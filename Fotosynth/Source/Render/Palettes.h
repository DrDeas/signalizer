/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    The colour palettes. Plain C++: used by the renderer and by the host
    parameter list. Every scene draws from five slots.
*/

#pragma once

namespace fotosynth
{
    /// The families the palette menu is divided into, in the order they are shown.
    enum class PaletteFamily { cool, warm, neon, earth, soft, mono };

    inline constexpr const char* const paletteFamilyNames[] = { "Cool", "Warm", "Neon", "Earth", "Soft", "Mono" };
    inline constexpr int numPaletteFamilies = (int) (sizeof(paletteFamilyNames) / sizeof(paletteFamilyNames[0]));

    struct Palette
    {
        const char* name;
        // sRGB hex colours: background, shadow, mid, accent, glow.
        unsigned int colours[5];
        PaletteFamily family;
    };

    // Every palette climbs in brightness through its five slots: a
    // background that is nearly black, a deep shadow that already carries
    // the palette's colour, a vivid middle, an accent (often from the other
    // side of the colour wheel, for contrast), and a glow that is almost
    // white but tinted. Scenes lean on that order, so a new palette must keep it.
    //
    // The order is saved in sessions as the Palette parameter's value:
    // add new palettes at the end, never reorder or remove. The menu is
    // arranged by family, so this order is not the order the user sees.
    inline constexpr Palette palettes[] = {
        { "Lagoon",       { 0x05060f, 0x0b2a4a, 0x1c8fa6, 0xf0a04a, 0xffe2b0 }, PaletteFamily::cool },
        { "Kiln",         { 0x0a0504, 0x4a1208, 0xc23b12, 0xff9a2e, 0xfff0c8 }, PaletteFamily::warm },
        { "Borealis",     { 0x04060e, 0x1a1650, 0x1fa37a, 0x7df2a0, 0xe8ffd8 }, PaletteFamily::cool },
        { "Dusk",         { 0x08040f, 0x35124f, 0xb02a7c, 0xff7a6b, 0xffd9c2 }, PaletteFamily::warm },
        { "Frost",        { 0x03070d, 0x0e2c48, 0x4f9fd1, 0xbfe6f5, 0xffffff }, PaletteFamily::cool },
        { "Lantern",      { 0x070604, 0x3a2a0a, 0xa67a12, 0xffc93c, 0xfff6d6 }, PaletteFamily::warm },
        { "Graphite",     { 0x050505, 0x242528, 0x6c7078, 0xc2c6cc, 0xffffff }, PaletteFamily::mono },
        { "Voltage",      { 0x05030c, 0x2a0f6b, 0x00c2d1, 0xff3fa4, 0xf6ff8a }, PaletteFamily::neon },

        // Cool: sea and night.
        { "Abyss",        { 0x02040a, 0x062a3d, 0x0e7c86, 0x4be0c8, 0xe6fff7 }, PaletteFamily::cool },
        { "Tidepool",     { 0x03070a, 0x0b3140, 0x1f8a70, 0xf2c14e, 0xfff3c4 }, PaletteFamily::cool },
        { "Nocturne",     { 0x05040d, 0x1b1a52, 0x4b3fd1, 0x8fb8ff, 0xeef2ff }, PaletteFamily::cool },

        // Warm: fire, sand and sunset.
        { "Supernova",    { 0x0b0306, 0x5a0f1e, 0xe0362c, 0xffb23e, 0xfff4c9 }, PaletteFamily::warm },
        { "Sirocco",      { 0x0a0603, 0x4d220e, 0xc7641f, 0xf2b866, 0xfff1d6 }, PaletteFamily::warm },
        { "Rosewood",     { 0x0a0406, 0x4a1026, 0xb3305a, 0xff8fa3, 0xffe3ea }, PaletteFamily::warm },
        { "Marigold",     { 0x090602, 0x4a3204, 0xd98e04, 0xffd23f, 0xfffbe0 }, PaletteFamily::warm },
        { "Vesper",       { 0x08040c, 0x3a1246, 0x9c2f8f, 0xff9f5a, 0xffe6c7 }, PaletteFamily::warm },

        // Neon: saturated, with accents from across the wheel.
        { "Arcade",       { 0x04020c, 0x1d0b5e, 0xff2bd6, 0x19f5ff, 0xf8ff8f }, PaletteFamily::neon },
        { "Synthwave",    { 0x07021a, 0x3b0a6b, 0xff3d81, 0xffb347, 0xfff2a8 }, PaletteFamily::neon },
        { "Reactor",      { 0x020703, 0x0a3a12, 0x2bff6a, 0xd4ff3d, 0xf5ffe0 }, PaletteFamily::neon },
        { "Ultraviolet",  { 0x05010f, 0x2a0a78, 0x8a2be2, 0xe05cff, 0xf4e3ff }, PaletteFamily::neon },
        { "Plasma",       { 0x050208, 0x3d0a52, 0xff2e63, 0x22d1ee, 0xf9f7ff }, PaletteFamily::neon },
        { "Hologram",     { 0x03060f, 0x142a6b, 0x3ef0d0, 0xff7ad9, 0xf5f0ff }, PaletteFamily::neon },

        // Earth: forest, wood and stone.
        { "Moss",         { 0x040604, 0x1c3320, 0x5f8f3a, 0xd9c46a, 0xfbf6d8 }, PaletteFamily::earth },
        { "Driftwood",    { 0x060606, 0x2e2a26, 0x7d6f5e, 0xc9b79c, 0xf7efe2 }, PaletteFamily::earth },
        { "Juniper",      { 0x030706, 0x14332f, 0x3d7a6a, 0xc8a35a, 0xf6ecd2 }, PaletteFamily::earth },

        // Soft: pastels over a dark ground.
        { "Sorbet",       { 0x07050a, 0x3a2a52, 0xf29bb7, 0xffd3a1, 0xfff7e8 }, PaletteFamily::soft },
        { "Opal",         { 0x05070a, 0x23384a, 0x86c5c9, 0xf1b8d8, 0xfcfbff }, PaletteFamily::soft },
        { "Lilac",        { 0x06050b, 0x2d2752, 0x8f86e8, 0xf0b3e6, 0xfdf5ff }, PaletteFamily::soft },

        // Mono: one colour from dark to light, or nearly.
        { "Phosphor",     { 0x020502, 0x0a2a0e, 0x1f8f2e, 0x6dff7a, 0xe6ffe8 }, PaletteFamily::mono },
        { "Amberglow",    { 0x060401, 0x3a2203, 0xb56a00, 0xffb000, 0xffe9b0 }, PaletteFamily::mono },
        { "Blueprint",    { 0x02050c, 0x0a2247, 0x1c5fb8, 0x6fb1ff, 0xeaf4ff }, PaletteFamily::mono },
        { "Crimson Noir", { 0x050303, 0x2a0c0c, 0x8f1515, 0xe8e8e8, 0xffffff }, PaletteFamily::mono },
    };

    inline constexpr int numPalettes = (int) (sizeof(palettes) / sizeof(palettes[0]));
}
