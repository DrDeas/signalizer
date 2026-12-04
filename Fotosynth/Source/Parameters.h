/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version. See <http://www.gnu.org/licenses/>.
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace fotosynth
{
    /// Host parameter IDs. These strings are saved in DAW sessions:
    /// never rename or reuse one once a build has shipped.
    namespace ParamID
    {
        inline constexpr const char* react = "react";
        inline constexpr const char* brightness = "brightness";
    }

    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
}
