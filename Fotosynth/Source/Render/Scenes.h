/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    The list of scenes. Plain C++: used by the renderer, the host parameter
    list, the shader check and the browser preview.
*/

#pragma once

namespace fotosynth
{
    /// The groups the scene menu is divided into, in the order they are shown.
    enum class SceneGroup { flow, geometry, tunnels, hypnotic, striped, light, fractals, architecture, escher, forms, landscapes, cosmos, classics, signal };

    inline constexpr const char* const sceneGroupNames[] = {
        "Flow", "Geometry", "Tunnels", "Hypnotic", "Striped worlds", "Light", "Fractals", "Fractal architecture", "After Escher",
        "Forms in motion", "Landscapes", "Cosmos", "Classics", "Signal",
    };
    inline constexpr int numSceneGroups = (int) (sizeof(sceneGroupNames) / sizeof(sceneGroupNames[0]));

    struct SceneInfo
    {
        const char* name;       ///< shown to the user and to the host
        const char* fragment;   ///< the scene's fragment function in Shaders.h
        const char* vertex;     ///< for a scene drawn as points: its vertex function; otherwise null
        int pointCount;         ///< for a scene drawn as points: how many
        bool usesAudioData;     ///< the scene reads the spectrum and waveform
        SceneGroup group;       ///< where the scene sits in the menu
    };

