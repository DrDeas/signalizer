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

    // The waveform, drawn as a line across the upper part. Where it is
    // steep the line is given the thickness it needs to stay unbroken.
    float centre = 0.20;
    float swing = 0.15 * (0.6 + 0.8 * u.react);
    float here = dataRow(data, s, x, 2.0);
    float beside = dataRow(data, s, x + 1.5 / u.resolution.x, 2.0);
    float y = centre - here * swing;
    float steep = abs(beside - here) * swing;
    float off = abs(uv.y - y);
    colour += u.palette[3].rgb * smoothstep(0.0035 + steep, 0.0, off);
    colour += glow * exp(-off * 70.0) * (0.25 + 0.5 * u.high * u.react);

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
