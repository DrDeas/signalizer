/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Parameters.h"
#include "Render/Frames.h"
#include "Render/Scenes.h"

namespace fotosynth
{
    FotosynthProcessor::FotosynthProcessor()
        : AudioProcessor(BusesProperties()
              .withInput("Input", juce::AudioChannelSet::stereo(), true)
              .withOutput("Output", juce::AudioChannelSet::stereo(), true))
        , parameters(*this, nullptr, "Fotosynth", createParameterLayout())
    {
        static const char* const ids[] = {
            ParamID::react, ParamID::brightness, ParamID::chaos, ParamID::trails, ParamID::heat,
            ParamID::vignette, ParamID::symmetry, ParamID::palette, ParamID::scene, ParamID::flashGuard,
            ParamID::frame,
        };
        for (size_t i = 0; i < std::size(ids); ++i)
            lookValues[i] = parameters.getRawParameterValue(ids[i]);

        // Drives auto-change. It belongs here, not in the editor, so that it
        // keeps going with the plugin window closed.
        startTimerHz(20);
    }

    FotosynthProcessor::~FotosynthProcessor()
    {
        stopTimer();
    }

    void FotosynthProcessor::autoChangeNow()
    {
        switch (autoChangeMode.load())
        {
            case 0:  presets.loadNext(); break;
            case 2:  presets.randomize(); break;
            default: presets.loadShuffled(); break;
        }
    }

    void FotosynthProcessor::timerCallback()
    {
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        const double dt = lastTimerTime > 0.0 ? juce::jlimit(0.0, 1.0, now - lastTimerTime) : 0.0;
        lastTimerTime = now;

        const int bars = autoChangeBars[juce::jlimit(0, numAutoChangeChoices - 1, autoChangeEvery.load())];
        if (bars == 0)
        {
            haveChangeSlot = false;
            freeRunSeconds = 0.0;
            return;
        }

        const auto relaxed = std::memory_order_relaxed;
        if (snapshot.hasTimeline.load(relaxed))
        {
            // With the host playing, change on the downbeat that starts each
            // group of bars, counted from the start of the song.
            const std::int64_t bar = snapshot.barIndex.load(relaxed);
            const std::int64_t slot = bar >= 0 ? bar / bars : -((-bar + bars - 1) / bars);
            if (haveChangeSlot && slot != lastChangeSlot)
                autoChangeNow();
            lastChangeSlot = slot;
            haveChangeSlot = true;
            freeRunSeconds = 0.0;
        }
        else
        {
            // With no bar position to go by, keep time by the clock: a bar
            // is four beats at the host's tempo, or at 120 if that is unknown.
            const float bpm = snapshot.bpm.load(relaxed);
            const double barSeconds = 240.0 / (bpm >= 30.0f ? (double) bpm : 120.0);
            freeRunSeconds += dt;
            if (freeRunSeconds >= barSeconds * bars)
            {
                freeRunSeconds = 0.0;
                autoChangeNow();
            }
            haveChangeSlot = false;
        }
    }

    FrameInputs FotosynthProcessor::currentFrameInputs()
    {
        const auto relaxed = std::memory_order_relaxed;
        FrameInputs inputs;
        inputs.level = snapshot.level.load(relaxed);
        inputs.bass = snapshot.bass.load(relaxed);
        inputs.mid = snapshot.mid.load(relaxed);
        inputs.high = snapshot.high.load(relaxed);
        inputs.kicks = snapshot.kicks.load(relaxed);
        inputs.kickStrength = snapshot.kickStrength.load(relaxed);
        inputs.accents = snapshot.accents.load(relaxed);
        inputs.react = lookValues[0]->load(relaxed);
        inputs.brightness = lookValues[1]->load(relaxed);
        inputs.chaos = lookValues[2]->load(relaxed);
        inputs.trails = lookValues[3]->load(relaxed);
        inputs.heat = lookValues[4]->load(relaxed);
        inputs.vignette = lookValues[5]->load(relaxed);
        inputs.symmetry = juce::roundToInt(lookValues[6]->load(relaxed));
        inputs.palette = juce::roundToInt(lookValues[7]->load(relaxed));
        inputs.scene = juce::roundToInt(lookValues[8]->load(relaxed));
        inputs.flashGuard = lookValues[9]->load(relaxed) >= 0.5f;

        const int shape = juce::jlimit(0, numFrameShapes - 1, juce::roundToInt(lookValues[10]->load(relaxed)));
        const float aspect = frameShapes[shape].aspect;
        inputs.aspect = aspect < 0.0f ? juce::jlimit(minCustomAspect, maxCustomAspect, customAspect.load(relaxed)) : aspect;

        if (scenes[juce::jlimit(0, numScenes - 1, inputs.scene)].usesAudioData)
            fillAudioData(inputs);
        return inputs;
    }

