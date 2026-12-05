/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#include "Parameters.h"
#include "Render/Frames.h"
#include "Render/Palettes.h"
#include "Render/Scenes.h"

namespace fotosynth
{
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
    {
        using Float = juce::AudioParameterFloat;
        juce::AudioProcessorValueTreeState::ParameterLayout layout;

        // The integer after each ID is the parameter's version hint: the
        // plugin version that introduced it. AU hosts need it to stay fixed.
        layout.add(std::make_unique<Float>(
            juce::ParameterID { ParamID::react, 1 }, "React",
            juce::NormalisableRange<float> { 0.0f, 1.0f }, 0.5f));

        layout.add(std::make_unique<Float>(
            juce::ParameterID { ParamID::brightness, 1 }, "Brightness",
            juce::NormalisableRange<float> { 0.0f, 1.0f }, 0.5f));

        const auto unit = [&layout](const char* id, const char* name, float defaultValue)
        {
            layout.add(std::make_unique<Float>(
                juce::ParameterID { id, 1 }, name,
                juce::NormalisableRange<float> { 0.0f, 1.0f }, defaultValue));
        };
        unit(ParamID::chaos, "Chaos", 0.5f);
        unit(ParamID::trails, "Trails", 0.3f);
        unit(ParamID::heat, "Heat", 0.5f);
        unit(ParamID::vignette, "Vignette", 0.3f);

        // 0 off, 1 mirror, 2 quad, 3 to 12 kaleidoscope segments.
        layout.add(std::make_unique<juce::AudioParameterInt>(
            juce::ParameterID { ParamID::symmetry, 1 }, "Symmetry", 0, 12, 0));

        juce::StringArray paletteNames;
        for (const auto& palette : palettes)
            paletteNames.add(palette.name);
        layout.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID { ParamID::palette, 1 }, "Palette", paletteNames, 0));

        juce::StringArray sceneNames;
        for (const auto& scene : scenes)
            sceneNames.add(scene.name);
        layout.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID { ParamID::scene, 1 }, "Scene", sceneNames, 0));

        // On by default. Presets never change it.
        layout.add(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID { ParamID::flashGuard, 1 }, "Flash Guard", true));

        // The picture's shape. Like the flash guard, presets leave it alone.
        juce::StringArray frameNames;
        for (const auto& shape : frameShapes)
            frameNames.add(shape.name);
        layout.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID { ParamID::frame, 1 }, "Frame", frameNames, 0));

        return layout;
    }
}
