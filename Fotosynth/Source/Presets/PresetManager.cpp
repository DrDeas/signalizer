/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#include "PresetManager.h"
#include "../Parameters.h"

namespace fotosynth
{
    namespace
    {
        // Values are the parameters' real values: 0..1 for the sliders, a
        // whole number for Symmetry, and an index for Scene and Palette.
        struct FactoryPreset
        {
            const char* name;
            int scene, palette, symmetry;
            float react, chaos, trails, heat, brightness, vignette;
        };

        const FactoryPreset factoryPresets[] = {
            //  name               scene palette sym  react chaos trails heat  bright vignette
            { "Lagoon Drift",        0,    0,     0,  0.50f, 0.50f, 0.30f, 0.50f, 0.50f, 0.00f },
            { "Voltage Mandala",     0,    7,    12,  1.00f, 1.00f, 0.00f, 0.00f, 0.50f, 0.00f },
            { "Ember Bloom",         0,    1,     6,  0.70f, 0.65f, 0.55f, 0.75f, 0.50f, 0.00f },
            { "Glass Cathedral",     1,    4,     0,  0.60f, 0.50f, 0.20f, 0.45f, 0.55f, 0.00f },
            { "Borealis Vault",      1,    2,     6,  0.70f, 0.40f, 0.35f, 0.60f, 0.50f, 0.00f },
            { "Night Transit",       2,    0,     0,  0.80f, 0.35f, 0.15f, 0.55f, 0.50f, 0.00f },
            { "Neon Aperture",       2,    7,     8,  0.90f, 0.60f, 0.40f, 0.65f, 0.50f, 0.00f },
            { "Lantern Plate",       3,    5,     0,  0.70f, 0.20f, 0.10f, 0.40f, 0.55f, 0.00f },
            { "Frost Lattice",       3,    4,     4,  0.80f, 0.30f, 0.45f, 0.60f, 0.50f, 0.00f },
            { "Graphite Study",      1,    6,     2,  0.50f, 0.55f, 0.00f, 0.25f, 0.55f, 0.00f },
            { "Lagoon Analyser",     4,    0,     0,  0.60f, 0.00f, 0.10f, 0.40f, 0.50f, 0.00f },
            { "Voltage Bars",        4,    7,     0,  0.80f, 0.70f, 0.25f, 0.55f, 0.50f, 0.00f },
            { "Ember Swarm",         5,    1,     0,  0.80f, 0.20f, 0.25f, 0.50f, 0.50f, 0.00f },
            { "Borealis Bloom",      5,    2,     6,  0.90f, 0.35f, 0.45f, 0.60f, 0.50f, 0.00f },
            { "Northern Curtain",    6,    2,     0,  0.70f, 0.45f, 0.30f, 0.50f, 0.50f, 0.00f },
            { "Rose Window",         7,    3,     8,  0.80f, 0.35f, 0.15f, 0.45f, 0.50f, 0.00f },
            { "Lagoon Glass",        7,    0,     0,  0.70f, 0.20f, 0.10f, 0.40f, 0.50f, 0.00f },
            { "Lantern Dunes",       8,    5,     0,  0.80f, 0.40f, 0.00f, 0.50f, 0.50f, 0.00f },
            { "Frost Ridge",         8,    4,     1,  0.80f, 0.70f, 0.10f, 0.45f, 0.50f, 0.00f },
            { "Dusk Corolla",        9,    3,     0,  0.80f, 0.50f, 0.35f, 0.55f, 0.50f, 0.00f },
            { "Kiln Molten",        10,    1,     0,  0.80f, 0.40f, 0.20f, 0.50f, 0.50f, 0.00f },
            { "Voltage Slick",      11,    7,     0,  0.80f, 0.35f, 0.10f, 0.45f, 0.50f, 0.00f },
            { "Dusk Marbling",      11,    3,     2,  0.70f, 0.60f, 0.30f, 0.55f, 0.50f, 0.00f },
            { "Dusk Vortex",        12,    3,     0,  0.85f, 0.35f, 0.15f, 0.50f, 0.50f, 0.00f },
            { "Kiln Bloom",         12,    1,     6,  0.80f, 0.20f, 0.30f, 0.60f, 0.50f, 0.00f },
            { "Graphite Warp",      13,    6,     0,  0.85f, 0.55f, 0.00f, 0.25f, 0.50f, 0.00f },
            { "Lantern Hive",       14,    5,     0,  0.85f, 0.45f, 0.15f, 0.50f, 0.50f, 0.00f },
            { "Borealis Labyrinth", 15,    2,     0,  0.80f, 0.40f, 0.30f, 0.55f, 0.50f, 0.00f },
            { "Dusk Horizon",       16,    3,     0,  0.85f, 0.50f, 0.00f, 0.50f, 0.50f, 0.00f },
            { "Lagoon Horizon",     16,    0,     0,  0.80f, 0.85f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Seahorse Valley",    17,    0,     0,  0.70f, 0.45f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Voltage Mandelbrot", 17,    7,     0,  0.80f, 0.75f, 0.10f, 0.50f, 0.50f, 0.00f },
            { "Dusk Julia",         18,    3,     0,  0.85f, 0.40f, 0.10f, 0.50f, 0.50f, 0.00f },
            { "Julia Mandala",      18,    2,     6,  0.80f, 0.55f, 0.20f, 0.55f, 0.50f, 0.00f },
            { "Kiln Ship",          19,    1,     0,  0.75f, 0.50f, 0.00f, 0.50f, 0.50f, 0.00f },
            { "Voltage Newton",     20,    7,     0,  0.85f, 0.50f, 0.05f, 0.45f, 0.50f, 0.00f },
            { "Borealis Magnet",    21,    2,     0,  0.80f, 0.50f, 0.05f, 0.45f, 0.50f, 0.00f },
            { "Lantern Multibrot",  22,    5,     0,  0.80f, 0.45f, 0.10f, 0.50f, 0.50f, 0.00f },
            { "Dusk Mandelbulb",    23,    3,     0,  0.80f, 0.50f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Frost Mandelbox",    24,    4,     0,  0.80f, 0.50f, 0.00f, 0.45f, 0.55f, 0.00f },
            { "Kiln Sponge",        25,    1,     0,  0.85f, 0.50f, 0.00f, 0.50f, 0.50f, 0.00f },
            { "Borealis Pyramid",   26,    2,     0,  0.80f, 0.60f, 0.10f, 0.50f, 0.50f, 0.00f },
            { "Lagoon Gates",       27,    0,     0,  0.85f, 0.45f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Lantern Gallery",    28,    5,     0,  0.80f, 0.50f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Circle Limit",       29,    0,     0,  0.80f, 0.25f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Voltage Limit",      29,    7,     0,  0.85f, 0.80f, 0.10f, 0.50f, 0.50f, 0.00f },
            { "Graphite Metamorphosis", 30, 6,    0,  0.80f, 0.35f, 0.00f, 0.25f, 0.50f, 0.00f },
            { "Golden Web",         31,    5,     0,  0.85f, 0.25f, 0.30f, 0.65f, 0.50f, 0.00f },
            { "Violet Tide",        31,    3,     0,  0.85f, 0.35f, 0.35f, 0.65f, 0.50f, 0.00f },
            { "Spiral Drift",       32,    3,     0,  0.85f, 0.55f, 0.30f, 0.60f, 0.50f, 0.00f },
            { "Voltage Galaxy",     32,    7,     0,  0.85f, 0.90f, 0.35f, 0.60f, 0.50f, 0.00f },
            { "Bullseye Bloom",     33,    7,     0,  0.85f, 0.45f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Lantern Bullseye",   33,    5,     0,  0.85f, 0.15f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Whirlpool Eyes",     34,    3,     0,  0.85f, 0.45f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Dragon Scales",      35,    1,     0,  0.85f, 0.50f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Serpent Coil",       36,    2,     0,  0.85f, 0.40f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Lagoon Romanesco",   37,    0,     0,  0.85f, 0.50f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Flower of Life",     38,    5,     0,  0.80f, 0.40f, 0.10f, 0.55f, 0.50f, 0.00f },
            { "Into the Light",     39,    1,     0,  0.80f, 0.45f, 0.10f, 0.55f, 0.50f, 0.00f },
            { "Hall of Light",      40,    3,     0,  0.85f, 0.45f, 0.00f, 0.55f, 0.50f, 0.00f },
            { "Frost Moire",        41,    4,     0,  0.80f, 0.40f, 0.00f, 0.30f, 0.50f, 0.00f },
            { "Slit-Scan Gate",     42,    7,     0,  0.85f, 0.50f, 0.10f, 0.50f, 0.50f, 0.00f },
            { "Lantern Wormhole",   43,    5,     0,  0.85f, 0.45f, 0.15f, 0.55f, 0.50f, 0.00f },
            { "Prism Gates",        44,    2,     0,  0.85f, 0.60f, 0.20f, 0.60f, 0.50f, 0.00f },
            { "Jack Lattice",       45,    4,     0,  0.85f, 0.50f, 0.00f, 0.45f, 0.55f, 0.00f },
            { "Cantor Dust",        46,    1,     0,  0.85f, 0.50f, 0.00f, 0.45f, 0.55f, 0.00f },
            { "Voltage Spirograph", 47,    7,     0,  0.85f, 0.45f, 0.45f, 0.60f, 0.50f, 0.00f },
            { "Phosphor Rain", 73, 28, 0, 0.85f, 0.45f, 0.10f, 0.50f, 0.50f, 0.00f },
            { "Amber Terminal", 73, 29, 0, 0.85f, 0.30f, 0.10f, 0.50f, 0.50f, 0.00f },
            { "Synthwave Horizon", 16, 17, 0, 0.85f, 0.55f, 0.00f, 0.50f, 0.50f, 0.00f },
            { "Arcade Vortex", 12, 16, 0, 0.85f, 0.45f, 0.10f, 0.50f, 0.50f, 0.00f },
            { "Abyss Jellyfish", 70, 8, 0, 0.85f, 0.45f, 0.15f, 0.65f, 0.50f, 0.00f },
            { "Tidepool Aquarium", 76, 9, 0, 0.85f, 0.45f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Nocturne Cosmos", 31, 10, 0, 0.85f, 0.25f, 0.30f, 0.65f, 0.50f, 0.00f },
            { "Supernova Galaxy", 32, 11, 0, 0.85f, 0.55f, 0.30f, 0.60f, 0.50f, 0.00f },
            { "Sirocco Dunes", 8, 12, 0, 0.85f, 0.45f, 0.00f, 0.50f, 0.50f, 0.00f },
            { "Rosewood Corolla", 9, 13, 0, 0.85f, 0.50f, 0.30f, 0.55f, 0.50f, 0.00f },
            { "Marigold Radiance", 39, 14, 0, 0.85f, 0.45f, 0.10f, 0.55f, 0.50f, 0.00f },
            { "Vesper Curtain", 6, 15, 0, 0.85f, 0.45f, 0.30f, 0.50f, 0.50f, 0.00f },
            { "Arcade Bullseye", 33, 16, 0, 0.85f, 0.45f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Plasma Whirlpool", 34, 20, 0, 0.85f, 0.45f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Reactor Mandelbrot", 17, 18, 0, 0.85f, 0.60f, 0.00f, 0.50f, 0.50f, 0.00f },
            { "Ultraviolet Julia", 18, 19, 0, 0.85f, 0.45f, 0.10f, 0.50f, 0.50f, 0.00f },
            { "Hologram Limit", 29, 21, 0, 0.85f, 0.55f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Moss Arcade", 65, 22, 0, 0.85f, 0.50f, 0.00f, 0.50f, 0.50f, 0.00f },
            { "Driftwood Tessellate", 30, 23, 0, 0.85f, 0.35f, 0.00f, 0.30f, 0.50f, 0.00f },
            { "Juniper Labyrinth", 15, 24, 0, 0.85f, 0.40f, 0.25f, 0.55f, 0.50f, 0.00f },
            { "Sorbet Slick", 11, 25, 0, 0.85f, 0.40f, 0.10f, 0.45f, 0.50f, 0.00f },
            { "Opal Bubbles", 75, 26, 0, 0.85f, 0.45f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Lilac Lotus", 77, 27, 0, 0.85f, 0.45f, 0.10f, 0.55f, 0.50f, 0.00f },
            { "Blueprint Pipeworks", 63, 30, 0, 0.85f, 0.50f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Blueprint Lattice", 45, 30, 0, 0.85f, 0.50f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Crimson Noir Warp", 13, 31, 0, 0.85f, 0.55f, 0.00f, 0.30f, 0.50f, 0.00f },
            { "Crimson Mandelbox", 24, 31, 0, 0.85f, 0.50f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Synthwave Prism", 44, 17, 0, 0.85f, 0.60f, 0.20f, 0.60f, 0.50f, 0.00f },
            { "Plasma Mystify", 74, 20, 0, 0.85f, 0.45f, 0.20f, 0.55f, 0.50f, 0.00f },
            { "Ultraviolet Kaleido", 78, 19, 0, 0.85f, 0.45f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Hologram Rings", 66, 21, 0, 0.85f, 0.50f, 0.25f, 0.60f, 0.50f, 0.00f },
            { "Supernova Embers", 72, 11, 0, 0.85f, 0.50f, 0.40f, 0.65f, 0.50f, 0.00f },
            { "Arcade Fireworks", 71, 16, 0, 0.85f, 0.50f, 0.45f, 0.60f, 0.50f, 0.00f },
            { "Abyss Wormhole", 43, 8, 0, 0.85f, 0.45f, 0.15f, 0.55f, 0.50f, 0.00f },
            { "Opal Seal", 38, 26, 0, 0.85f, 0.40f, 0.10f, 0.55f, 0.50f, 0.00f },
            { "Sorbet Romanesco", 37, 25, 0, 0.85f, 0.50f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Nocturne Starfield", 48, 10, 0, 0.85f, 0.30f, 0.20f, 0.50f, 0.50f, 0.00f },
            { "Reactor Hive", 14, 18, 0, 0.85f, 0.45f, 0.15f, 0.50f, 0.50f, 0.00f },
            { "Amber Spectra", 4, 29, 0, 0.85f, 0.00f, 0.10f, 0.40f, 0.50f, 0.00f },
            { "Moss Monolith", 1, 22, 0, 0.85f, 0.50f, 0.20f, 0.45f, 0.50f, 0.00f },
            { "Rosewood Facet", 7, 13, 0, 0.85f, 0.30f, 0.10f, 0.45f, 0.50f, 0.00f },
            { "Marigold Seal", 38, 14, 0, 0.85f, 0.60f, 0.10f, 0.55f, 0.50f, 0.00f },
            { "Tidepool Drift", 0, 9, 0, 0.85f, 0.50f, 0.30f, 0.50f, 0.50f, 0.00f },
            { "Vesper Molten", 10, 15, 0, 0.85f, 0.40f, 0.20f, 0.50f, 0.50f, 0.00f },
            { "Starfield",          48,    6,     0,  0.80f, 0.30f, 0.20f, 0.50f, 0.50f, 0.00f },
            { "Candy Horns", 49, 7, 0, 0.85f, 0.45f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Tidal Bloom", 50, 3, 0, 0.85f, 0.45f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Shapeshifter", 51, 1, 0, 0.85f, 0.45f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Budding Bloom", 52, 2, 0, 0.85f, 0.40f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Living Bloom", 53, 0, 0, 0.85f, 0.35f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Toadstool Grove", 54, 5, 0, 0.85f, 0.40f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Anemone Garden", 55, 4, 0, 0.85f, 0.50f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Pyramid Hall", 56, 5, 0, 0.85f, 0.50f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Corner Reef", 57, 1, 0, 0.85f, 0.50f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Cube Swarm", 58, 7, 0, 0.85f, 0.40f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Crystal Cavern", 59, 4, 0, 0.85f, 0.50f, 0.00f, 0.50f, 0.50f, 0.00f },
            { "Monolith Grove", 60, 2, 0, 0.85f, 0.40f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Polymorph", 61, 3, 0, 0.85f, 0.50f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Snowflake Vault", 62, 4, 0, 0.85f, 0.50f, 0.15f, 0.60f, 0.50f, 0.00f },
            { "Hilbert Pipeworks", 63, 0, 0, 0.85f, 0.50f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Pipe Dream", 64, 7, 0, 0.85f, 0.50f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Branching Arcade", 65, 2, 0, 0.85f, 0.50f, 0.00f, 0.50f, 0.50f, 0.00f },
            { "Gyro Rings", 66, 7, 0, 0.85f, 0.50f, 0.25f, 0.60f, 0.50f, 0.00f },
            { "Silk Ribbons", 67, 3, 0, 0.85f, 0.50f, 0.25f, 0.60f, 0.50f, 0.00f },
            { "Double Helix", 68, 0, 0, 0.85f, 0.45f, 0.20f, 0.60f, 0.50f, 0.00f },
            { "Bloom Bursts", 69, 5, 0, 0.85f, 0.50f, 0.15f, 0.60f, 0.50f, 0.00f },
            { "Jellyfish Deep", 70, 2, 0, 0.85f, 0.45f, 0.15f, 0.65f, 0.50f, 0.00f },
            { "Fireworks", 71, 7, 0, 0.85f, 0.50f, 0.45f, 0.60f, 0.50f, 0.00f },
            { "Ember Streams", 72, 1, 0, 0.85f, 0.50f, 0.40f, 0.65f, 0.50f, 0.00f },
            { "Glyph Rain", 73, 2, 0, 0.85f, 0.45f, 0.10f, 0.50f, 0.50f, 0.00f },
            { "Mystify", 74, 7, 0, 0.85f, 0.45f, 0.20f, 0.55f, 0.50f, 0.00f },
            { "Soap Bubbles", 75, 7, 0, 0.85f, 0.45f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Aquarium", 76, 0, 0, 0.85f, 0.45f, 0.00f, 0.40f, 0.50f, 0.00f },
            { "Lotus Mandala", 77, 3, 0, 0.85f, 0.45f, 0.10f, 0.55f, 0.50f, 0.00f },
            { "Kaleido Vortex", 78, 7, 0, 0.85f, 0.45f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Midnight Filaments", 31, 4, 0, 0.85f, 0.10f, 0.30f, 0.60f, 0.50f, 0.00f },
            { "Ember Nebula", 31, 1, 0, 0.85f, 0.45f, 0.35f, 0.70f, 0.50f, 0.00f },
            { "Aurora Web", 31, 2, 0, 0.85f, 0.30f, 0.35f, 0.65f, 0.50f, 0.00f },
            { "Pulsar Bloom", 31, 7, 0, 1.00f, 0.20f, 0.25f, 0.75f, 0.50f, 0.00f },
            { "Dark Matter Storm", 31, 6, 0, 0.85f, 0.80f, 0.45f, 0.60f, 0.50f, 0.00f },
            { "Genesis", 31, 0, 0, 0.85f, 1.00f, 0.50f, 0.80f, 0.50f, 0.00f },
            { "Blooming Jacks", 45, 2, 0, 1.00f, 0.85f, 0.00f, 0.45f, 0.50f, 0.00f },
            { "Breathing Sponge", 25, 3, 0, 1.00f, 0.85f, 0.00f, 0.50f, 0.50f, 0.00f },
        };

        const FactoryPreset* findFactory(const juce::String& name)
        {
            for (const auto& preset : factoryPresets)
                if (name == preset.name)
                    return &preset;
            return nullptr;
        }
    }

    PresetManager::PresetManager(juce::AudioProcessorValueTreeState& p) : parameters(p) {}

    juce::File PresetManager::directory()
    {
        auto base = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
       #if JUCE_MAC
        base = base.getChildFile("Application Support");
       #endif
        return base.getChildFile("Fotosynth").getChildFile("Presets");
    }

    juce::String PresetManager::cleanName(const juce::String& name)
    {
        return juce::File::createLegalFileName(name.trim()).substring(0, 60).trim();
    }

    juce::File PresetManager::fileFor(const juce::String& name) const
    {
        return directory().getChildFile(cleanName(name) + ".fotosynth");
    }

    bool PresetManager::isLookParameter(const juce::String& id)
    {
        // The flash guard and the frame shape are session settings, not part of a look.
        return id != ParamID::flashGuard && id != ParamID::frame;
    }

    juce::StringArray PresetManager::factoryNames() const
    {
        juce::StringArray names;
        for (const auto& preset : factoryPresets)
            names.add(preset.name);
        return names;
    }

    int PresetManager::factoryScene(const juce::String& name) const
    {
        const auto* factory = findFactory(name);
        return factory != nullptr ? factory->scene : -1;
    }

    void PresetManager::loadFavourites() const
    {
        if (favouritesLoaded)
            return;
        favouritesLoaded = true;
        favourites.clear();
        favourites.addLines(directory().getChildFile("Favourites.txt").loadFileAsString());
        favourites.removeEmptyStrings();
    }

    bool PresetManager::isFavourite(const juce::String& name) const
    {
        loadFavourites();
        return name.isNotEmpty() && favourites.contains(name);
    }

    void PresetManager::setFavourite(const juce::String& name, bool shouldBeFavourite)
    {
        loadFavourites();
        if (name.isEmpty() || shouldBeFavourite == favourites.contains(name))
            return;
        if (shouldBeFavourite)
            favourites.add(name);
        else
            favourites.removeString(name);
        directory().createDirectory();
        directory().getChildFile("Favourites.txt").replaceWithText(favourites.joinIntoString("\n"));
    }

    juce::StringArray PresetManager::favouriteNames() const
    {
        // Only those that still exist, in the order they were marked.
        loadFavourites();
        juce::StringArray names;
        for (const auto& name : favourites)
            if (findFactory(name) != nullptr || isUserPreset(name))
                names.add(name);
        return names;
    }

    juce::StringArray PresetManager::userNames() const
    {
        juce::StringArray names;
        for (const auto& file : directory().findChildFiles(juce::File::findFiles, false, "*.fotosynth"))
            names.add(file.getFileNameWithoutExtension());
        names.sortNatural();
        return names;
    }

    bool PresetManager::isUserPreset(const juce::String& name) const
    {
        return name.isNotEmpty() && findFactory(name) == nullptr && fileFor(name).existsAsFile();
    }

    PresetManager::Values PresetManager::captureValues() const
    {
        Values values;
        for (auto* parameter : parameters.processor.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(parameter))
                if (isLookParameter(ranged->getParameterID()))
                    values[ranged->getParameterID()] = ranged->convertFrom0to1(ranged->getValue());
        return values;
    }

    void PresetManager::applyValues(const Values& values)
    {
        for (const auto& [id, value] : values)
        {
            if (! isLookParameter(id))
                continue;
            if (auto* parameter = parameters.getParameter(id))
            {
                const float normalised = parameter->convertTo0to1(parameter->getNormalisableRange().snapToLegalValue(value));
                parameter->beginChangeGesture();
                parameter->setValueNotifyingHost(normalised);
                parameter->endChangeGesture();
            }
        }
        loadedValues = captureValues();
    }

    bool PresetManager::load(const juce::String& name)
    {
        Values values;

        if (const auto* factory = findFactory(name))
        {
            values[ParamID::scene] = (float) factory->scene;
            values[ParamID::palette] = (float) factory->palette;
            values[ParamID::symmetry] = (float) factory->symmetry;
            values[ParamID::react] = factory->react;
            values[ParamID::chaos] = factory->chaos;
            values[ParamID::trails] = factory->trails;
            values[ParamID::heat] = factory->heat;
            values[ParamID::brightness] = factory->brightness;
            values[ParamID::vignette] = factory->vignette;
        }
        else
        {
            const auto xml = juce::parseXML(fileFor(name));
            if (xml == nullptr || ! xml->hasTagName("FotosynthPreset"))
                return false;
            for (auto* entry : xml->getChildWithTagNameIterator("Parameter"))
                values[entry->getStringAttribute("id")] = (float) entry->getDoubleAttribute("value");
            if (values.empty())
                return false;
        }

        rememberCurrentLook();
        applyValues(values);
        current = name;
        return true;
    }

    void PresetManager::rememberCurrentLook()
    {
        previousValues = captureValues();
        previousName = current;
    }

    int PresetManager::sceneOf(const juce::String& name) const
    {
        if (const auto* factory = findFactory(name))
            return factory->scene;
        if (const auto xml = juce::parseXML(fileFor(name)))
            for (auto* entry : xml->getChildWithTagNameIterator("Parameter"))
                if (entry->getStringAttribute("id") == ParamID::scene)
                    return juce::roundToInt(entry->getDoubleAttribute("value"));
        return -1;
    }

    void PresetManager::randomize(bool keepScene)
    {
        rememberCurrentLook();

        const auto choiceCount = [this](const char* id)
        {
            auto* choice = dynamic_cast<juce::AudioParameterChoice*>(parameters.getParameter(id));
            return choice != nullptr ? choice->choices.size() : 1;
        };
        const auto between = [this](float low, float high) { return low + (high - low) * random.nextFloat(); };

        // Symmetry is off a little under half the time; otherwise one of the
        // counts that look best.
        static const int symmetries[] = { 1, 2, 3, 4, 5, 6, 8, 10, 12 };
        const int symmetry = random.nextFloat() < 0.45f ? 0 : symmetries[random.nextInt((int) std::size(symmetries))];

        const float trails = random.nextFloat();

        Values values;
        if (! keepScene)
            values[ParamID::scene] = (float) random.nextInt(choiceCount(ParamID::scene));
        values[ParamID::palette] = (float) random.nextInt(choiceCount(ParamID::palette));
        values[ParamID::symmetry] = (float) symmetry;
        values[ParamID::react] = between(0.45f, 1.0f);
        values[ParamID::chaos] = between(0.0f, 1.0f);
        values[ParamID::trails] = 0.85f * trails * trails;
        values[ParamID::heat] = between(0.15f, 0.85f);
        values[ParamID::brightness] = between(0.45f, 0.60f);
        values[ParamID::vignette] = 0.0f; // off unless the user asks for it

        applyValues(values);
        current = "Randomized";
    }

    juce::StringArray PresetManager::allNames() const
    {
        auto names = factoryNames();
        names.addArray(userNames());
        return names;
    }

    void PresetManager::loadNext(int onlyScene)
    {
        auto names = allNames();
        if (onlyScene >= 0)
        {
            juce::StringArray same;
            for (const auto& name : names)
                if (sceneOf(name) == onlyScene)
                    same.add(name);
            same.removeString(current);
            if (same.isEmpty())
            {
                // No other preset uses this scene: a fresh look within it.
                randomize(true);
                return;
            }
            // Step through this scene's presets, the current one included in the round.
            names.clear();
            for (const auto& name : allNames())
                if (sceneOf(name) == onlyScene)
                    names.add(name);
        }
        if (names.isEmpty())
            return;
        const int index = names.indexOf(current);
        load(names[(index + 1) % names.size()]);
    }

    void PresetManager::loadPrevious()
    {
        const auto names = allNames();
        if (names.isEmpty())
            return;
        const int index = names.indexOf(current);
        load(names[index <= 0 ? names.size() - 1 : index - 1]);
    }

    void PresetManager::loadShuffled(int onlyScene)
    {
        // The bag is filled for all scenes or for one; a change of that starts it afresh.
        if (onlyScene != shuffleScene)
        {
            shuffleBag.clear();
            shuffleScene = onlyScene;
        }

        // Refill the bag when it runs out, leaving out the look now showing
        // so the same one never plays twice running.
        shuffleBag.removeString(current);
        if (shuffleBag.isEmpty())
        {
            for (const auto& name : allNames())
                if (onlyScene < 0 || sceneOf(name) == onlyScene)
                    shuffleBag.add(name);
            shuffleBag.removeString(current);
        }
        if (shuffleBag.isEmpty())
        {
            if (onlyScene >= 0)
                randomize(true); // no other preset uses this scene
            return;
        }
        const int pick = random.nextInt(shuffleBag.size());
        const auto name = shuffleBag[pick];
        shuffleBag.remove(pick);
        load(name);
    }

    void PresetManager::goBack()
    {
        if (previousValues.empty())
            return;
        const auto values = previousValues;
        const auto name = previousName;
        rememberCurrentLook();
        applyValues(values);
        current = name;
    }

    bool PresetManager::save(const juce::String& requestedName, juce::String& error)
    {
        const auto name = cleanName(requestedName);
        if (name.isEmpty())
        {
            error = "Give the preset a name.";
            return false;
        }
        if (findFactory(name) != nullptr)
        {
            error = "That is a built-in preset's name. Choose another.";
            return false;
        }

        juce::XmlElement xml("FotosynthPreset");
        xml.setAttribute("version", 1);
        const auto values = captureValues();
        for (const auto& [id, value] : values)
        {
            auto* entry = xml.createNewChildElement("Parameter");
            entry->setAttribute("id", id);
            entry->setAttribute("value", (double) value);
        }

        const auto folder = directory();
        if (! folder.createDirectory().wasOk() || ! xml.writeTo(fileFor(name)))
        {
            error = "Could not write to " + folder.getFullPathName();
            return false;
        }

        loadedValues = values;
        current = name;
        return true;
    }

    bool PresetManager::remove(const juce::String& name)
    {
        if (! isUserPreset(name) || ! fileFor(name).deleteFile())
            return false;
        if (current == name)
            current.clear();
        return true;
    }

    bool PresetManager::isModified() const
    {
        if (current.isEmpty() || loadedValues.empty())
            return false;
        const auto now = captureValues();
        for (const auto& [id, value] : loadedValues)
        {
            const auto found = now.find(id);
            if (found != now.end() && std::abs(found->second - value) > 1.0e-4f)
                return true;
        }
        return false;
    }
}
