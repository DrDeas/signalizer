/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    The picture's frame: its shape, independent of the window it is shown in.
    Plain C++: used by the host parameter list and the processor.
*/

#pragma once

namespace fotosynth
{
    struct FrameShape
    {
        const char* name;
        float aspect; ///< width divided by height; 0 means "fill the window", -1 means "use the custom ratio"
    };

    // The order is saved in sessions as the Frame parameter's value:
    // add new shapes before Custom only by also migrating old sessions; otherwise add none in the middle.
    inline constexpr FrameShape frameShapes[] = {
        { "Window",  0.0f },
        { "16:9",    16.0f / 9.0f },
        { "9:16",    9.0f / 16.0f },
        { "4:3",     4.0f / 3.0f },
        { "1:1",     1.0f },
        { "4:5",     4.0f / 5.0f },
        { "2.39:1",  2.39f },
        { "Custom",  -1.0f },
    };

    inline constexpr int numFrameShapes = (int) (sizeof(frameShapes) / sizeof(frameShapes[0]));

    /// The custom ratio is kept between a very tall and a very wide strip.
    inline constexpr float minCustomAspect = 0.2f, maxCustomAspect = 5.0f;
}
