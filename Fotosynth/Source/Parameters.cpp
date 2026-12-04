/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#include "Parameters.h"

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

        return layout;
    }
}
