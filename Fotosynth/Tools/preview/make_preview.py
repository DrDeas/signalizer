#!/usr/bin/env python3
"""Builds a WebGL page from Fotosynth's Metal shaders, to check the look in a browser.

    python3 Tools/preview/make_preview.py out.html

It converts the PORTABLE section of Source/Render/Shaders.h to GLSL with plain
text substitutions and wraps it in a page that runs the same passes as the
Metal renderer (scene, frame, bright, blur x2, output) with synthetic audio.
Query parameters set the controls, e.g. ?palette=3&symmetry=6&trails=0.8.
The picture is upside down compared with Metal; nothing here depends on that.
"""
import json, re, sys
from pathlib import Path

root = Path(__file__).resolve().parents[2]
source = (root / "Source/Render/Shaders.h").read_text()
portable = source.split("// PORTABLE-BEGIN")[1].split("// PORTABLE-END")[0]
uniforms = re.search(r"struct Uniforms\s*\{.*?\};", source, re.S).group(0)

def to_glsl(text):
    text = re.sub(r"texture2d<float> (\w+), sampler \w+", r"sampler2D \1", text)
    text = re.sub(r"(\w+)\.sample\(\w+, ", r"texture(\1, ", text)
    text = re.sub(r"\b(data|scene|previous|picture|bloom), s2?\b", r"\1", text)  # a texture passed on with its sampler
    text = re.sub(r"\bfloat([234])\b", r"vec\1", text)
    text = text.replace("static ", "").replace("atan2(", "atan(")
    return text

palettes = []
for name, colours in re.findall(r'\{ "([\w ]+)",\s*\{([^}]*)\}[^}]*\}', (root / "Source/Render/Palettes.h").read_text()):
    palettes.append({"name": name, "colours": [int(c, 16) for c in colours.split(",")]})

declarations = "#version 300 es\nprecision highp float;\n" + to_glsl(uniforms) + """
uniform Uniforms u;
uniform sampler2D texA;
uniform sampler2D texB;
"""
body = to_glsl(portable)
prelude = declarations + "in vec2 vUv;\nout vec4 fragColor;\n" + body

mains = {
    "frame": "fragColor = framePass(vUv, u, texA, texB);",
    "bright": "fragColor = brightPass(vUv, u, texA);",
    "blur": "fragColor = blurPass(vUv, u, texA);",
    "output": "fragColor = outputPass(vUv, u, texA, texB);",
}

# Scenes.h lists each scene: its fragment function (fs_scene_drift, whose
# portable body is sceneDrift), and for a scene drawn as points its vertex
# function and how many points. A scene's uv has its origin at the top left,
# as in Metal, so it is flipped here.
scene_rows = re.findall(r'\{ "([\w ]+)",\s*"fs_scene_(\w+)",\s*(nullptr|"\w+"),\s*(\d+),\s*(true|false)[^}]*\}',
                        (root / "Source/Render/Scenes.h").read_text())
shaders = {k: prelude + "\nvoid main() { " + v + " }\n" for k, v in mains.items()}
scenes = []
flipped = "vec2(vUv.x, 1.0 - vUv.y)"
for index, (name, key, vertex, count, uses_data) in enumerate(scene_rows):
    entry = {"name": name, "points": int(count), "data": uses_data == "true"}
    if int(count) > 0:
        shaders["scene%d" % index] = (declarations + "in vec3 vColour;\nout vec4 fragColor;\n" + body
            + "\nvoid main() { fragColor = %sSprite(gl_PointCoord, vColour); }\n" % key)
        entry["vertex"] = (declarations + "out vec3 vColour;\n" + body
            + "\nvoid main() { vec4 p = %sPosition(float(gl_VertexID), u); gl_Position = vec4(p.xy, 0.0, 1.0);"
              " gl_PointSize = p.w; vColour = %sColour(float(gl_VertexID), u) * p.z; }\n" % (key, key))
    else:
        call = "scene%s(%s, u%s)" % (key.capitalize(), flipped, ", texA" if uses_data == "true" else "")
        shaders["scene%d" % index] = prelude + "\nvoid main() { fragColor = %s; }\n" % call
    scenes.append(entry)

page = (Path(__file__).parent / "page.html").read_text()
page = (page.replace("/*SHADERS*/", json.dumps(shaders)).replace("/*PALETTES*/", json.dumps(palettes))
            .replace("/*SCENES*/", json.dumps(scenes)))
Path(sys.argv[1]).write_text(page)
print("wrote", sys.argv[1])
