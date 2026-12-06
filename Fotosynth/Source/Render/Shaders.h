/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    The Metal shader source, compiled when the view is created.

    The part between PORTABLE-BEGIN and PORTABLE-END is written in a small
    subset of Metal Shading Language that Tools/preview converts to GLSL
    mechanically, so the look can be checked in a browser on any machine.
    Keep it to: float/float2/float3/float4, plain functions marked `static`,
    `texture2d<float> name` parameters each followed by a `sampler` parameter
    (and passed on as `name, s`), and `name.sample(s, uv)`.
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
    float transition;   // 1 normally; runs from 0 to 1 while the picture dissolves into a new look
    float4 palette[5];  // background, shadow, mid, accent, glow (linear RGB)
    float2 blurStep;    // blur passes: one texel along the blur direction
    float morph;        // rises by one, smoothly, on each accent
    float accent;       // 1 on an accent, fading over about a second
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

// Shared helpers for the scenes.

static float wrap(float x, float y)
{
    return x - y * floor(x / y);
}

static float2 rotate2(float2 p, float angle)
{
    float c = cos(angle);
    float s = sin(angle);
    return float2(c * p.x - s * p.y, s * p.x + c * p.y);
}

// The palette as one gradient: 0 is the background, 1 is the glow.
static float3 ramp(Uniforms u, float t)
{
    t = clamp(t, 0.0, 1.0) * 4.0;
    float3 c = mix(u.palette[0].rgb, u.palette[1].rgb, clamp(t, 0.0, 1.0));
    c = mix(c, u.palette[2].rgb, clamp(t - 1.0, 0.0, 1.0));
    c = mix(c, u.palette[3].rgb, clamp(t - 2.0, 0.0, 1.0));
    c = mix(c, u.palette[4].rgb, clamp(t - 3.0, 0.0, 1.0));
    return c;
}

// The palette as a wheel: round its four colours and back to the first,
// with no seam, for patterns whose colour keeps turning.
static float3 wheel(Uniforms u, float t)
{
    t = fract(t) * 4.0;
    float3 c = mix(u.palette[1].rgb, u.palette[2].rgb, clamp(t, 0.0, 1.0));
    c = mix(c, u.palette[3].rgb, clamp(t - 1.0, 0.0, 1.0));
    c = mix(c, u.palette[4].rgb, clamp(t - 2.0, 0.0, 1.0));
    c = mix(c, u.palette[1].rgb, clamp(t - 3.0, 0.0, 1.0));
    return c;
}

// ---- Scene: Drift. Folding, domain-warped smoke. ------------------------

static float4 sceneDrift(float2 uv, Uniforms u)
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

// ---- Scene: Monolith. A folded crystal the camera circles. --------------

static float monolithMap(float3 p, float fold)
{
    float scale = 1.0;
    for (int i = 0; i < 7; ++i)
    {
        p = abs(p);
        if (p.x < p.y) { p.xy = p.yx; }
        if (p.x < p.z) { p.xz = p.zx; }
        if (p.y < p.z) { p.yz = p.zy; }
        p.xy = rotate2(p.xy, fold);
        p = p * 2.0 - float3(1.55, 0.95, 0.45);
        scale *= 2.0;
    }
    return (length(p) - 1.3) / scale;
}

// Where along the palette a point on the surface falls.
static float monolithTint(float3 p, float fold)
{
    float nearest = 10.0;
    for (int i = 0; i < 7; ++i)
    {
        p = abs(p);
        if (p.x < p.y) { p.xy = p.yx; }
        if (p.x < p.z) { p.xz = p.zx; }
        if (p.y < p.z) { p.yz = p.zy; }
        p.xy = rotate2(p.xy, fold);
        p = p * 2.0 - float3(1.55, 0.95, 0.45);
        nearest = min(nearest, length(p) * 0.35);
    }
    return clamp(nearest, 0.0, 1.0);
}

static float4 sceneMonolith(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 screen = (uv - 0.5) * float2(aspect, 1.0);

    // Each accent eases the fold to a new angle, regrowing the crystal.
    float fold = 0.35 + 0.30 * sin(u.morph * 1.9) + 0.25 * (u.chaos - 0.5) + 0.03 * u.bass * u.react;

    float orbit = u.flow * 0.12;
    float distance = 4.6 - 0.30 * u.bass * u.react;
    float3 eye = float3(sin(orbit) * distance, 0.9 * sin(orbit * 0.6), cos(orbit) * distance);
    float3 forward = normalize(-eye);
    float3 right = normalize(cross(float3(0.0, 1.0, 0.0), forward));
    float3 up = cross(forward, right);
    float3 ray = normalize(forward * 1.5 + right * screen.x + up * screen.y);

    float travelled = 0.0;
    float halo = 0.0;
    float steps = 0.0;
    bool hit = false;
    for (int i = 0; i < 80; ++i)
    {
        float d = monolithMap(eye + ray * travelled, fold);
        halo += 0.004 / (0.02 + d * d * 60.0);
        if (d < 0.0012 * travelled)
        {
            hit = true;
            break;
        }
        travelled += d * 0.9;
        steps += 1.0;
        if (travelled > 9.0)
        {
            break;
        }
    }

    float3 glow = u.palette[4].rgb;
    float3 colour = u.palette[0].rgb * (1.0 - 0.5 * length(screen)) + u.palette[1].rgb * 0.25 * max(0.0, 0.6 - length(screen));

    if (hit)
    {
        float3 p = eye + ray * travelled;
        float e = 0.0015 * travelled;
        float3 normal = normalize(float3(
            monolithMap(p + float3(e, 0.0, 0.0), fold) - monolithMap(p - float3(e, 0.0, 0.0), fold),
            monolithMap(p + float3(0.0, e, 0.0), fold) - monolithMap(p - float3(0.0, e, 0.0), fold),
            monolithMap(p + float3(0.0, 0.0, e), fold) - monolithMap(p - float3(0.0, 0.0, e), fold)));

        float3 light = normalize(float3(0.6, 0.8, -0.4));
        float diffuse = max(dot(normal, light), 0.0);
        float rim = pow(1.0 - max(dot(normal, -ray), 0.0), 3.0);
        float occlusion = 1.0 - steps / 80.0;
        occlusion = occlusion * occlusion;

        float tint = monolithTint(p, fold);
        float3 surface = ramp(u, 0.25 + 0.6 * tint);
        colour = surface * (0.06 + 0.80 * diffuse) * occlusion;
        colour += u.palette[3].rgb * rim * (0.35 + 0.65 * u.mid) * occlusion;

        // Kicks light the crevices; the highs glint on the edges.
        colour += glow * (1.0 - occlusion) * (0.04 + 1.4 * u.kick * u.react);
        colour += glow * rim * rim * u.high * u.react * 0.8;
        colour = mix(colour, u.palette[0].rgb, clamp(travelled / 9.0, 0.0, 1.0) * 0.6);
    }

    // A haze of light around the structure, stronger with heat and on kicks.
    colour += u.palette[2].rgb * halo * (0.04 + 0.30 * u.heat + 0.50 * u.kick * u.react);
    return float4(colour, 1.0);
}

// ---- Scene: Conduit. An endless tunnel of lit rings. --------------------

static float4 sceneConduit(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0);

    // The tunnel's centre wanders a little, more with chaos.
    p += 0.10 * u.chaos * float2(sin(u.flow * 0.31), cos(u.flow * 0.23));

    float radius = max(length(p), 0.0005);
    float depth = 0.35 / radius;
    float travel = depth + u.flow * 0.9;
    float angle = atan2(p.y, p.x) / 6.28318530718 + 0.5;
    angle += (0.05 + 0.25 * u.chaos) * depth * sin(u.flow * 0.11);

    // Rings along the tunnel, split into panels around it. Each accent
    // re-divides the panels.
    float ring = floor(travel * 3.0);
    float along = fract(travel * 3.0);
    float panels = 8.0 + 4.0 * floor(wrap(u.morph + 0.5, 4.0));
    float panel = floor(wrap(angle + ring * 0.07, 1.0) * panels);
    float around = fract(wrap(angle + ring * 0.07, 1.0) * panels);

    float cell = hash21(float2(ring, panel));
    float edge = smoothstep(0.0, 0.06, along) * smoothstep(1.0, 0.90, along)
               * smoothstep(0.0, 0.05, around) * smoothstep(1.0, 0.95, around);

    float3 colour = ramp(u, 0.10 + 0.45 * cell) * edge * (0.30 + 0.50 * cell);

    // Some panels are lamps: the mids set how many are lit, the highs make them flicker.
    float lamp = step(1.0 - (0.06 + 0.22 * u.mid * u.react), hash21(float2(panel, ring) + 3.7));
    float flicker = 0.6 + 0.4 * sin(u.time * 12.0 * hash21(float2(ring, panel) + 9.1)) * u.high;
    colour += u.palette[3].rgb * lamp * edge * flicker * 1.1;

    // The seams between rings glow, and each kick sends a front of light away down the tunnel.
    float seam = 1.0 - smoothstep(0.0, 0.10, along);
    float front = exp(-abs(depth - (1.0 - u.kick) * 9.0) * 2.0) * u.kick * u.react;
    float3 glow = u.palette[4].rgb;
    colour += glow * seam * edge * (0.10 + 0.5 * u.bass * u.react);
    colour += glow * front * (0.12 + 1.3 * edge);

    // Far away the tunnel fades into the background, around a soft light at the end.
    float fog = exp(-depth * 0.22);
    colour = mix(u.palette[0].rgb, colour, fog);
    // The nearest rings, at the edge of the picture, fall into shadow.
    colour *= smoothstep(0.15, 1.1, depth);
    colour += u.palette[2].rgb * (1.0 - fog) * exp(-radius * 9.0) * (0.5 + 1.0 * u.bass * u.react);
    return float4(colour, 1.0);
}

// ---- Scene: Resonance. Sand gathering on a vibrating plate. --------------

// The figure a square plate makes for one pair of mode numbers.
static float plateFigure(float2 p, float index)
{
    float n = 1.0 + wrap(index * 2.0 + 1.0, 5.0);
    float m = n + 1.0 + wrap(index * 3.0, 4.0);
    float pi = 3.14159265359;
    return cos(n * pi * p.x) * cos(m * pi * p.y) - cos(m * pi * p.x) * cos(n * pi * p.y);
}

static float4 sceneResonance(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0) * 2.0;

    // Each accent moves the plate on to its next figure; the sand flows
    // from one to the other as the morph value passes between whole numbers.
    float index = floor(u.morph);
    float blend = smoothstep(0.0, 1.0, fract(u.morph));
    float figure = mix(plateFigure(p, index), plateFigure(p, index + 1.0), blend);

    // A kick tosses the sand off the lines for a moment; chaos keeps it restless.
    float toss = (0.5 * u.kick * u.react + 0.10 * u.chaos) * (valueNoise(p * 9.0 + u.flow * 2.0) - 0.5);
    float distance = abs(figure + toss);

    // Sand settles where the plate is still. The bass widens the lines.
    float width = 0.05 + 0.10 * u.bass * u.react + 0.04 * u.chaos;
    float settled = smoothstep(width, 0.0, distance);
    float nearby = smoothstep(width * 5.0, 0.0, distance);

    // Individual grains: a fine grid, each cell with its own brightness.
    float2 grid = uv * u.resolution / 2.0;
    float grain = hash21(floor(grid));
    float twinkle = hash21(floor(grid) + floor(u.time * 12.0));
    float sand = settled * step(0.25, grain) * (0.45 + 0.55 * grain) + nearby * 0.5 * step(0.86, grain);

    float3 colour = u.palette[0].rgb + u.palette[1].rgb * 0.25 * nearby;
    colour += ramp(u, 0.45 + 0.4 * grain) * sand;
    colour += u.palette[4].rgb * settled * step(0.93, twinkle) * u.high * u.react * 2.0;
    colour += u.palette[4].rgb * settled * (0.05 + 0.9 * u.kick * u.react) * grain;
    return float4(colour, 1.0);
}

// ---- Scene: Spectra. The sound itself: its spectrum and its waveform. ----
//
// `data` is a 256 x 4 texture: row 0 is the spectrum on a logarithmic
// frequency scale (0 is silence, 1 full scale), row 1 its peak-hold trace,
// rows 2 and 3 the left and right waveform (-1 to 1).

static float dataRow(texture2d<float> data, sampler s, float x, float row)
{
    return data.sample(s, float2(clamp(x, 0.002, 0.998), (row + 0.5) / 4.0)).r;
}

static float4 sceneSpectra(float2 uv, Uniforms u, texture2d<float> data, sampler s)
{
    float x = uv.x;
    float3 colour = u.palette[0].rgb;

    // Faint level lines behind everything.
    float base = 0.90;
    float tall = 0.52;
    float above = base - uv.y;
    float rule = 1.0 - smoothstep(0.0, 0.004, abs(fract(above / tall * 4.0 + 0.5) - 0.5) * tall / 4.0);
    colour += u.palette[1].rgb * 0.35 * rule * step(0.0, above) * step(above, tall);

    // The spectrum. Chaos turns the smooth curve into bars, fewer as it rises.
    float columns = mix(256.0, 20.0, smoothstep(0.15, 1.0, u.chaos));
    float cell = x * columns;
    float xq = u.chaos > 0.15 ? (floor(cell) + 0.5) / columns : x;
    float gap = u.chaos > 0.15 ? smoothstep(0.0, 0.10, fract(cell)) * smoothstep(1.0, 0.90, fract(cell)) : 1.0;

    float level = dataRow(data, s, xq, 0.0);
    float held = dataRow(data, s, xq, 1.0);
    float height = level * tall;

    float inside = step(0.0, above) * smoothstep(height, height - 0.004, above) * gap;
    float3 tint = ramp(u, 0.30 + 0.62 * x);
    colour += tint * inside * (0.30 + 0.70 * clamp(above / max(height, 0.001), 0.0, 1.0));

    // A bright edge along the top of the spectrum, and the peak trace above it.
    float3 glow = u.palette[4].rgb;
    colour += glow * exp(-abs(above - height) * 260.0) * gap * (0.45 + 1.3 * u.kick * u.react) * step(0.004, height);
    colour += u.palette[3].rgb * exp(-abs(above - held * tall) * 420.0) * gap * 0.9 * step(0.004, held);

    // A dim reflection below the baseline.
    float below = -above;
    colour += tint * 0.16 * step(0.0, below) * smoothstep(height * 0.35, 0.0, below) * gap;

    // The upper part is shared by the waveform, on the left, and the stereo
    // picture, in a circle on the right.
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float centre = 0.20;
    float scopeRadius = min(0.15, 0.20 * aspect);
    float scopeWidth = (2.0 * scopeRadius + 0.05) / aspect; // as a share of the picture's width
    float waveEnd = 1.0 - scopeWidth;

    // The waveform, drawn as a line. Where it is steep the line is given
    // the thickness it needs to stay unbroken.
    float swing = 0.15 * (0.6 + 0.8 * u.react);
    float wx = x / waveEnd;
    float here = dataRow(data, s, wx, 2.0);
    float beside = dataRow(data, s, wx + 1.5 / (u.resolution.x * waveEnd), 2.0);
    float y = centre - here * swing;
    float steep = abs(beside - here) * swing;
    float off = abs(uv.y - y);
    float inWave = smoothstep(waveEnd, waveEnd - 0.02, x);
    colour += u.palette[3].rgb * smoothstep(0.0035 + steep, 0.0, off) * inWave;
    colour += glow * exp(-off * 70.0) * (0.25 + 0.5 * u.high * u.react) * inWave;

    // The stereo picture: every moment of sound is a point, as far right
    // as the right channel is ahead of the left, as high as the two agree.
    // Mono sound draws an upright line, wide stereo a cloud, out-of-phase
    // sound a level line.
    float2 scopeCentre = float2((1.0 - scopeWidth * 0.5) * aspect, centre);
    float2 at = float2(x * aspect, uv.y) - scopeCentre;
    float away = length(at);
    if (away < scopeRadius * 1.25)
    {
        // The dial: a ring, and the two channels' axes as faint diagonals.
        colour += u.palette[1].rgb * 0.9 * exp(-abs(away - scopeRadius) * 380.0);
        float axes = min(abs(at.x - at.y), abs(at.x + at.y)) * 0.7071;
        colour += u.palette[1].rgb * 0.45 * exp(-axes * 420.0) * step(away, scopeRadius);

        float gain = scopeRadius * 0.7071 * (0.75 + 0.5 * u.react);
        float light = 0.0;
        float2 from = float2(0.0);
        for (int i = 0; i < 128; ++i)
        {
            float tx = (float(i) * 2.0 + 0.5) / 256.0;
            float left = dataRow(data, s, tx, 2.0);
            float right = dataRow(data, s, tx, 3.0);
            float2 to = float2(right - left, -(left + right)) * gain;
            if (i > 0)
            {
                // The distance from this pixel to the stroke between two moments.
                float2 along = to - from;
                float2 rel = at - from;
                float h = clamp(dot(rel, along) / max(dot(along, along), 0.0000001), 0.0, 1.0);
                float d = length(rel - along * h);
                // Fast strokes are fainter, as on a real scope.
                light += exp(-d * d * 90000.0) / (1.0 + length(along) * 60.0);
            }
            from = to;
        }
        float trace = 1.0 - exp(-light * 0.9);
        colour += mix(u.palette[3].rgb, glow, trace) * trace * (0.9 + 0.6 * u.kick * u.react) * smoothstep(scopeRadius * 1.2, scopeRadius, away);
    }

    return float4(colour, 1.0);
}

// ---- Scene: Murmuration. A swarm of points that gathers into shapes. -----
//
// Unlike the other scenes this one is drawn as points, each placed by
// these functions from nothing but its number, so there is no state to
// keep: the same moment always draws the same swarm.

static float hash11(float n)
{
    return fract(sin(n * 12.9898) * 43758.5453);
}

static float3 murmurationShape(float shape, float id, float t, float h1, float h2, float h3)
{
    float tau = 6.28318530718;
    if (shape < 0.5)
    {
        // A sphere, evenly covered.
        float z = 1.0 - 2.0 * t;
        float r = sqrt(max(0.0, 1.0 - z * z));
        float a = id * 2.39996323;
        return float3(r * cos(a), z, r * sin(a)) * 0.95;
    }
    if (shape < 1.5)
    {
        // A ring.
        float a = tau * h1;
        float b = tau * h2;
        float r = 0.80 + 0.26 * cos(b);
        return float3(r * cos(a), 0.26 * sin(b), r * sin(a));
    }
    if (shape < 2.5)
    {
        // Two strands wound round each other.
        float along = t * 2.0 - 1.0;
        float a = along * 8.0 + step(0.5, h1) * 3.14159265;
        float r = 0.42 + 0.06 * h2;
        return float3(r * cos(a), along * 1.15, r * sin(a));
    }
    if (shape < 3.5)
    {
        // A three-armed spiral disc.
        float r = pow(h1, 0.6) * 1.15;
        float a = floor(h2 * 3.0) * 2.0943951 + r * 4.5 + (h3 - 0.5) * 0.55;
        return float3(r * cos(a), (hash11(id * 3.7) - 0.5) * 0.14 * (1.3 - r), r * sin(a));
    }
    // A rippling sheet.
    float gx = h1 * 2.0 - 1.0;
    float gz = h2 * 2.0 - 1.0;
    return float3(gx * 1.25, 0.16 * sin(gx * 5.0) + 0.16 * cos(gz * 4.0), gz * 1.25);
}

// Where point number `id` is: xy in clip space, z its brightness from depth, w its size in pixels.
static float4 murmurationPosition(float id, Uniforms u)
{
    float count = 200000.0;
    float t = id / count;
    float h1 = hash11(id * 0.731 + 1.3);
    float h2 = hash11(id * 1.618 + 7.7);
    float h3 = hash11(id * 2.399 + 3.1);

    // Each accent sends the swarm on to its next shape.
    float index = floor(u.morph);
    float blend = smoothstep(0.0, 1.0, fract(u.morph));
    float3 from = murmurationShape(wrap(index, 5.0), id, t, h1, h2, h3);
    float3 to = murmurationShape(wrap(index + 1.0, 5.0), id, t, h1, h2, h3);
    float3 p = mix(from, to, blend);

    // On the way between shapes the points swirl, each by its own amount.
    p.xz = rotate2(p.xz, sin(blend * 3.14159265) * (h3 - 0.5) * 2.5);

    // The bass makes the swarm breathe; a kick throws it outwards.
    p *= 1.0 + 0.12 * u.bass * u.react + 0.35 * u.kick * u.react * h3;

    // Chaos loosens the points from their places.
    float n = u.flow * 0.6 + id * 0.01;
    float loose = 0.012 + 0.16 * u.chaos * u.chaos;
    p += float3(sin(n * 1.3 + h1 * 40.0), sin(n * 1.7 + h2 * 40.0), sin(n * 1.1 + h3 * 40.0)) * loose;

    // The whole swarm turns slowly, tilted toward the viewer.
    p.xz = rotate2(p.xz, u.flow * 0.15);
    p.yz = rotate2(p.yz, 0.40 + 0.15 * sin(u.flow * 0.07));

    float depth = p.z + 2.7;
    float focal = 1.9 / depth;
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float size = (1.1 + 2.0 * h3 * h3) * focal * u.resolution.y / 1080.0 * (1.0 + 0.5 * u.kick * u.react);

    // A point cannot be drawn smaller than one pixel. Where it should be,
    // it is dimmed instead, so the swarm is as bright in a small picture as
    // in a large one.
    float shown = max(size, 1.0);
    float light = clamp(2.2 - depth * 0.60, 0.15, 1.5) * (size * size) / (shown * shown);
    return float4(p.x * focal / aspect, p.y * focal, light, shown);
}

static float3 murmurationColour(float id, Uniforms u)
{
    float h2 = hash11(id * 1.618 + 7.7);
    float3 c = ramp(u, 0.32 + 0.64 * h2) * (0.55 + 0.75 * u.heat);

    // The highs set single points sparkling.
    float spark = step(0.988, hash11(id * 0.37 + floor(u.time * 10.0) * 1.7));
    c += u.palette[4].rgb * spark * u.high * u.react * 6.0;
    return c;
}

// One point: a soft round dot.
static float4 murmurationSprite(float2 coord, float3 colour)
{
    float d = clamp(1.0 - length(coord - 0.5) * 2.0, 0.0, 1.0);
    return float4(colour * d * d, 1.0);
}

// ---- Scene: Cosmos. A flight through the cosmic web. ---------------------
//
// Glowing knots joined by filaments, on every side, without end. The web
// is a lattice of cells, each with one knot somewhere inside it; a point
// of light belongs either to a knot or to the thread between two knots.

static float3 cosmosHash3(float3 cell)
{
    float n = dot(cell, float3(127.1, 311.7, 74.7));
    return float3(hash11(n), hash11(n + 19.19), hash11(n + 47.77));
}

// Where the knot of a cell is: somewhere inside it, swaying slowly.
static float3 cosmosKnot(float3 cell, float t)
{
    float3 h = cosmosHash3(cell);
    return cell + 0.5 + 0.34 * (h - 0.5) * 2.0 + 0.07 * sin(t * 0.35 + h * 40.0);
}

// x: 0 for a knot's point, 1 for a thread's. y: how far along the thread. z, w: two random numbers.
static float4 cosmosKind(float id)
{
    float isThread = step(0.22, hash11(id * 0.917 + 2.1));
    float along = hash11(id * 1.37 + 5.5);
    // Threads are denser near the knots they join.
    along = 0.5 + 0.5 * sign(along - 0.5) * pow(abs(along * 2.0 - 1.0), 0.65);
    return float4(isThread, along, hash11(id * 2.11 + 0.7), hash11(id * 3.07 + 9.1));
}

