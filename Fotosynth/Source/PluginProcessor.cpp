/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Parameters.h"

namespace fotosynth
{
    FotosynthProcessor::FotosynthProcessor()
        : AudioProcessor(BusesProperties()
              .withInput("Input", juce::AudioChannelSet::stereo(), true)
              .withOutput("Output", juce::AudioChannelSet::stereo(), true))
        , parameters(*this, nullptr, "Fotosynth", createParameterLayout())
    {
    }

    void FotosynthProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
    {
        snapshot.sampleRate.store(sampleRate);
        snapshot.blockSize.store(samplesPerBlock);
        // The level falls to about a third of its value in 250 ms.
        releasePerSample = (float) std::exp(-1.0 / (0.25 * juce::jmax(1.0, sampleRate)));
        levelState = 0.0f;
    }

    bool FotosynthProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
    {
        const auto in = layouts.getMainInputChannelSet();
        const auto out = layouts.getMainOutputChannelSet();
        if (in != out)
            return false;
        return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    }

    void FotosynthProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
    {
        juce::ScopedNoDenormals noDenormals;

        // The audio passes through untouched: this plugin only listens.
        const int numSamples = buffer.getNumSamples();
        const int numChannels = juce::jmin(getTotalNumInputChannels(), buffer.getNumChannels());

        float peak = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            peak = juce::jmax(peak, buffer.getMagnitude(ch, 0, numSamples));

        if (! std::isfinite(peak))
            peak = 0.0f;

        const float decayed = levelState * std::pow(releasePerSample, (float) numSamples);
        levelState = juce::jmax(juce::jmin(peak, 1.0f), decayed);
        snapshot.level.store(levelState, std::memory_order_relaxed);

        if (auto* hostPlayHead = getPlayHead())
        {
            if (auto position = hostPlayHead->getPosition())
            {
                snapshot.playing.store(position->getIsPlaying(), std::memory_order_relaxed);
                if (auto bpm = position->getBpm())
                    snapshot.bpm.store((float) *bpm, std::memory_order_relaxed);
            }
        }

        snapshot.blocks.fetch_add(1, std::memory_order_relaxed);
    }

    juce::AudioProcessorEditor* FotosynthProcessor::createEditor()
    {
        return new FotosynthEditor(*this);
    }

    void FotosynthProcessor::getStateInformation(juce::MemoryBlock& destData)
    {
        auto state = parameters.copyState();
        state.setProperty("editorWidth", editorWidth.load(), nullptr);
        state.setProperty("editorHeight", editorHeight.load(), nullptr);
        if (auto xml = state.createXml())
            copyXmlToBinary(*xml, destData);
    }

    void FotosynthProcessor::setStateInformation(const void* data, int sizeInBytes)
    {
        if (auto xml = getXmlFromBinary(data, sizeInBytes))
        {
            auto state = juce::ValueTree::fromXml(*xml);
            if (state.isValid() && state.hasType(parameters.state.getType()))
            {
                editorWidth.store(juce::jlimit(480, 7680, (int) state.getProperty("editorWidth", 960)));
                editorHeight.store(juce::jlimit(294, 4344, (int) state.getProperty("editorHeight", 564)));
                parameters.replaceState(state);
            }
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new fotosynth::FotosynthProcessor();
}
