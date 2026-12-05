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
        analyzer.prepare(sampleRate);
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

        if (numChannels > 0 && numSamples > 0)
        {
            analyzer.process(buffer.getReadPointer(0),
                             numChannels > 1 ? buffer.getReadPointer(1) : nullptr,
                             numSamples);

            const auto& reading = analyzer.reading();
            const auto relaxed = std::memory_order_relaxed;
            snapshot.level.store(reading.level, relaxed);
            snapshot.bass.store(reading.bass, relaxed);
            snapshot.mid.store(reading.mid, relaxed);
            snapshot.high.store(reading.high, relaxed);
            snapshot.kickStrength.store(reading.kickStrength, relaxed);
            snapshot.lastGapSeconds.store(reading.lastGapSeconds, relaxed);
            snapshot.lastAccentReason.store(reading.lastAccentReason, relaxed);
            snapshot.kicks.store(reading.kicks, relaxed);
            snapshot.accents.store(reading.accents, relaxed);
        }

        readHostTimeline();
        snapshot.blocks.fetch_add(1, std::memory_order_relaxed);
    }

    void FotosynthProcessor::readHostTimeline()
    {
        const auto relaxed = std::memory_order_relaxed;
        bool timeline = false;

        if (auto* hostPlayHead = getPlayHead())
        {
            if (auto position = hostPlayHead->getPosition())
            {
                const bool isPlaying = position->getIsPlaying();
                snapshot.playing.store(isPlaying, relaxed);
                if (auto bpm = position->getBpm())
                    snapshot.bpm.store((float) *bpm, relaxed);

                const auto ppq = position->getPpqPosition();
                if (isPlaying && ppq.hasValue())
                {
                    // One "ppq" is a quarter note. A beat is one denominator
                    // note, so 6/8 has six beats of half a quarter note each.
                    int numerator = 4, denominator = 4;
                    if (auto signature = position->getTimeSignature())
                    {
                        numerator = juce::jlimit(1, 64, signature->numerator);
                        denominator = juce::jlimit(1, 64, signature->denominator);
                    }
                    const double beatLength = 4.0 / denominator;
                    const double barLength = beatLength * numerator;
                    const double barStart = position->getPpqPositionOfLastBarStart().orFallback(
                        std::floor(*ppq / barLength) * barLength);

                    double inBar = (*ppq - barStart) / barLength;
                    inBar -= std::floor(inBar);
                    double inBeat = (*ppq - barStart) / beatLength;
                    inBeat -= std::floor(inBeat);

                    snapshot.barPhase.store((float) inBar, relaxed);
                    snapshot.beatPhase.store((float) inBeat, relaxed);
                    snapshot.beatsPerBar.store(numerator, relaxed);
                    timeline = true;
                }
            }
        }

        snapshot.hasTimeline.store(timeline, relaxed);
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
        state.setProperty("showAnalysis", showAnalysis.load(), nullptr);
        state.setProperty("showControls", showControls.load(), nullptr);
        state.setProperty("preset", presets.currentName(), nullptr);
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
                editorHeight.store(juce::jlimit(294, 4344, (int) state.getProperty("editorHeight", 656)));
                showAnalysis.store((bool) state.getProperty("showAnalysis", false));
                showControls.store((bool) state.getProperty("showControls", true));
                parameters.replaceState(state);
                presets.setCurrentName(state.getProperty("preset", "").toString());
            }
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new fotosynth::FotosynthProcessor();
}