static float4 cosmosPosition(float id, Uniforms u)
{
    float4 kind = cosmosKind(id);
    float deep = 9.0; // how far ahead the web is drawn before it repeats
    float camera = u.flow * 0.22;

    // The point's cell: within three cells of the path, and always ahead.
    float3 cell = floor(float3(hash11(id * 0.613 + 1.0) * 6.0 - 3.0, hash11(id * 0.829 + 4.0) * 6.0 - 3.0, hash11(id * 1.091 + 8.0) * deep));
    cell.z += deep * ceil((camera - 0.6 - cell.z) / deep);

    float3 knot = cosmosKnot(cell, u.flow);
    float3 p = knot;
    float3 scatter = float3(hash11(id * 4.1 + 0.3), hash11(id * 5.3 + 0.9), hash11(id * 6.7 + 2.2)) - 0.5;
    if (kind.x < 0.5)
    {
        // A knot: a ball of points, tight at its heart, swelling with the bass.
        float spread = 0.03 + 0.16 * kind.z * kind.z * kind.z;
        p += normalize(scatter + 0.0001) * spread * (1.0 + 0.9 * u.bass * u.react + 0.8 * u.kick * u.react);
    }
    else
    {
        // A thread to the knot of the next cell along one of the three axes, sagging a little.
        float axis = floor(kind.w * 3.0);
        float3 step_ = axis < 0.5 ? float3(1.0, 0.0, 0.0) : axis < 1.5 ? float3(0.0, 1.0, 0.0) : float3(0.0, 0.0, 1.0);
        float3 other = cosmosKnot(cell + step_, u.flow);
        float3 sag = (cosmosHash3(cell + step_ * 0.5) - 0.5) * 0.45;
        p = mix(knot, other, kind.y) + sag * sin(kind.y * 3.14159265) + scatter * (0.012 + 0.10 * u.chaos * u.chaos);
    }

    // The view: straight ahead, rolling slowly.
    float3 rel = p - float3(0.0, 0.0, camera);
    rel.xy = rotate2(rel.xy, u.flow * 0.03);
    float depth = rel.z;
    if (depth < 0.05)
        return float4(3.0, 3.0, 0.0, 1.0); // behind the eye: off the picture

    float focal = 1.15 / depth;
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float size = (kind.x < 0.5 ? 2.2 + 3.5 * kind.w : 1.3 + 1.2 * kind.z) * focal * u.resolution.y / 1080.0;
    float shown = clamp(size, 1.0, 64.0);
    float light = exp(-depth * 0.36) * smoothstep(0.05, 0.5, depth) * smoothstep(deep, deep - 2.0, depth)
                * (size * size) / (shown * shown) * (kind.x < 0.5 ? 2.6 : 3.2);
    return float4(rel.x * focal / aspect, -rel.y * focal, light, shown);
}

static float3 cosmosColour(float id, Uniforms u)
{
    float4 kind = cosmosKind(id);
    float band = hash11(id * 0.613 + 1.0) + hash11(id * 1.091 + 8.0) * 3.0; // from where it lies in the web
    // Colour sweeps through the web in slow bands.
    float turn = 0.5 + 0.5 * sin(band * 1.7 + u.flow * 0.16 + u.morph * 1.57);
    float3 c;
    if (kind.x < 0.5)
        c = mix(u.palette[3].rgb, u.palette[4].rgb, 0.35 + 0.65 * (1.0 - kind.z)) * (0.8 + 1.6 * u.kick * u.react + 0.6 * u.bass * u.react);
    else
        c = ramp(u, 0.30 + 0.45 * turn + 0.15 * sin(kind.y * 3.14159265)) * (0.65 + 0.5 * u.mid * u.react);
    c *= 0.50 + 0.80 * u.heat;

    float spark = step(0.990, hash11(id * 0.37 + floor(u.time * 10.0) * 1.7));
    c += u.palette[4].rgb * spark * u.high * u.react * 5.0;
    return c;
}

static float4 cosmosSprite(float2 coord, float3 colour)
{
    return murmurationSprite(coord, colour);
}

// ---- Scene: Galaxy. Coiling arms of stars streaming past. -----------------

static float4 galaxyPosition(float id, Uniforms u)
{
    float deep = 12.0;
    // Each random number is drawn from the one before, so that no two of them march in step.
    float h1 = hash11(id * 0.731 + 1.3);
    float h2 = hash11(h1 * 917.3 + id * 0.0131);
    float h3 = hash11(h2 * 613.7 + id * 0.0173);
    float h4 = hash11(h3 * 431.1 + id * 0.0191);
    float h5 = hash11(h4 * 277.7 + id * 0.0211);

    // Nine in ten stars ride an arm; the rest are scattered between.
    float arms = floor(2.0 + 4.0 * u.chaos + 0.5);
    float arm = floor(h1 * arms);
    float loose = step(0.90, h4);
    // The arms lie on the wall of a wide tunnel, a band of stars each; the
    // scattered stars fill the space inside and outside it.
    float radius = mix(0.80 + 0.55 * h2 * h2, 0.2 + 3.0 * h2, loose);
    float z = wrap(h3 * deep - u.flow * 0.45, deep);

    // The arms wind as they go away, and the whole coil turns.
    float spread = (h5 - 0.5) * (h5 - 0.5) * sign(h5 - 0.5) * 1.5 + loose * (h1 - 0.5) * 6.0;
    float angle = arm * 6.28318530718 / arms + z * 0.62 + spread - u.flow * 0.08 + u.morph * 0.5;
    radius *= 1.0 + 0.10 * u.bass * u.react + 0.10 * u.kick * u.react * h4;
    float3 rel = float3(radius * cos(angle), radius * sin(angle), z);

    float depth = rel.z;
    if (depth < 0.06)
        return float4(3.0, 3.0, 0.0, 1.0);

    float focal = 1.05 / depth;
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float size = (1.4 + 4.0 * h4 * h4 * h4) * focal * u.resolution.y / 1080.0 * (1.0 + 0.4 * u.kick * u.react);
    float shown = clamp(size, 1.0, 48.0);
    float light = 3.6 * exp(-depth * 0.16) * smoothstep(0.06, 0.6, depth) * smoothstep(deep, deep - 2.5, depth) * (size * size) / (shown * shown);
    return float4(rel.x * focal / aspect, -rel.y * focal, light, shown);
}

static float3 galaxyColour(float id, Uniforms u)
{
    float h1 = hash11(id * 0.731 + 1.3);
    float h2 = hash11(h1 * 917.3 + id * 0.0131);
    float h3 = hash11(h2 * 613.7 + id * 0.0173);
    float h4 = hash11(h3 * 431.1 + id * 0.0191);
    float arms = floor(2.0 + 4.0 * u.chaos + 0.5);
    float arm = floor(h1 * arms);
    // Each arm has its own colour from the palette; the scattered stars are pale.
    float3 c = ramp(u, 0.36 + 0.60 * fract(arm / arms + 0.15 * h4 + u.morph * 0.25));
    c = mix(c, u.palette[4].rgb, step(0.90, h4) * 0.6);
    c *= (0.55 + 0.80 * u.heat) * (0.8 + 0.7 * u.bass * u.react);

    float spark = step(0.990, hash11(id * 0.37 + floor(u.time * 10.0) * 1.7));
    c += u.palette[4].rgb * spark * u.high * u.react * 5.0;
    return c;
}

static float4 galaxySprite(float2 coord, float3 colour)
{
    return murmurationSprite(coord, colour);
}

// ---- Scenes drawn as points, seen from the middle of a path. --------------

// Places a point at `rel` (already relative to the eye, z ahead) on the picture.
static float4 pointProject(float3 rel, Uniforms u, float baseSize, float deep, float fogRate, float gain)
{
    float depth = rel.z;
    if (depth < 0.06)
        return float4(3.0, 3.0, 0.0, 1.0); // behind the eye: off the picture
    float focal = 1.05 / depth;
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float size = baseSize * focal * u.resolution.y / 1080.0;
    float shown = clamp(size, 1.0, 48.0);
    float light = gain * exp(-depth * fogRate) * smoothstep(0.06, 0.6, depth) * smoothstep(deep, deep * 0.8, depth) * (size * size) / (shown * shown);
    return float4(rel.x * focal / aspect, -rel.y * focal, light, shown);
}

// Four random numbers for point `id`, each drawn from the one before so none march in step.
static float4 pointHash(float id)
{
    float h1 = hash11(id * 0.731 + 1.3);
    float h2 = hash11(h1 * 917.3 + id * 0.0131);
    float h3 = hash11(h2 * 613.7 + id * 0.0173);
    float h4 = hash11(h3 * 431.1 + id * 0.0191);
    return float4(h1, h2, h3, h4);
}

// A direction, evenly spread over the sphere, from two random numbers.
static float3 pointDirection(float a, float b)
{
    float z = 1.0 - 2.0 * a;
    float r = sqrt(max(0.0, 1.0 - z * z));
    return float3(r * cos(b * 6.28318530718), z, r * sin(b * 6.28318530718));
}

// ---- Scene: Rings. Paired hoops rocking against each other like a gyroscope.

static float4 ringsPosition(float id, Uniforms u)
{
    float4 h = pointHash(id);
    float deep = 14.4;
    float pair = floor(h.x * 16.0);
    float hoop = step(0.5, h.y);
    float z = wrap(pair * 0.9 - u.flow * 0.40, deep);
    float a = h.z * 6.28318530718;
    float rock = (0.35 + 0.6 * u.chaos) * sin(u.flow * 0.45 + pair * 1.3 + u.morph) * (1.0 + 0.4 * u.bass * u.react);
    float3 p = float3(cos(a), sin(a), 0.0) * (0.95 + 0.10 * hoop + (h.w - 0.5) * 0.03);
    if (hoop < 0.5)
        p.yz = rotate2(p.yz, rock);
    else
        p.xz = rotate2(p.xz, -rock);
    return pointProject(p + float3(0.0, 0.0, z), u, 2.0 + 2.0 * h.w * (1.0 + 0.8 * u.kick * u.react), deep, 0.16, 2.6);
}

static float3 ringsColour(float id, Uniforms u)
{
    float4 h = pointHash(id);
    float pair = floor(h.x * 16.0);
    float3 c = wheel(u, pair * 0.11 + step(0.5, h.y) * 0.5 + u.flow * 0.01);
    float chase = pow(0.5 + 0.5 * sin(h.z * 6.28318530718 * 2.0 - u.flow * 1.2), 3.0);
    return c * (0.35 + 0.8 * chase) * (0.55 + 0.80 * u.heat) * (0.8 + 0.6 * u.bass * u.react) + u.palette[4].rgb * chase * 0.5 * u.high * u.react;
}

static float4 ringsSprite(float2 coord, float3 colour) { return murmurationSprite(coord, colour); }

// ---- Scene: Ribbons. Long bands of colour weaving and twisting round you. --

static float4 ribbonsPosition(float id, Uniforms u)
{
    float4 h = pointHash(id);
    float deep = 12.0;
    float ribbon = floor(h.x * 6.0);
    float z = wrap(h.y * deep - u.flow * 0.35, deep);
    float along = z + u.flow * 0.35;
    float across = (h.z * 2.0 - 1.0) * (0.10 + 0.14 * u.chaos);

    float angle = ribbon * 1.0471976 + 0.9 * sin(along * 0.45 + ribbon * 2.0) + u.flow * 0.03 + u.morph * 0.4;
    float radius = 0.80 + 0.30 * sin(along * 0.37 + ribbon * 1.3) + 0.10 * u.bass * u.react;
    float2 outward = float2(cos(angle), sin(angle));
    float2 sideways = float2(-outward.y, outward.x);
    float twist = along * 0.9 + ribbon;
    float2 xy = outward * radius + across * (cos(twist) * outward + sin(twist) * sideways);
    return pointProject(float3(xy, z), u, 1.8 + 1.4 * h.w, deep, 0.17, 2.4);
}

static float3 ribbonsColour(float id, Uniforms u)
{
    float4 h = pointHash(id);
    float ribbon = floor(h.x * 6.0);
    // Colour varies across the band, like silk catching the light.
    float sheen = 0.5 + 0.5 * cos(h.z * 6.28318530718);
    float3 c = mix(wheel(u, ribbon / 6.0 + u.morph * 0.25), u.palette[4].rgb, 0.45 * sheen * sheen);
    return c * (0.40 + 0.6 * sheen) * (0.55 + 0.80 * u.heat) * (0.8 + 0.6 * u.mid * u.react + 0.6 * u.kick * u.react);
}

static float4 ribbonsSprite(float2 coord, float3 colour) { return murmurationSprite(coord, colour); }

// ---- Scene: Helix. Twin strands and their rungs, turning. -----------------

static float4 helixPosition(float id, Uniforms u)
{
    float4 h = pointHash(id);
    float wind = 1.6 + 1.6 * u.chaos;
    float radius = 0.48 * (1.0 + 0.12 * u.bass * u.react);
    float t = h.x * 2.0 - 1.0;   // along the helix
    float x = t * 3.4;
    float3 p;
    if (h.y < 0.80)
    {
        float turn = x * wind + u.flow * 0.5 + (h.y < 0.40 ? 0.0 : 3.14159265);
        float2 off = (float2(h.z, h.w) - 0.5) * 0.05;
        p = float3(x, radius * sin(turn) + off.x, radius * cos(turn) + off.y);
    }
    else
    {
        // A rung, at regular steps along the strands.
        float step_ = 3.14159265 / (wind * 5.0);
        float xr = floor(x / step_ + 0.5) * step_;
        float turn = xr * wind + u.flow * 0.5;
        float across = h.z * 2.0 - 1.0;
        p = float3(xr, radius * across * sin(turn), radius * across * cos(turn));
    }
    // The whole helix leans away from you and sways.
    p.xz = rotate2(p.xz, 0.45 + 0.20 * sin(u.flow * 0.07 + u.morph));
    p.xy = rotate2(p.xy, 0.18 * sin(u.flow * 0.05));
    return pointProject(p + float3(0.0, 0.0, 2.7), u, 2.0 + 2.6 * h.w * h.w * (1.0 + 0.7 * u.kick * u.react), 9.0, 0.12, 2.2);
}

static float3 helixColour(float id, Uniforms u)
{
    float4 h = pointHash(id);
    float3 c = h.y < 0.40 ? u.palette[3].rgb : h.y < 0.80 ? u.palette[2].rgb : mix(u.palette[4].rgb, u.palette[3].rgb, 0.3) * 0.7;
    float chase = pow(0.5 + 0.5 * sin(h.x * 20.0 - u.flow * 1.5), 4.0);
    return c * (0.55 + 0.6 * chase) * (0.55 + 0.80 * u.heat) * (0.8 + 0.6 * u.bass * u.react) + u.palette[4].rgb * chase * 0.5 * u.high * u.react;
}

static float4 helixSprite(float2 coord, float3 colour) { return murmurationSprite(coord, colour); }

// ---- Scene: Blooms. Seeds of light that open into dandelion heads. --------

static float4 bloomsPosition(float id, Uniforms u)
{
    float4 h = pointHash(id);
    float deep = 11.0;
    float bloom = floor(h.x * 36.0);
    float b1 = hash11(bloom * 3.17 + 0.5);
    float b2 = hash11(bloom * 5.31 + 1.7);
    float z = wrap(b1 * deep * 7.0 + bloom * deep / 36.0 - u.flow * 0.30, deep);
    float around = b2 * 6.28318530718;
    float3 centre = float3((0.55 + 1.5 * b1) * cos(around), (0.55 + 1.5 * b1) * sin(around) * 0.8, z);

    // Each opens as you near it, and swells on a kick.
    float open = smoothstep(deep * 0.95, 2.5, z) * (1.0 + 0.25 * u.kick * u.react + 0.15 * u.bass * u.react);
    float spokes = 40.0 + 60.0 * u.chaos;
    float spoke = floor(h.y * spokes);
    float3 dir = pointDirection((spoke + 0.5) / spokes, spoke * 0.61803399 + b1);
    float3 p;
    if (h.z < 0.30)
        p = dir * h.w * 0.36 * open;                                           // the stem of a seed
    else
        p = dir * 0.36 * open + pointDirection(h.w, h.z * 3.3) * 0.035 * open; // the tuft at its end
    return pointProject(centre + p, u, 1.6 + 2.0 * step(0.30, h.z) * h.w, deep, 0.20, 2.4);
}

static float3 bloomsColour(float id, Uniforms u)
{
    float4 h = pointHash(id);
    float bloom = floor(h.x * 36.0);
    float3 c = mix(ramp(u, 0.40 + 0.5 * hash11(bloom * 7.7)), u.palette[4].rgb, step(0.30, h.z) * 0.55);
    return c * (0.55 + 0.80 * u.heat) * (0.75 + 0.6 * u.mid * u.react + 0.7 * u.kick * u.react);
}

static float4 bloomsSprite(float2 coord, float3 colour) { return murmurationSprite(coord, colour); }

// ---- Scene: Jellyfish. Luminous jellyfish pulsing through dark water. -----

static float4 jellyfishPosition(float id, Uniforms u)
{
    float4 h = pointHash(id);
    float deep = 9.0;
    float jelly = floor(h.x * 14.0);
    float j1 = hash11(jelly * 3.17 + 0.5);
    float j2 = hash11(jelly * 5.31 + 1.7);
    float3 centre = float3((j1 - 0.5) * 4.2, wrap(j2 * 5.0 + u.flow * (0.05 + 0.05 * j1), 5.0) - 2.5,
                           wrap(j2 * deep * 3.0 + jelly * deep / 14.0 - u.flow * 0.12, deep));

    // The bell squeezes and relaxes; the bass makes each stroke stronger.
    float stroke = sin(u.flow * (0.9 + 0.5 * j1) + jelly * 2.0);
    float squeeze = 1.0 - (0.16 + 0.14 * u.bass * u.react) * stroke;
    float size = 0.22 + 0.16 * j2;
    float around = h.z * 6.28318530718;
    float3 p;
    if (h.y < 0.55)
    {
        // The bell: a dome, denser at its rim.
        float down = sqrt(h.w) * 1.5707963;
        p = float3(sin(down) * cos(around) * squeeze, cos(down) / squeeze * 0.85, sin(down) * sin(around) * squeeze) * size;
    }
    else
    {
        // Tentacles trailing from the rim, with waves running down them.
        float strand = floor(h.z * (8.0 + 16.0 * u.chaos));
        float sa = strand * 2.39996323;
        float hang = h.w * (0.9 + 1.2 * j1) * size * 3.0;
        float wave = 0.05 * sin(hang * 14.0 - u.flow * 2.6 + strand) * (0.3 + hang * 2.0);
        float rim = (0.55 + 0.45 * hash11(strand * 1.7 + jelly)) * squeeze;
        p = float3(rim * cos(sa) * size + wave, -hang - 0.12 * size * stroke, rim * sin(sa) * size + wave * 0.6);
    }
    // Up is up: the bell above, the tentacles trailing below, the whole animal rising.
    p.y = -p.y;
    centre.y = -centre.y;
    return pointProject(centre + p + float3(0.0, 0.0, 0.8), u, 1.8 + 2.0 * h.w * step(h.y, 0.55), deep + 1.0, 0.16, 4.5);
}

static float3 jellyfishColour(float id, Uniforms u)
{
    float4 h = pointHash(id);
    float jelly = floor(h.x * 14.0);
    float3 body = ramp(u, 0.42 + 0.5 * hash11(jelly * 7.7));
    float3 c = h.y < 0.55 ? mix(body, u.palette[4].rgb, 0.5 * h.w * h.w) : body * 0.55;
    float pulse = 0.6 + 0.4 * sin(u.flow * (0.9 + 0.5 * hash11(jelly * 3.17 + 0.5)) + jelly * 2.0);
    return c * pulse * (0.55 + 0.80 * u.heat) * (0.8 + 0.5 * u.mid * u.react + 0.8 * u.kick * u.react);
}

static float4 jellyfishSprite(float2 coord, float3 colour) { return murmurationSprite(coord, colour); }

// ---- Scene: Fireworks. Shells bursting ahead, beside, above and below. -----

static float4 fireworksPosition(float id, Uniforms u)
{
    float4 h = pointHash(id);
    float shells = 9.0;
    float shell = floor(h.x * shells);
    float length_ = 3.4;
    float clock = u.time * (0.75 + 0.5 * u.chaos) / length_ + shell / shells + hash11(shell * 1.9) * 0.3;
    float round_ = floor(clock);
    float age = (clock - round_) * length_;            // seconds since this shell went up
    float s1 = hash11(shell * 3.17 + round_ * 7.7);
    float s2 = hash11(shell * 5.31 + round_ * 3.3);
    float3 burstAt = float3((s1 - 0.5) * 3.6, (s2 - 0.35) * 1.8, 2.4 + 2.2 * hash11(s1 * 91.0));

    float rise = 0.55;
    float3 p;
    float light;
    if (age < rise)
    {
        // The shell climbing: a short streak of sparks.
        float up = age / rise;
        p = float3(burstAt.x, mix(-1.6, burstAt.y, up * (2.0 - up)) - h.y * 0.12, burstAt.z) + (float3(h.z, h.w, h.y) - 0.5) * 0.02;
        light = step(h.w, 0.12) * 0.8;
    }
    else
    {
        float t = age - rise;
        float3 dir = pointDirection(h.y, h.z);
        float speed = (0.75 + 0.35 * h.w) * (0.8 + 0.5 * s2);
        p = burstAt + dir * speed * (1.0 - exp(-t * 1.9)) * 0.62 + float3(0.0, -0.11 * t * t, 0.0);
        float fade = max(0.0, 1.0 - t / (length_ - rise));
        light = fade * fade * (1.2 + 1.2 * exp(-t * 6.0)) * (0.7 + 0.3 * sin(u.time * 30.0 * h.w + h.z * 40.0) * step(0.5, fade < 0.5 ? 1.0 : 0.0));
    }
    p.y = -p.y; // up is up: shells climb, sparks fall
    float4 placed = pointProject(p, u, 2.0 + 2.2 * h.w, 20.0, 0.08, 4.5);
    placed.z *= light * (0.8 + 0.7 * u.kick * u.react + 0.4 * u.bass * u.react);
    return placed;
}

static float3 fireworksColour(float id, Uniforms u)
{
    float4 h = pointHash(id);
    float shells = 9.0;
    float shell = floor(h.x * shells);
    float clock = u.time * (0.75 + 0.5 * u.chaos) / 3.4 + shell / shells + hash11(shell * 1.9) * 0.3;
    float tintAt = hash11(shell * 2.3 + floor(clock) * 5.1);
    // Each shell in one colour, its sparks paling toward white at their hearts.
    float3 c = mix(wheel(u, tintAt + u.morph * 0.25), u.palette[4].rgb, 0.25 + 0.3 * h.w);
    return c * (0.55 + 0.80 * u.heat);
}

static float4 fireworksSprite(float2 coord, float3 colour) { return murmurationSprite(coord, colour); }

// ---- Scene: Embers. Swirling ribbons of sparks. ---------------------------

static float4 embersPosition(float id, Uniforms u)
{
    float4 h = pointHash(id);
    float deep = 12.0;
    float stream = floor(h.x * 7.0);
    float z = wrap(h.y * deep - u.flow * (0.55 + 0.25 * hash11(stream * 1.3)), deep);
    float along = z + u.flow * 0.2;
    float angle = stream * 0.8975979 + along * (0.55 + 0.5 * u.chaos) + 0.7 * sin(along * 0.4 + stream + u.flow * 0.1) + u.morph * 0.5;
    float radius = 0.75 + 0.35 * sin(along * 0.3 + stream * 1.7) + 0.10 * u.bass * u.react;
    // Sparks scatter from the heart of each stream, most close in.
    float3 loose = pointDirection(h.z, h.w) * (0.02 + 0.22 * h.z * h.z * h.z) * (1.0 + 0.8 * u.kick * u.react);
    float3 p = float3(radius * cos(angle), radius * sin(angle), z) + loose;
    return pointProject(p, u, 1.4 + 3.0 * h.w * h.w * h.w, deep, 0.16, 3.0);
}

static float3 embersColour(float id, Uniforms u)
{
    float4 h = pointHash(id);
    // Hot at the heart of the stream, cooling as they scatter.
    float3 c = ramp(u, 0.92 - 0.55 * h.z);
    float flicker = 0.7 + 0.3 * sin(u.time * (3.0 + 9.0 * h.w) + h.w * 50.0);
    return c * flicker * (0.55 + 0.80 * u.heat) * (0.8 + 0.6 * u.bass * u.react) + u.palette[4].rgb * step(0.985, h.w) * u.high * u.react * 3.0;
}

static float4 embersSprite(float2 coord, float3 colour) { return murmurationSprite(coord, colour); }

// ---- Scene: Spirograph. Looping curves that slowly redraw themselves. -----

