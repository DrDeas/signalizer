/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#include "PluginEditor.h"
#include "Parameters.h"

namespace fotosynth
{
    FotosynthEditor::FotosynthEditor(FotosynthProcessor& p)
        : AudioProcessorEditor(&p), fotosynth(p)
    {
        reactValue = fotosynth.parameters.getRawParameterValue(ParamID::react);
        brightnessValue = fotosynth.parameters.getRawParameterValue(ParamID::brightness);

        setOpaque(true);

       #if JUCE_MAC
        metalView = std::make_unique<MetalView>();
        if (metalView->isAvailable())
        {
            // The view reads these atomics on the main thread, once a frame.
            // It is stopped in the destructor before any of them go away.
            auto* snapshot = &fotosynth.snapshot;
            auto* react = reactValue;
            auto* brightness = brightnessValue;
            metalView->setFrameSource([snapshot, react, brightness]
            {
                FrameInputs inputs;
                inputs.level = snapshot->level.load(std::memory_order_relaxed);
                inputs.react = react->load(std::memory_order_relaxed);
                inputs.brightness = brightness->load(std::memory_order_relaxed);
                return inputs;
            });
            metalHost.setView(metalView->nativeView());
            addAndMakeVisible(metalHost);
            rendererNote = "Metal: " + juce::String(metalView->deviceName());
        }
        else
        {
            rendererNote = "Metal unavailable: " + juce::String(metalView->error());
        }
       #else
        rendererNote = "No renderer on this platform yet (the Metal renderer is macOS only)";
       #endif

        setResizable(true, true);
        setResizeLimits(480, 270 + statusHeight, 7680, 4320 + statusHeight);
        setSize(fotosynth.editorWidth.load(), fotosynth.editorHeight.load());
        startTimerHz(10);
    }

    FotosynthEditor::~FotosynthEditor()
    {
        stopTimer();
       #if JUCE_MAC
        // Stop drawing and detach the native view before anything it reads is destroyed.
        if (metalView != nullptr)
            metalView->stop();
        metalHost.setView(nullptr);
        metalView.reset();
       #endif
    }

    juce::Rectangle<int> FotosynthEditor::pictureArea() const
    {
        return getLocalBounds().withTrimmedBottom(statusHeight);
    }

    void FotosynthEditor::paint(juce::Graphics& g)
    {
        g.fillAll(juce::Colour(0xff07070c));

        bool showFallback = true;
       #if JUCE_MAC
        showFallback = metalView == nullptr || ! metalView->isAvailable();
       #endif
        if (showFallback)
        {
            g.setColour(juce::Colours::white.withAlpha(0.7f));
            g.setFont(juce::FontOptions(15.0f));
            g.drawFittedText(rendererNote, pictureArea().reduced(20), juce::Justification::centred, 3);
        }

        auto status = getLocalBounds().removeFromBottom(statusHeight);
        g.setColour(juce::Colour(0xff11121a));
        g.fillRect(status);
        g.setColour(juce::Colours::white.withAlpha(0.75f));
        g.setFont(juce::FontOptions(12.0f));
        g.drawText(statusText, status.reduced(8, 0), juce::Justification::centredLeft, true);
    }

    void FotosynthEditor::resized()
    {
       #if JUCE_MAC
        metalHost.setBounds(pictureArea());
       #endif
        fotosynth.editorWidth.store(getWidth());
        fotosynth.editorHeight.store(getHeight());
    }

    void FotosynthEditor::timerCallback()
    {
        const auto& snapshot = fotosynth.snapshot;

        const auto blocks = snapshot.blocks.load(std::memory_order_relaxed);
        ticksSinceAudio = blocks != lastBlocks ? 0 : ticksSinceAudio + 1;
        lastBlocks = blocks;

        juce::String text;
        text << "Fotosynth " << FOTOSYNTH_VERSION_STRING << "  |  " << rendererNote;

       #if JUCE_MAC
        if (metalView != nullptr && metalView->isAvailable())
        {
            const auto stats = metalView->stats();
            text << "  |  " << juce::String(stats.framesPerSecond, 1) << " fps  "
                 << stats.pixelWidth << "x" << stats.pixelHeight;
        }
       #endif

        if (ticksSinceAudio > 10)
        {
            text << "  |  waiting for audio";
        }
        else
        {
            text << "  |  level " << juce::String(snapshot.level.load(std::memory_order_relaxed), 2)
                 << "  " << juce::String(snapshot.sampleRate.load() / 1000.0, 1) << " kHz";
            const float bpm = snapshot.bpm.load(std::memory_order_relaxed);
            if (bpm > 0.0f)
                text << "  " << juce::String(bpm, 1) << " bpm"
                     << (snapshot.playing.load(std::memory_order_relaxed) ? " playing" : " stopped");
        }

        if (text != statusText)
        {
            statusText = text;
            repaint(getLocalBounds().removeFromBottom(statusHeight));
        }
    }
}
