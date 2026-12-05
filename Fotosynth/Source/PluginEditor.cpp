/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#include "PluginEditor.h"
#include "Parameters.h"

namespace fotosynth
{
    namespace
    {
        constexpr int timerHz = 30;
        const juce::Colour panelColour { 0xff11121a };
        const juce::Colour trackColour { 0xff23252f };
        const juce::Colour textColour { 0xc0ffffff };
    }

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
                const auto relaxed = std::memory_order_relaxed;
                FrameInputs inputs;
                inputs.level = snapshot->level.load(relaxed);
                inputs.bass = snapshot->bass.load(relaxed);
                inputs.mid = snapshot->mid.load(relaxed);
                inputs.high = snapshot->high.load(relaxed);
                inputs.kicks = snapshot->kicks.load(relaxed);
                inputs.kickStrength = snapshot->kickStrength.load(relaxed);
                inputs.react = react->load(relaxed);
                inputs.brightness = brightness->load(relaxed);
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

        // Read the remembered size first: setting up resizing below already
        // triggers resized(), which must not overwrite it with a default.
        const int savedWidth = fotosynth.editorWidth.load();
        const int savedHeight = fotosynth.editorHeight.load();

        // Never larger than the screen, less some room for the host's own
        // window header: a window whose corner is off screen cannot be resized.
        const int minWidth = 480, minHeight = 270 + statusHeight + analysisHeight;
        int maxWidth = 7680, maxHeight = 4320 + statusHeight + analysisHeight;
        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto screen = display->userBounds.toNearestInt();
            maxWidth = juce::jmax(minWidth, screen.getWidth());
            maxHeight = juce::jmax(minHeight, screen.getHeight() - 140);
        }

        // Resizable, but with our own corner grip in place of JUCE's (see ResizeGrip).
        setResizable(true, false);
        addAndMakeVisible(resizeGrip);
        setResizeLimits(minWidth, minHeight, maxWidth, maxHeight);
        setSize(juce::jlimit(minWidth, maxWidth, savedWidth), juce::jlimit(minHeight, maxHeight, savedHeight));
        sizeIsLive = true;
        startTimerHz(timerHz);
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

    FotosynthEditor::ResizeGrip::ResizeGrip(FotosynthEditor& e) : editor(e)
    {
        setMouseCursor(juce::MouseCursor::BottomRightCornerResizeCursor);
    }

    void FotosynthEditor::ResizeGrip::paint(juce::Graphics& g)
    {
        g.setColour(textColour.withAlpha(0.5f));
        const float w = (float) getWidth(), h = (float) getHeight();
        for (float inset : { 5.0f, 9.0f, 13.0f })
            g.drawLine(w - inset, h - 3.0f, w - 3.0f, h - inset, 1.0f);
    }

    void FotosynthEditor::ResizeGrip::mouseDown(const juce::MouseEvent&)
    {
        // Positions come straight from the system's global mouse location,
        // never from this window's own coordinates: a host such as Logic moves
        // and resizes the window a moment after we ask, and positions measured
        // inside a window that is still catching up make the size jump.
        startMouse = juce::Desktop::getMousePosition();
        startWidth = editor.getWidth();
        startHeight = editor.getHeight();
    }

    void FotosynthEditor::ResizeGrip::mouseDrag(const juce::MouseEvent&)
    {
        const auto delta = juce::Desktop::getMousePosition() - startMouse;
        int width = startWidth + delta.x, height = startHeight + delta.y;
        if (auto* limits = editor.getConstrainer())
        {
            width = juce::jlimit(limits->getMinimumWidth(), limits->getMaximumWidth(), width);
            height = juce::jlimit(limits->getMinimumHeight(), limits->getMaximumHeight(), height);
        }
        if (width != editor.getWidth() || height != editor.getHeight())
            editor.setSize(width, height);
    }

    juce::Rectangle<int> FotosynthEditor::statusArea() const
    {
        return getLocalBounds().removeFromBottom(statusHeight);
    }

    juce::Rectangle<int> FotosynthEditor::analysisArea() const
    {
        if (! fotosynth.showAnalysis.load())
            return {};
        return getLocalBounds().withTrimmedBottom(statusHeight).removeFromBottom(analysisHeight);
    }

    juce::Rectangle<int> FotosynthEditor::pictureArea() const
    {
        return getLocalBounds().withTrimmedBottom(statusHeight + analysisArea().getHeight());
    }

    void FotosynthEditor::layoutPicture()
    {
       #if JUCE_MAC
        metalHost.setBounds(pictureArea());
       #endif
    }

    void FotosynthEditor::resized()
    {
        layoutPicture();
        resizeGrip.setBounds(getLocalBounds().removeFromBottom(statusHeight).removeFromRight(statusHeight));
        if (! sizeIsLive)
            return;
        fotosynth.editorWidth.store(getWidth());
        fotosynth.editorHeight.store(getHeight());
    }

    void FotosynthEditor::mouseUp(const juce::MouseEvent& event)
    {
        // Clicking the status line shows or hides the analysis strip.
        if (statusArea().contains(event.getPosition()))
        {
            fotosynth.showAnalysis.store(! fotosynth.showAnalysis.load());
            layoutPicture();
            repaint();
        }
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

        if (auto analysis = analysisArea(); ! analysis.isEmpty())
            paintAnalysis(g, analysis);

        const auto status = statusArea();
        g.setColour(panelColour);
        g.fillRect(status);
        g.setColour(textColour);
        g.setFont(juce::FontOptions(12.0f));
        // The toggle sits at the right, clear of the resize corner.
        auto textArea = status.reduced(8, 0).withTrimmedRight(18);
        const juce::String toggle = fotosynth.showAnalysis.load() ? "hide analysis" : "show analysis";
        g.drawText(toggle, textArea.removeFromRight(96), juce::Justification::centredRight);
        g.drawText(statusText, textArea, juce::Justification::centredLeft, true);
    }

    void FotosynthEditor::paintAnalysis(juce::Graphics& g, juce::Rectangle<int> area)
    {
        const auto& snapshot = fotosynth.snapshot;
        const auto relaxed = std::memory_order_relaxed;

        g.setColour(juce::Colour(0xff0b0c12));
        g.fillRect(area);
        g.setFont(juce::FontOptions(11.0f));

        auto content = area.reduced(10, 8);
        const int rowHeight = content.getHeight() / 4;

        // Left half: one meter per row.
        auto meters = content.removeFromLeft(content.getWidth() / 2).withTrimmedRight(16);
        const auto meter = [&g, &meters, rowHeight](const juce::String& label, float value, juce::Colour colour)
        {
            auto row = meters.removeFromTop(rowHeight).reduced(0, 3);
            g.setColour(textColour);
            g.drawText(label, row.removeFromLeft(44), juce::Justification::centredLeft);
            g.setColour(trackColour);
            g.fillRect(row);
            g.setColour(colour);
            g.fillRect(row.withWidth(juce::roundToInt((float) row.getWidth() * juce::jlimit(0.0f, 1.0f, value))));
        };
        meter("level", snapshot.level.load(relaxed), juce::Colour(0xffb8c0cc));
        meter("bass", snapshot.bass.load(relaxed), juce::Colour(0xffe8703a));
        meter("mid", snapshot.mid.load(relaxed), juce::Colour(0xff3fb6a8));
        meter("high", snapshot.high.load(relaxed), juce::Colour(0xff7aa8f0));

        // Right half: hit lamps, then the host's beat and bar position.
        auto lamps = content.removeFromTop(rowHeight * 2);
        const auto lamp = [&g, &lamps](const juce::String& label, float brightness, juce::Colour colour)
        {
            auto cell = lamps.removeFromLeft(110);
            auto dot = cell.removeFromLeft(cell.getHeight()).reduced(7).toFloat();
            g.setColour(trackColour);
            g.fillEllipse(dot);
            g.setColour(colour.withAlpha(juce::jlimit(0.0f, 1.0f, brightness)));
            g.fillEllipse(dot);
            g.setColour(textColour);
            g.drawText(label, cell, juce::Justification::centredLeft);
        };
        lamp("kick " + juce::String(snapshot.kicks.load(relaxed)), kickLamp, juce::Colour(0xffe8703a));
        lamp("accent " + juce::String(snapshot.accents.load(relaxed)), accentLamp, juce::Colour(0xfff2d15c));

        // Why the latest hit was or was not an accent, for tuning the detector.
        static const char* const reasons[] = { "no accent", "accent: after a rest", "accent: loudest recent hit" };
        const int reason = juce::jlimit(0, 2, snapshot.lastAccentReason.load(relaxed));
        g.setColour(textColour.withAlpha(0.6f));
        g.drawText("last hit: " + juce::String(snapshot.lastGapSeconds.load(relaxed), 2) + " s after the one before, " + reasons[reason],
                   lamps, juce::Justification::centredLeft, true);

        const bool timeline = snapshot.hasTimeline.load(relaxed);
        const auto phase = [&g, &content, rowHeight, timeline](const juce::String& label, float value, int divisions)
        {
            auto row = content.removeFromTop(rowHeight).reduced(0, 3);
            g.setColour(textColour.withAlpha(timeline ? 0.75f : 0.35f));
            g.drawText(label, row.removeFromLeft(44), juce::Justification::centredLeft);
            g.setColour(trackColour);
            g.fillRect(row);
            if (! timeline)
                return;
            g.setColour(juce::Colour(0xff9a8cf0));
            g.fillRect(row.withWidth(juce::roundToInt((float) row.getWidth() * juce::jlimit(0.0f, 1.0f, value))));
            g.setColour(juce::Colour(0xff0b0c12));
            for (int i = 1; i < divisions; ++i)
                g.fillRect(row.getX() + row.getWidth() * i / divisions, row.getY(), 1, row.getHeight());
        };
        phase("beat", snapshot.beatPhase.load(relaxed), 1);
        phase("bar", snapshot.barPhase.load(relaxed), snapshot.beatsPerBar.load(relaxed));
    }

    void FotosynthEditor::updateStatusText()
    {
        const auto& snapshot = fotosynth.snapshot;
        const auto relaxed = std::memory_order_relaxed;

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

        if (ticksSinceAudio > timerHz)
        {
            text << "  |  waiting for audio";
        }
        else
        {
            text << "  |  level " << juce::String(snapshot.level.load(relaxed), 2)
                 << "  " << juce::String(snapshot.sampleRate.load() / 1000.0, 1) << " kHz";
            const float bpm = snapshot.bpm.load(relaxed);
            if (bpm > 0.0f)
                text << "  " << juce::String(bpm, 1) << " bpm"
                     << (snapshot.playing.load(relaxed) ? " playing" : " stopped");
        }

        if (text != statusText)
        {
            statusText = text;
            repaint(statusArea());
        }
    }

    void FotosynthEditor::timerCallback()
    {
        const auto& snapshot = fotosynth.snapshot;
        const auto relaxed = std::memory_order_relaxed;

        const auto blocks = snapshot.blocks.load(relaxed);
        ticksSinceAudio = blocks != lastBlocks ? 0 : ticksSinceAudio + 1;
        lastBlocks = blocks;

        const auto kicks = snapshot.kicks.load(relaxed);
        const auto accents = snapshot.accents.load(relaxed);
        if (haveCounts && kicks != lastKicks)
            kickLamp = 1.0f;
        if (haveCounts && accents != lastAccents)
            accentLamp = 1.0f;
        lastKicks = kicks;
        lastAccents = accents;
        haveCounts = true;
        kickLamp *= 0.75f;
        accentLamp *= 0.85f;

        // The status text changes slowly; the analysis strip is live.
        if (++tick % 3 == 0)
            updateStatusText();
        if (fotosynth.showAnalysis.load())
            repaint(analysisArea());
    }
}