static float4 spirographPosition(float id, Uniforms u)
{
    float count = 150000.0;
    // Three curves, one behind another, each a wheel rolling inside a ring.
    float layer = floor(id / count * 3.0);
    float t = fract(id / count * 3.0);
    float h = hash11(id * 0.731 + 1.3);

    float lobes = floor(3.0 + 6.0 * u.chaos + 0.5) + layer;
    float ratio = 1.0 / lobes;
    float reach = 0.55 + 0.40 * sin(u.flow * 0.07 + layer * 2.1 + u.morph * 1.2);
    float a = t * 6.28318530718 * 1.0;
    float inner = a * (lobes - 1.0) + u.flow * (0.10 + 0.05 * layer);
    float2 q = (1.0 - ratio) * float2(cos(a), sin(a)) + ratio * reach * 2.2 * float2(cos(inner), -sin(inner));
    q *= 0.95 * (1.0 + 0.08 * u.bass * u.react + 0.10 * u.kick * u.react);
    q = rotate2(q, u.flow * 0.04 * (layer - 1.0));
    q += (float2(h, hash11(h * 311.7)) - 0.5) * 0.006;

    float3 rel = float3(q, 1.15 + 0.35 * layer);
    return pointProject(rel, u, 2.4 + 1.2 * h, 6.0, 0.10, 1.5);
}

static float3 spirographColour(float id, Uniforms u)
{
    float count = 150000.0;
    float layer = floor(id / count * 3.0);
    float t = fract(id / count * 3.0);
    // Colour runs round each curve, and light chases along it.
    float3 c = wheel(u, t + layer * 0.33 + u.flow * 0.02);
    float chase = pow(0.5 + 0.5 * sin(t * 6.28318530718 * 3.0 - u.flow * 1.4 + layer), 4.0);
    c *= (0.30 + 0.9 * chase) * (0.50 + 0.80 * u.heat) * (0.8 + 0.6 * u.mid * u.react);
    return c + u.palette[4].rgb * chase * u.high * u.react * 0.6;
}

static float4 spirographSprite(float2 coord, float3 colour)
{
    return murmurationSprite(coord, colour);
}

// ---- Scene: Starfield. The classic: stars drifting past. ------------------

static float4 starfieldPosition(float id, Uniforms u)
{
    float deep = 14.0;
    float h1 = hash11(id * 0.731 + 1.3);
    float h2 = hash11(h1 * 917.3 + id * 0.0131);
    float h3 = hash11(h2 * 613.7 + id * 0.0173);
    float h4 = hash11(h3 * 431.1 + id * 0.0191);
    float3 rel = float3((h1 - 0.5) * 9.0, (h2 - 0.5) * 9.0, wrap(h3 * deep - u.flow * (0.5 + 1.2 * u.chaos), deep));
    return pointProject(rel, u, 1.2 + 4.5 * h4 * h4 * h4 * (1.0 + 0.8 * u.kick * u.react), deep, 0.10, 3.0);
}

static float3 starfieldColour(float id, Uniforms u)
{
    float h = hash11(id * 1.917 + 4.2);
    // Mostly white, a few tinted.
    float3 c = mix(u.palette[4].rgb, ramp(u, 0.45 + 0.5 * h), step(0.75, h) * 0.7);
    c *= (0.55 + 0.80 * u.heat) * (0.8 + 0.7 * u.bass * u.react);
    float twinkle = 0.7 + 0.3 * sin(u.time * (2.0 + 6.0 * h) + h * 40.0) * (0.3 + 0.7 * u.high * u.react);
    return c * twinkle;
}

static float4 starfieldSprite(float2 coord, float3 colour)
{
    return murmurationSprite(coord, colour);
}

// ---- Scene: Curtain. Hanging sheets of light. ---------------------------

static float4 sceneCurtain(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float x = (uv.x - 0.5) * aspect;
    float t = u.flow;

    // A dark sky, a little lighter toward the bottom.
    float3 colour = u.palette[0].rgb + u.palette[1].rgb * 0.30 * uv.y * uv.y;

    for (int i = 0; i < 5; ++i)
    {
        float layer = float(i);

        // The lower edge of this sheet wanders across the picture; the bass lifts it.
        float sway = fbm(float2(x * 0.9 + layer * 3.7, t * 0.10 + layer * 1.9));
        float hem = 0.36 + 0.12 * layer + 0.34 * (sway - 0.5) * (0.6 + u.chaos) - 0.10 * u.bass * u.react;

        // Above the hem the light fades upward; below it, it stops sharply.
        float above = hem - uv.y;
        float body = smoothstep(-0.012, 0.02, above) * exp(-max(above, 0.0) * (5.0 + 0.8 * layer));

        // Fine vertical rays inside the sheet, which the highs set shimmering.
        float rays = valueNoise(float2(x * (26.0 + 7.0 * layer) + sway * 6.0, t * 0.35 + layer * 5.0));
        rays = 0.45 + 0.55 * pow(rays, 1.6 - 0.9 * u.high * u.react);

        float3 tint = ramp(u, 0.34 + 0.14 * layer + 0.10 * sin(t * 0.21 + layer));
        colour += tint * body * rays * (0.26 + 0.34 * u.mid + 0.55 * u.kick * u.react);

        // The hem itself is the brightest line.
        colour += u.palette[4].rgb * exp(-abs(above) * 70.0) * 0.38 * rays * (0.5 + 1.2 * u.kick * u.react);
    }
    return float4(colour, 1.0);
}

// ---- Scene: Facet. Panes of coloured glass. ------------------------------

static float2 facetSite(float2 cell, float t)
{
    float a = hash21(cell) * 6.28318530718;
    float b = hash21(cell + 17.3);
    return float2(0.5) + 0.36 * float2(cos(a + t * (0.25 + 0.5 * b)), sin(a * 1.3 + t * (0.20 + 0.4 * b)));
}

static float4 sceneFacet(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0) * (2.6 + 5.0 * u.chaos);
    p += float2(u.flow * 0.05, 0.0);

    float2 cell = floor(p);
    float2 inside = fract(p);

    // The nearest and second-nearest pane centres.
    float nearest = 8.0;
    float second = 8.0;
    float2 nearestCell = cell;
    float2 toNearest = float2(0.0);
    for (int j = -1; j <= 1; ++j)
    {
        for (int i = -1; i <= 1; ++i)
        {
            float2 offset = float2(float(i), float(j));
            float2 delta = offset + facetSite(cell + offset, u.flow) - inside;
            float d = dot(delta, delta);
            if (d < nearest)
            {
                second = nearest;
                nearest = d;
                nearestCell = cell + offset;
                toNearest = delta;
            }
            else if (d < second)
            {
                second = d;
            }
        }
    }
    float edge = sqrt(second) - sqrt(nearest);

    // Each pane takes a colour from the palette; an accent re-colours them all.
    float stage = floor(u.morph);
    float turn = smoothstep(0.0, 1.0, fract(u.morph));
    float shade = mix(hash21(nearestCell + stage * 7.1), hash21(nearestCell + (stage + 1.0) * 7.1), turn);
    float3 colour = ramp(u, 0.16 + 0.62 * shade);

    // Glass: each pane is lit across its width, as if it were tilted.
    float tilt = dot(normalize(toNearest + float2(0.0001)), float2(0.6, -0.8));
    colour *= 0.55 + 0.35 * tilt + 0.25 * shade;

    // Some panes are lit from behind: the mids choose how many, a kick flares them.
    float lit = step(1.0 - (0.10 + 0.30 * u.mid * u.react), hash21(nearestCell + 3.3));
    colour += u.palette[3].rgb * lit * (0.30 + 0.9 * u.kick * u.react);

    // The leading between panes is dark, with light catching its edge.
    float lead = smoothstep(0.0, 0.05, edge);
    colour *= 0.08 + 0.92 * lead;
    colour += u.palette[4].rgb * exp(-edge * 34.0) * (0.10 + 0.5 * u.high * u.react + 0.9 * u.kick * u.react) * lead;
    return float4(colour, 1.0);
}

// ---- Scene: Dunes. A flight over rolling ground drawn in contour lines. ---

static float dunesHeight(float2 p, float lift)
{
    float h = valueNoise(p * 0.35) * 1.0 + valueNoise(p * 0.9 + 4.2) * 0.35;
    return (h - 0.55) * lift;
}

static float4 sceneDunes(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 screen = float2((uv.x - 0.5) * aspect, 0.5 - uv.y);

    // The bass raises the ground; chaos makes it more rugged.
    float lift = (0.9 + 1.6 * u.chaos) * (1.0 + 0.5 * u.bass * u.react);

    // The camera rides high enough to clear the tallest ground.
    float3 eye = float3(0.0, 1.25 + 0.60 * lift, u.flow * 1.6);
    float3 ray = normalize(float3(screen.x, screen.y - 0.22, 1.2));

    // Walk along the ray until it meets the ground.
    float travelled = 0.3;
    bool hit = false;
    float stride = 0.0;
    for (int i = 0; i < 90; ++i)
    {
        float3 p = eye + ray * travelled;
        float gap = p.y - dunesHeight(p.xz, lift);
        if (gap < 0.0)
        {
            hit = true;
            break;
        }
        stride = max(0.03, gap * 0.40);
        travelled += stride;
        if (travelled > 34.0)
        {
            break;
        }
    }

    // Having stepped past the surface, home in on it, so slopes are smooth
    // and not terraced by the size of the last step.
    if (hit)
    {
        float near = travelled - stride;
        float far = travelled;
        for (int i = 0; i < 6; ++i)
        {
            float middle = 0.5 * (near + far);
            float3 p = eye + ray * middle;
            if (p.y - dunesHeight(p.xz, lift) < 0.0)
            {
                far = middle;
            }
            else
            {
                near = middle;
            }
        }
        travelled = 0.5 * (near + far);
    }

    // The sky: dark above, a band of light on the horizon that kicks brighten.
    float horizon = exp(-abs(screen.y - 0.20) * 9.0);
    float3 sky = u.palette[0].rgb + u.palette[1].rgb * 0.5 * horizon;
    sky += u.palette[3].rgb * horizon * horizon * (0.25 + 0.9 * u.kick * u.react) * exp(-screen.x * screen.x * 1.5);
    float3 colour = sky;

    if (hit)
    {
        float3 p = eye + ray * travelled;
        float h = dunesHeight(p.xz, lift);

        // Contour lines at even heights, finer lines between them.
        float bands = h * 7.0 / max(lift, 0.3) + 0.5;
        float line = 1.0 - smoothstep(0.0, 0.035 + 0.006 * travelled, abs(fract(bands) - 0.5));
        float level = clamp((h / max(lift, 0.3) + 0.55) / 1.35, 0.0, 1.0);

        float3 ground = ramp(u, 0.04 + 0.22 * level) * (0.10 + 0.30 * level);
        ground += ramp(u, 0.40 + 0.50 * level) * line * (0.45 + 0.5 * u.mid);

        // The highest ground catches light on a kick, and glints with the highs.
        ground += u.palette[4].rgb * smoothstep(0.78, 1.0, level) * (0.03 + 0.9 * u.kick * u.react);
        ground += u.palette[4].rgb * line * u.high * u.react * 0.5 * step(0.8, valueNoise(p.xz * 9.0));

        float fog = clamp(travelled / 30.0, 0.0, 1.0);
        colour = mix(ground, sky, fog * fog);
    }
    return float4(colour, 1.0);
}

// ---- Scene: Corolla. Rings of petals, one inside another. -----------------

static float4 sceneCorolla(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0) * 2.0;
    float r = length(p);
    float a = atan2(p.y, p.x);

    float3 colour = u.palette[0].rgb * (1.0 - 0.35 * r);

    // An accent changes how many petals the flower has, between three and eight.
    float stage = floor(u.morph);
    float turn = smoothstep(0.0, 1.0, fract(u.morph));
    float petalsFrom = 3.0 + wrap(stage * 2.0, 6.0);
    float petalsTo = 3.0 + wrap((stage + 1.0) * 2.0, 6.0);

    for (int i = 0; i < 6; ++i)
    {
        float ring = float(i);
        float direction = 1.0 - 2.0 * wrap(ring, 2.0);
        float spin = u.flow * (0.10 + 0.03 * ring) * direction;

        // This ring's outline: a circle pushed in and out to make petals.
        float size = (0.20 + 0.15 * ring) * (1.0 + 0.16 * u.bass * u.react);
        float depth = (0.30 + 0.25 * u.chaos) * size;
        float outlineFrom = size + depth * cos(a * petalsFrom + spin * petalsFrom + ring * 0.9);
        float outlineTo = size + depth * cos(a * petalsTo + spin * petalsTo + ring * 0.9);
        float outline = mix(outlineFrom, outlineTo, turn);

        float3 tint = ramp(u, 0.22 + 0.13 * ring);
        float within = smoothstep(outline, outline - 0.012, r);

        // A soft fill that is brightest just inside the edge, then the edge itself.
        colour += tint * within * exp(-(outline - r) * 5.5) * (0.20 + 0.30 * u.mid);
        float edge = exp(-abs(r - outline) * (70.0 - 6.0 * ring));
        colour += mix(tint, u.palette[4].rgb, 0.5) * edge * (0.45 + 1.1 * u.kick * u.react);

        // The highs scatter sparks along the edge.
        colour += u.palette[4].rgb * edge * u.high * u.react * step(0.82, valueNoise(float2(a * 24.0 + ring * 5.0, u.time * 6.0)));
    }

    // A glowing heart.
    colour += u.palette[4].rgb * exp(-r * 16.0) * (0.5 + 1.4 * u.kick * u.react);
    return float4(colour, 1.0);
}

// ---- Scene: Molten. Blobs of liquid that merge and part. ------------------

static float moltenField(float2 p, Uniforms u)
{
    float t = u.flow * 0.35;
    float swell = 1.0 + 0.30 * u.bass * u.react + 0.25 * u.kick * u.react;
    float field = 0.0;
    for (int i = 0; i < 7; ++i)
    {
        float n = float(i);
        float2 centre = float2(0.95 * sin(t * (0.50 + 0.13 * n) + n * 2.1),
                               0.62 * cos(t * (0.41 + 0.17 * n) + n * 1.3));
        float radius = (0.17 + 0.05 * sin(n * 1.7)) * swell;
        float2 d = p - centre;
        field += radius * radius / (dot(d, d) + 0.0008);
    }
    return field;
}

static float4 sceneMolten(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0) * 2.0;

    // Chaos ripples the surface.
    float2 q = p + (0.02 + 0.10 * u.chaos) * float2(valueNoise(p * 3.0 + u.flow * 0.4) - 0.5,
                                                     valueNoise(p * 3.0 + 9.0 - u.flow * 0.4) - 0.5);

    float field = moltenField(q, u);
    float e = 0.012;
    float2 slope = float2(moltenField(q + float2(e, 0.0), u) - field, moltenField(q + float2(0.0, e), u) - field) / e;

    float3 colour = u.palette[0].rgb + u.palette[1].rgb * 0.30 * smoothstep(0.25, 1.0, field);

    // Inside the liquid: lit as a rounded surface, hotter toward its middle.
    float body = smoothstep(0.98, 1.06, field);
    float3 normal = normalize(float3(-slope * 0.22, 1.0));
    float3 light = normalize(float3(-0.45, -0.60, 0.65));
    float diffuse = max(dot(normal, light), 0.0);
    float glint = pow(max(dot(reflect(-light, normal), float3(0.0, 0.0, 1.0)), 0.0), 26.0);

    float core = clamp((field - 1.0) * 0.22, 0.0, 1.0);
    float3 liquid = ramp(u, 0.30 + 0.40 * core) * (0.18 + 0.62 * diffuse);
    liquid += u.palette[4].rgb * glint * (0.45 + 0.8 * u.high * u.react);
    liquid += u.palette[4].rgb * core * core * core * (0.02 + 1.0 * u.kick * u.react);
    colour = mix(colour, liquid, body);

    // A rim of light where the liquid meets the dark.
    colour += u.palette[3].rgb * exp(-abs(field - 1.0) * 14.0) * (0.14 + 0.4 * u.mid);
    return float4(colour, 1.0);
}

// ---- Scene: Slick. Colours folding over each other like oil on water. ----

static float4 sceneSlick(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0) * (1.5 + 2.4 * u.chaos);
    float t = u.flow * 0.30;

    // Fold the surface over itself a few times. The bass pushes the folds further.
    float push = 0.50 + 0.45 * u.bass * u.react;
    float2 q = p;
    for (int i = 0; i < 4; ++i)
    {
        float k = float(i);
        q += push * float2(sin(q.y * 1.7 + t * 1.1 + k * 1.3), cos(q.x * 1.5 - t * 0.9 + k * 2.1));
    }

    float v = sin(q.x * 1.3 + t) + sin(q.y * 1.1 - t * 0.8)
            + sin(length(q) * 1.6 - t * 1.2 + u.morph * 1.5708)
            + sin((q.x + q.y) * 0.9 + 2.0 * sin(t * 0.5));

    // Broad colour that turns round the palette, cut into bands by a finer ripple.
    float ripple = 0.5 + 0.5 * sin(v * (3.0 + 1.6 * u.mid * u.react));
    float3 colour = wheel(u, v * 0.15 + u.flow * 0.015 + u.morph * 0.25) * (0.16 + 0.84 * ripple);
    colour = mix(u.palette[0].rgb, colour, 0.92);

    // A film of light on the crest of each band: the highs and kicks catch it.
    float crest = pow(ripple, 10.0);
    colour += u.palette[4].rgb * crest * (0.10 + 0.55 * u.high * u.react + 0.75 * u.kick * u.react);
    return float4(colour, 1.0);
}

// ---- Scene: Vortex. Spiral arms winding down a tunnel. -------------------

static float4 sceneVortex(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0);
    float r = length(p) + 0.0001;
    float angle = atan2(p.y, p.x);
    float depth = -log(r); // grows without end toward the middle: the way down the tunnel

    // Whole numbers of arms, so the pattern closes on itself round the tunnel.
    // Winding them by the logarithm of the radius keeps every turn the same shape.
    float arms = floor(2.0 + 5.0 * u.chaos + 0.5);
    float travel = u.flow * 1.2;
    float wind = 4.2 + 1.4 * sin(u.flow * 0.11);
    float sway = 0.8 * sin(depth * 1.7 - u.flow * 0.35);

    float arm = smoothstep(-0.10, 0.10, sin(arms * angle + wind * depth + sway - travel + u.morph * 1.0472));

    // The arms take the palette's brighter colours, turning as they go down.
    float3 lit = ramp(u, 0.50 + 0.42 * sin(depth * 1.3 - u.flow * 0.22 + angle));
    float3 dark = u.palette[0].rgb + u.palette[1].rgb * 0.22;
    float3 colour = mix(dark, lit, arm);

    // A finer spiral inside the arms, wound the other way.
    float inner = smoothstep(-0.25, 0.25, sin(-(arms * 2.0 + 1.0) * angle + wind * 1.9 * depth + travel * 0.8));
    colour *= 0.50 + 0.50 * mix(1.0, inner, 0.75);

    // Rings pass outward along the wall, as if you were falling in.
    float rings = 0.5 + 0.5 * sin(depth * 9.0 + u.flow * 2.2);
    colour *= 0.78 + 0.22 * rings;

    // The far end is dark; the bass lights it from within.
    colour *= smoothstep(0.015, 0.22, r);
    colour += u.palette[4].rgb * exp(-r * 13.0) * (0.12 + 1.0 * u.bass * u.react);

    // A kick sends a ring of light out along the walls; the highs edge the arms.
    float ring = (1.0 - u.kick) * 0.75 + 0.03;
    colour += u.palette[3].rgb * exp(-abs(r - ring) * 26.0) * u.kick * u.react * 0.9;
    colour += u.palette[4].rgb * arm * inner * 0.22 * u.high * u.react;
    return float4(colour, 1.0);
}

// ---- Scene: Warp. A chequerboard that swells and pinches. ----------------

static float4 sceneWarp(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0);
    p = rotate2(p, 0.12 * sin(u.flow * 0.11));

    // Three slow lenses under the surface: two push it out, one draws it in.
    // The bass deepens them; `lift` remembers how far the surface was moved.
    float2 q = p;
    float lift = 0.0;
    for (int i = 0; i < 3; ++i)
    {
        float k = float(i);
        float2 centre = float2(0.50 * aspect * sin(u.flow * 0.19 + k * 2.1 + u.morph * 0.7), 0.36 * cos(u.flow * 0.15 + k * 1.7));
        float2 d = q - centre;
        float bulge = exp(-dot(d, d) * 5.0) * (0.42 + 0.40 * u.bass * u.react) * (i == 1 ? -0.8 : 1.0);
        q = centre + d * (1.0 - bulge);
        lift += bulge;
    }
    // A kick pinches the middle for a moment.
    q *= 1.0 + 0.30 * u.kick * u.react * exp(-dot(p, p) * 3.0);

    float cells = 5.0 + 13.0 * u.chaos;
    float check = sin(3.14159265 * q.x * cells) * sin(3.14159265 * q.y * cells);
    float soft = cells * 2.2 / u.resolution.y * (1.0 + 1.5 * abs(lift));
    float ink = smoothstep(-soft, soft, check);

    // Held a little under full brightness, so the glow does not blur the edges.
    float3 light = 0.62 * mix(u.palette[4].rgb, wheel(u, u.flow * 0.02 + u.morph * 0.25 + lift * 0.3), 0.30 + 0.25 * u.mid * u.react);
    float3 colour = mix(u.palette[0].rgb * 0.6, light, ink);

    // The raised parts catch the light, the drawn-in parts fall into shade.
    colour *= clamp(0.80 + 0.45 * lift, 0.35, 1.25);
    colour += u.palette[3].rgb * ink * 0.20 * u.high * u.react;
    return float4(colour, 1.0);
}

// ---- Scene: Hive. Hexagonal cells lighting up in travelling waves. -------

static float4 sceneHive(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float scale = 4.5 + 9.0 * u.chaos;
    float2 p = (uv - 0.5) * float2(aspect, 1.0) * scale;
    p.y += u.flow * 0.12;

    // The nearest cell centre in a hexagonal grid, and the distance to the cell's wall.
    float2 pitch = float2(1.0, 1.7320508);
    float2 half_ = pitch * 0.5;
    float2 a = p - pitch * floor(p / pitch) - half_;
    float2 b = (p - half_) - pitch * floor((p - half_) / pitch) - half_;
    float2 g = dot(a, a) < dot(b, b) ? a : b;
    float2 id = p - g;
    float wall = 0.5 - max(abs(g.x), dot(abs(g), float2(0.5, 0.8660254)));

    // Slow waves of light cross the comb; the bass makes them brighter.
    float wave = sin(id.y * 0.62 + 1.6 * sin(id.x * 0.33 + u.flow * 0.13) - u.flow * 1.0 + u.morph * 1.5708);
    float fill = 0.05 + 0.75 * pow(max(wave, 0.0), 3.0) * (0.45 + 0.9 * u.bass * u.react);

    // A kick lights a ring of cells that spreads from the middle.
    float2 centreId = id - float2(0.0, u.flow * 0.12);
    float reach = length(centreId) / scale;
    fill += exp(-abs(reach - (1.0 - u.kick) * 0.7) * 9.0) * u.kick * u.react * 1.1;

    // The highs set single cells glinting, each in its own time.
    float glint = pow(0.5 + 0.5 * sin(hash21(id) * 40.0 + u.time * 2.4), 12.0);
    fill += glint * 0.9 * u.high * u.react;

    float3 tint = wheel(u, id.y * 0.035 + 0.10 * sin(id.x * 0.4) + u.flow * 0.015 + u.morph * 0.25);
    float3 colour = u.palette[0].rgb + tint * fill * smoothstep(0.0, 0.30, wall);

    // The walls of the comb.
    float line = 1.0 - smoothstep(0.0, 0.045, wall);
    colour += mix(u.palette[1].rgb, u.palette[3].rgb, 0.35 + 0.65 * u.mid * u.react) * line * 0.75;
    return float4(colour, 1.0);
}

// ---- Scene: Labyrinth. Interlocking arcs with light running along them. --

static float labyrinthArcs(float2 f, float flip)
{
    if (flip < 0.5)
        f.x = 1.0 - f.x;
    return min(abs(length(f) - 0.5), abs(length(f - float2(1.0)) - 0.5));
}

