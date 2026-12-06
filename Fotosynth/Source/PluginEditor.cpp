/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#include "PluginEditor.h"
#include "Parameters.h"
#include "Recording/RecordingSettings.h"
#include "Render/Frames.h"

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
        : AudioProcessorEditor(&p), fotosynth(p), controls(p.parameters, p.presets), settings(p.parameters, p)
    {

        setOpaque(true);

       #if JUCE_MAC
        auto& engine = fotosynth.visualEngine();
        if (engine.isAvailable())
        {
            nativeView = engine.createView();
            metalHost.setView(nativeView);
            addAndMakeVisible(metalHost);
            rendererNote = "Metal: " + juce::String(engine.deviceName());

            controls.onOutputClicked = [this]
            {
                auto& e = fotosynth.visualEngine();
                e.setOutputWindowVisible(! e.isOutputWindowVisible(), "Fotosynth Output");
            };
            controls.isOutputShowing = [this] { return fotosynth.visualEngine().isOutputWindowVisible(); };

            controls.onRecordClicked = [this]
            {
                auto& e = fotosynth.visualEngine();
                if (e.recordingStatus().recording)
                {
                    e.stopRecording();
                }
                else
                {
                    std::string error;
                    // A failure shows through recordingStatus().message.
                    e.startRecording(recordLongEdges[juce::jlimit(0, numRecordSizes - 1, fotosynth.recordSize.load())],
                                     recordFrameRates[juce::jlimit(0, numRecordFrameRates - 1, fotosynth.recordRate.load())],
                                     fotosynth.recordQuality.load(), error);
                }
            };
            // The message line and the Show button serve the newest file,
            // whether a recording made it or an export with the bounce.
            shownBounceMessage = fotosynth.bounceStatus().messageNumber;
            controls.onShowRecording = [this]
            {
                if (newestMessageIsBounce)
                    fotosynth.revealLastBounce();
                else
                    fotosynth.visualEngine().revealLastRecording();
            };
            controls.recordingState = [this]
            {
                const auto status = fotosynth.visualEngine().recordingStatus();
                const auto bounce = fotosynth.bounceStatus();
                const juce::String takeMessage(status.message);
                if (bounce.messageNumber != shownBounceMessage)
                {
                    shownBounceMessage = bounce.messageNumber;
                    newestMessageIsBounce = true;
                }
                else if (takeMessage != shownTakeMessage)
                {
                    newestMessageIsBounce = false;
                }
                shownTakeMessage = takeMessage;

                ControlsStrip::Recording state;
                state.active = status.recording;
                state.seconds = status.seconds;
                state.message = newestMessageIsBounce ? bounce.message : takeMessage;
                state.hasFile = newestMessageIsBounce ? bounce.hasFile : status.hasFile;
                return state;
            };
        }
        else
        {
            rendererNote = "Metal unavailable: " + juce::String(engine.error());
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
        const int minWidth = 900, minHeight = 270 + statusHeight + analysisHeight + controlsHeight + settingsHeight;
        int maxWidth = 7680, maxHeight = 4320 + statusHeight + analysisHeight + controlsHeight + settingsHeight;
        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto screen = display->userBounds.toNearestInt();
            maxWidth = juce::jmax(minWidth, screen.getWidth());
            maxHeight = juce::jmax(minHeight, screen.getHeight() - 140);
        }

        // Resizable, but with our own corner grip in place of JUCE's (see ResizeGrip).
        setResizable(true, false);
        addAndMakeVisible(resizeGrip);
        addChildComponent(controls);
        addChildComponent(settings);
        setResizeLimits(minWidth, minHeight, maxWidth, maxHeight);
        setSize(juce::jlimit(minWidth, maxWidth, savedWidth), juce::jlimit(minHeight, maxHeight, savedHeight));
        sizeIsLive = true;
        startTimerHz(timerHz);
    }

    FotosynthEditor::~FotosynthEditor()
    {
        stopTimer();
       #if JUCE_MAC
        // Detach this window's view. The engine, and the output window if it
        // is open, carry on without it.
        metalHost.setView(nullptr);
        if (nativeView != nullptr)
            fotosynth.visualEngine().releaseView(nativeView);
       #endif
    }

    FotosynthEditor::ControlsStrip::ControlsStrip(juce::AudioProcessorValueTreeState& parameters,
                                                  PresetManager& presetManager)
        : presets(presetManager)
    {
        const auto styleLabel = [this](juce::Label& label, const juce::String& text)
        {
            label.setText(text, juce::dontSendNotification);
            label.setFont(juce::FontOptions(11.0f));
            label.setColour(juce::Label::textColourId, textColour);
            label.setJustificationType(juce::Justification::centredLeft);
            label.setInterceptsMouseClicks(false, false);
            addAndMakeVisible(label);
        };

        // The preset row.
        styleLabel(presetLabel, "Preset");
        styleLabel(messageLabel, {});
        messageLabel.setColour(juce::Label::textColourId, juce::Colour(0xfff0a04a));

        presetBox.setTextWhenNothingSelected("No preset");
        presetBox.onChange = [this]
        {
            const int index = presetBox.getSelectedId() - 1;
            if (juce::isPositiveAndBelow(index, menuNames.size()) && presets.load(menuNames[index]))
                showCurrentPreset();
        };
        addAndMakeVisible(presetBox);

        nameEditor.setTextToShowWhenEmpty("Name this look, then press Return", textColour.withAlpha(0.5f));
        nameEditor.onReturnKey = [this] { endNaming(true); };
        nameEditor.onEscapeKey = [this] { endNaming(false); };
        nameEditor.onFocusLost = [this] { endNaming(false); };
        addChildComponent(nameEditor);

        randomizeButton.setTooltip("A fresh scene, palette and settings.");
        randomizeButton.onClick = [this]
        {
            presets.randomize();
            shownText.clear();
            showCurrentPreset();
        };
        backButton.setTooltip("Return to the look before the last preset or Randomize.");
        backButton.onClick = [this]
        {
            presets.goBack();
            shownText.clear();
            showCurrentPreset();
        };
        outputButton.setTooltip("A separate window with the picture only, for a second screen. Double-click it for full screen.");
        outputButton.setClickingTogglesState(false);
        outputButton.onClick = [this]
        {
            if (onOutputClicked)
                onOutputClicked();
            refresh();
        };
        recordButton.setTooltip("Records the picture and sound to an MP4 in Movies/Fotosynth. Keeps going if this window is closed.");
        recordButton.onClick = [this]
        {
            if (onRecordClicked)
                onRecordClicked();
            refresh();
        };
        showButton.setTooltip("Shows the last recording in the Finder.");
        showButton.onClick = [this]
        {
            if (onShowRecording)
                onShowRecording();
        };
        addAndMakeVisible(randomizeButton);
        addAndMakeVisible(backButton);
        addChildComponent(outputButton);
        addChildComponent(recordButton);
        addChildComponent(showButton);

        saveButton.onClick = [this] { nameEditor.isVisible() ? endNaming(true) : beginNaming(); };
        deleteButton.onClick = [this] { deleteClicked(); };
        addAndMakeVisible(saveButton);
        addAndMakeVisible(deleteButton);

        // The sliders and menus.
        const std::pair<const char*, const char*> sliders[] = {
            { ParamID::react, "React" }, { ParamID::chaos, "Chaos" }, { ParamID::trails, "Trails" },
            { ParamID::heat, "Heat" }, { ParamID::brightness, "Brightness" },
            { ParamID::symmetry, "Symmetry" }, { ParamID::vignette, "Vignette" },
        };
        for (const auto& [id, name] : sliders)
        {
            auto* knob = knobs.add(new Knob());
            styleLabel(knob->label, name);
            knob->slider.setSliderStyle(juce::Slider::LinearBar);
            knob->slider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
            knob->slider.setColour(juce::Slider::trackColourId, juce::Colour(0xff3fb6a8));
            knob->slider.setColour(juce::Slider::backgroundColourId, trackColour);
            knob->slider.setDoubleClickReturnValue(true, parameters.getParameter(id)->convertFrom0to1(parameters.getParameter(id)->getDefaultValue()));
            addAndMakeVisible(knob->slider);
            knob->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(parameters, id, knob->slider);
        }

        const auto setUpMenu = [this, &parameters, &styleLabel](Menu& menu, const char* id, const char* name)
        {
            styleLabel(menu.label, name);
            if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(parameters.getParameter(id)))
                menu.box.addItemList(choice->choices, 1);
            addAndMakeVisible(menu.box);
            menu.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(parameters, id, menu.box);
        };
        setUpMenu(sceneMenu, ParamID::scene, "Scene");
        setUpMenu(paletteMenu, ParamID::palette, "Palette");

        rebuildPresetMenu();
        refresh();
    }

    void FotosynthEditor::ControlsStrip::rebuildPresetMenu()
    {
        presetBox.clear(juce::dontSendNotification);
        menuNames.clear();

        const auto addGroup = [this](const juce::String& heading, const juce::StringArray& names)
        {
            if (names.isEmpty())
                return;
            presetBox.addSectionHeading(heading);
            for (const auto& name : names)
            {
                menuNames.add(name);
                presetBox.addItem(name, menuNames.size());
            }
        };
        addGroup("Built in", presets.factoryNames());
        addGroup("Yours", presets.userNames());

        shownText.clear();
        showCurrentPreset();
    }

    void FotosynthEditor::ControlsStrip::showCurrentPreset()
    {
        const auto name = presets.currentName();
        const auto text = name.isEmpty() ? juce::String() : name + (presets.isModified() ? "  (edited)" : "");
        if (text != shownText)
        {
            shownText = text;
            const int index = menuNames.indexOf(name);
            if (index >= 0 && ! presets.isModified())
                presetBox.setSelectedId(index + 1, juce::dontSendNotification);
            else
                presetBox.setText(text, juce::dontSendNotification);
        }
        deleteButton.setEnabled(presets.isUserPreset(name));
        backButton.setEnabled(presets.canGoBack());
    }

    void FotosynthEditor::ControlsStrip::beginNaming()
    {
        const auto name = presets.currentName();
        nameEditor.setText(presets.isUserPreset(name) ? name : juce::String(), juce::dontSendNotification);
        presetBox.setVisible(false);
        nameEditor.setVisible(true);
        nameEditor.grabKeyboardFocus();
        nameEditor.selectAll();
        saveButton.setButtonText("OK");
    }

    void FotosynthEditor::ControlsStrip::endNaming(bool save)
    {
        if (! nameEditor.isVisible())
            return;

        // Hide first: saving moves focus, which calls this again through onFocusLost.
        nameEditor.setVisible(false);
        presetBox.setVisible(true);
        saveButton.setButtonText("Save");

        if (save)
        {
            juce::String error;
            if (presets.save(nameEditor.getText(), error))
            {
                rebuildPresetMenu();
                messageLabel.setText("Saved", juce::dontSendNotification);
            }
            else
            {
                messageLabel.setText(error, juce::dontSendNotification);
            }
            messageTicks = 16;
        }
    }

    void FotosynthEditor::ControlsStrip::deleteClicked()
    {
        // Two clicks: the first arms the button for a few seconds.
        if (deleteArmedTicks <= 0)
        {
            deleteArmedTicks = 12;
            deleteButton.setButtonText("Sure?");
            return;
        }
        deleteArmedTicks = 0;
        deleteButton.setButtonText("Delete");
        if (presets.remove(presets.currentName()))
            rebuildPresetMenu();
        refresh();
    }

    void FotosynthEditor::ControlsStrip::refresh()
    {
        showCurrentPreset();
        outputButton.setVisible(onOutputClicked != nullptr);
        outputButton.setToggleState(isOutputShowing != nullptr && isOutputShowing(), juce::dontSendNotification);

        recordButton.setVisible(onRecordClicked != nullptr);
        if (recordingState)
        {
            const auto recording = recordingState();
            if (recording.active)
            {
                const int total = (int) recording.seconds;
                recordButton.setButtonText("Stop " + juce::String(total / 60) + ":" + juce::String(total % 60).paddedLeft('0', 2));
                recordButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xffb3261e));
            }
            else
            {
                recordButton.setButtonText("Record");
                recordButton.removeColour(juce::TextButton::buttonColourId);
            }

            // A message about a take stays up until the next one replaces it.
            if (recording.message != lastRecordingMessage)
            {
                lastRecordingMessage = recording.message;
                messageLabel.setText(recording.message, juce::dontSendNotification);
                messageTicks = 0;
            }
            const bool show = recording.hasFile && ! recording.active;
            if (show != showButton.isVisible())
            {
                showButton.setVisible(show);
                resized();
            }
        }
        if (deleteArmedTicks > 0 && --deleteArmedTicks == 0)
            deleteButton.setButtonText("Delete");
        if (messageTicks > 0 && --messageTicks == 0)
            messageLabel.setText({}, juce::dontSendNotification);
    }

    void FotosynthEditor::ControlsStrip::paint(juce::Graphics& g)
    {
        g.fillAll(juce::Colour(0xff0b0c12));
    }

    void FotosynthEditor::ControlsStrip::resized()
    {
        auto area = getLocalBounds().reduced(10, 8);

        auto presetRow = area.removeFromTop(24);
        area.removeFromTop(10);
        presetLabel.setBounds(presetRow.removeFromLeft(46));
        const auto nameArea = presetRow.removeFromLeft(juce::jmin(200, presetRow.getWidth() / 5));
        presetBox.setBounds(nameArea);
        nameEditor.setBounds(nameArea);
        presetRow.removeFromLeft(8);
        saveButton.setBounds(presetRow.removeFromLeft(56));
        presetRow.removeFromLeft(6);
        deleteButton.setBounds(presetRow.removeFromLeft(62));
        presetRow.removeFromLeft(14);
        randomizeButton.setBounds(presetRow.removeFromLeft(88));
        presetRow.removeFromLeft(6);
        backButton.setBounds(presetRow.removeFromLeft(52));
        outputButton.setBounds(presetRow.removeFromRight(66));
        presetRow.removeFromRight(6);
        recordButton.setBounds(presetRow.removeFromRight(84));
        if (showButton.isVisible())
        {
            presetRow.removeFromRight(4);
            showButton.setBounds(presetRow.removeFromRight(50));
        }
        messageLabel.setBounds(presetRow.reduced(10, 0));

        const int columns = knobs.size() + 2;
        constexpr int gap = 10;
        const int columnWidth = (area.getWidth() - gap * (columns - 1)) / columns;

        const auto place = [&area, columnWidth](juce::Label& label, juce::Component& control)
        {
            auto column = area.removeFromLeft(columnWidth);
            area.removeFromLeft(gap);
            label.setBounds(column.removeFromTop(16));
            control.setBounds(column.removeFromBottom(22));
        };
        place(sceneMenu.label, sceneMenu.box);
        for (auto* knob : knobs)
            place(knob->label, knob->slider);
        place(paletteMenu.label, paletteMenu.box);
    }

    FotosynthEditor::SettingsStrip::SettingsStrip(juce::AudioProcessorValueTreeState& parameters, FotosynthProcessor& processor)
        : owner(processor)
    {
        const auto styleLabel = [this](juce::Label& label, const juce::String& text)
        {
            label.setText(text, juce::dontSendNotification);
            label.setFont(juce::FontOptions(11.0f));
            label.setColour(juce::Label::textColourId, textColour);
            label.setJustificationType(juce::Justification::centredLeft);
            label.setInterceptsMouseClicks(false, false);
            addAndMakeVisible(label);
        };
        styleLabel(frameLabel, "Frame");
        styleLabel(sizeLabel, "Recording size");
        styleLabel(rateLabel, "Frame rate");
        styleLabel(qualityLabel, "Recording quality");
        styleLabel(estimateLabel, {});
        estimateLabel.setColour(juce::Label::textColourId, textColour.withAlpha(0.7f));

        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(parameters.getParameter(ParamID::frame)))
            frameBox.addItemList(choice->choices, 1);
        frameBox.setTooltip("The picture's shape. Window fills whatever it is shown in.");
        addAndMakeVisible(frameBox);
        frameAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(parameters, ParamID::frame, frameBox);
        frameBox.onChange = [this]
        {
            showCustomAspect();
            showEstimate();
        };

        customAspectEditor.setTooltip("A custom shape as width:height, for example 3:2 or 2.2:1");
        customAspectEditor.setJustification(juce::Justification::centred);
        customAspectEditor.onReturnKey = [this] { commitCustomAspect(); };
        customAspectEditor.onFocusLost = [this] { commitCustomAspect(); };
        customAspectEditor.onEscapeKey = [this] { showCustomAspect(); };
        addChildComponent(customAspectEditor);

        for (int i = 0; i < numRecordSizes; ++i)
            sizeBox.addItem(recordSizeNames[i], i + 1);
        sizeBox.setSelectedId(juce::jlimit(0, numRecordSizes - 1, owner.recordSize.load()) + 1, juce::dontSendNotification);
        sizeBox.setTooltip("The length of the recording's longer side: 1920, 2560 or 3840 pixels.");
        sizeBox.onChange = [this]
        {
            owner.recordSize.store(sizeBox.getSelectedId() - 1);
            showEstimate();
        };
        addAndMakeVisible(sizeBox);

        for (int i = 0; i < numRecordFrameRates; ++i)
            rateBox.addItem(juce::String(recordFrameRates[i]) + " fps", i + 1);
        rateBox.setSelectedId(juce::jlimit(0, numRecordFrameRates - 1, owner.recordRate.load()) + 1, juce::dontSendNotification);
        rateBox.setTooltip("60 is smoothest. 30 makes smaller files and is what some social apps play back.");
        rateBox.onChange = [this]
        {
            owner.recordRate.store(rateBox.getSelectedId() - 1);
            showEstimate();
        };
        addAndMakeVisible(rateBox);

        qualitySlider.setSliderStyle(juce::Slider::LinearBar);
        qualitySlider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        qualitySlider.setRange(0.0, 1.0);
        qualitySlider.setColour(juce::Slider::trackColourId, juce::Colour(0xff3fb6a8));
        qualitySlider.setColour(juce::Slider::backgroundColourId, trackColour);
        qualitySlider.setDoubleClickReturnValue(true, defaultRecordQuality);
        qualitySlider.setValue(owner.recordQuality.load(), juce::dontSendNotification);
        qualitySlider.setTooltip("Left for smaller files, right for a cleaner picture. Double-click for the standard setting.");
        qualitySlider.onValueChange = [this]
        {
            owner.recordQuality.store((float) qualitySlider.getValue());
            showEstimate();
        };
        addAndMakeVisible(qualitySlider);

        flashGuardButton.setTooltip("Limits flashes to three a second. Lowers the risk for photosensitive viewers; not a guarantee.");
        flashGuardButton.setColour(juce::ToggleButton::textColourId, textColour);
        addAndMakeVisible(flashGuardButton);
        flashGuardAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(parameters, ParamID::flashGuard, flashGuardButton);

        exportButton.setTooltip("Arm this, then bounce the song offline in your host. Fotosynth writes a video beside the bounce, "
                                "to Movies/Fotosynth: every frame drawn, at the recording size, frame rate and quality above, "
                                "and in step with the sound to the sample.");
        exportButton.setClickingTogglesState(false);
        exportButton.onClick = [this]
        {
            const auto status = owner.bounceStatus();
            if (! status.active)
                owner.setBounceExportArmed(! status.armed);
            refresh(false);
        };
        addChildComponent(exportButton);
        exportButton.setVisible(owner.bounceStatus().available);

        // Auto-change: a new look every so many bars.
        styleLabel(changeLabel, "Auto-change");
        styleLabel(changeModeLabel, "Change to");
        styleLabel(changeNote, "On the downbeat while the host plays; by the clock otherwise.");
        changeNote.setColour(juce::Label::textColourId, textColour.withAlpha(0.55f));

        changeBox.addItem("Off", 1);
        for (int i = 1; i < FotosynthProcessor::numAutoChangeChoices; ++i)
            changeBox.addItem("Every " + juce::String(FotosynthProcessor::autoChangeBars[i]) + " bars", i + 1);
        changeBox.setSelectedId(juce::jlimit(0, FotosynthProcessor::numAutoChangeChoices - 1, owner.autoChangeEvery.load()) + 1,
                                juce::dontSendNotification);
        changeBox.setTooltip("Moves to a new look by itself, in time with the music.");
        changeBox.onChange = [this] { owner.autoChangeEvery.store(changeBox.getSelectedId() - 1); };
        addAndMakeVisible(changeBox);

        changeModeBox.addItemList({ "Next preset", "A shuffled preset", "A randomized look" }, 1);
        changeModeBox.setSelectedId(juce::jlimit(0, 2, owner.autoChangeMode.load()) + 1, juce::dontSendNotification);
        changeModeBox.setTooltip("Shuffled plays every preset once before any repeats.");
        changeModeBox.onChange = [this] { owner.autoChangeMode.store(changeModeBox.getSelectedId() - 1); };
        addAndMakeVisible(changeModeBox);

        showCustomAspect();
        showEstimate();
    }

    /// Shows the custom ratio box only while the Custom frame is chosen.
    void FotosynthEditor::SettingsStrip::showCustomAspect()
    {
        const bool custom = frameBox.getSelectedId() == numFrameShapes;
        const float aspect = owner.customAspect.load();
        customAspectEditor.setText(aspect >= 1.0f ? juce::String(aspect, 2) + ":1" : "1:" + juce::String(1.0f / aspect, 2),
                                   juce::dontSendNotification);
        if (custom != customAspectEditor.isVisible())
        {
            customAspectEditor.setVisible(custom);
            resized();
        }
    }

    /// Reads "3:2", "3/2", "3x2" or "1.5" from the custom ratio box.
    void FotosynthEditor::SettingsStrip::commitCustomAspect()
    {
        const auto text = customAspectEditor.getText().trim().replaceCharacters("/xX", ":::");
        const auto first = text.upToFirstOccurrenceOf(":", false, false).getFloatValue();
        const auto second = text.contains(":") ? text.fromFirstOccurrenceOf(":", false, false).getFloatValue() : 1.0f;
        if (first > 0.0f && second > 0.0f)
            owner.customAspect.store(juce::jlimit(minCustomAspect, maxCustomAspect, first / second));
        showCustomAspect();
        showEstimate();
    }

    /// The recording's pixel size, bit rate and size on disk for the current choices.
    void FotosynthEditor::SettingsStrip::showEstimate()
    {
        // The Window frame follows whatever the picture is shown in; assume 16:9 for the estimate.
        const int shape = juce::jlimit(0, numFrameShapes - 1, frameBox.getSelectedId() - 1);
        float aspect = frameShapes[shape].aspect;
        if (aspect < 0.0f)
            aspect = owner.customAspect.load();
        const bool assumed = shape == 0; // the Window frame
        if (assumed)
            aspect = 16.0f / 9.0f;

        int width = 0, height = 0;
        recordDimensions(aspect, recordLongEdges[juce::jlimit(0, numRecordSizes - 1, owner.recordSize.load())], width, height);
        const int rate = recordFrameRates[juce::jlimit(0, numRecordFrameRates - 1, owner.recordRate.load())];
        const double video = videoBitRate(width, height, rate, owner.recordQuality.load());
        const double megabytesPerMinute = (video + audioBitRate) * 60.0 / 8.0e6;

        juce::String text;
        text << juce::String(width) << " x " << juce::String(height) << (assumed ? " in a 16:9 window" : "")
             << ",  " << juce::String(juce::roundToInt(video / 1.0e6)) << " Mbit/s,  about "
             << juce::String(juce::roundToInt(megabytesPerMinute / 10.0) * 10) << " MB a minute";
        if (text != shownEstimate)
        {
            shownEstimate = text;
            estimateLabel.setText(text, juce::dontSendNotification);
        }
    }

    void FotosynthEditor::SettingsStrip::refresh(bool recording)
    {
        // A take keeps the size, rate and quality it started with.
        sizeBox.setEnabled(! recording);
        rateBox.setEnabled(! recording);
        qualitySlider.setEnabled(! recording);
        showEstimate();

        const auto bounce = owner.bounceStatus();
        if (bounce.active)
        {
            const int total = (int) bounce.seconds;
            exportButton.setButtonText("Exporting " + juce::String(total / 60) + ":" + juce::String(total % 60).paddedLeft('0', 2));
            exportButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xffb3261e));
        }
        else if (bounce.armed)
        {
            exportButton.setButtonText("Armed: bounce now");
            exportButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff9a6a00));
        }
        else
        {
            exportButton.setButtonText("Export with bounce");
            exportButton.removeColour(juce::TextButton::buttonColourId);
        }
    }

    void FotosynthEditor::SettingsStrip::paint(juce::Graphics& g)
    {
        g.fillAll(juce::Colour(0xff0b0c12));
        g.setColour(trackColour);
        g.fillRect(getLocalBounds().removeFromTop(1));
    }

    void FotosynthEditor::SettingsStrip::resized()
    {
        auto area = getLocalBounds().reduced(10, 8);
        constexpr int gap = 12;

        const auto column = [](juce::Rectangle<int>& row, int width, juce::Label& label, juce::Component& control)
        {
            auto c = row.removeFromLeft(width);
            row.removeFromLeft(gap);
            label.setBounds(c.removeFromTop(16));
            control.setBounds(c.removeFromBottom(22));
        };

        // First row: the frame and the recording.
        auto top = area.removeFromTop(42);
        area.removeFromTop(8);
        column(top, 100, frameLabel, frameBox);
        if (customAspectEditor.isVisible())
        {
            customAspectEditor.setBounds(top.removeFromLeft(64).removeFromBottom(22));
            top.removeFromLeft(gap);
        }
        column(top, 100, sizeLabel, sizeBox);
        column(top, 84, rateLabel, rateBox);

        // Quality takes what is left: the slider under its label, the estimate beside the label.
        auto heading = top.removeFromTop(16);
        qualityLabel.setBounds(heading.removeFromLeft(104));
        estimateLabel.setBounds(heading);
        qualitySlider.setBounds(top.removeFromBottom(22));

        // Second row: auto-change, and the flash guard at the far right.
        auto bottom = area.removeFromTop(42);
        column(bottom, 130, changeLabel, changeBox);
        column(bottom, 160, changeModeLabel, changeModeBox);
        flashGuardButton.setBounds(bottom.removeFromRight(112).removeFromBottom(22));
        bottom.removeFromRight(gap);
        if (exportButton.isVisible())
        {
            exportButton.setBounds(bottom.removeFromRight(150).removeFromBottom(22));
            bottom.removeFromRight(gap);
        }
        changeNote.setBounds(bottom.removeFromBottom(22));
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

    juce::Rectangle<int> FotosynthEditor::settingsArea() const
    {
        if (! fotosynth.showSettings.load())
            return {};
        return getLocalBounds().withTrimmedBottom(statusHeight + analysisArea().getHeight()).removeFromBottom(settingsHeight);
    }

    juce::Rectangle<int> FotosynthEditor::controlsArea() const
    {
        if (! fotosynth.showControls.load())
            return {};
        return getLocalBounds()
            .withTrimmedBottom(statusHeight + analysisArea().getHeight() + settingsArea().getHeight())
            .removeFromBottom(controlsHeight);
    }

    juce::Rectangle<int> FotosynthEditor::pictureArea() const
    {
        return getLocalBounds().withTrimmedBottom(statusHeight + analysisArea().getHeight()
                                                  + settingsArea().getHeight() + controlsArea().getHeight());
    }

    /// The clickable words at the right of the status line: 0 controls, 1 settings, 2 analysis.
    juce::Rectangle<int> FotosynthEditor::toggleArea(int index) const
    {
        auto area = statusArea().withTrimmedRight(statusHeight + 4);
        const auto analysis = area.removeFromRight(62);
        const auto settingsToggle = area.removeFromRight(62);
        const auto controlsToggle = area.removeFromRight(62);
        return index == 0 ? controlsToggle : index == 1 ? settingsToggle : analysis;
    }

    void FotosynthEditor::layoutPicture()
    {
        controls.setVisible(fotosynth.showControls.load());
        controls.setBounds(controlsArea());
        settings.setVisible(fotosynth.showSettings.load());
        settings.setBounds(settingsArea());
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
        // The words at the right of the status line show or hide each strip.
        std::atomic<bool>* toggled = nullptr;
        if (toggleArea(0).contains(event.getPosition()))
            toggled = &fotosynth.showControls;
        else if (toggleArea(1).contains(event.getPosition()))
            toggled = &fotosynth.showSettings;
        else if (toggleArea(2).contains(event.getPosition()))
            toggled = &fotosynth.showAnalysis;

        if (toggled != nullptr)
        {
            toggled->store(! toggled->load());
            layoutPicture();
            repaint();
        }
    }

    void FotosynthEditor::paint(juce::Graphics& g)
    {
        g.fillAll(juce::Colour(0xff07070c));

        bool showFallback = true;
       #if JUCE_MAC
        showFallback = nativeView == nullptr;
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
        // Two toggles sit at the right, clear of the resize corner; lit when their strip is open.
        const auto toggle = [this, &g](int index, const char* word, bool open)
        {
            g.setColour(open ? juce::Colour(0xfff0a04a) : textColour.withAlpha(0.55f));
            g.drawText(word, toggleArea(index), juce::Justification::centred);
        };
        toggle(0, "controls", fotosynth.showControls.load());
        toggle(1, "settings", fotosynth.showSettings.load());
        toggle(2, "analysis", fotosynth.showAnalysis.load());
        g.setColour(textColour);
        const auto textArea = status.withTrimmedLeft(8).withRight(toggleArea(0).getX() - 8);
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
        if (nativeView != nullptr)
        {
            const auto stats = fotosynth.visualEngine().stats();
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
        if (tick % 8 == 0 && fotosynth.showControls.load())
            controls.refresh();
        if (tick % 8 == 0 && fotosynth.showSettings.load())
        {
            bool recording = false;
           #if JUCE_MAC
            recording = nativeView != nullptr && fotosynth.visualEngine().recordingStatus().recording;
           #endif
            settings.refresh(recording);
        }
        if (fotosynth.showAnalysis.load())
            repaint(analysisArea());
    }
}
