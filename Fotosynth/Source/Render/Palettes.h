/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    The colour palettes. Plain C++: used by the renderer and by the host
    parameter list. Every scene draws from five slots.
*/

#pragma once

namespace fotosynth
{
    struct Palette
    {
        const char* name;
        // sRGB hex colours: background, shadow, mid, accent, glow.
        unsigned int colours[5];
    };

    // The order is saved in sessions as the Palette parameter's value:
    // add new palettes at the end, never reorder or remove.
    inline constexpr Palette palettes[] = {
        { "Lagoon",   { 0x05060f, 0x0b2a4a, 0x1c8fa6, 0xf0a04a, 0xffe2b0 } },
        { "Kiln",     { 0x0a0504, 0x4a1208, 0xc23b12, 0xff9a2e, 0xfff0c8 } },
        { "Borealis", { 0x04060e, 0x1a1650, 0x1fa37a, 0x7df2a0, 0xe8ffd8 } },
        { "Dusk",     { 0x08040f, 0x35124f, 0xb02a7c, 0xff7a6b, 0xffd9c2 } },
        { "Frost",    { 0x03070d, 0x0e2c48, 0x4f9fd1, 0xbfe6f5, 0xffffff } },
        { "Lantern",  { 0x070604, 0x3a2a0a, 0xa67a12, 0xffc93c, 0xfff6d6 } },
        { "Graphite", { 0x050505, 0x242528, 0x6c7078, 0xc2c6cc, 0xffffff } },
        { "Voltage",  { 0x05030c, 0x2a0f6b, 0x00c2d1, 0xff3fa4, 0xf6ff8a } },
    };

    inline constexpr int numPalettes = (int) (sizeof(palettes) / sizeof(palettes[0]));
}