static float4 sceneLabyrinth(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0) * (3.5 + 8.0 * u.chaos);
    p += float2(u.flow * 0.07, u.flow * 0.045);

    float2 cell = floor(p);
    float2 f = fract(p);

    // Each tile holds two quarter circles, one way round or the other. An
    // accent redraws the maze: the old paths fade as the new ones come up.
    float stage = floor(u.morph);
    float turn = smoothstep(0.0, 1.0, fract(u.morph));
    float before = labyrinthArcs(f, step(0.5, hash21(cell + stage * 3.1)));
    float after = labyrinthArcs(f, step(0.5, hash21(cell + (stage + 1.0) * 3.1)));

    float width = 0.06 + 0.05 * u.mid * u.react;
    float pathBefore = 1.0 - smoothstep(width, width + 0.06, before);
    float pathAfter = 1.0 - smoothstep(width, width + 0.06, after);
    float path = mix(pathBefore, pathAfter, turn);
    float core = mix(1.0 - smoothstep(0.0, 0.028, before), 1.0 - smoothstep(0.0, 0.028, after), turn);

    // Light runs along the paths in waves; the bass brightens the whole maze.
    float run = 0.50 + 0.50 * sin((p.x + p.y) * 0.9 - u.flow * 1.5 + 3.0 * sin(p.x * 0.31 - p.y * 0.17));
    float3 tint = wheel(u, (p.x - p.y) * 0.022 + u.flow * 0.02);

    float3 colour = u.palette[0].rgb + u.palette[1].rgb * 0.10;
    colour += tint * path * (0.22 + 0.78 * run) * (0.65 + 0.7 * u.bass * u.react);
    colour += u.palette[4].rgb * core * run * (0.30 + 0.5 * u.high * u.react + 1.0 * u.kick * u.react);
    return float4(colour, 1.0);
}

// ---- Scene: Horizon. A glowing grid running to a striped sun. ------------

static float4 sceneHorizon(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float x = (uv.x - 0.5) * aspect;
    float y = 0.5 - uv.y; // up is positive
    float horizon = -0.04;
    float above = y - horizon;

    // The sky: dark overhead, warming toward the horizon.
    float3 colour = mix(u.palette[1].rgb * 0.55, u.palette[0].rgb, smoothstep(0.0, 0.55, above));
    colour += u.palette[2].rgb * 0.30 * exp(-max(above, 0.0) * 7.0);

    // Stars, steadier low down, set twinkling by the highs.
    float2 starCell = floor(float2(x, y) * 46.0);
    float star = step(0.985, hash21(starCell));
    float2 starAt = fract(float2(x, y) * 46.0) - 0.5;
    float twinkle = 0.55 + 0.45 * sin(u.time * 2.0 + hash21(starCell + 5.0) * 40.0) * (0.3 + 0.7 * u.high * u.react);
    colour += u.palette[4].rgb * star * exp(-dot(starAt, starAt) * 60.0) * twinkle * smoothstep(0.05, 0.30, above);

    // The sun: a disc that swells with the bass, cut by dark bands that widen toward its foot.
    float2 sunAt = float2(x, above - 0.20);
    float radius = 0.215 * (1.0 + 0.07 * u.bass * u.react);
    float sunDistance = length(sunAt);
    float disc = 1.0 - smoothstep(radius - 0.004, radius + 0.004, sunDistance);
    float down = clamp((radius * 0.35 - sunAt.y) / (radius * 1.35), 0.0, 1.0); // 0 above the bands, 1 at the foot
    float band = fract(sunAt.y * 24.0 + u.flow * 0.10);
    float cut = step(0.001, down) * (1.0 - smoothstep(down * 0.62, down * 0.62 + 0.10, band));
    float3 sunColour = mix(u.palette[3].rgb, u.palette[4].rgb, smoothstep(-radius, radius, sunAt.y));
    colour = mix(colour, sunColour * (1.05 + 0.5 * u.kick * u.react), disc * (1.0 - cut));
    colour += u.palette[3].rgb * exp(-max(sunDistance - radius, 0.0) * 9.0) * (0.28 + 0.35 * u.bass * u.react) * (1.0 - disc);

    // Mountains either side of a valley, in outline. Chaos raises them.
    float side = smoothstep(0.10, 0.62, abs(x));
    float ridge = (0.03 + 0.20 * (0.35 + 0.65 * u.chaos) * (0.35 * valueNoise(float2(x * 2.3 + 11.0, 3.0)) + 0.65 * valueNoise(float2(x * 6.1, 9.0)))) * side;
    float under = 1.0 - smoothstep(ridge - 0.003, ridge + 0.003, above);
    colour = mix(colour, u.palette[0].rgb * 0.7 + u.palette[1].rgb * 0.18 * (1.0 - above / max(ridge, 0.001)), under * step(0.0, above));
    colour += u.palette[2].rgb * exp(-abs(above - ridge) * 260.0) * side * (0.55 + 0.6 * u.mid * u.react) * step(0.0, above);

    // The ground: a grid that runs toward you, drawn in perspective.
    if (above < 0.0)
    {
        float depth = 0.16 / max(-above, 0.0005);
        float across = x * depth * 1.6;
        float along = depth * 1.2 + u.flow * 0.9;
        float thick = 0.006 + depth * 0.012;
        float lines = max(1.0 - smoothstep(0.0, thick * 1.3, abs(fract(across + 0.5) - 0.5)),
                          1.0 - smoothstep(0.0, thick, abs(fract(along) - 0.5)));
        float fade = exp(-depth * 0.055);

        float3 ground = u.palette[0].rgb * 0.55 + u.palette[1].rgb * 0.22 * fade;
        ground += mix(u.palette[2].rgb, u.palette[3].rgb, 0.25 + 0.75 * u.kick * u.react) * lines * fade * (0.75 + 0.9 * u.kick * u.react);
        // The sun lies on the ground as a path of light, and the horizon glows.
        ground += u.palette[3].rgb * exp(-abs(x) * 5.5) * (1.0 - fade) * 0.55;
        ground += u.palette[2].rgb * exp(above * 30.0) * 0.45;
        colour = ground;
    }
    return float4(colour, 1.0);
}

// ---- Fractals in the plane. ----------------------------------------------
//
// Each point of the picture is a number; a rule is applied to it over and
// over, and the point is coloured by how long the result takes to fly off
// (or settle). The colours turn round the palette, pushed by the bass.

static float2 complexMultiply(float2 a, float2 b)
{
    return float2(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x);
}

static float2 complexDivide(float2 a, float2 b)
{
    return float2(a.x * b.x + a.y * b.y, a.y * b.x - a.x * b.y) / max(dot(b, b), 0.0000001);
}

static float2 complexPower(float2 z, float power)
{
    float r = length(z);
    if (r < 0.0000001)
        return float2(0.0);
    float angle = atan2(z.y, z.x) * power;
    return pow(r, power) * float2(cos(angle), sin(angle));
}

// The colour for a point that flew off after `count` steps (not a whole
// number: the fraction smooths the bands away). `edge` is 0 far from the
// set and 1 beside it.
static float3 escapeColour(Uniforms u, float count, float edge)
{
    float bands = 0.022 + 0.05 * u.chaos;
    float turn = count * bands + u.flow * 0.02 + 0.10 * u.bass * u.react + u.morph * 0.25;
    float3 colour = wheel(u, turn) * (0.30 + 0.70 * (0.5 + 0.5 * sin(count * 0.55 - u.flow * 0.8)));
    // Far from the set there is little to see: let it fall away into the dark.
    colour *= 0.10 + 0.90 * smoothstep(1.5, 9.0, count);
    // The filaments beside the set glow, and flare on a kick.
    colour += u.palette[4].rgb * edge * edge * (0.25 + 0.5 * u.high * u.react + 0.9 * u.kick * u.react);
    return colour;
}

// The view: `width` of the plane across the picture's height, centred on
// `centre`, turned by `angle`.
static float2 planePoint(float2 uv, Uniforms u, float2 centre, float width, float angle)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    return centre + rotate2((uv - 0.5) * float2(aspect, -1.0), angle) * width;
}

// A slow breath between 0 and 1 and back, for zooming in and out.
static float breath(float t)
{
    return 0.5 - 0.5 * cos(t);
}

// ---- Scene: Mandelbrot. A slow dive into the seahorse valley. ------------

static float4 sceneMandelbrot(float2 uv, Uniforms u)
{
    float dive = breath(u.flow * 0.045);
    float width = exp(mix(1.1, -6.4, dive)) * (1.0 - 0.06 * u.bass * u.react);
    float2 c = planePoint(uv, u, float2(-0.743643887, 0.131825904), width, u.flow * 0.03 + u.morph * 0.5);

    float2 z = float2(0.0);
    float count = 0.0;
    float escaped = 0.0;
    for (int i = 0; i < 220; ++i)
    {
        z = float2(z.x * z.x - z.y * z.y, 2.0 * z.x * z.y) + c;
        if (dot(z, z) > 256.0)
        {
            escaped = 1.0;
            break;
        }
        count += 1.0;
    }
    if (escaped < 0.5)
        return float4(u.palette[0].rgb + u.palette[1].rgb * 0.10 * u.bass * u.react, 1.0);

    count += 1.0 - log2(max(log2(dot(z, z)) * 0.5, 0.0001));
    float edge = smoothstep(18.0, 150.0, count);
    return float4(mix(u.palette[0].rgb, escapeColour(u, count, edge), 0.94), 1.0);
}

// ---- Scene: Julia. A set that never stops changing shape. ----------------

static float4 sceneJulia(float2 uv, Uniforms u)
{
    // The constant circles the edge of the Mandelbrot set, where the shapes
    // are richest; the bass pushes it in and out.
    float around = u.flow * 0.11 + u.morph * 0.9;
    float2 c = (0.7885 - 0.035 * u.bass * u.react) * float2(cos(around), sin(around));

    float2 z = planePoint(uv, u, float2(0.0), 2.9 - 1.5 * u.chaos, u.flow * 0.04);
    float count = 0.0;
    float escaped = 0.0;
    float trap = 100.0; // the closest the point ever comes to the middle
    for (int i = 0; i < 160; ++i)
    {
        z = float2(z.x * z.x - z.y * z.y, 2.0 * z.x * z.y) + c;
        trap = min(trap, dot(z, z));
        if (dot(z, z) > 256.0)
        {
            escaped = 1.0;
            break;
        }
        count += 1.0;
    }
    if (escaped < 0.5)
    {
        // Inside, the set is shaded by how close each point came to the middle.
        float inner = sqrt(trap);
        float3 inside = ramp(u, 0.12 + 0.55 * (0.5 + 0.5 * sin(inner * 14.0 - u.flow * 0.9)));
        return float4(inside * (0.35 + 0.5 * u.bass * u.react), 1.0);
    }
    count += 1.0 - log2(max(log2(dot(z, z)) * 0.5, 0.0001));
    float edge = smoothstep(8.0, 70.0, count);
    return float4(mix(u.palette[0].rgb, escapeColour(u, count, edge), 0.94), 1.0);
}

// ---- Scene: Burning Ship. The fractal with masts and rigging. ------------

static float4 sceneBurningship(float2 uv, Uniforms u)
{
    // From the whole fleet down to one small ship on the horizon, and back.
    float dive = breath(u.flow * 0.05);
    float width = exp(mix(0.75, -2.75, dive)) * (1.0 - 0.05 * u.bass * u.react);
    float2 centre = mix(float2(-0.55, 0.45), float2(-1.757, 0.028), smoothstep(0.0, 0.45, dive));
    float2 c = planePoint(uv, u, centre, width, 0.0);
    c.y = -c.y; // the ship floats mast-up this way round

    float2 z = float2(0.0);
    float count = 0.0;
    float escaped = 0.0;
    for (int i = 0; i < 180; ++i)
    {
        z = abs(z);
        z = float2(z.x * z.x - z.y * z.y, 2.0 * z.x * z.y) + c;
        if (dot(z, z) > 256.0)
        {
            escaped = 1.0;
            break;
        }
        count += 1.0;
    }
    if (escaped < 0.5)
        return float4(u.palette[0].rgb, 1.0);

    count += 1.0 - log2(max(log2(dot(z, z)) * 0.5, 0.0001));
    float edge = smoothstep(10.0, 90.0, count);
    return float4(mix(u.palette[0].rgb, escapeColour(u, count, edge), 0.94), 1.0);
}

// ---- Scene: Newton. Basins of attraction, swirling. ----------------------

static float4 sceneNewton(float2 uv, Uniforms u)
{
    // Newton's method hunting the roots of z^n = 1. Each point is coloured
    // by the root it ends at and shaded by how long it took. The step is
    // turned a little off true, which sets the borders swirling.
    float n = floor(3.0 + 4.0 * u.chaos + 0.5);
    float lean = 0.55 * sin(u.flow * 0.13) + 0.35 * u.bass * u.react;
    float2 relax = float2(cos(lean), sin(lean)) * (1.0 + 0.25 * sin(u.flow * 0.09));

    float2 z = planePoint(uv, u, float2(0.0), 3.0, u.flow * 0.05 + u.morph * 0.6);
    float count = 0.0;
    float settle = 0.0;
    for (int i = 0; i < 40; ++i)
    {
        float2 zn1 = complexPower(z, n - 1.0);
        float2 zn = complexMultiply(zn1, z);
        float2 step_ = complexMultiply(relax, complexDivide(zn - float2(1.0, 0.0), n * zn1));
        z -= step_;
        float moved = dot(step_, step_);
        settle += exp(-moved * 40.0);
        if (moved < 0.000001)
            break;
        count += 1.0;
    }

    // Which root: its place round the circle.
    float which = floor(atan2(z.y, z.x) / 6.28318530718 * n + 0.5);
    float shade = 0.5 + 0.5 * sin(count * 0.9 - u.flow * 1.1);
    float3 colour = wheel(u, which / n + u.flow * 0.015 + u.morph * 0.25) * (0.22 + 0.78 * shade);

    // Points that never settle sit on the borders: they glow.
    float border = smoothstep(14.0, 36.0, count);
    colour = mix(colour, u.palette[4].rgb * (0.5 + 0.5 * u.high * u.react + 0.9 * u.kick * u.react), border);
    colour *= 0.55 + 0.45 * smoothstep(0.0, 6.0, settle);
    return float4(mix(u.palette[0].rgb, colour, 0.94), 1.0);
}

// ---- Scene: Magnet. A fractal from the physics of magnets. ---------------

static float4 sceneMagnet(float2 uv, Uniforms u)
{
    // The Julia sets of the magnet rule: the constant wanders, and the
    // shape follows. Points either fly off or settle at 1.
    float around = u.flow * 0.09 + u.morph * 0.8;
    float2 c = float2(1.35, 0.0) + (0.95 + 0.06 * u.bass * u.react) * float2(cos(around), 0.8 * sin(around));

    float2 z = planePoint(uv, u, float2(0.0), 5.2 - 2.4 * u.chaos, u.flow * 0.03);
    float count = 0.0;
    float ending = 0.0; // 1 flew off, 2 settled
    for (int i = 0; i < 90; ++i)
    {
        float2 top = complexMultiply(z, z) + c - float2(1.0, 0.0);
        float2 bottom = 2.0 * z + c - float2(2.0, 0.0);
        float2 q = complexDivide(top, bottom);
        z = complexMultiply(q, q);
        if (dot(z, z) > 10000.0)
        {
            ending = 1.0;
            break;
        }
        float2 from = z - float2(1.0, 0.0);
        if (dot(from, from) < 0.00001)
        {
            ending = 2.0;
            break;
        }
        count += 1.0;
    }
    if (ending < 0.5)
        return float4(u.palette[0].rgb, 1.0);

    if (ending > 1.5)
    {
        // Settled: rings of the palette's deeper colours.
        float3 calm = ramp(u, 0.15 + 0.5 * (0.5 + 0.5 * sin(count * 0.8 + u.flow * 0.7)));
        return float4(calm * (0.5 + 0.5 * u.bass * u.react), 1.0);
    }
    count += 1.0 - log2(max(log2(dot(z, z)) / log2(10000.0), 0.0001));
    float edge = smoothstep(6.0, 40.0, count);
    return float4(mix(u.palette[0].rgb, escapeColour(u, count * 2.0, edge), 0.94), 1.0);
}

// ---- Scene: Multibrot. The Mandelbrot set growing extra lobes. -----------

static float4 sceneMultibrot(float2 uv, Uniforms u)
{
    // The same rule as the Mandelbrot set with a different power: 2 gives
    // the familiar shape, 3 two lobes, 4 three, and the powers between
    // them show one shape growing out of another.
    float power = 2.0 + 4.0 * breath(u.flow * 0.06) + 0.20 * u.bass * u.react;
    float2 c = planePoint(uv, u, float2(-0.15 * (3.0 - min(power, 3.0)), 0.0), 3.1 - 0.9 * u.chaos, u.flow * 0.05 + u.morph * 0.5);

    float2 z = float2(0.0);
    float count = 0.0;
    float escaped = 0.0;
    float trap = 100.0;
    for (int i = 0; i < 70; ++i)
    {
        z = complexPower(z, power) + c;
        trap = min(trap, dot(z, z));
        if (dot(z, z) > 64.0)
        {
            escaped = 1.0;
            break;
        }
        count += 1.0;
    }
    if (escaped < 0.5)
    {
        float3 inside = ramp(u, 0.10 + 0.5 * (0.5 + 0.5 * sin(sqrt(trap) * 18.0 - u.flow * 0.9)));
        return float4(inside * (0.30 + 0.5 * u.bass * u.react), 1.0);
    }
    count += 1.0 - log(max(log(dot(z, z)) * 0.5, 0.0001) / log(8.0)) / log(power);
    float edge = smoothstep(5.0, 40.0, count);
    return float4(mix(u.palette[0].rgb, escapeColour(u, count * 2.0, edge), 0.94), 1.0);
}

// ---- Fractals in space. ---------------------------------------------------
//
// Four solid fractals share one way of being drawn: a ray is walked out
// from the eye, each step as long as the nearest surface is known to be
// far. `which` chooses the shape: 0 the Mandelbulb, 1 the Mandelbox, 2 an
// endless Menger sponge, 3 a Sierpinski pyramid. `shape` is the one number
// each of them is tuned by.

static float solidMap(float3 p, float which, float shape)
{
    if (which < 0.5)
    {
        // Mandelbulb: the Mandelbrot rule carried into three dimensions.
        float3 z = p;
        float dr = 1.0;
        float r = 0.0;
        for (int i = 0; i < 7; ++i)
        {
            r = length(z);
            if (r > 2.0)
                break;
            float theta = acos(clamp(z.z / r, -1.0, 1.0)) * shape;
            float phi = atan2(z.y, z.x) * shape;
            dr = pow(r, shape - 1.0) * shape * dr + 1.0;
            z = pow(r, shape) * float3(sin(theta) * cos(phi), sin(theta) * sin(phi), cos(theta)) + p;
        }
        return 0.5 * log(max(r, 0.0001)) * r / dr;
    }
    if (which < 1.5)
    {
        // Mandelbox: fold space in on itself, box-wise and ball-wise, and scale.
        float3 z = p;
        float dr = 1.0;
        for (int i = 0; i < 10; ++i)
        {
            z = clamp(z, -1.0, 1.0) * 2.0 - z;
            float r2 = dot(z, z);
            if (r2 < 0.25)
            {
                z *= 4.0;
                dr *= 4.0;
            }
            else if (r2 < 1.0)
            {
                z /= r2;
                dr /= r2;
            }
            z = z * shape + p;
            dr = dr * abs(shape) + 1.0;
        }
        return length(z) / abs(dr);
    }
    if (which < 2.5)
    {
        // Menger sponge, without end in every direction. `shape` is how
        // wide its holes stand open.
        float d = -1000.0;
        float scale = 1.0;
        for (int i = 0; i < 4; ++i)
        {
            float3 a = p * scale;
            a = a - 2.0 * floor(a * 0.5) - 1.0;
            scale *= 3.0;
            float3 r = abs(1.0 - 3.0 * abs(a));
            float open = min(max(r.x, r.y), min(max(r.y, r.z), max(r.z, r.x)));
            d = max(d, (open - shape) / scale);
        }
        return d;
    }
    if (which > 3.5 && which < 4.5)
    {
        // A lattice of jacks: three-armed crosses with smaller crosses on
        // every arm, and smaller ones on theirs. `shape` is how far the arms reach.
        p = p - 2.4 * floor(p / 2.4 + 0.5);
        float d = 1000.0;
        float size = 1.0;
        for (int i = 0; i < 4; ++i)
        {
            p = abs(p);
            float3 arm = float3(shape, 0.075, 0.075);
            float3 a = abs(p) - arm;
            float3 b = abs(p) - arm.yxz;
            float3 c = abs(p) - arm.yzx;
            float jack = min(max(a.x, max(a.y, a.z)), min(max(b.x, max(b.y, b.z)), max(c.x, max(c.y, c.z))));
            d = min(d, jack / size);
            // On to the tip of the longest arm, three times smaller.
            if (p.y > p.x)
                p.xy = p.yx;
            if (p.z > p.x)
                p.xz = p.zx;
            p = (p - float3(shape, 0.0, 0.0)) * 3.0;
            size *= 3.0;
        }
        return d;
    }
    if (which > 4.5 && which < 5.5)
    {
        // Cantor dust: a cube's eight corners kept, the rest thrown away,
        // and the same done to each corner. `shape` is how far the pieces have drifted apart.
        p = p - 3.6 * floor(p / 3.6 + 0.5);
        float size = 1.0;
        for (int i = 0; i < 3; ++i)
        {
            p = abs(p) * 3.0 - float3(2.0 * shape);
            size *= 3.0;
        }
        float3 q = abs(p) - float3(1.0);
        return (length(max(q, 0.0)) + min(max(q.x, max(q.y, q.z)), 0.0)) / size;
    }
    if (which > 6.5 && which < 7.5)
    {
        // Reef: cubes that bud smaller cubes from every corner. `shape` is how far the buds have pushed out.
        p = p - 5.2 * floor(p / 5.2 + 0.5);
        float3 q = abs(p) - float3(0.8);
        float d = length(max(q, 0.0)) + min(max(q.x, max(q.y, q.z)), 0.0);
        float size = 1.0;
        for (int i = 0; i < 4; ++i)
        {
            p = (abs(p) - float3(0.8 + 0.42 * shape)) * 2.1;
            size *= 2.1;
            q = abs(p) - float3(0.8);
            d = min(d, (length(max(q, 0.0)) + min(max(q.x, max(q.y, q.z)), 0.0)) / size);
        }
        return d;
    }
    if (which > 7.5 && which < 8.5)
    {
        // Cubes: one tumbling, breathing cube in every cell of space. `shape` is the time.
        float3 cell = floor(p / 2.0 + 0.5);
        float3 q = p - 2.0 * cell;
        float h = hash21(cell.xy + cell.z * 7.3);
        q.xy = rotate2(q.xy, shape * (0.3 + 0.5 * h) + h * 6.0);
        q.yz = rotate2(q.yz, shape * (0.25 + 0.4 * fract(h * 7.0)));
        float3 e = abs(q) - float3(0.36 + 0.12 * sin(shape * 0.9 + h * 30.0));
        return (length(max(e, 0.0)) + min(max(e.x, max(e.y, e.z)), 0.0) - 0.03) * 0.8;
    }
    if (which > 8.5 && which < 9.5)
    {
        // Crystal: a throat lined with shards that point inward. `shape` is how far they reach.
        float r = length(p.xy);
        float sector = 6.28318530718 / 9.0;
        float ring = floor(p.z / 0.9 + 0.5);
        float a = atan2(p.y, p.x) + ring * 0.35;
        float slot = floor(a / sector + 0.5);
        a -= slot * sector;
        float h = hash21(float2(wrap(slot, 9.0), ring));
        float3 q = float3(r * cos(a) - 1.30, r * sin(a), p.z - ring * 0.9 + (h - 0.5) * 0.3);
        q.xz = rotate2(q.xz, (h - 0.5) * 0.9);
        float shard = (abs(q.x) * (0.30 / (0.6 + shape + 0.6 * h)) + abs(q.y) + abs(q.z) * 0.9 - 0.20) * 0.55;
        return min(shard, 1.42 - r);
    }
    if (which > 9.5 && which < 10.5)
    {
        // Grove: ranks of tall slabs on a floor, rising and falling in waves. `shape` is the time.
        float2 cell = floor(p.xz / 1.3 + 0.5);
        float2 q = p.xz - 1.3 * cell;
        float tall = 0.35 + 0.95 * (0.5 + 0.5 * sin(cell.x * 0.9 + cell.y * 0.7 - shape));
        float3 e = abs(float3(q.x, p.y + 1.0 - tall, q.y)) - float3(0.30, tall, 0.09);
        float slab = length(max(e, 0.0)) + min(max(e.x, max(e.y, e.z)), 0.0);
        return min(slab, p.y + 1.0) * 0.9;
    }
    if (which > 10.5)
    {
        // Polymorph: a shoal of solids melting between diamond, ball and cube.
        // `shape` runs from 0 (diamond) through 1 (ball) to 2 (cube).
        float3 q = abs(p - 1.5 * floor(p / 1.5 + 0.5));
        float power = shape < 1.0 ? mix(1.0, 2.0, shape) : mix(2.0, 9.0, (shape - 1.0) * (shape - 1.0));
        float size = pow(pow(q.x, power) + pow(q.y, power) + pow(q.z, power), 1.0 / power);
        return (size - 0.42) * 0.6;
    }
    // Sierpinski pyramid: fold toward one corner, double, repeat. `shape`
    // turns the space a little between folds, which regrows it.
    float scale = 1.0;
    if (which > 5.5)
    {
        // Hall: the same pyramids reaching in from all four walls of a corridor.
        // `shape` is how far their tiers have risen.
        p.z = p.z - 2.4 * floor(p.z / 2.4 + 0.5);
        p.xy = abs(p.xy);
        if (p.y > p.x)
            p.xy = p.yx;
        p = float3(p.y, p.z, 1.85 - p.x) / (0.72 + 0.14 * shape);
        scale = 1.0 / (0.72 + 0.14 * shape);
        shape = 0.0;
    }
    for (int i = 0; i < 9; ++i)
    {
        p.xy = rotate2(p.xy, shape);
        if (p.x + p.y < 0.0)
            p.xy = -p.yx;
        if (p.x + p.z < 0.0)
            p.xz = -p.zx;
        if (p.y + p.z < 0.0)
            p.yz = -p.zy;
        p = p * 2.0 - float3(1.0);
        scale *= 2.0;
    }
    return (length(p) - 1.5) / scale;
}

