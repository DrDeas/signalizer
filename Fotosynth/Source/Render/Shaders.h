/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    The Metal shader source, compiled when the view is created.

    The part between PORTABLE-BEGIN and PORTABLE-END is written in a small
    subset of Metal Shading Language that Tools/preview converts to GLSL
    mechanically, so the look can be checked in a browser on any machine.
    Keep it to: float/float2/float3/float4, plain functions marked `static`,
    `texture2d<float> name` parameters each followed by the shared `sampler s`,
    and `name.sample(s, uv)`.
*/

#pragma once

namespace fotosynth
{
    static const char* const shaderSource = R"METAL(
#include <metal_stdlib>
using namespace metal;

// Must match `Uniforms` in MetalView.mm, field for field: 160 bytes.
struct Uniforms
{
    float2 resolution;  // of the picture, in pixels
    float time;         // seconds since the view opened
    float flow;         // the scene's own clock, pushed along by the music
    float bass;
    float mid;
    float high;
    float kick;         // 1 on a kick, fading over a third of a second
    float react;
    float chaos;
    float trails;       // per-frame persistence of the previous picture, 0..1
    float heat;
    float brightness;
    float symmetry;     // 0 off, 1 mirror, 2 quad, 3 and up kaleidoscope segments
    float vignette;
    float level;
    float4 palette[5];  // background, shadow, mid, accent, glow (linear RGB)
    float2 blurStep;    // blur passes: one texel along the blur direction
    float2 padding;
};

struct VertexOut
{
    float4 position [[position]];
    float2 uv;
};

vertex VertexOut fs_vertex(uint vid [[vertex_id]])
{
    // One triangle that covers the whole screen. uv has its origin at the
    // top left, like Metal's textures, so one pass can sample the last.
    float2 p = float2(float((vid << 1) & 2), float(vid & 2));
    VertexOut out;
    out.position = float4(p * 2.0 - 1.0, 0.0, 1.0);
    out.uv = float2(p.x, 1.0 - p.y);
    return out;
}

// PORTABLE-BEGIN

static float hash21(float2 p)
{
    p = fract(p * float2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

static float valueNoise(float2 p)
{
    float2 i = floor(p);
    float2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + float2(1.0, 0.0));
    float c = hash21(i + float2(0.0, 1.0));
    float d = hash21(i + float2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

static float fbm(float2 p)
{
    float amplitude = 0.5;
    float sum = 0.0;
    for (int i = 0; i < 5; ++i)
    {
        sum += amplitude * valueNoise(p);
        p = p * 2.02 + float2(17.0, 9.0);
        amplitude *= 0.5;
    }
    return sum;
}

// ---- Scene: ink. Folding, domain-warped smoke. -------------------------

static float4 scenePass(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0) * 3.0;
    float t = u.flow;

    // Chaos sets how far the smoke folds; the bass folds it further.
    float warp = (0.7 + 2.6 * u.chaos) * (1.0 + 0.9 * u.bass * u.react);

    float2 q = float2(fbm(p + float2(0.0, t * 0.25)),
                      fbm(p + float2(5.2, -t * 0.20)));
    float2 r = float2(fbm(p + warp * q + float2(1.7, 9.2) + 0.150 * t),
                      fbm(p + warp * q + float2(8.3, 2.8) - 0.126 * t));
    float f = fbm(p + warp * r);
    float folds = length(r);

    float3 colour = u.palette[0].rgb;
    colour = mix(colour, u.palette[1].rgb, smoothstep(0.26, 0.52, f));
    colour = mix(colour, u.palette[2].rgb, smoothstep(0.46, 0.80, f));
    colour = mix(colour, u.palette[3].rgb, smoothstep(0.62, 1.05, folds) * (0.40 + 0.60 * u.mid));

    // Fine detail that the highs light up, and light that a kick pushes
    // through the brightest folds. Both go above 1.0 so the bloom finds them.
    float detail = fbm(p * 4.0 + warp * r + float2(t * 0.3, 0.0));
    float sparks = smoothstep(0.58, 0.92, detail) * u.high * u.react;
    float crest = smoothstep(0.62, 0.95, f * 0.6 + folds * 0.5);
    float3 glow = u.palette[4].rgb;
    // Heat makes the lit parts of the smoke burn brighter.
    colour *= 1.0 + 0.9 * u.heat * smoothstep(0.40, 0.85, f);
    colour += glow * sparks * 0.9;
    colour += glow * crest * (0.04 + 0.55 * u.heat + (1.0 + 1.4 * u.heat) * u.kick * u.react);

    return float4(colour, 1.0);
}

// ---- Frame: symmetry and trails. --------------------------------------

static float2 foldSymmetry(float2 uv, float symmetry, float aspect)
{
    if (symmetry < 0.5)
        return uv;

    float2 p = (uv - 0.5) * float2(aspect, 1.0);
    if (symmetry < 1.5)
    {
        p.x = abs(p.x);
    }
    else if (symmetry < 2.5)
    {
        p = abs(p);
    }
    else
    {
        float segment = 6.28318530718 / floor(symmetry + 0.5);
        float angle = atan2(p.y, p.x) + 3.14159265359;
        angle = angle - segment * floor(angle / segment);
        angle = abs(angle - segment * 0.5);
        p = length(p) * float2(cos(angle), sin(angle));
    }
    return p / float2(aspect, 1.0) + 0.5;
}

static float4 framePass(float2 uv, Uniforms u, texture2d<float> scene, sampler s, texture2d<float> previous, sampler s2)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float3 current = scene.sample(s, foldSymmetry(uv, u.symmetry, aspect)).rgb;

    // The previous picture, drawn back very slightly larger so trails
    // drift outwards instead of sitting still, then faded.
    float2 from = (uv - 0.5) * (1.0 - 0.006 * u.chaos) + 0.5;
    float3 before = previous.sample(s2, from).rgb * u.trails;

    return float4(max(current, before), 1.0);
}

// ---- Bloom: keep the bright parts, blur them. ---------------------------

static float4 brightPass(float2 uv, Uniforms u, texture2d<float> picture, sampler s)
{
    float3 c = picture.sample(s, uv).rgb;
    float peak = max(c.r, max(c.g, c.b));
    // Heat lowers the bar: at zero only the brightest light glows, at full
    // the picture's own mid-tones do too.
    float threshold = mix(0.90, 0.06, u.heat);
    return float4(c * smoothstep(threshold, threshold + 0.50, peak), 1.0);
}

static float4 blurPass(float2 uv, Uniforms u, texture2d<float> picture, sampler s)
{
    float3 sum = picture.sample(s, uv).rgb * 0.2270270270;
    sum += picture.sample(s, uv + u.blurStep * 1.3846153846).rgb * 0.3162162162;
    sum += picture.sample(s, uv - u.blurStep * 1.3846153846).rgb * 0.3162162162;
    sum += picture.sample(s, uv + u.blurStep * 3.2307692308).rgb * 0.0702702703;
    sum += picture.sample(s, uv - u.blurStep * 3.2307692308).rgb * 0.0702702703;
    return float4(sum, 1.0);
}

// ---- Output: add the bloom, expose, tone map. --------------------------

static float4 outputPass(float2 uv, Uniforms u, texture2d<float> picture, sampler s, texture2d<float> bloom, sampler s2)
{
    float3 c = picture.sample(s, uv).rgb;
    float3 halo = bloom.sample(s2, uv).rgb;
    c += halo * (2.0 * u.heat) * (1.0 + 0.4 * u.kick * u.react);

    c *= 0.4 + 1.2 * u.brightness;

    float2 v = uv - 0.5;
    c *= 1.0 - u.vignette * 2.2 * dot(v, v);

    // Leave the lower tones as they are and roll the highlights off
    // smoothly instead of clipping, then encode
    // for the display. A little noise hides banding in dark gradients.
    c = max(c, float3(0.0));
    float3 over = max(c - float3(0.7), float3(0.0));
    c = min(c, float3(0.7)) + 0.3 * (float3(1.0) - exp(-over / 0.3));
    c = pow(c, float3(1.0 / 2.2));
    c += (hash21(uv * u.resolution + fract(u.time)) - 0.5) / 255.0;
    return float4(c, 1.0);
}

// PORTABLE-END

fragment float4 fs_scene(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return scenePass(in.uv, u);
}

fragment float4 fs_frame(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]],
                         texture2d<float> scene [[texture(0)]], texture2d<float> previous [[texture(1)]],
                         sampler s [[sampler(0)]])
{
    return framePass(in.uv, u, scene, s, previous, s);
}

fragment float4 fs_bright(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]],
                          texture2d<float> picture [[texture(0)]], sampler s [[sampler(0)]])
{
    return brightPass(in.uv, u, picture, s);
}

fragment float4 fs_blur(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]],
                        texture2d<float> picture [[texture(0)]], sampler s [[sampler(0)]])
{
    return blurPass(in.uv, u, picture, s);
}

fragment float4 fs_output(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]],
                          texture2d<float> picture [[texture(0)]], texture2d<float> bloom [[texture(1)]],
                          sampler s [[sampler(0)]])
{
    return outputPass(in.uv, u, picture, s, bloom, s);
}
)METAL";
}
