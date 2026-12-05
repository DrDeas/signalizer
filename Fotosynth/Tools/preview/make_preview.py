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
    text = re.sub(r"\bfloat([234])\b", r"vec\1", text)
    text = text.replace("static ", "").replace("atan2(", "atan(")
    return text

palettes = []
for name, colours in re.findall(r'\{ "(\w+)",\s*\{([^}]*)\} \}', (root / "Source/Render/Palettes.h").read_text()):
    palettes.append({"name": name, "colours": [int(c, 16) for c in colours.split(",")]})

prelude = "#version 300 es\nprecision highp float;\n" + to_glsl(uniforms) + """
uniform Uniforms u;
uniform sampler2D texA;
uniform sampler2D texB;
in vec2 vUv;
out vec4 fragColor;
""" + to_glsl(portable)

# Scenes.h names each scene's fragment function, e.g. fs_scene_drift, whose
# portable body is sceneDrift.
scene_names = re.findall(r'\{ "(\w+)",\s*"fs_scene_(\w+)" \}', (root / "Source/Render/Scenes.h").read_text())
mains = {
    "frame": "fragColor = framePass(vUv, u, texA, texB);",
    "bright": "fragColor = brightPass(vUv, u, texA);",
    "blur": "fragColor = blurPass(vUv, u, texA);",
    "output": "fragColor = outputPass(vUv, u, texA, texB);",
}
for index, (name, key) in enumerate(scene_names):
    mains["scene%d" % index] = "fragColor = scene%s(vUv, u);" % key.capitalize()
shaders = {k: prelude + "\nvoid main() { " + v + " }\n" for k, v in mains.items()}

page = (Path(__file__).parent / "page.html").read_text()
page = page.replace("/*SHADERS*/", json.dumps(shaders)).replace("/*PALETTES*/", json.dumps(palettes))
Path(sys.argv[1]).write_text(page)
print("wrote", sys.argv[1])