// A number from 0 to 1 that varies over the surface, for colouring it.
static float solidTint(float3 p, float which, float shape)
{
    if (which < 0.5)
    {
        float3 z = p;
        float trap = 10.0;
        for (int i = 0; i < 5; ++i)
        {
            float r = length(z);
            if (r > 2.0)
                break;
            float theta = acos(clamp(z.z / r, -1.0, 1.0)) * shape;
            float phi = atan2(z.y, z.x) * shape;
            z = pow(r, shape) * float3(sin(theta) * cos(phi), sin(theta) * sin(phi), cos(theta)) + p;
            trap = min(trap, length(z));
        }
        return clamp(trap, 0.0, 1.0);
    }
    if (which < 1.5)
    {
        float3 z = p;
        float trap = 10.0;
        for (int i = 0; i < 6; ++i)
        {
            z = clamp(z, -1.0, 1.0) * 2.0 - z;
            float r2 = dot(z, z);
            if (r2 < 0.25)
                z *= 4.0;
            else if (r2 < 1.0)
                z /= r2;
            z = z * shape + p;
            trap = min(trap, r2);
        }
        return clamp(sqrt(trap) * 0.7, 0.0, 1.0);
    }
    if (which < 2.5)
    {
        // Finer blocks take further colours.
        float3 a = p * 3.0;
        a = a - 2.0 * floor(a * 0.5) - 1.0;
        float3 b = p * 9.0;
        b = b - 2.0 * floor(b * 0.5) - 1.0;
        return clamp(0.5 + 0.25 * (a.x * a.y + a.y * a.z) + 0.2 * b.x * b.z, 0.0, 1.0);
    }
    return clamp(0.5 + 0.35 * sin(p.x * 2.1 + p.y * 1.7 - p.z * 1.3), 0.0, 1.0);
}

// Draws one of the solids from `eye`, looking at `target`. `reach` is how
// far the ray is walked; beyond it the surface fades into the background.
static float4 solidRender(float2 uv, Uniforms u, float which, float shape, float3 eye, float3 target, float reach, float lens)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 screen = (uv - 0.5) * float2(aspect, 1.0);

    float3 forward = normalize(target - eye);
    float3 right = normalize(cross(float3(0.0, 1.0, 0.0), forward));
    float3 up = cross(forward, right);
    float3 ray = normalize(forward * lens + right * screen.x - up * screen.y);

    float travelled = 0.0;
    float halo = 0.0;
    float steps = 0.0;
    bool hit = false;
    for (int i = 0; i < 96; ++i)
    {
        float d = solidMap(eye + ray * travelled, which, shape);
        halo += 0.0025 / (0.02 + d * d * 60.0);
        if (d < 0.0010 * travelled + 0.0002)
        {
            hit = true;
            break;
        }
        travelled += d * 0.85;
        steps += 1.0;
        if (travelled > reach)
            break;
    }

    float3 glow = u.palette[4].rgb;
    float3 back = u.palette[0].rgb * (1.0 - 0.5 * length(screen)) + u.palette[1].rgb * 0.22 * max(0.0, 0.7 - length(screen));
    float3 colour = back;

    if (hit)
    {
        float3 p = eye + ray * travelled;
        float e = 0.0012 * travelled + 0.0003;
        float3 normal = normalize(float3(
            solidMap(p + float3(e, 0.0, 0.0), which, shape) - solidMap(p - float3(e, 0.0, 0.0), which, shape),
            solidMap(p + float3(0.0, e, 0.0), which, shape) - solidMap(p - float3(0.0, e, 0.0), which, shape),
            solidMap(p + float3(0.0, 0.0, e), which, shape) - solidMap(p - float3(0.0, 0.0, e), which, shape)));

        // Lit from over the eye's shoulder, so the light travels with the view.
        float3 light = normalize(forward * -0.55 + up * 0.75 + right * 0.45);
        float diffuse = max(dot(normal, light), 0.0);
        float rim = pow(1.0 - max(dot(normal, -ray), 0.0), 3.0);
        float occlusion = 1.0 - steps / 96.0;
        occlusion = occlusion * occlusion;

        float tint = solidTint(p, which, shape);
        float3 surface = ramp(u, 0.22 + 0.66 * tint);
        colour = surface * (0.07 + 0.85 * diffuse) * occlusion;
        colour += u.palette[3].rgb * rim * (0.30 + 0.60 * u.mid * u.react) * occlusion;

        // Kicks light the crevices; the highs glint on the edges.
        colour += glow * (1.0 - occlusion) * (0.05 + 1.3 * u.kick * u.react);
        colour += glow * rim * rim * u.high * u.react * 0.8;
        colour = mix(colour, back, smoothstep(0.45, 1.0, travelled / reach));
    }

    colour += u.palette[2].rgb * halo * (0.03 + 0.24 * u.heat + 0.40 * u.kick * u.react);
    return float4(colour, 1.0);
}

// ---- Scene: Mandelbulb. ---------------------------------------------------

static float4 sceneMandelbulb(float2 uv, Uniforms u)
{
    // The power decides how many lobes the bulb has; it drifts, and the bass leans on it.
    float power = 7.0 + 2.5 * sin(u.flow * 0.05 + u.morph * 1.3) + 2.0 * (u.chaos - 0.5) + 0.35 * u.bass * u.react;
    float orbit = u.flow * 0.10;
    float distance = 3.5 - 0.15 * u.bass * u.react;
    float3 eye = float3(sin(orbit) * distance, 1.0 * sin(orbit * 0.63), cos(orbit) * distance);
    return solidRender(uv, u, 0.0, power, eye, float3(0.0), 6.5, 1.55);
}

// ---- Scene: Mandelbox. ----------------------------------------------------

static float4 sceneMandelbox(float2 uv, Uniforms u)
{
    // The scale decides how ornate the box is; each accent eases it to another.
    float scale = 2.55 + 0.30 * sin(u.morph * 1.7) + 0.5 * (u.chaos - 0.5) + 0.04 * u.bass * u.react;
    float orbit = u.flow * 0.07;
    // The box is larger at smaller scales: stand back in proportion.
    float size = 2.0 * (scale + 1.0) / (scale - 1.0);
    float distance = size * 3.3 - 0.6 * u.bass * u.react;
    float3 eye = float3(sin(orbit) * distance, 0.38 * distance * sin(orbit * 0.55), cos(orbit) * distance);
    return solidRender(uv, u, 1.0, scale, eye, float3(0.0), distance * 2.0, 1.5);
}

// ---- Scene: Sponge. A flight down the shaft of a Menger sponge. ----------

static float4 sceneSponge(float2 uv, Uniforms u)
{
    // The holes breathe open and shut with the bass; chaos opens them wider.
    float open = 1.0 + 0.10 * sin(u.flow * 0.21) + 0.22 * (u.chaos - 0.5) + 0.07 * u.bass * u.react;
    float along = u.flow * 0.22;
    float3 eye = float3(0.10 * sin(u.flow * 0.13), 0.10 * cos(u.flow * 0.11), along);
    float3 target = eye + float3(0.25 * sin(u.flow * 0.07 + u.morph), 0.20 * sin(u.flow * 0.09), 1.0);
    return solidRender(uv, u, 2.0, open, eye, target, 7.0, 0.95);
}

// ---- Scene: Pyramid. A Sierpinski pyramid that regrows. ------------------

static float4 scenePyramid(float2 uv, Uniforms u)
{
    // Turning the space between folds breaks the pyramid into new forms.
    float turn = 0.22 * sin(u.morph * 1.1) * (0.4 + 1.2 * u.chaos) + 0.03 * u.bass * u.react;
    float orbit = u.flow * 0.11;
    float distance = 3.7 - 0.2 * u.bass * u.react;
    float3 eye = float3(sin(orbit) * distance, 1.5 + 0.8 * sin(orbit * 0.5), cos(orbit) * distance);
    return solidRender(uv, u, 3.0, turn, eye, float3(0.0, 0.1, 0.0), 9.0, 1.7);
}

// ---- Scene: Lattice. A flight through crosses built of smaller crosses. ---

static float4 sceneLattice(float2 uv, Uniforms u)
{
    // The arms reach out and draw back with the bass.
    float reach = 0.62 + 0.10 * sin(u.flow * 0.17) + 0.16 * (u.chaos - 0.5) + 0.06 * u.bass * u.react;
    float along = u.flow * 0.30;
    float3 eye = float3(1.2 + 0.25 * sin(u.flow * 0.11), 1.2 + 0.25 * cos(u.flow * 0.09), along);
    float3 target = eye + float3(0.30 * sin(u.flow * 0.06 + u.morph), 0.25 * sin(u.flow * 0.08), 1.0);
    return solidRender(uv, u, 4.0, reach, eye, target, 9.0, 0.95);
}

// ---- Scene: Dust. Cubes scattered into clusters of clusters. --------------

static float4 sceneDust(float2 uv, Uniforms u)
{
    // The pieces drift apart into dust and gather again.
    float apart = 1.0 + 0.16 * (0.5 + 0.5 * sin(u.flow * 0.13 + u.morph)) + 0.3 * (u.chaos - 0.5) * 0.5 + 0.05 * u.bass * u.react;
    float along = u.flow * 0.35;
    float3 eye = float3(1.8 + 0.3 * sin(u.flow * 0.10), 1.8 + 0.3 * cos(u.flow * 0.08), along);
    float3 target = eye + float3(0.35 * sin(u.flow * 0.05), 0.30 * sin(u.flow * 0.07 + 1.0), 1.0);
    return solidRender(uv, u, 5.0, apart, eye, target, 12.0, 0.95);
}

// ---- More solids, each a flight or a slow turn through one of the shapes above.

static float4 sceneHall(float2 uv, Uniforms u)
{
    float rise = 0.5 + 0.5 * sin(u.flow * 0.20 + u.morph) + 0.5 * (u.chaos - 0.5) + 0.25 * u.bass * u.react;
    float along = u.flow * 0.30;
    float3 eye = float3(0.18 * sin(u.flow * 0.11), 0.18 * cos(u.flow * 0.09), along);
    float3 target = eye + float3(0.20 * sin(u.flow * 0.06), 0.16 * sin(u.flow * 0.08), 1.0);
    return solidRender(uv, u, 6.0, rise, eye, target, 10.0, 0.9);
}

static float4 sceneReef(float2 uv, Uniforms u)
{
    // The buds push out and sink back.
    float out_ = 0.5 + 0.5 * sin(u.flow * 0.16 + u.morph) + 0.4 * (u.chaos - 0.5) + 0.20 * u.bass * u.react;
    float along = u.flow * 0.40;
    float3 eye = float3(2.6 + 0.4 * sin(u.flow * 0.10), 2.6 + 0.4 * cos(u.flow * 0.08), along);
    float3 target = eye + float3(0.35 * sin(u.flow * 0.05), 0.30 * sin(u.flow * 0.07 + 1.0), 1.0);
    return solidRender(uv, u, 7.0, out_, eye, target, 14.0, 0.95);
}

static float4 sceneCubes(float2 uv, Uniforms u)
{
    float along = u.flow * 0.45;
    float3 eye = float3(1.0 + 0.3 * sin(u.flow * 0.10), 1.0 + 0.3 * cos(u.flow * 0.08), along);
    float3 target = eye + float3(0.35 * sin(u.flow * 0.05 + u.morph), 0.30 * sin(u.flow * 0.07), 1.0);
    return solidRender(uv, u, 8.0, u.flow * (0.6 + 0.8 * u.chaos), eye, target, 12.0, 0.95);
}

static float4 sceneCrystal(float2 uv, Uniforms u)
{
    float reach = 0.25 + 0.7 * u.chaos + 0.30 * u.bass * u.react + 0.15 * sin(u.flow * 0.2 + u.morph);
    float along = u.flow * 0.35;
    float3 eye = float3(0.12 * sin(u.flow * 0.11), 0.12 * cos(u.flow * 0.09), along);
    float3 target = eye + float3(0.20 * sin(u.flow * 0.06), 0.16 * sin(u.flow * 0.08), 1.0);
    return solidRender(uv, u, 9.0, reach, eye, target, 8.0, 0.85);
}

static float4 sceneGrove(float2 uv, Uniforms u)
{
    float along = u.flow * 0.30;
    float3 eye = float3(0.65 + 0.20 * sin(u.flow * 0.07), 0.05 + 0.35 * (0.5 + 0.5 * sin(u.flow * 0.05)), along);
    float3 target = eye + float3(0.30 * sin(u.flow * 0.045 + u.morph), -0.10, 1.0);
    return solidRender(uv, u, 10.0, u.flow * (0.5 + 0.8 * u.chaos) + 2.0 * u.bass * u.react, eye, target, 13.0, 1.0);
}

static float4 scenePolymorph(float2 uv, Uniforms u)
{
    // Diamond to ball to cube and back; the bass pushes it on.
    float form = 1.0 + sin(u.flow * 0.22 + u.morph * 1.57) + 0.35 * u.bass * u.react + 0.6 * (u.chaos - 0.5);
    float along = u.flow * 0.35;
    float3 eye = float3(0.75 + 0.2 * sin(u.flow * 0.10), 0.75 + 0.2 * cos(u.flow * 0.08), along);
    float3 target = eye + float3(0.35 * sin(u.flow * 0.05), 0.30 * sin(u.flow * 0.07), 1.0);
    return solidRender(uv, u, 11.0, clamp(form, 0.0, 2.0), eye, target, 11.0, 0.95);
}

// ---- Scene: Snowflake. A twisting tunnel whose cross-section is a Koch snowflake.

// The distance from `p` to the outline of a Koch snowflake about one unit across.
static float snowflakeOutline(float2 p)
{
    float2 n = float2(0.5, -0.8660254);
    p.x = abs(p.x);
    p.y -= 0.2886751;
    float d = dot(p - float2(0.5, 0.0), n);
    p -= n * max(0.0, d) * 2.0;

    n = float2(0.8660254, -0.5);
    float scale = 1.0;
    p.x += 0.5;
    for (int i = 0; i < 4; ++i)
    {
        p *= 3.0;
        scale *= 3.0;
        p.x -= 1.5;
        p.x = abs(p.x);
        p.x -= 0.5;
        p -= n * min(0.0, dot(p, n)) * 2.0;
    }
    return length(p - float2(clamp(p.x, -1.0, 1.0), 0.0)) / scale;
}

static float4 sceneSnowflake(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0);

    float spacing = 0.40;
    float travel = u.flow * 0.26;
    float passed = floor(travel / spacing);
    float into = travel - passed * spacing;

    float3 colour = u.palette[0].rgb + u.palette[1].rgb * 0.2 * exp(-length(p) * 3.0);
    for (int i = 0; i < 14; ++i)
    {
        float number = passed + float(i) + 1.0;
        float depth = (float(i) + 1.0) * spacing - into;
        float turn = number * (0.10 + 0.08 * sin(u.flow * 0.06 + u.morph)) + u.flow * 0.03;
        float2 at = rotate2(p, turn) * depth * (1.25 - 0.5 * u.chaos);
        float edge = snowflakeOutline(at * 0.62);

        float fine = 0.004 * depth;
        float line = exp(-edge / (fine * 1.6));
        float halo = exp(-edge * 14.0 / depth) * 0.16;
        float fog = exp(-depth * 0.40) * smoothstep(0.02, 0.22, depth);
        float pulse = exp(-abs(depth - (1.0 - u.kick) * 5.0) * 1.5) * u.kick * u.react;
        float3 tint = ramp(u, 0.40 + 0.50 * fract(number * 0.13 + u.morph * 0.25));
        colour += tint * (line * (0.9 + 0.6 * u.mid * u.react) + halo * (0.6 + 1.2 * u.bass * u.react)) * fog;
        colour += u.palette[4].rgb * line * fog * (0.25 * u.high * u.react + 1.5 * pulse);
    }
    return float4(colour, 1.0);
}

// ---- Scenes: Pipeworks and Pipe Dream. One unbroken pipe that fills the plane.

// How far along a Hilbert curve the cell `c` lies, on a grid `n` cells across.
static float hilbertIndex(float2 c, float n)
{
    float d = 0.0;
    float s = n * 0.5;
    for (int i = 0; i < 6; ++i)
    {
        if (s < 1.0)
            break;
        float rx = wrap(floor(c.x / s), 2.0);
        float ry = wrap(floor(c.y / s), 2.0);
        d += s * s * (rx < 0.5 ? ry : 3.0 - ry);
        if (ry < 0.5)
        {
            if (rx > 0.5)
                c = float2(n - 1.0, n - 1.0) - c;
            c = c.yx;
        }
        s *= 0.5;
    }
    return d;
}

// growing: 0 the whole pipe with light running along it, 1 a pipe that grows until it fills and starts over.
static float4 pipeScene(float2 uv, Uniforms u, float growing)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float n = u.chaos < 0.34 ? 8.0 : u.chaos < 0.67 ? 16.0 : 32.0;
    float2 p = (uv - 0.5) * float2(aspect, 1.0);
    p = rotate2(p, 0.06 * sin(u.flow * 0.05)) * (1.05 + 0.10 * sin(u.flow * 0.04)) + float2(0.5, 0.5);
    p += float2(u.flow * 0.006, 0.0);

    // The curve fills one square; the squares repeat side by side.
    float2 tile = floor(p);
    float2 inTile = (p - tile) * n;
    float2 cell = floor(inTile);
    float2 f = inTile - cell - 0.5;
    float here = hilbertIndex(cell, n);
    float total = n * n;

    float period = growing > 0.5 ? fract(u.flow * 0.012 + hash21(tile) * 0.0) : 2.0;
    float grown = growing > 0.5 ? smoothstep(0.0, 0.85, period) * total : total + 1.0;

    // The pipe runs from this cell's middle to whichever neighbours come next to it on the curve.
    float nearest = 10.0;
    float alongPipe = here;
    for (int i = 0; i < 4; ++i)
    {
        float2 step_ = i == 0 ? float2(1.0, 0.0) : i == 1 ? float2(-1.0, 0.0) : i == 2 ? float2(0.0, 1.0) : float2(0.0, -1.0);
        float2 other = cell + step_;
        if (other.x < 0.0 || other.y < 0.0 || other.x > n - 0.5 || other.y > n - 0.5)
            continue;
        float there = hilbertIndex(other, n);
        if (abs(there - here) > 1.5 || max(there, here) > grown)
            continue;
        float t = clamp(dot(f, step_), 0.0, 0.5);
        float d = length(f - step_ * t);
        if (d < nearest)
        {
            nearest = d;
            alongPipe = here + (there - here) * t;
        }
    }
    if (here > grown)
        nearest = 10.0;

    float width = 0.22;
    float joint = here <= grown ? length(f) / (width * 1.35) : 10.0; // a ball at every turn
    float body = nearest / width;
    float round_ = sqrt(max(0.0, 1.0 - min(body, joint) * min(body, joint)));
    float shown = step(min(body, joint), 1.0);

    // Colour runs along the pipe; light chases down it, faster on kicks.
    float progress = alongPipe / total;
    float3 tint = wheel(u, progress * 3.0 + hash21(tile) + u.morph * 0.25);
    float chase = pow(0.5 + 0.5 * sin(progress * 60.0 - u.flow * 2.2), 6.0);
    float3 colour = u.palette[0].rgb + u.palette[1].rgb * 0.08;
    float3 pipe = tint * (0.18 + 0.70 * round_) * (0.75 + 0.5 * u.bass * u.react);
    pipe += u.palette[4].rgb * round_ * round_ * round_ * (0.25 + 0.4 * u.high * u.react);
    pipe += u.palette[4].rgb * chase * round_ * (0.5 + 1.2 * u.kick * u.react);
    // The growing end glows.
    pipe += u.palette[4].rgb * growing * exp(-abs(here - grown) * 0.6) * 1.2;
    colour = mix(colour, pipe, shown);
    return float4(colour, 1.0);
}

static float4 scenePipeworks(float2 uv, Uniforms u) { return pipeScene(uv, u, 0.0); }
static float4 scenePipedream(float2 uv, Uniforms u) { return pipeScene(uv, u, 1.0); }

// ---- Scene: Arcade. Trees that fork again and again, knitting a vault. ----

// The distance from `p` to a tree that forks seven times, rooted at the origin, one unit of trunk.
static float arcadeTree(float2 p, float spread)
{
    float d = length(p - float2(0.0, clamp(p.y, 0.0, 1.0)));
    float scale = 1.0;
    for (int i = 0; i < 7; ++i)
    {
        p.y -= 1.0;
        p.x = abs(p.x);
        p = rotate2(p, spread) * 1.38;
        scale *= 1.38;
        d = min(d, length(p - float2(0.0, clamp(p.y, 0.0, 1.0))) / scale);
    }
    return d;
}

static float4 sceneArcade(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 screen = float2((uv.x - 0.5) * aspect, 0.5 - uv.y);
    screen.y += 0.18;

    float3 colour = mix(u.palette[0].rgb, u.palette[1].rgb * 0.5, smoothstep(-0.3, 0.6, screen.y));
    float spacing = 0.50;
    float travel = u.flow * 0.20;
    float passed = floor(travel / spacing);
    float into = travel - passed * spacing;
    float end = length(screen - float2(0.0, 0.10));
    colour += u.palette[3].rgb * exp(-end * 4.0) * (0.35 + 0.5 * u.bass * u.react);

    for (int i = 11; i >= 0; --i)
    {
        float number = passed + float(i) + 1.0;
        float depth = (float(i) + 1.0) * spacing - into;
        if (depth < 0.03)
            continue;
        float2 at = screen * depth * 1.5;
        // A tree each side of the path, leaning in; their crowns meet overhead.
        float2 q = float2(abs(at.x) - 0.78, at.y + 0.55);
        q = rotate2(q, -0.16);
        float spread = 0.42 + 0.14 * sin(number * 1.3 + u.flow * 0.2) + 0.25 * (u.chaos - 0.5) + 0.06 * u.bass * u.react;
        float d = arcadeTree(q / 0.40, spread) * 0.40;

        float thick = 0.010 + 0.004 * depth;
        float wood = 1.0 - smoothstep(thick, thick + 0.004 * depth, d);
        float glow = exp(-d * 70.0 / depth) * 0.6;
        float fog = exp(-depth * 0.40) * smoothstep(0.40, 1.0, depth);
        float pulse = exp(-abs(depth - (1.0 - u.kick) * 5.0) * 1.6) * u.kick * u.react;
        float3 tint = ramp(u, 0.35 + 0.45 * fract(number * 0.17 + u.morph * 0.25));
        colour = mix(colour, mix(u.palette[0].rgb, tint * (0.8 + 0.5 * u.mid * u.react) + u.palette[4].rgb * (0.2 + 1.4 * pulse), fog), wood * fog);
        colour += tint * glow * fog * (0.10 + 0.25 * u.high * u.react + 0.6 * pulse);
    }
    return float4(colour, 1.0);
}

