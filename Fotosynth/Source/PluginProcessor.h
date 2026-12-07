/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#pragma once

#include <atomic>
#include <juce_audio_processors/juce_audio_processors.h>
#include "Analysis/Analyzer.h"
#include "Analysis/Spectrum.h"
#include "Presets/PresetManager.h"
#include "Recording/AudioTap.h"
#include "Recording/RecordingSettings.h"
#include "Render/FrameInputs.h"

#if JUCE_MAC
 #include "Recording/BounceExport.h"
 #include "Render/VisualEngine.h"
#endif

#include <mutex>

namespace fotosynth
{
    /// What the audio thread publishes for the picture. Every field is a
    /// lock-free atomic: the audio thread only writes, the UI only reads.
    struct AudioSnapshot
    {
        std::atomic<float> level { 0.0f };       ///< smoothed peak, 0..1
        std::atomic<float> bass { 0.0f }, mid { 0.0f }, high { 0.0f }; ///< band envelopes, 0..1
        std::atomic<std::uint32_t> kicks { 0 };   ///< counts low-band hits
        std::atomic<std::uint32_t> accents { 0 }; ///< counts strong hits and hits after a rest
        std::atomic<float> kickStrength { 0.0f };
        std::atomic<float> lastGapSeconds { 0.0f };
        std::atomic<int> lastAccentReason { 0 };

        std::atomic<float> bpm { 0.0f };         ///< host tempo, 0 when unknown
        std::atomic<bool> playing { false };     ///< host transport state
        std::atomic<bool> hasTimeline { false }; ///< true when the host reports bar and beat position
        std::atomic<float> beatPhase { 0.0f };   ///< 0..1 through the current beat
        std::atomic<float> barPhase { 0.0f };    ///< 0..1 through the current bar
        std::atomic<int> beatsPerBar { 4 };
        std::atomic<std::int64_t> barIndex { 0 }; ///< the number of the current bar, while the host reports one
        std::atomic<std::int64_t> halfBarIndex { 0 }; ///< the same in half bars: twice barIndex, plus one in a bar's second half
        std::atomic<double> sampleRate { 0.0 };
        std::atomic<int> blockSize { 0 };
        std::atomic<std::uint32_t> blocks { 0 }; ///< counts processed blocks
    };

    class FotosynthProcessor final : public juce::AudioProcessor,
                                     private juce::Timer
    {
    public:
        FotosynthProcessor();
        ~FotosynthProcessor() override;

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
        PresetManager presets { parameters };
        AudioSnapshot snapshot;

        /// Editor size, kept here so it survives closing the window and is
        /// saved with the session.
        std::atomic<int> editorWidth { 1040 }, editorHeight { 729 };
        std::atomic<bool> showAnalysis { false };
        std::atomic<bool> showControls { true };

        /// The Custom frame's width over height. Saved with the session.
        std::atomic<float> customAspect { 1.5f };

        /// Recording size: 0 is 1080p, 1 is 1440p, 2 is 4K. Saved with the session.
        std::atomic<int> recordSize { 1 };

        /// Recording frame rate (an index into recordFrameRates) and quality (0 to 1).
        std::atomic<int> recordRate { 0 };
        std::atomic<float> recordQuality { defaultRecordQuality };

        std::atomic<bool> showSettings { false };

        /// Auto-change: a new look every so often. `autoChangeEvery` is an
        /// index into autoChangeHalfBars (0 is off), whose lengths are in half
        /// bars; `autoChangeMode` is 0 for the presets in order, 1 for the
        /// presets shuffled, 2 for Randomize. With `autoChangeKeepScene` the
        /// scene stays as it is: only that scene's presets are used, or only
        /// the other settings are randomized.
        static constexpr int autoChangeHalfBars[] = { 0, 1, 2, 8, 16, 32 };
        static constexpr const char* const autoChangeNames[] = { "Off", "Every 1/2 bar", "Every 1 bar", "Every 4 bars", "Every 8 bars", "Every 16 bars" };
        static constexpr int numAutoChangeChoices = 6;
        std::atomic<int> autoChangeEvery { 0 };
        std::atomic<bool> autoChangeKeepScene { false };
        std::atomic<int> autoChangeMode { 1 };

        /// Everything the picture needs for one frame. Called by the picture
        /// on screen (message thread) with no argument, and by a bounce export
        /// with the length of one of its frames in seconds.
        FrameInputs currentFrameInputs(float exportFrameSeconds = 0.0f);

        /// Export with the bounce: once armed, the next time the host bounces
        /// offline a video of the picture is written beside it, drawn frame
        /// by frame from the bounce's own audio. Message thread.
        struct BounceStatus
        {
            bool available = false; ///< false in the standalone app and off the Mac
            bool armed = false;
            bool active = false;
            double seconds = 0.0;   ///< length of the song exported so far
            juce::String message;   ///< how the last export ended
            int messageNumber = 0;  ///< goes up with each new message
            bool hasFile = false;
        };
        void setBounceExportArmed(bool shouldBeArmed);
        BounceStatus bounceStatus() const;
        void revealLastBounce();

       #if JUCE_MAC
        /// The picture and its windows, made on first use. It outlives the
        /// editor, so the output window keeps running when the editor closes.
        /// Message thread only.
        VisualEngine& visualEngine();
       #endif

    private:
        void readHostTimeline();
        void timerCallback() override;
        void autoChangeNow();
        std::int64_t autoChangeSlot(int halfBars) const;

        void publishReading();
        static void onMessageThread(std::function<void()>);

       #if JUCE_MAC
        bool processForExport(juce::AudioBuffer<float>&, int numChannels);
        void finishExport(const char* why, bool onlyIfStopped = false);
        void finishExportLocked(const char* why);
        bool exportHasStopped() const;
        void planExport();

        // The export. The lock is only ever taken off the real-time path:
        // by an offline bounce, and by the message thread.
        std::mutex exportLock;
        BounceExport exporter;
        std::atomic<bool> exportArmed { false }, exportActive { false };
        std::atomic<float> exportSeconds { 0.0f };
        std::atomic<double> lastExportBlockTime { 0.0 };
        std::atomic<int> planWidth { 1920 }, planHeight { 1080 }, planRate { 60 };
        std::int64_t exportSlot = 0;
        bool exportHaveSlot = false;
        double exportFreeSamples = 0.0;

        struct BounceReport
        {
            std::mutex lock;
            juce::String message, path;
            int messageNumber = 0;
        };
        std::shared_ptr<BounceReport> bounceReport { std::make_shared<BounceReport>() };
       #endif

        std::mutex audioDataLock; ///< the spectrum is read by the screen and by an export

        // Auto-change, on the message thread.
        std::int64_t lastChangeSlot = 0;
        bool haveChangeSlot = false;
        double freeRunSeconds = 0.0;
        double lastTimerTime = 0.0;

        Analyzer analyzer;
        AudioTap audioTap; ///< carries audio to the recorder
        ScopeBuffer scopeBuffer; ///< the newest audio, for scenes that draw it

        // Message thread: the spectrum, worked out only while a scene shows it.
        void fillAudioData(FrameInputs&, float exportFrameSeconds);
        SpectrumAnalyzer spectrum;
        std::vector<float> scopeLeft, scopeRight, scopeMono;
        double spectrumRate = 0.0;
        double lastSpectrumTime = 0.0;

        std::atomic<float>* lookValues[11] = {};

       #if JUCE_MAC
        std::unique_ptr<VisualEngine> engine;
       #endif

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FotosynthProcessor)
    };
}
