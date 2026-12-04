/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#pragma once

#include <atomic>
#include <juce_audio_processors/juce_audio_processors.h>

namespace fotosynth
{
    /// What the audio thread publishes for the picture. Every field is a
    /// lock-free atomic: the audio thread only writes, the UI only reads.
    struct AudioSnapshot
    {
        std::atomic<float> level { 0.0f };       ///< smoothed peak, 0..1
        std::atomic<float> bpm { 0.0f };         ///< host tempo, 0 when unknown
        std::atomic<bool> playing { false };     ///< host transport state
        std::atomic<double> sampleRate { 0.0 };
        std::atomic<int> blockSize { 0 };
        std::atomic<std::uint32_t> blocks { 0 }; ///< counts processed blocks
    };

    class FotosynthProcessor final : public juce::AudioProcessor
    {
    public:
        FotosynthProcessor();
        ~FotosynthProcessor() override = default;

        void prepareToPlay(double sampleRate, int samplesPerBlock) override;
        void releaseResources() override {}
        bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
        void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
        using juce::AudioProcessor::processBlock;

        juce::AudioProcessorEditor* createEditor() override;
        bool hasEditor() const override { return true; }

        const juce::String getName() const override { return "Fotosynth"; }
        bool acceptsMidi() const override { return false; }
        bool producesMidi() const override { return false; }
        bool isMidiEffect() const override { return false; }
        double getTailLengthSeconds() const override { return 0.0; }

        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram(int) override {}
        const juce::String getProgramName(int) override { return {}; }
        void changeProgramName(int, const juce::String&) override {}

        void getStateInformation(juce::MemoryBlock& destData) override;
        void setStateInformation(const void* data, int sizeInBytes) override;

        juce::AudioProcessorValueTreeState parameters;
        AudioSnapshot snapshot;

        /// Editor size, kept here so it survives closing the window and is
        /// saved with the session.
        std::atomic<int> editorWidth { 960 }, editorHeight { 564 };

    private:
        float levelState = 0.0f;
        float releasePerSample = 0.0f;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FotosynthProcessor)
    };
}
