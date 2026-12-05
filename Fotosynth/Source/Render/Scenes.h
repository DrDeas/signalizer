/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    The list of scenes. Plain C++: used by the renderer, the host parameter
    list, the shader check and the browser preview.
*/

#pragma once

namespace fotosynth
{
    struct SceneInfo
    {
        const char* name;       ///< shown to the user and to the host
        const char* fragment;   ///< the scene's fragment function in Shaders.h
        const char* vertex;     ///< for a scene drawn as points: its vertex function; otherwise null
        int pointCount;         ///< for a scene drawn as points: how many
        bool usesAudioData;     ///< the scene reads the spectrum and waveform
    };

    // The order is saved in sessions as the Scene parameter's value:
    // add new scenes at the end, never reorder or remove.
    inline constexpr SceneInfo scenes[] = {
        { "Drift",       "fs_scene_drift",       nullptr,                0,      false },
        { "Monolith",    "fs_scene_monolith",    nullptr,                0,      false },
        { "Conduit",     "fs_scene_conduit",     nullptr,                0,      false },
        { "Resonance",   "fs_scene_resonance",   nullptr,                0,      false },
        { "Spectra",     "fs_scene_spectra",     nullptr,                0,      true  },
        { "Murmuration", "fs_scene_murmuration", "vs_scene_murmuration", 200000, false },
        { "Curtain",     "fs_scene_curtain",     nullptr,                0,      false },
        { "Facet",       "fs_scene_facet",       nullptr,                0,      false },
        { "Dunes",       "fs_scene_dunes",       nullptr,                0,      false },
        { "Corolla",     "fs_scene_corolla",     nullptr,                0,      false },
        { "Molten",      "fs_scene_molten",      nullptr,                0,      false },
    };

    inline constexpr int numScenes = (int) (sizeof(scenes) / sizeof(scenes[0]));

    /// The size of the texture that carries the spectrum and waveform to a
    /// scene: row 0 the spectrum, row 1 its peaks, rows 2 and 3 the left
    /// and right waveform.
    inline constexpr int audioDataWidth = 256, audioDataRows = 4;
}