    void FotosynthProcessor::fillAudioData(FrameInputs& inputs)
    {
        const int window = SpectrumAnalyzer::fftSize;
        const int points = FrameInputs::audioDataPoints;
        scopeLeft.resize((size_t) window);
        scopeRight.resize((size_t) window);
        scopeMono.resize((size_t) window);
        scopeBuffer.copyLatest(scopeLeft.data(), scopeRight.data(), window);
        for (int i = 0; i < window; ++i)
            scopeMono[(size_t) i] = 0.5f * (scopeLeft[(size_t) i] + scopeRight[(size_t) i]);

        const double rate = snapshot.sampleRate.load();
        if (std::abs(rate - spectrumRate) > 0.5)
        {
            spectrumRate = rate;
            spectrum.prepare(rate);
        }
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        const float dt = lastSpectrumTime > 0.0 ? (float) juce::jlimit(0.0, 0.25, now - lastSpectrumTime) : 1.0f / 60.0f;
        lastSpectrumTime = now;
        spectrum.process(scopeMono.data(), dt);

        static_assert(SpectrumAnalyzer::numBands == FrameInputs::audioDataPoints, "one spectrum band per point");
        std::copy(spectrum.bands(), spectrum.bands() + points, inputs.spectrum);
        std::copy(spectrum.peaks(), spectrum.peaks() + points, inputs.spectrumPeaks);

        // The waveform: the newest stretch, four samples to a point, starting
        // where the sound rises through zero so that a steady tone stands still.
        const int span = points * 4;
        int start = window - span;
        for (int i = window - span; i > window - 2 * span; --i)
        {
            if (scopeMono[(size_t) i - 1] <= 0.0f && scopeMono[(size_t) i] > 0.0f)
            {
                start = i;
                break;
            }
        }
        start = juce::jlimit(0, window - span, start);
        for (int i = 0; i < points; ++i)
        {
            inputs.waveformLeft[i] = juce::jlimit(-1.0f, 1.0f, scopeLeft[(size_t) (start + i * 4)]);
            inputs.waveformRight[i] = juce::jlimit(-1.0f, 1.0f, scopeRight[(size_t) (start + i * 4)]);
        }
    }

   #if JUCE_MAC
    VisualEngine& FotosynthProcessor::visualEngine()
    {
        if (engine == nullptr)
        {
            engine = std::make_unique<VisualEngine>();
            // The engine is destroyed with this processor, before the values it reads.
            engine->setFrameSource([this] { return currentFrameInputs(); });
            engine->setAudioTap(&audioTap);
        }
        return *engine;
    }
   #endif

    void FotosynthProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
    {
        snapshot.sampleRate.store(sampleRate);
        snapshot.blockSize.store(samplesPerBlock);
        analyzer.prepare(sampleRate);
        audioTap.setSampleRate(sampleRate);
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

            scopeBuffer.push(buffer.getReadPointer(0),
                             numChannels > 1 ? buffer.getReadPointer(1) : nullptr,
                             numSamples);

            // Does nothing unless a recording is in progress.
            audioTap.push(buffer.getReadPointer(0),
                          numChannels > 1 ? buffer.getReadPointer(1) : nullptr,
                          numSamples, AudioTap::now());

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
                    snapshot.barIndex.store((std::int64_t) std::llround(barStart / barLength), relaxed);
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
        state.setProperty("customAspect", customAspect.load(), nullptr);
        state.setProperty("recordSize", recordSize.load(), nullptr);
        state.setProperty("recordRate", recordRate.load(), nullptr);
        state.setProperty("recordQuality", recordQuality.load(), nullptr);
        state.setProperty("showSettings", showSettings.load(), nullptr);
        state.setProperty("autoChangeEvery", autoChangeEvery.load(), nullptr);
        state.setProperty("autoChangeMode", autoChangeMode.load(), nullptr);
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
                editorWidth.store(juce::jlimit(480, 7680, (int) state.getProperty("editorWidth", 1040)));
                editorHeight.store(juce::jlimit(294, 4344, (int) state.getProperty("editorHeight", 706)));
                showAnalysis.store((bool) state.getProperty("showAnalysis", false));
                showControls.store((bool) state.getProperty("showControls", true));
                parameters.replaceState(state);
                presets.setCurrentName(state.getProperty("preset", "").toString());
                recordSize.store(juce::jlimit(0, numRecordSizes - 1, (int) state.getProperty("recordSize", 1)));
                recordRate.store(juce::jlimit(0, numRecordFrameRates - 1, (int) state.getProperty("recordRate", 0)));
                recordQuality.store(juce::jlimit(0.0f, 1.0f, (float) state.getProperty("recordQuality", defaultRecordQuality)));
                showSettings.store((bool) state.getProperty("showSettings", false));
                autoChangeEvery.store(juce::jlimit(0, numAutoChangeChoices - 1, (int) state.getProperty("autoChangeEvery", 0)));
                autoChangeMode.store(juce::jlimit(0, 2, (int) state.getProperty("autoChangeMode", 1)));
                customAspect.store(juce::jlimit(minCustomAspect, maxCustomAspect, (float) state.getProperty("customAspect", 1.5)));
            }
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new fotosynth::FotosynthProcessor();
}