// ---- Scene: Gates. A flight through one Sierpinski carpet after another. --

// How deep inside the carpet's material this point is: negative in a hole.
static float carpetSolid(float2 p, float open)
{
    float solid = 1.0;
    float scale = 1.0;
    for (int i = 0; i < 4; ++i)
    {
        float2 f = abs(fract(p) - 0.5);       // 0 at the middle of this cell
        float hole = (1.0 / 6.0) * open - max(f.x, f.y); // positive inside the middle hole
        solid = min(solid, -hole / scale);
        p *= 3.0;
        scale *= 3.0;
    }
    return solid;
}

static float4 sceneGates(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 screen = (uv - 0.5) * float2(aspect, 1.0);
    screen = rotate2(screen, 0.15 * sin(u.flow * 0.07));

    float3 colour = u.palette[0].rgb;
    float spacing = 0.42;
    float travel = u.flow * 0.16;
    float passed = floor(travel / spacing);
    float into = travel - passed * spacing;

    // The nearest carpet is drawn last, over the ones behind it.
    for (int i = 8; i >= 0; --i)
    {
        float number = passed + float(i) + 1.0;
        float depth = (float(i) + 1.0) * spacing - into;
        if (depth < 0.02)
            continue;

        // Each carpet hangs a little turned from the one before, its holes at their own width.
        float2 at = rotate2(screen * depth * 1.35, 0.10 * sin(number * 1.3) + u.morph * 0.5);
        float open = 1.0 + 0.30 * sin(number * 1.9 + u.flow * 0.5) + 0.5 * (u.chaos - 0.5) + 0.30 * u.bass * u.react;
        float solid = carpetSolid(at / (2.2) + float2(0.5), open);

        float edge = 0.0035 * depth;
        float cover = smoothstep(0.0, edge, solid);
        float fog = exp(-depth * 0.75);
        float3 face = ramp(u, 0.22 + 0.50 * fract(number * 0.21));
        face *= 0.35 + 0.45 * smoothstep(0.0, 0.05, solid);
        // The rims of the holes are lit; a kick runs down the row of gates.
        float rim = exp(-max(solid, 0.0) * 55.0) * cover;
        float pulse = exp(-abs(depth - (1.0 - u.kick) * 3.5) * 2.5) * u.kick * u.react;
        face += u.palette[3].rgb * rim * (0.6 + 0.8 * u.mid * u.react) + u.palette[4].rgb * rim * (0.2 + 1.6 * pulse + 0.5 * u.high * u.react);

        colour = mix(colour, mix(u.palette[0].rgb, face, fog), cover * smoothstep(0.02, 0.25, depth));
    }
    return float4(colour, 1.0);
}

// ---- After Escher. ---------------------------------------------------------

// ---- Scene: Gallery. A picture that contains itself, spiralling inward. ---
//
// After "Print Gallery": the picture is wound round its own middle, so
// that following it once round brings you to a smaller copy of where you
// began, and the zoom never arrives.

static float3 galleryPicture(float2 p, Uniforms u, float level)
{
    // p lies in a square ring: its larger coordinate runs from 1 to 4.
    float size = max(abs(p.x), abs(p.y));
    float3 paper = mix(u.palette[1].rgb, u.palette[2].rgb, 0.35) * 0.55;
    float3 colour = paper;

    // A tiled floor in two tones, coarser toward the outside of the ring.
    float2 tile = floor(p * 2.0);
    float check = wrap(tile.x + tile.y, 2.0);
    colour = mix(paper * 0.55, mix(u.palette[2].rgb, u.palette[3].rgb, 0.5 + 0.5 * sin(level * 1.7 + u.morph * 1.57)) * 0.85, check);

    // A window in every tile: an arch of light, lit by the mids and flaring on kicks.
    float2 f = fract(p * 2.0) - 0.5;
    float arch = max(abs(f.x) - 0.17, max(-f.y - 0.26, length(float2(f.x, max(f.y - 0.06, 0.0))) - 0.17));
    float window = 1.0 - smoothstep(0.0, 0.02, arch);
    float lit = 0.35 + 0.65 * (0.5 + 0.5 * sin(tile.x * 1.3 + tile.y * 2.1 + u.flow * 0.6));
    colour = mix(colour, u.palette[4].rgb * lit * (0.55 + 0.6 * u.mid * u.react + 0.8 * u.kick * u.react), window);
    colour = mix(colour, u.palette[0].rgb, (1.0 - smoothstep(0.0, 0.025, abs(arch) - 0.012)) * 0.9);

    // The frame round each copy of the picture.
    float frame = smoothstep(1.16, 1.12, size) + smoothstep(3.55, 3.62, size);
    colour = mix(colour, u.palette[0].rgb + u.palette[3].rgb * 0.30, clamp(frame, 0.0, 1.0));
    float inlay = exp(-abs(size - 1.07) * 60.0) + exp(-abs(size - 3.80) * 30.0);
    colour += u.palette[4].rgb * inlay * (0.35 + 0.7 * u.high * u.react);
    return colour;
}

static float4 sceneGallery(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0);
    p = rotate2(p, u.flow * 0.03);

    // To the logarithm: across is now "how far out", up is "how far round".
    float ratio = log(4.0);
    float2 w = float2(log(length(p) + 0.00001), atan2(p.y, p.x));
    w.x -= u.flow * 0.10 + 0.10 * u.bass * u.react; // the endless zoom

    // Shear the logarithm so that once round lands one copy further in.
    // Chaos winds it tighter: none at 0, one copy at the middle, two at the top.
    float copies = floor(u.chaos * 2.0 + 0.5);
    float2 turned = float2(w.x + w.y * copies * ratio / 6.28318530718, w.y - w.x * copies * ratio / 6.28318530718 * 0.0);
    w = turned;

    // Every copy is the same picture, so only the place within one copy
    // matters. Taking whole copies off first keeps the numbers small: left
    // in, the zoom would run them down to nothing after a few minutes.
    float copiesIn = floor(w.x / ratio);
    w.x -= copiesIn * ratio;

    // Back from the logarithm, then into the one ring every copy shares.
    float2 q = exp(w.x) * float2(cos(w.y), sin(w.y));
    float size = max(abs(q.x), abs(q.y));
    float level = floor(log(max(size, 0.0000001)) / ratio);
    q /= exp(level * ratio);
    level = wrap(level + copiesIn, 64.0);

    float3 colour = galleryPicture(q, u, level);
    colour *= 0.80 + 0.20 * smoothstep(0.0, 0.5, length(p));
    return float4(colour, 1.0);
}

// ---- Scene: Limit. A tiling of the hyperbolic plane, crowding to its rim. --
//
// After the "Circle Limit" prints: the same tile repeats for ever, each
// copy smaller as it nears the edge of the disc, which none ever reach.

static float4 sceneLimit(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 z = (uv - 0.5) * float2(aspect, 1.0) * 2.08;
    float r2 = dot(z, z);
    float3 back = u.palette[0].rgb;
    if (r2 >= 1.0)
    {
        // Outside the disc: its rim glows.
        float3 rim = u.palette[3].rgb * exp(-(sqrt(r2) - 1.0) * 26.0) * (0.5 + 0.8 * u.kick * u.react);
        return float4(back + rim, 1.0);
    }

    // Slide the whole plane under the disc: the tiles stream across it.
    float2 a = (0.55 + 0.10 * u.bass * u.react) * float2(cos(u.flow * 0.10), sin(u.flow * 0.13));
    float2 top = z - a;
    float2 bottom = float2(1.0, 0.0) - complexMultiply(float2(a.x, -a.y), z);
    z = complexDivide(top, bottom);
    z = rotate2(z, u.flow * 0.04 + u.morph * 0.6);

    // The tile: a triangle with corners of pi/P, pi/Q and a right angle.
    float pick = floor(u.chaos * 4.0 + 0.5);
    float P = pick < 0.5 ? 4.0 : pick < 1.5 ? 6.0 : pick < 2.5 ? 5.0 : pick < 3.5 ? 7.0 : 8.0;
    float Q = pick < 0.5 ? 6.0 : pick < 1.5 ? 4.0 : pick < 2.5 ? 4.0 : pick < 3.5 ? 3.0 : 3.0;
    float sp = sin(3.14159265 / P);
    float cp = cos(3.14159265 / P);
    float cq = cos(3.14159265 / Q);
    float span = sqrt(cq * cq - sp * sp);
    float radius = sp / span;
    float2 centre = float2(cq / span, 0.0);
    float2 normal = float2(-sp, cp);

    // Fold the point into the one tile, counting the folds.
    float folds = 0.0;
    for (int i = 0; i < 40; ++i)
    {
        float moved = 0.0;
        if (z.y < 0.0)
        {
            z.y = -z.y;
            folds += 1.0;
            moved = 1.0;
        }
        float over = dot(z, normal);
        if (over > 0.0)
        {
            z -= 2.0 * over * normal;
            folds += 1.0;
            moved = 1.0;
        }
        float2 d = z - centre;
        float d2 = dot(d, d);
        if (d2 < radius * radius)
        {
            z = centre + d * (radius * radius / d2);
            folds += 1.0;
            moved = 1.0;
        }
        if (moved < 0.5)
            break;
    }

    // Tiles alternate light and dark, like the fish and the gaps between them.
    float parity = wrap(folds, 2.0);
    // Held under full brightness, so the glow does not wash the tiling out.
    float3 light = 0.66 * mix(u.palette[3].rgb, u.palette[4].rgb, 0.45);
    float3 dark = 0.85 * mix(u.palette[1].rgb, u.palette[2].rgb, 0.45 + 0.35 * sin(u.morph * 1.57));
    float3 colour = mix(dark, light, parity);

    // Inside each tile: a spine along its long side and an eye near its corner.
    float toSide = min(z.y, min(-dot(z, normal), length(z - centre) - radius));
    float spine = exp(-abs(length(z - centre) - radius * 1.22) * 90.0);
    float eye = 1.0 - smoothstep(0.012, 0.020, length(z - float2(0.16, 0.05)));
    float3 ink = mix(light, dark, parity);
    colour = mix(colour, ink, clamp(spine * 0.55 + eye, 0.0, 1.0));

    // The edges between tiles, and light running in from the rim on a kick.
    float fine = 0.010 + 0.02 * (1.0 - r2);
    colour = mix(u.palette[0].rgb, colour, smoothstep(0.0, fine * 0.35, toSide));
    float rimward = smoothstep(0.35, 1.0, r2);
    colour *= 1.0 - 0.75 * rimward * rimward;
    colour += u.palette[4].rgb * parity * (0.10 * u.high * u.react + 0.55 * u.kick * u.react * exp(-abs(sqrt(r2) - (1.0 - u.kick)) * 7.0));
    colour += u.palette[3].rgb * exp(-(1.0 - sqrt(r2)) * 30.0) * 0.6;
    return float4(colour, 1.0);
}

// ---- Scene: Tessellate. Squares that turn into interlocking creatures. ----
//
// After "Metamorphosis" and "Sky and Water": a plain chequerboard at one
// side, whose edges bend further and further until every square has
// become a figure locked into its neighbours.

static float4 sceneTessellate(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0) * (4.0 + 6.0 * u.chaos);
    p += float2(u.flow * 0.10, 0.0);

    // How far the change has gone: a wave of it crosses the picture, pushed by the bass.
    float across = (uv.x - 0.5) * 2.2 + 0.9 * sin(u.flow * 0.09 + u.morph * 1.2);
    float change = smoothstep(-0.9, 0.9, across) * (0.75 + 0.35 * u.bass * u.react);

    // Bend the grid's edges. Each edge is bent the same on both sides, so
    // the light and dark figures stay the same shape as each other.
    float tau = 6.28318530718;
    float2 bend = float2(0.20 * sin(tau * p.y) + 0.09 * sin(2.0 * tau * p.y + 1.1),
                         0.17 * sin(tau * p.x) - 0.10 * sin(2.0 * tau * p.x + 0.6));
    float2 q = p + bend * change;

    float2 cell = floor(q);
    float2 f = fract(q);
    float parity = wrap(cell.x + cell.y, 2.0);

    float3 light = 0.68 * mix(u.palette[3].rgb, u.palette[4].rgb, 0.55);
    float3 dark = mix(u.palette[0].rgb, u.palette[1].rgb, 0.75);
    float3 mine = mix(dark, light, parity);
    float3 other = mix(light, dark, parity);
    float3 colour = mine;

    // As a square becomes a creature it gains an eye and markings.
    float edge = min(min(f.x, 1.0 - f.x), min(f.y, 1.0 - f.y));
    float2 eyeAt = mix(float2(0.74, 0.70), float2(0.26, 0.70), parity);
    float eye = (1.0 - smoothstep(0.035, 0.050, length(f - eyeAt))) * change;
    float marks = (0.5 + 0.5 * sin((f.x + f.y * 0.6) * 30.0)) * smoothstep(0.10, 0.30, edge) * (1.0 - smoothstep(0.30, 0.45, edge));
    colour = mix(colour, other, eye);
    colour = mix(colour, mix(mine, other, 0.28), marks * change * (0.6 + 0.6 * u.mid * u.react));

    // The line between figures; highs glint along it, kicks light the light ones.
    float line = 1.0 - smoothstep(0.0, 0.025, edge);
    colour = mix(colour, u.palette[2].rgb * 0.8, line * 0.85);
    colour += u.palette[4].rgb * line * 0.5 * u.high * u.react;
    colour += light * parity * 0.35 * u.kick * u.react;
    return float4(colour, 1.0);
}

// ---- Striped worlds. -------------------------------------------------------
//
// Tunnels packed wall to wall with solid forms in bold repeating bands of
// two vivid colours and black. The wall is laid out by the logarithm of
// the distance from the middle, so every form keeps its shape however far
// down the tunnel it is, and the flight never ends.

// Bold bands: colour, black, the other colour, black. `soft` is the width of their edges.
static float3 stripedBands(Uniforms u, float x, float soft)
{
    float f = fract(x);
    float3 first = mix(u.palette[3].rgb, u.palette[4].rgb, 0.5 + 0.5 * sin(u.morph * 1.5708));
    float3 second = mix(u.palette[2].rgb, u.palette[1].rgb, 0.5 - 0.5 * cos(u.morph * 1.5708)) * 1.15;
    float a = smoothstep(0.0, soft, f) * smoothstep(0.34, 0.34 - soft, f);
    float b = smoothstep(0.50, 0.50 + soft, f) * smoothstep(0.84, 0.84 - soft, f);
    return first * a + second * b;
}

// The nearest centre of a honeycomb of round forms: xy is the offset from it, zw its cell.
static float4 stripedCell(float2 p)
{
    float2 pitch = float2(1.0, 1.7320508);
    float2 halfPitch = pitch * 0.5;
    float2 a = p - pitch * floor(p / pitch) - halfPitch;
    float2 b = (p - halfPitch) - pitch * floor((p - halfPitch) / pitch) - halfPitch;
    float2 g = dot(a, a) < dot(b, b) ? a : b;
    return float4(g, p - g);
}

// kind: 0 Bullseye, 1 Whirlpool, 2 Scales, 3 Serpent, 4 Romanesco, 5 Horns,
// 6 Tidal, 7 Shapeshifter, 8 Budding, 9 Living, 10 Toadstool, 11 Anemone.
static float4 stripedWorld(float2 uv, Uniforms u, float kind)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 screen = (uv - 0.5) * float2(aspect, 1.0);
    float r = length(screen) + 0.00001;
    float angle = atan2(screen.y, screen.x);

    // How many forms fit round the tunnel: a whole number, so the wall closes on itself.
    float around = floor(5.0 + 9.0 * u.chaos + 0.5);
    float unit = around / 6.28318530718;
    float travel = u.flow * 0.20;
    float2 p = float2(angle * unit, -log(r) * unit + travel);
    float soft = 0.05 + 0.01 * unit / max(r * u.resolution.y * 0.02, 0.3);

    float3 colour = float3(0.0);
    float lift = 0.0; // how far the form stands out of the wall here, 0 to 1

    if (kind > 8.5 && kind < 9.5)
    {
        // Living: bullseyes that drift across the wall, press together, merge and part.
        float2 cell = floor(p);
        float2 f = fract(p);
        float blend = 0.0;
        for (int j = -1; j <= 1; ++j)
        {
            for (int i = -1; i <= 1; ++i)
            {
                float2 o = float2(float(i), float(j));
                float2 name = float2(wrap(cell.x + o.x, around), cell.y + o.y);
                float h = hash21(name);
                float2 site = o + 0.5 + 0.38 * float2(sin(u.flow * (0.20 + 0.25 * h) + h * 40.0), cos(u.flow * (0.17 + 0.22 * h) + h * 23.0));
                float d = length(site - f);
                blend += exp(-d * 7.0);
            }
        }
        // A smooth "distance to the nearest centre": where two are close their rings join.
        float away = -log(blend) / 7.0 / 0.62;
        lift = clamp(1.0 - away * away, 0.0, 1.0);
        colour = stripedBands(u, away * 3.2 - u.flow * 0.40 - u.kick * u.react * 0.6 + 0.3 * u.bass * u.react, soft * 2.4);
    }
    else if (kind > 10.5)
    {
        // Anemone: slender tentacles, side by side, with waves running from root to tip.
        float lanes = around * 3.0;
        float lx = angle * lanes / 6.28318530718;
        float sway = 0.32 * sin(p.y * 2.2 - u.flow * 1.6 + floor(lx) * 1.7) * (0.6 + 0.8 * u.bass * u.react);
        float lane = lx + sway;
        float across = fract(lane) - 0.5;
        float name = wrap(floor(lane), lanes);
        lift = sqrt(max(0.0, 1.0 - across * across * 5.5));
        colour = stripedBands(u, p.y * 1.6 + hash11(name) * 3.0 - u.flow * 0.5 - u.kick * u.react * 0.5, soft * 3.0) * step(abs(across), 0.43);
    }
    else if (kind < 0.5 || (kind > 0.5 && kind < 1.5) || kind > 3.5)
    {
        // Round forms in a honeycomb. Romanesco and Horns wind the honeycomb into spirals.
        if (kind > 3.5 && kind < 5.5)
            p.x += p.y * 0.5773503 + u.flow * 0.02 * unit;
        float4 cell = stripedCell(p);
        float2 g = cell.xy;
        float away = length(g) / 0.5774;
        // The cell's own number: rounded, and the same after a full turn of the tunnel.
        float2 name = floor(cell.zw * float2(2.0, 1.1547005) + 0.5);
        name.x = wrap(name.x, around * 2.0);
        float mark = hash21(name);
        float swell = 1.0 + 0.10 * u.bass * u.react * sin(mark * 40.0 + u.flow);
        lift = clamp(1.0 - away * away / swell, 0.0, 1.0);

        float bands;
        if (kind < 0.5)
        {
            // Bullseye: rings that pour outward from each centre.
            bands = away * (2.0 + floor(mark * 3.0)) - u.flow * 0.45 - u.kick * u.react * 0.6;
        }
        else if (kind < 1.5)
        {
            // Whirlpool: a spiral in every form, each row turning the other way.
            float way = wrap(floor(cell.w / 0.8660254 + 0.5), 2.0) < 0.5 ? 1.0 : -1.0;
            bands = atan2(g.y, g.x) / 6.28318530718 * 2.0 * way + away * 1.8 - u.flow * 0.30 * way - u.kick * u.react * 0.4;
        }
        else if (kind < 4.5)
        {
            // Romanesco: cones whose bands wind up to their tips.
            bands = away * 2.6 + atan2(g.y, g.x) / 6.28318530718 - u.flow * 0.35;
        }
        else if (kind < 5.5)
        {
            // Horns: each form curls over to a tip at one side, its bands crowding toward it.
            float2 tip = 0.26 * float2(cos(mark * 6.28 + u.flow * 0.2), sin(mark * 6.28 + u.flow * 0.2));
            float toTip = length(g - tip * (1.0 - away)) / 0.5774;
            bands = sqrt(toTip) * 4.2 + atan2(g.y - tip.y, g.x - tip.x) / 6.28318530718 - u.flow * 0.40 - u.kick * u.react * 0.5;
            lift = clamp(1.0 - away * away, 0.0, 1.0) * (0.55 + 0.45 * (1.0 - toTip));
        }
        else if (kind < 6.5)
        {
            // Tidal: waves run down the tunnel; where one passes, the domes rise into peaks.
            float tide = 0.5 + 0.5 * sin(cell.w * 1.1 - u.flow * 1.3 + 0.8 * sin(cell.z * 6.28318530718 / around));
            tide = tide * tide * (0.6 + 0.6 * u.bass * u.react);
            bands = pow(away, 1.0 - 0.55 * tide) * (2.2 + 3.0 * tide) - u.flow * 0.5 - u.kick * u.react * 0.6;
            lift = clamp(pow(max(1.0 - away, 0.0), 1.0 + 2.0 * tide) * (1.0 + 0.6 * tide), 0.0, 1.2);
        }
        else if (kind < 7.5)
        {
            // Shapeshifter: every form melts between a soft dome and a sharp-pointed star.
            float sharp = 0.5 + 0.5 * sin(u.flow * 0.35 + mark * 6.28 + u.morph * 1.57);
            float points = 5.0 + floor(mark * 3.0);
            float star = away * (1.0 + 0.42 * sharp * cos(atan2(g.y, g.x) * points + u.flow * 0.3));
            bands = star * 2.8 - u.flow * 0.40 - u.kick * u.react * 0.6;
            lift = clamp(1.0 - star * star, 0.0, 1.0);
        }
        else if (kind < 8.5)
        {
            // Budding: a great dome crowned with smaller domes that circle it slowly.
            float best = away;
            float small = 0.0;
            for (int i = 0; i < 5; ++i)
            {
                float a = float(i) * 1.2566371 + u.flow * 0.25 * (mark > 0.5 ? 1.0 : -1.0);
                float d = length(g - 0.30 * float2(cos(a), sin(a))) / 0.15;
                if (d < 1.0)
                {
                    best = d;
                    small = 1.0;
                }
            }
            bands = best * (small > 0.5 ? 1.6 : 2.6) - u.flow * 0.45 - u.kick * u.react * 0.5;
            lift = clamp(1.0 - away * away, 0.0, 1.0) * 0.75 + small * (1.0 - best * best) * 0.45;
        }
        else
        {
            // Toadstool: a ringed cap that opens and closes, over a striped stalk.
            float open = 0.62 + 0.30 * sin(u.flow * 0.6 + mark * 6.28) * (0.6 + 0.6 * u.bass * u.react);
            float2 capAt = float2(g.x, (g.y - 0.12) / 0.75);
            float cap = length(capAt) / (0.5774 * open);
            float stalk = max(abs(g.x) / 0.11, (-g.y - 0.02) / 0.52);
            if (cap < 1.0 && g.y > 0.12 - 0.10)
            {
                bands = cap * 2.4 - u.flow * 0.40 - u.kick * u.react * 0.5;
                lift = clamp(1.0 - cap * cap, 0.0, 1.0);
                away = cap * 0.9;
            }
            else if (stalk < 1.0 && g.y < 0.12)
            {
                bands = g.y * 9.0 + u.flow * 0.3;
                lift = sqrt(max(0.0, 1.0 - (g.x / 0.11) * (g.x / 0.11))) * 0.8;
                away = 0.5;
            }
            else
            {
                bands = 0.40; // black
                lift = 0.0;
                away = 0.5;
            }
        }
        colour = stripedBands(u, bands, soft * 2.2);
        // The seams between forms are black.
        colour *= smoothstep(1.0, 0.90, away);
    }
    else if (kind < 2.5)
    {
        // Scales: rows of rounded tiles, each row overlapping the one further down the tunnel.
        float ruffle = 0.035 * sin(p.y * 1.3 + p.x * 6.28318530718 / around * 2.0 - u.flow * 1.2) * (0.5 + u.bass * u.react);
        float rowScale = 0.62;
        float row = floor(p.y / rowScale);
        float found = 0.0;
        float away = 0.0;
        float mark = 0.0;
        for (int i = 0; i < 3; ++i)
        {
            float rr = row + float(i); // the row nearest the viewer lies on top
            float shift = 0.5 * wrap(rr, 2.0);
            float k = floor(p.x - shift) + 0.5 + shift;
            float2 centre = float2(k, rr * rowScale);
            float d = length((p - centre) * float2(1.0, 0.72)) / (0.56 + ruffle);
            if (found < 0.5 && d < 1.0)
            {
                found = 1.0;
                away = d;
                mark = hash21(float2(wrap(k, around), rr));
            }
        }
        lift = found * (1.0 - away * away);
        colour = stripedBands(u, away * 2.3 + mark * 0.5 - u.flow * 0.25 - u.kick * u.react * 0.5, soft * 2.0) * found;
        colour *= smoothstep(1.0, 0.92, away);
    }
    else
    {
        // Serpent: two sets of fat bodies woven over and under each other.
        // An even number of bodies each way, so the weave closes round the tunnel.
        float pairs = max(2.0, floor(around * 0.5));
        float2 woven = float2(angle * pairs * 2.0 / 6.28318530718, -log(r) * pairs * 2.0 / 6.28318530718 + travel);
        float2 q = float2(woven.x + woven.y, woven.x - woven.y) * 0.5;
        float2 f = fract(q) - 0.5;
        float over = wrap(floor(q.x) + floor(q.y), 2.0);
        // Where the two cross, one lies on top; elsewhere each shows between the other's coils.
        float widthA = 0.43;
        float inA = step(abs(f.x), widthA);
        float inB = step(abs(f.y), widthA);
        float useA = inA * (inB < 0.5 ? 1.0 : over);
        float useB = inB * (1.0 - useA);
        float across = useA > 0.5 ? f.x : f.y;
        float alongBody = useA > 0.5 ? q.y : q.x;
        float slide = useA > 0.5 ? 1.0 : -1.0;
        lift = (useA + useB) * sqrt(max(0.0, 1.0 - (across / widthA) * (across / widthA)));
        colour = stripedBands(u, alongBody * 3.0 + slide * u.flow * 0.45 - u.kick * u.react * 0.4, soft * 3.0) * (useA + useB);
        // Each body darkens as it dives under the one crossing it.
        float under = useA > 0.5 ? 1.0 - over : over;
        float crossing = smoothstep(0.62, 0.40, abs(useA > 0.5 ? f.y : f.x));
        colour *= 1.0 - 0.45 * (1.0 - crossing) * step(0.5, 1.0 - under) - 0.0 * under;
    }

    // Round the forms with light: bright where they stand proud, dark in the seams.
    colour *= 0.30 + 0.85 * lift;
    colour += u.palette[4].rgb * pow(lift, 6.0) * (0.10 + 0.35 * u.high * u.react + 0.5 * u.kick * u.react);

    // The far end is lost in the dark; the bass lights it.
    colour *= smoothstep(0.01, 0.16, r);
    colour += mix(u.palette[3].rgb, u.palette[4].rgb, 0.5) * exp(-r * 16.0) * (0.10 + 0.8 * u.bass * u.react);
    return float4(colour, 1.0);
}