    // The order is saved in sessions as the Scene parameter's value:
    // add new scenes at the end, never reorder or remove. The menu is
    // arranged by group, so this order is not the order the user sees.
    inline constexpr SceneInfo scenes[] = {
        { "Drift",       "fs_scene_drift",       nullptr,                0,      false, SceneGroup::flow },
        { "Monolith",    "fs_scene_monolith",    nullptr,                0,      false, SceneGroup::geometry },
        { "Conduit",     "fs_scene_conduit",     nullptr,                0,      false, SceneGroup::tunnels },
        { "Resonance",   "fs_scene_resonance",   nullptr,                0,      false, SceneGroup::geometry },
        { "Spectra",     "fs_scene_spectra",     nullptr,                0,      true,  SceneGroup::signal },
        { "Murmuration", "fs_scene_murmuration", "vs_scene_murmuration", 200000, false, SceneGroup::cosmos },
        { "Curtain",     "fs_scene_curtain",     nullptr,                0,      false, SceneGroup::flow },
        { "Facet",       "fs_scene_facet",       nullptr,                0,      false, SceneGroup::geometry },
        { "Dunes",       "fs_scene_dunes",       nullptr,                0,      false, SceneGroup::landscapes },
        { "Corolla",     "fs_scene_corolla",     nullptr,                0,      false, SceneGroup::geometry },
        { "Molten",      "fs_scene_molten",      nullptr,                0,      false, SceneGroup::flow },
        { "Slick",       "fs_scene_slick",       nullptr,                0,      false, SceneGroup::flow },
        { "Vortex",      "fs_scene_vortex",      nullptr,                0,      false, SceneGroup::tunnels },
        { "Warp",        "fs_scene_warp",        nullptr,                0,      false, SceneGroup::hypnotic },
        { "Hive",        "fs_scene_hive",        nullptr,                0,      false, SceneGroup::hypnotic },
        { "Labyrinth",   "fs_scene_labyrinth",   nullptr,                0,      false, SceneGroup::hypnotic },
        { "Horizon",     "fs_scene_horizon",     nullptr,                0,      false, SceneGroup::landscapes },
        { "Mandelbrot",  "fs_scene_mandelbrot",  nullptr,                0,      false, SceneGroup::fractals },
        { "Julia",       "fs_scene_julia",       nullptr,                0,      false, SceneGroup::fractals },
        { "Burning Ship", "fs_scene_burningship", nullptr,               0,      false, SceneGroup::fractals },
        { "Newton",      "fs_scene_newton",      nullptr,                0,      false, SceneGroup::fractals },
        { "Magnet",      "fs_scene_magnet",      nullptr,                0,      false, SceneGroup::fractals },
        { "Multibrot",   "fs_scene_multibrot",   nullptr,                0,      false, SceneGroup::fractals },
        { "Mandelbulb",  "fs_scene_mandelbulb",  nullptr,                0,      false, SceneGroup::fractals },
        { "Mandelbox",   "fs_scene_mandelbox",   nullptr,                0,      false, SceneGroup::fractals },
        { "Sponge",      "fs_scene_sponge",      nullptr,                0,      false, SceneGroup::architecture },
        { "Pyramid",     "fs_scene_pyramid",     nullptr,                0,      false, SceneGroup::architecture },
        { "Gates",       "fs_scene_gates",       nullptr,                0,      false, SceneGroup::architecture },
        { "Gallery",     "fs_scene_gallery",     nullptr,                0,      false, SceneGroup::escher },
        { "Limit",       "fs_scene_limit",       nullptr,                0,      false, SceneGroup::escher },
        { "Tessellate",  "fs_scene_tessellate",  nullptr,                0,      false, SceneGroup::escher },
        { "Cosmos",      "fs_scene_cosmos",      "vs_scene_cosmos",      180000, false, SceneGroup::cosmos },
        { "Galaxy",      "fs_scene_galaxy",      "vs_scene_galaxy",      120000, false, SceneGroup::cosmos },
        { "Bullseye",    "fs_scene_bullseye",    nullptr,                0,      false, SceneGroup::striped },
        { "Whirlpool",   "fs_scene_whirlpool",   nullptr,                0,      false, SceneGroup::striped },
        { "Scales",      "fs_scene_scales",      nullptr,                0,      false, SceneGroup::striped },
        { "Serpent",     "fs_scene_serpent",     nullptr,                0,      false, SceneGroup::striped },
        { "Romanesco",   "fs_scene_romanesco",   nullptr,                0,      false, SceneGroup::striped },
        { "Seal",        "fs_scene_seal",        nullptr,                0,      false, SceneGroup::light },
        { "Radiance",    "fs_scene_radiance",    nullptr,                0,      false, SceneGroup::light },
        { "Nave",        "fs_scene_nave",        nullptr,                0,      false, SceneGroup::light },
        { "Moire",       "fs_scene_moire",       nullptr,                0,      false, SceneGroup::hypnotic },
        { "Slitscan",    "fs_scene_slitscan",    nullptr,                0,      false, SceneGroup::hypnotic },
        { "Wormhole",    "fs_scene_wormhole",    nullptr,                0,      false, SceneGroup::tunnels },
        { "Prism",       "fs_scene_prism",       nullptr,                0,      false, SceneGroup::tunnels },
        { "Lattice",     "fs_scene_lattice",     nullptr,                0,      false, SceneGroup::architecture },
        { "Dust",        "fs_scene_dust",        nullptr,                0,      false, SceneGroup::architecture },
        { "Spirograph",  "fs_scene_spirograph",  "vs_scene_spirograph",  150000, false, SceneGroup::geometry },
        { "Starfield",   "fs_scene_starfield",   "vs_scene_starfield",   30000,  false, SceneGroup::classics },
        { "Horns", "fs_scene_horns", nullptr, 0, false, SceneGroup::striped },
        { "Tidal", "fs_scene_tidal", nullptr, 0, false, SceneGroup::striped },
        { "Shapeshifter", "fs_scene_shapeshifter", nullptr, 0, false, SceneGroup::striped },
        { "Budding", "fs_scene_budding", nullptr, 0, false, SceneGroup::striped },
        { "Living", "fs_scene_living", nullptr, 0, false, SceneGroup::striped },
        { "Toadstool", "fs_scene_toadstool", nullptr, 0, false, SceneGroup::striped },
        { "Anemone", "fs_scene_anemone", nullptr, 0, false, SceneGroup::striped },
        { "Hall", "fs_scene_hall", nullptr, 0, false, SceneGroup::architecture },
        { "Reef", "fs_scene_reef", nullptr, 0, false, SceneGroup::architecture },
        { "Cubes", "fs_scene_cubes", nullptr, 0, false, SceneGroup::forms },
        { "Crystal", "fs_scene_crystal", nullptr, 0, false, SceneGroup::forms },
        { "Grove", "fs_scene_grove", nullptr, 0, false, SceneGroup::forms },
        { "Polymorph", "fs_scene_polymorph", nullptr, 0, false, SceneGroup::forms },
        { "Snowflake", "fs_scene_snowflake", nullptr, 0, false, SceneGroup::architecture },
        { "Pipeworks", "fs_scene_pipeworks", nullptr, 0, false, SceneGroup::architecture },
        { "Pipe Dream", "fs_scene_pipedream", nullptr, 0, false, SceneGroup::classics },
        { "Arcade", "fs_scene_arcade", nullptr, 0, false, SceneGroup::architecture },
        { "Rings", "fs_scene_rings", "vs_scene_rings", 110000, false, SceneGroup::forms },
        { "Ribbons", "fs_scene_ribbons", "vs_scene_ribbons", 140000, false, SceneGroup::forms },
        { "Helix", "fs_scene_helix", "vs_scene_helix", 90000, false, SceneGroup::forms },
        { "Blooms", "fs_scene_blooms", "vs_scene_blooms", 150000, false, SceneGroup::forms },
        { "Jellyfish", "fs_scene_jellyfish", "vs_scene_jellyfish", 120000, false, SceneGroup::forms },
        { "Fireworks", "fs_scene_fireworks", "vs_scene_fireworks", 90000, false, SceneGroup::classics },
        { "Embers", "fs_scene_embers", "vs_scene_embers", 110000, false, SceneGroup::classics },
        { "Glyphs", "fs_scene_glyphs", nullptr, 0, false, SceneGroup::classics },
        { "Mystify", "fs_scene_mystify", nullptr, 0, false, SceneGroup::classics },
        { "Bubbles", "fs_scene_bubbles", nullptr, 0, false, SceneGroup::classics },
        { "Aquarium", "fs_scene_aquarium", nullptr, 0, false, SceneGroup::classics },
        { "Lotus", "fs_scene_lotus", nullptr, 0, false, SceneGroup::light },
        { "Kaleido", "fs_scene_kaleido", nullptr, 0, false, SceneGroup::tunnels },
    };

    inline constexpr int numScenes = (int) (sizeof(scenes) / sizeof(scenes[0]));

    /// The size of the texture that carries the spectrum and waveform to a
    /// scene: row 0 the spectrum, row 1 its peaks, rows 2 and 3 the left
    /// and right waveform.
    inline constexpr int audioDataWidth = 256, audioDataRows = 4;
}
