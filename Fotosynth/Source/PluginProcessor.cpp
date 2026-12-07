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
       #if JUCE_MAC
        finishExport("the plugin was removed");
       #endif
    }

    void FotosynthProcessor::onMessageThread(std::function<void()> work)
    {
        auto* messages = juce::MessageManager::getInstanceWithoutCreating();
        if (messages == nullptr || messages->isThisTheMessageThread())
        {
            work();
            return;
        }
        // Wait for it, but not for ever: a host may be holding its main
        // thread until the bounce is done.
        auto done = std::make_shared<juce::WaitableEvent>();
        juce::MessageManager::callAsync([task = std::move(work), done] { task(); done->signal(); });
        done->wait(1500);
    }

    void FotosynthProcessor::autoChangeNow()
    {
        const bool keep = autoChangeKeepScene.load();
        const int scene = keep ? juce::roundToInt(lookValues[8]->load()) : -1;
        switch (autoChangeMode.load())
        {
            case 0:  presets.loadNext(scene); break;
            case 2:  presets.randomize(keep); break;
            default: presets.loadShuffled(scene); break;
        }
    }

    /// Which stretch of the song the host is in, counted in stretches of `halfBars` half bars.
    std::int64_t FotosynthProcessor::autoChangeSlot(int halfBars) const
    {
        const std::int64_t half = snapshot.halfBarIndex.load(std::memory_order_relaxed);
        return half >= 0 ? half / halfBars : -((-half + halfBars - 1) / halfBars);
    }

    void FotosynthProcessor::timerCallback()
    {
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        const double dt = lastTimerTime > 0.0 ? juce::jlimit(0.0, 1.0, now - lastTimerTime) : 0.0;
        lastTimerTime = now;

       #if JUCE_MAC
        if (exportActive.load())
        {
            // The bounce is over when the host leaves its offline mode, or
            // simply stops sending audio.
            if (exportHasStopped())
                finishExport(isNonRealtime() ? "the host sent no audio for two seconds" : "the host left its offline mode", true);
            haveChangeSlot = false;
            freeRunSeconds = 0.0;
            return; // an export changes looks itself, by the song's own bars
        }
        if (exportArmed.load())
            planExport();
       #endif

        const int bars = autoChangeHalfBars[juce::jlimit(0, numAutoChangeChoices - 1, autoChangeEvery.load())]; // in half bars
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
            const std::int64_t slot = autoChangeSlot(bars);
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
            if (freeRunSeconds >= barSeconds * bars * 0.5)
            {
                freeRunSeconds = 0.0;
                autoChangeNow();
            }
            haveChangeSlot = false;
        }
    }

    FrameInputs FotosynthProcessor::currentFrameInputs(float exportFrameSeconds)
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
            fillAudioData(inputs, exportFrameSeconds);
        return inputs;
    }

    void FotosynthProcessor::fillAudioData(FrameInputs& inputs, float exportFrameSeconds)
    {
        const std::lock_guard<std::mutex> guard(audioDataLock);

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
        if (exportFrameSeconds > 0.0f)
        {
            // An export moves the spectrum on by its own frames, not by the clock.
            spectrum.process(scopeMono.data(), exportFrameSeconds);
            lastSpectrumTime = 0.0;
        }
        else
        {
            bool exporting = false;
           #if JUCE_MAC
            exporting = exportActive.load();
           #endif
            // While an export runs the screen only looks at the spectrum; the export moves it.
            if (! exporting)
            {
                const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
                const float dt = lastSpectrumTime > 0.0 ? (float) juce::jlimit(0.0, 0.25, now - lastSpectrumTime) : 1.0f / 60.0f;
                lastSpectrumTime = now;
                spectrum.process(scopeMono.data(), dt);
            }
        }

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
       #if JUCE_MAC
        if (exportActive.load() || exportArmed.load())
            BounceExport::log("NOTE  the host prepared the plugin again: sample rate " + std::to_string(sampleRate)
                              + ", block " + std::to_string(samplesPerBlock) + ", offline " + std::to_string((int) isNonRealtime()));
       #endif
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

       #if JUCE_MAC
        // Only an offline bounce with an export armed takes this path.
        if (isNonRealtime() && numChannels > 0 && numSamples > 0
            && (exportArmed.load(std::memory_order_relaxed) || exportActive.load(std::memory_order_relaxed))
            && processForExport(buffer, numChannels))
            return;
       #endif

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

            publishReading();
        }

        readHostTimeline();
        snapshot.blocks.fetch_add(1, std::memory_order_relaxed);
    }

    void FotosynthProcessor::publishReading()
    {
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

   #if JUCE_MAC
    void FotosynthProcessor::planExport()
    {
        // The file takes the picture's shape: the Frame setting, or with
        // Frame set to Window, the shape of the picture now on screen.
        const auto relaxed = std::memory_order_relaxed;
        const int shape = juce::jlimit(0, numFrameShapes - 1, juce::roundToInt(lookValues[10]->load(relaxed)));
        double aspect = frameShapes[shape].aspect;
        if (aspect < 0.0)
            aspect = juce::jlimit(minCustomAspect, maxCustomAspect, customAspect.load(relaxed));
        if (aspect == 0.0)
        {
            aspect = 16.0 / 9.0;
            if (engine != nullptr)
            {
                const auto stats = engine->stats();
                if (stats.pixelWidth > 0 && stats.pixelHeight > 0)
                    aspect = (double) stats.pixelWidth / (double) stats.pixelHeight;
            }
        }
        int width = 0, height = 0;
        recordDimensions(aspect, recordLongEdges[juce::jlimit(0, numRecordSizes - 1, recordSize.load())], width, height);
        planWidth.store(width);
        planHeight.store(height);
        planRate.store(recordFrameRates[juce::jlimit(0, numRecordFrameRates - 1, recordRate.load())]);
    }

    void FotosynthProcessor::setBounceExportArmed(bool shouldBeArmed)
    {
        if (shouldBeArmed)
            planExport();
        exportArmed.store(shouldBeArmed);
    }

    FotosynthProcessor::BounceStatus FotosynthProcessor::bounceStatus() const
    {
        BounceStatus status;
        status.available = wrapperType != wrapperType_Standalone;
        status.armed = exportArmed.load();
        status.active = exportActive.load();
        status.seconds = exportSeconds.load();
        const std::lock_guard<std::mutex> guard(bounceReport->lock);
        status.message = bounceReport->message;
        status.messageNumber = bounceReport->messageNumber;
        status.hasFile = bounceReport->path.isNotEmpty();
        return status;
    }

    void FotosynthProcessor::revealLastBounce()
    {
        juce::String path;
        {
            const std::lock_guard<std::mutex> guard(bounceReport->lock);
            path = bounceReport->path;
        }
        BounceExport::revealInFinder(path.toStdString());
    }

    bool FotosynthProcessor::exportHasStopped() const
    {
        return ! isNonRealtime() || AudioTap::now() - lastExportBlockTime.load() > 2.0;
    }

    void FotosynthProcessor::finishExport(const char* why, bool onlyIfStopped)
    {
        const std::lock_guard<std::mutex> guard(exportLock);

        // Waiting for the lock may have meant waiting for the bounce to hand
        // over a block: look again before closing the file under it.
        if (onlyIfStopped && ! exportHasStopped())
            return;
        finishExportLocked(why);
    }

    void FotosynthProcessor::finishExportLocked(const char* why)
    {

        if (! exporter.isRunning())
        {
            exportActive.store(false);
            return;
        }

        const long long missing = exporter.picturesMissing();
        const double length = exporter.seconds();
        // The report outlives this plugin if the host removes it before the file is closed.
        exporter.finish(why, [report = bounceReport, missing, length](std::string path, std::string error)
        {
            const std::lock_guard<std::mutex> reportGuard(report->lock);
            if (path.empty())
            {
                report->message = "Export failed: " + juce::String(error);
            }
            else
            {
                const int total = (int) std::lround(length);
                report->path = juce::String(path);
                report->message = "Exported " + juce::String(total / 60) + ":" + juce::String(total % 60).paddedLeft('0', 2)
                                + " with the bounce to " + juce::File(report->path).getParentDirectory().getFullPathName()
                                      .replace(juce::File::getSpecialLocation(juce::File::userHomeDirectory).getFullPathName(), "~");
                if (missing > 0)
                    report->message << " (" << juce::String(missing) << " frames are missing)";
            }
            ++report->messageNumber;
        });
        exportActive.store(false);
        exportArmed.store(false); // one bounce, one file
    }

    bool FotosynthProcessor::processForExport(juce::AudioBuffer<float>& buffer, int numChannels)
    {
        const std::lock_guard<std::mutex> guard(exportLock);
        const int numSamples = buffer.getNumSamples();
        if (exporter.isRunning())
            lastExportBlockTime.store(AudioTap::now());

        if (! exporter.isRunning())
        {
            if (! exportArmed.load())
                return false;

            BounceExport::Settings settings;
            settings.width = planWidth.load();
            settings.height = planHeight.load();
            settings.framesPerSecond = planRate.load();
            settings.quality = recordQuality.load();
            settings.sampleRate = getSampleRate();
            settings.path = BounceExport::newFilePath();
            const float frameSeconds = 1.0f / (float) settings.framesPerSecond;

            std::string error;
            if (! exporter.begin(settings, [this, frameSeconds] { return currentFrameInputs(frameSeconds); }, error))
            {
                const std::lock_guard<std::mutex> reportGuard(bounceReport->lock);
                bounceReport->message = "Export failed: " + juce::String(error);
                ++bounceReport->messageNumber;
                exportArmed.store(false);
                return false;
            }
            exportHaveSlot = false;
            exportFreeSamples = 0.0;
            // The time of the newest block must be fresh before anyone is told
            // an export is running, or it would look long stopped.
            lastExportBlockTime.store(AudioTap::now());
            exportActive.store(true);
        }

        // Auto-change, by the song's own bars rather than the clock.
        readHostTimeline();
        const auto relaxed = std::memory_order_relaxed;
        const int bars = autoChangeHalfBars[juce::jlimit(0, numAutoChangeChoices - 1, autoChangeEvery.load())]; // in half bars
        if (bars > 0)
        {
            bool change = false;
            if (snapshot.hasTimeline.load(relaxed))
            {
                const std::int64_t slot = autoChangeSlot(bars);
                change = exportHaveSlot && slot != exportSlot;
                exportSlot = slot;
                exportHaveSlot = true;
                exportFreeSamples = 0.0;
            }
            else
            {
                const float bpm = snapshot.bpm.load(relaxed);
                const double barSeconds = 240.0 / (bpm >= 30.0f ? (double) bpm : 120.0);
                exportFreeSamples += numSamples;
                if (exportFreeSamples >= barSeconds * bars * 0.5 * getSampleRate())
                {
                    exportFreeSamples = 0.0;
                    change = true;
                }
                exportHaveSlot = false;
            }
            if (change)
                onMessageThread([this] { autoChangeNow(); });
        }

        // The audio goes through in pieces that end where a picture is due,
        // so each picture is drawn from exactly what the song has played by then.
        const float* left = buffer.getReadPointer(0);
        const float* right = numChannels > 1 ? buffer.getReadPointer(1) : nullptr;
        int offset = 0;
        while (offset < numSamples)
        {
            exporter.drawDuePictures();
            const int piece = juce::jmin(numSamples - offset, juce::jmax(1, exporter.samplesUntilNextPicture()));
            analyzer.process(left + offset, right != nullptr ? right + offset : nullptr, piece);
            scopeBuffer.push(left + offset, right != nullptr ? right + offset : nullptr, piece);
            publishReading();
            exporter.addAudio(left + offset, right != nullptr ? right + offset : nullptr, piece);
            offset += piece;
        }

        exportSeconds.store((float) exporter.seconds(), relaxed);
        lastExportBlockTime.store(AudioTap::now());

        // If the file writer has given up, say so now rather than carry on to the end of the song.
        if (exporter.hasFailed())
            finishExportLocked("the file writer failed");

        snapshot.blocks.fetch_add(1, relaxed);
        return true;
    }
   #else
    void FotosynthProcessor::setBounceExportArmed(bool) {}
    FotosynthProcessor::BounceStatus FotosynthProcessor::bounceStatus() const { return {}; }
    void FotosynthProcessor::revealLastBounce() {}
   #endif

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
                    snapshot.halfBarIndex.store((std::int64_t) std::llround(barStart / barLength) * 2 + (inBar >= 0.5 ? 1 : 0), relaxed);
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
        // Saved as a length in half bars, so the list of choices can change without moving anyone's setting.
        state.setProperty("autoChangeHalfBars", autoChangeHalfBars[juce::jlimit(0, numAutoChangeChoices - 1, autoChangeEvery.load())], nullptr);
        state.setProperty("autoChangeKeepScene", autoChangeKeepScene.load(), nullptr);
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
                editorHeight.store(juce::jlimit(294, 4344, (int) state.getProperty("editorHeight", 729)));
                showAnalysis.store((bool) state.getProperty("showAnalysis", false));
                showControls.store((bool) state.getProperty("showControls", true));
                parameters.replaceState(state);
                presets.setCurrentName(state.getProperty("preset", "").toString());
                recordSize.store(juce::jlimit(0, numRecordSizes - 1, (int) state.getProperty("recordSize", 1)));
                recordRate.store(juce::jlimit(0, numRecordFrameRates - 1, (int) state.getProperty("recordRate", 0)));
                recordQuality.store(juce::jlimit(0.0f, 1.0f, (float) state.getProperty("recordQuality", defaultRecordQuality)));
                showSettings.store((bool) state.getProperty("showSettings", false));
                {
                    // Sessions from before 0.20 saved an index into Off, 4, 8, 16 and 32 bars.
                    static const int oldHalfBars[] = { 0, 8, 16, 32, 32 };
                    int halfBars = state.hasProperty("autoChangeHalfBars")
                        ? (int) state.getProperty("autoChangeHalfBars")
                        : oldHalfBars[juce::jlimit(0, 4, (int) state.getProperty("autoChangeEvery", 0))];
                    int choice = 0;
                    for (int i = 0; i < numAutoChangeChoices; ++i)
                        if (autoChangeHalfBars[i] <= halfBars)
                            choice = i;
                    autoChangeEvery.store(choice);
                    autoChangeKeepScene.store((bool) state.getProperty("autoChangeKeepScene", false));
                }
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