static float4 sceneBullseye(float2 uv, Uniforms u)  { return stripedWorld(uv, u, 0.0); }
static float4 sceneWhirlpool(float2 uv, Uniforms u) { return stripedWorld(uv, u, 1.0); }
static float4 sceneScales(float2 uv, Uniforms u)    { return stripedWorld(uv, u, 2.0); }
static float4 sceneSerpent(float2 uv, Uniforms u)   { return stripedWorld(uv, u, 3.0); }
static float4 sceneRomanesco(float2 uv, Uniforms u) { return stripedWorld(uv, u, 4.0); }
static float4 sceneHorns(float2 uv, Uniforms u) { return stripedWorld(uv, u, 5.0); }
static float4 sceneTidal(float2 uv, Uniforms u) { return stripedWorld(uv, u, 6.0); }
static float4 sceneShapeshifter(float2 uv, Uniforms u) { return stripedWorld(uv, u, 7.0); }
static float4 sceneBudding(float2 uv, Uniforms u) { return stripedWorld(uv, u, 8.0); }
static float4 sceneLiving(float2 uv, Uniforms u) { return stripedWorld(uv, u, 9.0); }
static float4 sceneToadstool(float2 uv, Uniforms u) { return stripedWorld(uv, u, 10.0); }
static float4 sceneAnemone(float2 uv, Uniforms u) { return stripedWorld(uv, u, 11.0); }

// ---- Light. ----------------------------------------------------------------

// ---- Scene: Seal. Turning seals of interlocking circles. -----------------

// The Flower of Life at `p`: x is the light of its lines, y how many circles overlap here.
static float2 sealFigure(float2 p, float fine)
{
    float4 cell = stripedCell(p);
    float lines = 0.0;
    float inside = 0.0;
    for (int i = 0; i < 7; ++i)
    {
        // The nearest centre and the six round it.
        float a = float(i) * 1.0471976;
        float2 centre = i == 6 ? float2(0.0) : float2(cos(a), sin(a));
        float d = length(cell.xy - centre);
        lines += exp(-abs(d - 1.0) * fine);
        inside += 1.0 - smoothstep(0.98, 1.0, d);
    }
    return float2(lines, inside);
}

static float4 sceneSeal(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0);
    float r = length(p);

    // Two seals, one inside the other, turning against each other.
    float scale = 2.6 + 3.4 * u.chaos;
    float2 outer = sealFigure(rotate2(p, u.flow * 0.035) * scale, 70.0);
    float2 inner = sealFigure(rotate2(p, -u.flow * 0.05 + u.morph * 0.5236) * scale * 1.7320508, 55.0);

    // Petals are tinted by how many circles overlap in them; the bass deepens the tint.
    float3 colour = u.palette[0].rgb;
    colour += ramp(u, 0.18 + 0.11 * outer.y) * (0.10 + 0.05 * outer.y) * (0.7 + 0.8 * u.bass * u.react);

    // The lines themselves, in light. A kick sends a ring of brightness outward.
    float ring = exp(-abs(r - (1.0 - u.kick) * 0.9) * 6.0) * u.kick * u.react;
    colour += mix(u.palette[3].rgb, u.palette[4].rgb, 0.6) * outer.x * (0.55 + 0.5 * u.mid * u.react + 1.2 * ring);
    colour += u.palette[2].rgb * inner.x * (0.22 + 0.5 * u.high * u.react + 0.6 * ring);

    // The whole figure glows from its middle.
    colour *= 1.15 - 0.55 * smoothstep(0.0, 0.9, r);
    colour += u.palette[4].rgb * exp(-r * 7.0) * (0.10 + 0.5 * u.bass * u.react);
    return float4(colour, 1.0);
}

// ---- Scene: Radiance. A slow approach toward a source of light. -----------

static float4 sceneRadiance(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0);
    p += 0.03 * float2(sin(u.flow * 0.11), cos(u.flow * 0.09));
    float r = length(p) + 0.0001;
    float angle = atan2(p.y, p.x);

    // Shafts: bands of brightness by angle, wide ones and fine ones, turning slowly opposite ways.
    float count = floor(5.0 + 10.0 * u.chaos + 0.5);
    float wide = 0.5 + 0.5 * sin(angle * count + u.flow * 0.10 + 2.0 * sin(angle * 2.0 - u.flow * 0.05));
    float narrow = 0.5 + 0.5 * sin(angle * count * 3.0 - u.flow * 0.17 + 3.0 * sin(angle * 3.0 + u.flow * 0.04));
    float shafts = pow(wide, 3.0) * 0.7 + pow(narrow, 6.0) * 0.5;
    shafts *= exp(-r * (1.6 - 0.7 * u.bass * u.react));

    // Halos: rings that drift outward, a new one on each kick.
    float halos = 0.0;
    for (int i = 0; i < 4; ++i)
    {
        float at = fract(u.flow * 0.035 + float(i) * 0.25);
        halos += exp(-abs(r - at * 1.2) * (26.0 - 14.0 * at)) * (1.0 - at) * 0.45;
    }
    halos += exp(-abs(r - (1.0 - u.kick) * 0.9) * 14.0) * u.kick * u.react * 0.9;

    // The source: white at its heart, the palette's glow around it.
    float core = 0.030 / (r * r + 0.012) * (0.8 + 0.5 * u.bass * u.react);
    float3 colour = u.palette[0].rgb + u.palette[1].rgb * 0.35 * exp(-r * 1.3);
    colour += mix(u.palette[2].rgb, u.palette[3].rgb, wide) * shafts * (0.9 + 0.8 * u.mid * u.react);
    colour += u.palette[3].rgb * halos;
    colour += u.palette[4].rgb * core;

    // Motes drifting toward you, caught in the light.
    float2 grid = float2(angle * 7.0, log(r) * 2.2 + u.flow * 0.10);
    float2 mote = fract(grid) - 0.5;
    float seed = hash21(floor(grid));
    colour += u.palette[4].rgb * step(0.80, seed) * exp(-dot(mote, mote) * 220.0) * (0.25 + 0.9 * u.high * u.react) * smoothstep(0.05, 0.3, r);
    return float4(colour, 1.0);
}

// ---- Scene: Nave. An endless hall of pointed arches over a mirror floor. --

// How far `p` lies outside a pointed arch's opening: negative inside it.
static float naveArch(float2 p, float halfWidth, float springing)
{
    if (p.y < springing)
        return abs(p.x) - halfWidth;
    float reach = halfWidth * 2.0;
    return max(length(p - float2(-halfWidth, springing)), length(p - float2(halfWidth, springing))) - reach;
}

static float4 sceneNave(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 screen = float2((uv.x - 0.5) * aspect, 0.5 - uv.y);
    screen.y += 0.06;

    float3 colour = u.palette[0].rgb;
    float spacing = 0.55;
    float travel = u.flow * 0.20;
    float passed = floor(travel / spacing);
    float into = travel - passed * spacing;
    float floorAt = -0.62;

    // The light at the far end of the hall.
    float end = length(screen - float2(0.0, 0.02));
    colour += u.palette[4].rgb * 0.020 / (end * end + 0.010) * (0.6 + 0.6 * u.bass * u.react);
    colour += u.palette[3].rgb * exp(-end * 5.0) * 0.5;

    for (int i = 11; i >= 0; --i)
    {
        float number = passed + float(i) + 1.0;
        float depth = (float(i) + 1.0) * spacing - into;
        if (depth < 0.03)
            continue;
        float2 at = screen * depth * 1.5;

        // Below the floor everything is seen again, upside down and dimmer.
        float mirrored = step(at.y, floorAt);
        if (mirrored > 0.5)
            at.y = 2.0 * floorAt - at.y;

        float outside = naveArch(at, 0.52, 0.10 + 0.25 * u.chaos);
        float rib = smoothstep(0.0, 0.004 * depth, outside) * smoothstep(0.13, 0.11, outside); // the stone of the arch
        float fog = exp(-depth * 0.42);

        // Each arch is lit along its inner edge; light runs down the hall on a kick.
        float pulse = exp(-abs(depth - (1.0 - u.kick) * 5.0) * 1.6) * u.kick * u.react;
        float3 stone = ramp(u, 0.25 + 0.30 * fract(number * 0.17 + u.morph * 0.25)) * 0.55;
        stone += u.palette[3].rgb * exp(-max(outside, 0.0) * 40.0) * (0.55 + 0.6 * u.mid * u.react);
        stone += u.palette[4].rgb * exp(-max(outside, 0.0) * 90.0) * (0.35 + 1.5 * pulse + 0.4 * u.high * u.react);
        // The wall beyond the stone is dark, so each arch stands out against the next.
        float wall = smoothstep(0.11, 0.13, outside);
        float3 layer = mix(stone, u.palette[0].rgb * 0.5 + u.palette[1].rgb * 0.10, wall);
        float cover = smoothstep(0.0, 0.004 * depth, outside) * smoothstep(0.03, 0.2, depth);
        layer = mix(u.palette[0].rgb, layer, fog) * (mirrored > 0.5 ? 0.42 : 1.0);
        colour = mix(colour, layer, cover * (rib + wall > 0.0 ? 1.0 : 0.0));
    }
    return float4(colour, 1.0);
}

// ---- Scene: Moire. Two sets of fine rings sliding across each other. ------

static float4 sceneMoire(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0);

    // Two families of rings, almost the same pitch, their centres wandering.
    float pitch = 34.0 + 50.0 * u.chaos;
    float2 c1 = 0.22 * float2(sin(u.flow * 0.13), cos(u.flow * 0.17 + u.morph));
    float2 c2 = 0.22 * float2(cos(u.flow * 0.11 + 1.0), sin(u.flow * 0.15)) * (1.0 + 0.5 * u.bass * u.react);
    float a = length(p - c1) * pitch * 6.28318530718;
    float b = length(p - c2) * pitch * 1.045 * 6.28318530718 - u.flow * 0.6;

    float soft = pitch * 14.0 / u.resolution.y;
    float fine = smoothstep(-soft, soft, sin(a)) * smoothstep(-soft, soft, sin(b));
    // Where the two fall in step the picture brightens: these broad fringes are the pattern.
    float fringe = 0.5 + 0.5 * cos(a - b);

    float3 ink = mix(u.palette[4].rgb, wheel(u, 0.35 * fringe + u.flow * 0.02 + u.morph * 0.25), 0.7) * 0.75;
    float3 colour = mix(u.palette[0].rgb, ink, fine) * (0.40 + 1.0 * fringe);
    colour += u.palette[3].rgb * pow(fringe, 4.0) * (0.10 + 0.5 * u.kick * u.react + 0.25 * u.high * u.react);
    return float4(colour, 1.0);
}

// ---- Scene: Slitscan. Four walls of streaming colour. --------------------

static float4 sceneSlitscan(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0);
    p = rotate2(p, 0.10 * sin(u.flow * 0.06) + u.morph * 0.7854);

    // A square corridor: which wall this is, how far down it, and where across it.
    float reach = max(abs(p.x), abs(p.y)) + 0.0001;
    float depth = 0.30 / reach;
    float sideways = abs(p.x) > abs(p.y) ? p.y / reach : p.x / reach;
    float wall = abs(p.x) > abs(p.y) ? (p.x > 0.0 ? 0.0 : 2.0) : (p.y > 0.0 ? 1.0 : 3.0);

    // Streaks run the length of each wall: their colour depends on where
    // they are across it, and only slowly on how far down.
    float lanes = 10.0 + 30.0 * u.chaos;
    float lane = floor(sideways * lanes) + wall * 61.0;
    float within = fract(sideways * lanes);
    float seed = hash21(float2(lane, 3.0));
    float stream = log(depth + 0.2) * (2.2 + 2.0 * seed) + u.flow * (0.5 + 1.2 * seed);
    float dash = smoothstep(0.38, 0.62, valueNoise(float2(stream * 2.2, lane)));

    float3 tint = wheel(u, seed + 0.08 * stream + u.flow * 0.01);
    float3 colour = tint * (0.10 + 0.90 * dash) * smoothstep(0.0, 0.12, within) * smoothstep(1.0, 0.88, within);
    colour *= 0.6 + 0.9 * u.bass * u.react * dash;

    // The corners of the corridor are dark seams; the vanishing point glows.
    float corner = abs(abs(p.x) - abs(p.y)) / reach;
    colour *= smoothstep(0.0, 0.05, corner);
    colour *= smoothstep(0.0, 0.10, reach);
    colour += u.palette[4].rgb * exp(-reach * 18.0) * (0.25 + 1.0 * u.kick * u.react);
    colour += u.palette[4].rgb * dash * 0.25 * u.high * u.react;
    return float4(u.palette[0].rgb * 0.5 + colour, 1.0);
}

// ---- Scene: Wormhole. A tube of light that snakes away ahead. -------------

static float4 sceneWormhole(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0);

    // The tube bends: further rings sit further off to one side. Find how
    // deep this point of the wall is by guessing and correcting.
    float bend = 0.16 + 0.22 * u.chaos;
    float depth = 0.32 / (length(p) + 0.02);
    float2 middle = float2(0.0);
    for (int i = 0; i < 4; ++i)
    {
        float far = 1.0 - exp(-depth * 0.22); // 0 near, 1 far
        middle = bend * far * float2(sin(depth * 0.33 + u.flow * 0.23), cos(depth * 0.27 + u.flow * 0.19 + u.morph));
        depth = 0.32 / (length(p - middle) + 0.02);
    }
    float2 q = p - middle;
    float r = length(q);
    float angle = atan2(q.y, q.x);

    // The wall: rings going by, and lines running its length.
    float along = depth + u.flow * 1.1;
    float rings = pow(0.5 + 0.5 * sin(log(depth + 0.3) * 14.0 + u.flow * 2.4), 5.0);
    float lines = pow(0.5 + 0.5 * sin(angle * 12.0 + 0.8 * sin(along * 0.5)), 10.0);
    float glowing = 0.5 + 0.5 * sin(along * 0.45 - u.flow * 0.3 + angle);

    float3 colour = u.palette[0].rgb;
    float3 tint = wheel(u, along * 0.035 + 0.15 * glowing);
    colour += tint * (0.03 + 0.60 * rings + 0.22 * lines) * (0.6 + 0.8 * u.bass * u.react);
    colour += u.palette[4].rgb * rings * lines * (0.5 + 0.8 * u.high * u.react);

    // A kick sends a bright ring down the tube.
    colour += u.palette[4].rgb * exp(-abs(depth - (1.0 - u.kick) * 9.0) * 1.2) * u.kick * u.react * 0.9;

    // Far away the tube fades into the light at its end.
    float fade = exp(-depth * 0.10);
    colour = mix(u.palette[0].rgb, colour, smoothstep(0.02, 0.3, fade));
    colour += mix(u.palette[3].rgb, u.palette[4].rgb, 0.5) * exp(-r * 22.0) * (0.3 + 0.8 * u.bass * u.react);
    return float4(colour, 1.0);
}

// ---- Scene: Prism. Nested rings of glowing polygons, twisting. ------------

static float4 scenePrism(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0);

    float sides = floor(3.0 + 5.0 * u.chaos + 0.5);
    float wedge = 6.28318530718 / sides;
    float spacing = 0.5;
    float travel = u.flow * 0.30;
    float passed = floor(travel / spacing);
    float into = travel - passed * spacing;

    float3 colour = u.palette[0].rgb + u.palette[1].rgb * 0.15 * exp(-length(p) * 3.0);
    for (int i = 0; i < 14; ++i)
    {
        float number = passed + float(i) + 1.0;
        float depth = (float(i) + 1.0) * spacing - into;
        // Each gate is turned a little from the one before; the twist breathes.
        float turn = number * (0.20 + 0.14 * sin(u.flow * 0.07 + u.morph)) + u.flow * 0.05;
        float2 at = rotate2(p, turn) * depth;
        float angle = atan2(at.y, at.x);
        float folded = angle - wedge * floor(angle / wedge + 0.5);
        float edge = length(at) * cos(folded) - 0.62; // distance from the polygon's outline

        float fine = 0.006 * depth;
        float line = exp(-abs(edge) / (fine * 1.6));
        float halo = exp(-abs(edge) * 9.0 / depth) * 0.20;
        float fog = exp(-depth * 0.36) * smoothstep(0.02, 0.25, depth);
        float pulse = exp(-abs(depth - (1.0 - u.kick) * 6.0) * 1.4) * u.kick * u.react;

        float3 tint = wheel(u, number * 0.09 + u.flow * 0.01);
        colour += tint * (line * (0.9 + 0.6 * u.mid * u.react) + halo * (0.6 + 1.2 * u.bass * u.react)) * fog;
        colour += u.palette[4].rgb * line * fog * (0.25 * u.high * u.react + 1.6 * pulse);
    }
    return float4(colour, 1.0);
}

// ---- Scene: Glyphs. Falling code: columns of flickering characters. --------

static float glyphsLayer(float2 p, Uniforms u, float columns, float seed, float speed)
{
    float2 grid = p * float2(columns, columns * 0.62);
    float2 cell = floor(grid);
    float2 f = fract(grid);
    float h = hash21(float2(cell.x, seed));

    // Each column has a head that falls, and a tail fading behind it.
    float tail = 9.0 + 16.0 * h;
    // The rain keeps a steady pace by the clock; the music's own clock adds a little to it.
    float fall = (u.time * 0.80 + u.flow * 0.22) * speed * (0.5 + 1.0 * h) + h * 60.0;
    float behind = wrap(fall - cell.y, tail + 14.0); // rows behind the head; y grows downward
    float lit = behind < tail ? (1.0 - behind / tail) : 0.0;
    lit = lit * lit;
    float head = behind < 1.0 ? 1.0 : 0.0;

    // A made-up character: a 4 by 6 pattern of dots that changes now and then.
    float change = floor(u.time * (1.5 + 6.0 * hash21(cell + seed)) + h * 10.0);
    float2 dot_ = floor(f * float2(5.0, 7.0));
    float2 inDot = fract(f * float2(5.0, 7.0)) - 0.5;
    float on = step(0.52, hash21(cell * 7.0 + dot_ * 13.0 + change * 3.7 + seed));
    on *= step(0.5, dot_.x) * step(0.5, dot_.y); // a gap between characters
    float mark = on * (1.0 - smoothstep(0.30, 0.45, length(inDot)));
    return mark * (lit + head * 1.5);
}

static float4 sceneGlyphs(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = float2((uv.x - 0.5) * aspect, uv.y);
    float density = 0.6 + 1.0 * u.chaos;

    // The pump: each kick pushes the rain out from the middle of the picture
    // and lets it settle back, the nearest sheet furthest; the bass swells its light.
    float2 middle = float2(0.0, 0.5);
    float pump = u.kick * u.react;
    float2 pNear = middle + (p - middle) * (1.0 - 0.10 * pump);
    float2 pMiddle = middle + (p - middle) * (1.0 - 0.05 * pump);
    float2 pFar = middle + (p - middle) * (1.0 - 0.02 * pump);
    float swell = 0.70 + 0.75 * u.bass * u.react + 0.55 * pump;

    // Three sheets of rain, the further ones finer and dimmer.
    float far = glyphsLayer(pFar + float2(0.37, 0.0), u, 70.0 * density, 3.0, 9.0);
    float between = glyphsLayer(pMiddle + float2(0.11, 0.0), u, 42.0 * density, 2.0, 12.0);
    float near = glyphsLayer(pNear, u, 24.0 * density, 1.0, 16.0);

    float3 body = mix(u.palette[2].rgb, u.palette[3].rgb, 0.6);
    float3 colour = u.palette[0].rgb;
    colour += body * far * 0.22 * swell;
    colour += body * between * 0.50 * swell;
    colour += mix(body, u.palette[4].rgb, clamp(near - 0.9, 0.0, 1.0)) * near * (0.85 + 0.5 * u.mid * u.react) * swell;
    // On the kick itself, a glow rises behind the rain and fades.
    colour += body * 0.16 * pump * (1.0 - 1.2 * length(p - middle));
    // A kick sweeps a brighter band down the rain.
    colour *= 1.0 + 1.3 * u.kick * u.react * exp(-abs(uv.y - (1.0 - u.kick)) * 6.0);
    colour += u.palette[4].rgb * near * 0.3 * u.high * u.react;
    return float4(colour, 1.0);
}

// ---- Scene: Mystify. Gliding polygons whose corners bounce off the walls. --

// A corner's place at time `t`: it travels in straight lines and bounces.
static float2 mystifyCorner(float t, float seed, float aspect)
{
    float2 speed = float2(0.11 + 0.10 * hash11(seed * 1.7), 0.09 + 0.11 * hash11(seed * 2.9 + 1.0));
    float2 phase = float2(hash11(seed * 4.3 + 2.0), hash11(seed * 5.1 + 3.0)) * 2.0;
    float2 q = abs(fract((t * speed + phase) * 0.5) * 2.0 - 1.0); // 0 to 1 and back
    return (q - 0.5) * float2(aspect, 1.0) * 0.94;
}

