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
        const char* name;      ///< shown to the user and to the host
        const char* fragment;  ///< the scene's fragment function in Shaders.h
    };

    // The order is saved in sessions as the Scene parameter's value:
    // add new scenes at the end, never reorder or remove.
    inline constexpr SceneInfo scenes[] = {
        { "Drift",     "fs_scene_drift" },
        { "Monolith",  "fs_scene_monolith" },
        { "Conduit",   "fs_scene_conduit" },
        { "Resonance", "fs_scene_resonance" },
    };

    inline constexpr int numScenes = (int) (sizeof(scenes) / sizeof(scenes[0]));
}