static float4 sceneMystify(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0);
    float t = u.flow * 1.6;
    float corners = 4.0;
    float spacing = 0.10 + 0.25 * u.chaos;

    float3 colour = u.palette[0].rgb;
    for (int shape = 0; shape < 2; ++shape)
    {
        float3 tint = wheel(u, float(shape) * 0.5 + u.flow * 0.02 + u.morph * 0.25);
        for (int echo = 0; echo < 8; ++echo)
        {
            float when = t - float(echo) * spacing;
            float nearest = 10.0;
            for (int i = 0; i < 4; ++i)
            {
                float2 a = mystifyCorner(when, float(shape) * 10.0 + float(i), aspect);
                float2 b = mystifyCorner(when, float(shape) * 10.0 + wrap(float(i) + 1.0, corners), aspect);
                float2 ab = b - a;
                float along = clamp(dot(p - a, ab) / max(dot(ab, ab), 0.000001), 0.0, 1.0);
                nearest = min(nearest, length(p - a - ab * along));
            }
            float fade = 1.0 - float(echo) / 8.0;
            float line = exp(-nearest * u.resolution.y * 0.35);
            float halo = exp(-nearest * 40.0) * 0.12;
            colour += tint * (line + halo * (0.5 + 1.5 * u.bass * u.react)) * fade * fade * (echo == 0 ? 1.0 + 1.2 * u.kick * u.react : 0.75);
        }
    }
    return float4(colour, 1.0);
}

// ---- Scene: Bubbles. Iridescent soap bubbles wobbling upward. -------------

static float3 bubblesLayer(float2 p, Uniforms u, float scale, float seed, float rise)
{
    float2 grid = p * scale + float2(seed * 3.7, u.flow * rise + seed);
    float2 cell = floor(grid);
    float2 f = fract(grid) - 0.5;
    float h = hash21(cell + seed * 17.0);
    if (h < 0.35)
        return float3(0.0);

    float radius = 0.16 + 0.24 * hash21(cell + 5.0 + seed);
    float2 centre = 0.20 * float2(sin(u.flow * (0.3 + 0.4 * h) + h * 30.0), cos(u.flow * 0.25 + h * 17.0));
    float2 d = f - centre;
    // A bubble is not quite round: it wobbles, more on the bass.
    float wobble = 1.0 + (0.04 + 0.07 * u.bass * u.react) * sin(atan2(d.y, d.x) * 3.0 + u.flow * 2.0 + h * 20.0);
    float away = length(d) / (radius * wobble);
    if (away > 1.06)
        return float3(0.0);

    // The film: colours that depend on its thickness, which varies over the bubble and with time.
    float film = away * away * 1.4 + 0.25 * sin(d.x * 9.0 + u.flow * 0.7 + h * 9.0) + 0.2 * d.y * 4.0;
    float3 sheen = wheel(u, film + h + u.morph * 0.25);
    float rim = smoothstep(0.55, 1.0, away) * (1.0 - smoothstep(1.0, 1.05, away));
    float glint = exp(-dot(d - float2(-0.35, -0.35) * radius, d - float2(-0.35, -0.35) * radius) / (radius * radius * 0.02));
    float3 colour = sheen * (0.10 + 0.95 * rim) * (0.8 + 0.7 * u.kick * u.react);
    colour += u.palette[4].rgb * (glint * 0.9 + rim * 0.25 * u.high * u.react);
    return colour * (1.0 - smoothstep(1.0, 1.05, away));
}

static float4 sceneBubbles(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0);
    float crowd = 0.7 + 1.0 * u.chaos;
    float3 colour = mix(u.palette[0].rgb, u.palette[1].rgb * 0.5, uv.y);
    colour += bubblesLayer(p, u, 7.0 * crowd, 3.0, 0.10) * 0.35;
    colour += bubblesLayer(p, u, 4.2 * crowd, 2.0, 0.16) * 0.65;
    colour += bubblesLayer(p, u, 2.4 * crowd, 1.0, 0.24);
    return float4(colour, 1.0);
}

// ---- Scene: Aquarium. Schools of bright fish in blue water. ---------------

static float3 aquariumLayer(float2 p, Uniforms u, float scale, float seed, float way, float dim)
{
    float2 grid = p * scale * float2(1.0, 2.2);
    grid.x += -way * (u.flow * 0.45 + seed * 5.0) + 0.5 * floor(grid.y) * 0.37; // each fish swims the way it faces
    float2 cell = floor(grid);
    float2 f = fract(grid) - 0.5;
    float h = hash21(cell + seed * 23.0);

    // Fish swim in schools: whole patches of the water are full or empty.
    float school = valueNoise(cell * float2(0.22, 0.35) + seed * 9.0);
    if (school < 0.50 || h < 0.25)
        return float3(0.0);

    float2 q = float2(f.x * way, f.y / 2.2 * 2.2) + float2(0.0, 0.10 * sin(u.flow * 1.3 + h * 30.0));
    q.y += 0.05 * sin(q.x * 9.0 - u.flow * 5.0 - h * 20.0) * (0.5 - q.x); // the tail end swishes
    float body = length(q * float2(1.0, 2.6) - float2(0.05, 0.0)) / 0.26;
    float tail = max(abs(q.y) * 2.2 - (-q.x - 0.18) * 1.3, max(-q.x - 0.40, q.x + 0.18));
    float fish = min(body - 1.0, tail * 3.0);
    float shape = 1.0 - smoothstep(-0.05, 0.04, fish);

    float3 tint = ramp(u, 0.45 + 0.5 * hash21(float2(floor(cell.y * 0.5), seed)));
    float stripes = 0.75 + 0.25 * sin(q.x * 40.0);
    float3 colour = tint * stripes * (0.55 + 0.6 * (0.5 - q.y * 3.0)) * (0.8 + 0.6 * u.mid * u.react + 0.6 * u.kick * u.react);
    float2 eyeAt = q - float2(0.20, 0.02);
    colour = mix(colour, u.palette[0].rgb, 1.0 - smoothstep(0.012, 0.022, length(eyeAt)));
    return colour * shape * dim;
}

static float4 sceneAquarium(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0);

    // The water: lighter above, with shafts of light slanting down through it.
    float3 colour = mix(u.palette[1].rgb * 0.85 + u.palette[2].rgb * 0.15, u.palette[0].rgb, smoothstep(0.0, 1.0, uv.y));
    float shafts = fbm(float2(p.x * 3.0 + uv.y * 1.2 + u.flow * 0.04, u.flow * 0.05));
    colour += u.palette[2].rgb * pow(shafts, 3.0) * (1.0 - uv.y) * (0.9 + 1.0 * u.bass * u.react);

    float crowd = 0.8 + 0.9 * u.chaos;
    float3 far = aquariumLayer(p, u, 9.0 * crowd, 3.0, -1.0, 0.35);
    float3 middle = aquariumLayer(p + float2(0.0, 0.07), u, 6.0 * crowd, 2.0, 1.0, 0.65);
    float3 near = aquariumLayer(p + float2(0.0, 0.13), u, 3.6 * crowd, 1.0, -1.0, 1.0);
    colour = mix(colour, far, step(0.001, dot(far, float3(1.0))) * 0.8);
    colour = mix(colour, middle, step(0.001, dot(middle, float3(1.0))));
    colour = mix(colour, near, step(0.001, dot(near, float3(1.0))));

    // Motes in the water, glinting on the highs.
    float2 mote = fract(p * 9.0 + float2(u.flow * 0.03, -u.flow * 0.05)) - 0.5;
    colour += u.palette[4].rgb * step(0.93, hash21(floor(p * 9.0 + float2(u.flow * 0.03, -u.flow * 0.05)))) * exp(-dot(mote, mote) * 300.0) * (0.25 + 0.8 * u.high * u.react);
    return float4(colour, 1.0);
}

// ---- Scene: Lotus. Great flowers of light that open, ring by ring. --------

static float4 sceneLotus(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 p = (uv - 0.5) * float2(aspect, 1.0);
    float petals = floor(6.0 + 10.0 * u.chaos + 0.5);

    float spacing = 0.45;
    float travel = u.flow * 0.22;
    float passed = floor(travel / spacing);
    float into = travel - passed * spacing;

    float3 colour = u.palette[0].rgb + u.palette[3].rgb * 0.25 * exp(-length(p) * 5.0) * (0.6 + u.bass * u.react);
    for (int i = 0; i < 12; ++i)
    {
        float number = passed + float(i) + 1.0;
        float depth = (float(i) + 1.0) * spacing - into;
        // Each ring of petals is turned half a petal from the one before, and opens as it nears.
        float2 at = rotate2(p, number * 3.14159265 / petals + u.flow * 0.02 * (wrap(number, 2.0) < 0.5 ? 1.0 : -1.0)) * depth;
        float r = length(at);
        float angle = atan2(at.y, at.x);
        float open = smoothstep(5.5, 1.0, depth) * (0.85 + 0.25 * u.bass * u.react);
        float petal = pow(abs(cos(angle * petals * 0.5)), 0.7 + 1.6 * (1.0 - open));
        float outline = 0.30 + 0.34 * open * petal;
        float edge = abs(r - outline);

        float fine = 0.005 * depth;
        float line = exp(-edge / (fine * 1.5));
        float inside = smoothstep(outline, outline - 0.10, r) * smoothstep(0.24, 0.30, r);
        float fog = exp(-depth * 0.38) * smoothstep(0.03, 0.3, depth);
        float pulse = exp(-abs(depth - (1.0 - u.kick) * 5.0) * 1.5) * u.kick * u.react;
        float3 tint = ramp(u, 0.42 + 0.50 * fract(number * 0.15 + u.morph * 0.25));
        colour += tint * inside * petal * 0.16 * fog * (0.7 + 0.8 * u.mid * u.react);
        colour += mix(tint, u.palette[4].rgb, 0.4) * line * fog * (0.9 + 1.5 * pulse + 0.3 * u.high * u.react);
    }
    return float4(colour, 1.0);
}

// ---- Scene: Kaleido. A tunnel whose walls are a slowly morphing fractal. --

static float4 sceneKaleido(float2 uv, Uniforms u)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 screen = (uv - 0.5) * float2(aspect, 1.0);
    float r = length(screen) + 0.00001;
    float angle = atan2(screen.y, screen.x);

    float around = floor(3.0 + 5.0 * u.chaos + 0.5);
    float unit = around / 6.28318530718;
    float2 p = float2(angle * unit, -log(r) * unit + u.flow * 0.15);

    // Mirror the wall into tiles, then fold each tile into itself over and
    // over. The fold's constant drifts, so the pattern never stops changing.
    float2 q = abs(fract(p * 0.5) * 2.0 - 1.0);
    float2 c = float2(0.62 + 0.14 * sin(u.flow * 0.07 + u.morph * 0.8), 0.52 + 0.14 * cos(u.flow * 0.09)) + 0.03 * u.bass * u.react;
    float glow = 0.0;
    float trap = 10.0;
    for (int i = 0; i < 8; ++i)
    {
        q = abs(q) / max(dot(q, q), 0.02) - c;
        glow += exp(-abs(q.x) * 6.0) + exp(-abs(q.y) * 6.0);
        trap = min(trap, length(q));
    }

    float3 colour = wheel(u, trap * 0.9 + u.flow * 0.02 + u.morph * 0.25) * (0.20 + 0.80 * smoothstep(0.0, 1.2, trap));
    colour *= 0.55 + 0.25 * glow * (0.5 + 0.6 * u.mid * u.react);
    colour += u.palette[4].rgb * pow(glow * 0.12, 3.0) * (0.4 + 0.6 * u.high * u.react + 0.9 * u.kick * u.react);

    colour *= smoothstep(0.01, 0.16, r);
    colour += mix(u.palette[3].rgb, u.palette[4].rgb, 0.5) * exp(-r * 16.0) * (0.15 + 0.8 * u.bass * u.react);
    return float4(mix(u.palette[0].rgb, colour, 0.94), 1.0);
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

// A scene can, at some pixel, divide by zero or take the root of a negative
// number. Such a value must not get into the kept picture: nothing fades
// it, and it spreads to its neighbours every frame.
static float usable(float v)
{
    return (v >= 0.0 && v < 256.0) ? v : 0.0;
}

static float3 usable3(float3 c)
{
    return float3(usable(c.x), usable(c.y), usable(c.z));
}

static float4 framePass(float2 uv, Uniforms u, texture2d<float> scene, sampler s, texture2d<float> previous, sampler s2)
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float3 current = usable3(scene.sample(s, foldSymmetry(uv, u.symmetry, aspect)).rgb);

    // The previous picture, drawn back very slightly larger so trails
    // drift outwards instead of sitting still, then faded.
    float2 from = (uv - 0.5) * (1.0 - 0.006 * u.chaos) + 0.5;
    float3 held = usable3(previous.sample(s2, from).rgb);
    float3 picture = max(current, held * u.trails);

    // When the scene or its symmetry changes, the picture that was on
    // screen is kept, drifting, and the new one comes up through it.
    float arrived = smoothstep(0.0, 1.0, u.transition);
    return float4(mix(held, picture, 0.04 + 0.96 * arrived * arrived), 1.0);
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

fragment float4 fs_scene_drift(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneDrift(in.uv, u);
}

fragment float4 fs_scene_monolith(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneMonolith(in.uv, u);
}

fragment float4 fs_scene_conduit(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneConduit(in.uv, u);
}

fragment float4 fs_scene_resonance(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneResonance(in.uv, u);
}

fragment float4 fs_scene_curtain(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneCurtain(in.uv, u);
}

fragment float4 fs_scene_facet(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneFacet(in.uv, u);
}

fragment float4 fs_scene_dunes(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneDunes(in.uv, u);
}

fragment float4 fs_scene_corolla(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneCorolla(in.uv, u);
}

fragment float4 fs_scene_molten(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneMolten(in.uv, u);
}

fragment float4 fs_scene_slick(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneSlick(in.uv, u);
}

fragment float4 fs_scene_vortex(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneVortex(in.uv, u);
}

fragment float4 fs_scene_warp(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneWarp(in.uv, u);
}

fragment float4 fs_scene_hive(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneHive(in.uv, u);
}

fragment float4 fs_scene_labyrinth(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneLabyrinth(in.uv, u);
}

fragment float4 fs_scene_horizon(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneHorizon(in.uv, u);
}

fragment float4 fs_scene_mandelbrot(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneMandelbrot(in.uv, u);
}

fragment float4 fs_scene_julia(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneJulia(in.uv, u);
}

fragment float4 fs_scene_burningship(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneBurningship(in.uv, u);
}

fragment float4 fs_scene_newton(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneNewton(in.uv, u);
}

fragment float4 fs_scene_magnet(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneMagnet(in.uv, u);
}

fragment float4 fs_scene_multibrot(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneMultibrot(in.uv, u);
}

fragment float4 fs_scene_mandelbulb(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneMandelbulb(in.uv, u);
}

fragment float4 fs_scene_mandelbox(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneMandelbox(in.uv, u);
}

fragment float4 fs_scene_sponge(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneSponge(in.uv, u);
}

fragment float4 fs_scene_pyramid(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return scenePyramid(in.uv, u);
}

fragment float4 fs_scene_gates(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneGates(in.uv, u);
}

fragment float4 fs_scene_gallery(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneGallery(in.uv, u);
}

fragment float4 fs_scene_limit(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneLimit(in.uv, u);
}

fragment float4 fs_scene_tessellate(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneTessellate(in.uv, u);
}

fragment float4 fs_scene_bullseye(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneBullseye(in.uv, u);
}

fragment float4 fs_scene_whirlpool(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneWhirlpool(in.uv, u);
}

fragment float4 fs_scene_scales(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneScales(in.uv, u);
}

fragment float4 fs_scene_serpent(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneSerpent(in.uv, u);
}

fragment float4 fs_scene_romanesco(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneRomanesco(in.uv, u);
}

fragment float4 fs_scene_seal(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneSeal(in.uv, u);
}

fragment float4 fs_scene_radiance(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneRadiance(in.uv, u);
}

fragment float4 fs_scene_nave(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneNave(in.uv, u);
}

fragment float4 fs_scene_moire(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneMoire(in.uv, u);
}

fragment float4 fs_scene_slitscan(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneSlitscan(in.uv, u);
}

fragment float4 fs_scene_wormhole(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneWormhole(in.uv, u);
}

fragment float4 fs_scene_prism(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return scenePrism(in.uv, u);
}

fragment float4 fs_scene_lattice(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneLattice(in.uv, u);
}

fragment float4 fs_scene_dust(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneDust(in.uv, u);
}

fragment float4 fs_scene_horns(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneHorns(in.uv, u);
}

fragment float4 fs_scene_tidal(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneTidal(in.uv, u);
}

fragment float4 fs_scene_shapeshifter(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneShapeshifter(in.uv, u);
}

fragment float4 fs_scene_budding(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneBudding(in.uv, u);
}

fragment float4 fs_scene_living(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneLiving(in.uv, u);
}

fragment float4 fs_scene_toadstool(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneToadstool(in.uv, u);
}

fragment float4 fs_scene_anemone(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneAnemone(in.uv, u);
}

fragment float4 fs_scene_hall(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneHall(in.uv, u);
}

fragment float4 fs_scene_reef(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneReef(in.uv, u);
}

fragment float4 fs_scene_cubes(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneCubes(in.uv, u);
}

fragment float4 fs_scene_crystal(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneCrystal(in.uv, u);
}

fragment float4 fs_scene_grove(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneGrove(in.uv, u);
}

fragment float4 fs_scene_polymorph(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return scenePolymorph(in.uv, u);
}

fragment float4 fs_scene_snowflake(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneSnowflake(in.uv, u);
}

fragment float4 fs_scene_pipeworks(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return scenePipeworks(in.uv, u);
}

fragment float4 fs_scene_pipedream(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return scenePipedream(in.uv, u);
}

fragment float4 fs_scene_arcade(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneArcade(in.uv, u);
}

fragment float4 fs_scene_glyphs(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneGlyphs(in.uv, u);
}

fragment float4 fs_scene_mystify(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneMystify(in.uv, u);
}

fragment float4 fs_scene_bubbles(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneBubbles(in.uv, u);
}

fragment float4 fs_scene_aquarium(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneAquarium(in.uv, u);
}

fragment float4 fs_scene_lotus(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneLotus(in.uv, u);
}

fragment float4 fs_scene_kaleido(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    return sceneKaleido(in.uv, u);
}

fragment float4 fs_scene_spectra(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]],
                                 texture2d<float> data [[texture(0)]], sampler s [[sampler(0)]])
{
    return sceneSpectra(in.uv, u, data, s);
}

struct PointOut
{
    float4 position [[position]];
    float size [[point_size]];
    float3 colour;
};

vertex PointOut vs_scene_murmuration(uint vid [[vertex_id]], constant Uniforms& u [[buffer(0)]])
{
    float4 p = murmurationPosition(float(vid), u);
    PointOut out;
    out.position = float4(p.x, p.y, 0.0, 1.0);
    out.size = p.w;
    out.colour = murmurationColour(float(vid), u) * p.z;
    return out;
}

fragment float4 fs_scene_murmuration(PointOut in [[stage_in]], float2 coord [[point_coord]])
{
    return murmurationSprite(coord, in.colour);
}

vertex PointOut vs_scene_cosmos(uint vid [[vertex_id]], constant Uniforms& u [[buffer(0)]])
{
    float4 p = cosmosPosition(float(vid), u);
    PointOut out;
    out.position = float4(p.x, p.y, 0.0, 1.0);
    out.size = p.w;
    out.colour = cosmosColour(float(vid), u) * p.z;
    return out;
}

fragment float4 fs_scene_cosmos(PointOut in [[stage_in]], float2 coord [[point_coord]])
{
    return cosmosSprite(coord, in.colour);
}

vertex PointOut vs_scene_galaxy(uint vid [[vertex_id]], constant Uniforms& u [[buffer(0)]])
{
    float4 p = galaxyPosition(float(vid), u);
    PointOut out;
    out.position = float4(p.x, p.y, 0.0, 1.0);
    out.size = p.w;
    out.colour = galaxyColour(float(vid), u) * p.z;
    return out;
}

fragment float4 fs_scene_galaxy(PointOut in [[stage_in]], float2 coord [[point_coord]])
{
    return galaxySprite(coord, in.colour);
}

vertex PointOut vs_scene_rings(uint vid [[vertex_id]], constant Uniforms& u [[buffer(0)]])
{
    float4 p = ringsPosition(float(vid), u);
    PointOut out;
    out.position = float4(p.x, p.y, 0.0, 1.0);
    out.size = p.w;
    out.colour = ringsColour(float(vid), u) * p.z;
    return out;
}

fragment float4 fs_scene_rings(PointOut in [[stage_in]], float2 coord [[point_coord]])
{
    return ringsSprite(coord, in.colour);
}

vertex PointOut vs_scene_ribbons(uint vid [[vertex_id]], constant Uniforms& u [[buffer(0)]])
{
    float4 p = ribbonsPosition(float(vid), u);
    PointOut out;
    out.position = float4(p.x, p.y, 0.0, 1.0);
    out.size = p.w;
    out.colour = ribbonsColour(float(vid), u) * p.z;
    return out;
}

fragment float4 fs_scene_ribbons(PointOut in [[stage_in]], float2 coord [[point_coord]])
{
    return ribbonsSprite(coord, in.colour);
}

vertex PointOut vs_scene_helix(uint vid [[vertex_id]], constant Uniforms& u [[buffer(0)]])
{
    float4 p = helixPosition(float(vid), u);
    PointOut out;
    out.position = float4(p.x, p.y, 0.0, 1.0);
    out.size = p.w;
    out.colour = helixColour(float(vid), u) * p.z;
    return out;
}

fragment float4 fs_scene_helix(PointOut in [[stage_in]], float2 coord [[point_coord]])
{
    return helixSprite(coord, in.colour);
}

vertex PointOut vs_scene_blooms(uint vid [[vertex_id]], constant Uniforms& u [[buffer(0)]])
{
    float4 p = bloomsPosition(float(vid), u);
    PointOut out;
    out.position = float4(p.x, p.y, 0.0, 1.0);
    out.size = p.w;
    out.colour = bloomsColour(float(vid), u) * p.z;
    return out;
}

fragment float4 fs_scene_blooms(PointOut in [[stage_in]], float2 coord [[point_coord]])
{
    return bloomsSprite(coord, in.colour);
}

vertex PointOut vs_scene_jellyfish(uint vid [[vertex_id]], constant Uniforms& u [[buffer(0)]])
{
    float4 p = jellyfishPosition(float(vid), u);
    PointOut out;
    out.position = float4(p.x, p.y, 0.0, 1.0);
    out.size = p.w;
    out.colour = jellyfishColour(float(vid), u) * p.z;
    return out;
}

fragment float4 fs_scene_jellyfish(PointOut in [[stage_in]], float2 coord [[point_coord]])
{
    return jellyfishSprite(coord, in.colour);
}

vertex PointOut vs_scene_fireworks(uint vid [[vertex_id]], constant Uniforms& u [[buffer(0)]])
{
    float4 p = fireworksPosition(float(vid), u);
    PointOut out;
    out.position = float4(p.x, p.y, 0.0, 1.0);
    out.size = p.w;
    out.colour = fireworksColour(float(vid), u) * p.z;
    return out;
}

fragment float4 fs_scene_fireworks(PointOut in [[stage_in]], float2 coord [[point_coord]])
{
    return fireworksSprite(coord, in.colour);
}

vertex PointOut vs_scene_embers(uint vid [[vertex_id]], constant Uniforms& u [[buffer(0)]])
{
    float4 p = embersPosition(float(vid), u);
    PointOut out;
    out.position = float4(p.x, p.y, 0.0, 1.0);
    out.size = p.w;
    out.colour = embersColour(float(vid), u) * p.z;
    return out;
}

fragment float4 fs_scene_embers(PointOut in [[stage_in]], float2 coord [[point_coord]])
{
    return embersSprite(coord, in.colour);
}

vertex PointOut vs_scene_spirograph(uint vid [[vertex_id]], constant Uniforms& u [[buffer(0)]])
{
    float4 p = spirographPosition(float(vid), u);
    PointOut out;
    out.position = float4(p.x, p.y, 0.0, 1.0);
    out.size = p.w;
    out.colour = spirographColour(float(vid), u) * p.z;
    return out;
}

fragment float4 fs_scene_spirograph(PointOut in [[stage_in]], float2 coord [[point_coord]])
{
    return spirographSprite(coord, in.colour);
}

vertex PointOut vs_scene_starfield(uint vid [[vertex_id]], constant Uniforms& u [[buffer(0)]])
{
    float4 p = starfieldPosition(float(vid), u);
    PointOut out;
    out.position = float4(p.x, p.y, 0.0, 1.0);
    out.size = p.w;
    out.colour = starfieldColour(float(vid), u) * p.z;
    return out;
}

fragment float4 fs_scene_starfield(PointOut in [[stage_in]], float2 coord [[point_coord]])
{
    return starfieldSprite(coord, in.colour);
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
