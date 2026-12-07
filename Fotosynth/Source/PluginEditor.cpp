/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#include "PluginEditor.h"
#include "Parameters.h"
#include "Recording/RecordingSettings.h"
#include "Render/Frames.h"
#include "Render/Palettes.h"
#include "Render/Scenes.h"

namespace fotosynth
{
    namespace
    {
        constexpr int timerHz = 30;
        const juce::Colour panelColour = colours::panel;
        const juce::Colour trackColour = colours::surface;
        const juce::Colour textColour = colours::text;

        /// "1:07" for a length in seconds.
        juce::String clockText(double seconds)
        {
            const int total = (int) seconds;
            return juce::String(total / 60) + ":" + juce::String(total % 60).paddedLeft('0', 2);
        }

        /// A caption above a control: small capitals, dimmed.
        void styleCaption(juce::Label& label, const juce::String& text)
        {
            label.setText(text.toUpperCase(), juce::dontSendNotification);
            label.setFont(Look::captionFont());
            label.setBorderSize(juce::BorderSize<int>(0, 1, 0, 0));
            label.setColour(juce::Label::textColourId, colours::textDim);
            label.setJustificationType(juce::Justification::centredLeft);
            label.setInterceptsMouseClicks(false, false);
        }

        /// A line of ordinary text.
        void styleNote(juce::Label& label, juce::Colour colour)
        {
            label.setFont(Look::bodyFont(12.0f));
            label.setBorderSize(juce::BorderSize<int>(0, 1, 0, 0));
            label.setColour(juce::Label::textColourId, colour);
            label.setJustificationType(juce::Justification::centredLeft);
            label.setInterceptsMouseClicks(false, false);
        }
    }

    FotosynthEditor::FotosynthEditor(FotosynthProcessor& p)
        : AudioProcessorEditor(&p), fotosynth(p), controls(p.parameters, p.presets), settings(p.parameters, p)
    {
        setLookAndFeel(&look);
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
        const int chrome = headerHeight + statusHeight + analysisHeight + controlsHeight + settingsHeight;
        const int minWidth = 900, minHeight = 270 + chrome;
        int maxWidth = 7680, maxHeight = 4320 + chrome;
        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto screen = display->userBounds.toNearestInt();
            maxWidth = juce::jmax(minWidth, screen.getWidth());
            maxHeight = juce::jmax(minHeight, screen.getHeight() - 140);
        }

        // Resizable, but with our own corner grip in place of JUCE's (see ResizeGrip).
        setResizable(true, false);
        addAndMakeVisible(controls.header);
        addChildComponent(controls);
        addChildComponent(settings);

        // The footer's three switches show and hide the strips.
        const auto setUpToggle = [this](juce::TextButton& button, std::atomic<bool>& shown, const char* tip)
        {
            button.setClickingTogglesState(true);
            button.setToggleState(shown.load(), juce::dontSendNotification);
            button.setColour(juce::TextButton::buttonColourId, colours::panel);
            button.setColour(juce::TextButton::buttonOnColourId, colours::surfaceLit);
            button.setColour(juce::TextButton::textColourOffId, colours::textDim);
            button.setColour(juce::TextButton::textColourOnId, colours::accent);
            button.setTooltip(tip);
            button.onClick = [this, &button, &shown]
            {
                shown.store(button.getToggleState());
                showStrips();
            };
            addAndMakeVisible(button);
        };
        setUpToggle(controlsToggle, fotosynth.showControls, "The scene, the palette and the sliders that shape the look.");
        setUpToggle(settingsToggle, fotosynth.showSettings, "The picture's shape, recording and export, auto-change and the flash guard.");
        setUpToggle(analysisToggle, fotosynth.showAnalysis, "What Fotosynth hears: band levels, kicks, accents and the host's beat.");
        addAndMakeVisible(resizeGrip);
        setResizeLimits(minWidth, minHeight, maxWidth, maxHeight);
        setSize(juce::jlimit(minWidth, maxWidth, savedWidth), juce::jlimit(minHeight, maxHeight, savedHeight));
        sizeIsLive = true;
        startTimerHz(timerHz);
    }

    FotosynthEditor::~FotosynthEditor()
    {
        stopTimer();
        setLookAndFeel(nullptr);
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
            styleCaption(label, text);
            addAndMakeVisible(label);
        };

        // The preset row.
        styleNote(messageLabel, colours::notice);
        header.addAndMakeVisible(messageLabel);
        header.onResized = [this] { layoutHeader(); };

        previousButton.setTooltip("The preset before this one.");
        previousButton.onClick = [this]
        {
            presets.loadPrevious();
            shownText.clear();
            showCurrentPreset();
        };
        nextButton.setTooltip("The next preset.");
        nextButton.onClick = [this]
        {
            presets.loadNext();
            shownText.clear();
            showCurrentPreset();
        };
        header.addAndMakeVisible(previousButton);
        header.addAndMakeVisible(nextButton);

        // A star: marks the preset now loaded as a favourite, or unmarks it.
        juce::Path star;
        star.addStar({ 0.0f, 0.0f }, 5, 4.2f, 10.0f);
        favouriteButton.setShape(star, false, true, false);
        favouriteButton.setBorderSize(juce::BorderSize<int>(5));
        favouriteButton.setTooltip("Marks this preset as a favorite. Favorites have a group of their own at the top of the preset menu.");
        favouriteButton.onClick = [this]
        {
            const auto name = presets.currentName();
            if (name.isEmpty())
                return;
            presets.setFavourite(name, ! presets.isFavourite(name));
            rebuildPresetMenu();
        };
        header.addAndMakeVisible(favouriteButton);
        saveButton.setTooltip("Saves the current look as a preset of your own.");
        deleteButton.setTooltip("Deletes this preset. Only your own presets can be deleted.");

        presetBox.setTextWhenNothingSelected("No preset");
        presetBox.onChange = [this]
        {
            const int index = presetBox.getSelectedId() - 1;
            if (juce::isPositiveAndBelow(index, menuNames.size()) && presets.load(menuNames[index]))
                showCurrentPreset();
        };
        header.addAndMakeVisible(presetBox);

        nameEditor.setTextToShowWhenEmpty("Name this look, then press Return", colours::textDim);
        nameEditor.onReturnKey = [this] { endNaming(true); };
        nameEditor.onEscapeKey = [this] { endNaming(false); };
        nameEditor.onFocusLost = [this] { endNaming(false); };
        header.addChildComponent(nameEditor);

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
        header.addAndMakeVisible(randomizeButton);
        header.addAndMakeVisible(backButton);
        header.addChildComponent(outputButton);
        header.addChildComponent(recordButton);
        header.addChildComponent(showButton);

        saveButton.onClick = [this] { nameEditor.isVisible() ? endNaming(true) : beginNaming(); };
        deleteButton.onClick = [this] { deleteClicked(); };
        header.addAndMakeVisible(saveButton);
        header.addAndMakeVisible(deleteButton);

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
            knob->slider.setDoubleClickReturnValue(true, parameters.getParameter(id)->convertFrom0to1(parameters.getParameter(id)->getDefaultValue()));
            addAndMakeVisible(knob->slider);
            knob->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(parameters, id, knob->slider);

            // The value written on the bar: a percentage, or for Symmetry the name of the fold.
            if (juce::String(id) == ParamID::symmetry)
                knob->slider.textFromValueFunction = [](double value)
                {
                    const int n = juce::roundToInt(value);
                    return n <= 0 ? juce::String("Off") : n == 1 ? juce::String("Mirror") : n == 2 ? juce::String("Quad")
                                                                                         : juce::String(n) + " way";
                };
            else
                knob->slider.textFromValueFunction = [](double value) { return juce::String(juce::roundToInt(value * 100.0)); };
            knob->slider.updateText();
        }

        // The scenes, by group. An item's id is its scene's number plus one.
        styleLabel(sceneMenu.label, "Scene");
        // The groups open first, each onto its own scenes.
        for (int group = 0; group < numSceneGroups; ++group)
        {
            juce::PopupMenu inGroup;
            for (int i = 0; i < numScenes; ++i)
                if ((int) scenes[i].group == group)
                    inGroup.addItem(i + 1, scenes[i].name);
            if (inGroup.getNumItems() > 0)
                sceneMenu.box.getRootMenu()->addSubMenu(sceneGroupNames[group], inGroup);
        }
        addAndMakeVisible(sceneMenu.box);
        sceneAttachment = std::make_unique<juce::ParameterAttachment>(
            *parameters.getParameter(ParamID::scene),
            [this](float value) { sceneMenu.box.setSelectedId(juce::roundToInt(value) + 1, juce::dontSendNotification); });
        sceneMenu.box.onChange = [this]
        {
            if (sceneMenu.box.getSelectedId() > 0)
                sceneAttachment->setValueAsCompleteGesture((float) (sceneMenu.box.getSelectedId() - 1));
        };
        sceneAttachment->sendInitialUpdate();
        // The palettes, by family, each with its five colours beside its name.
        styleLabel(paletteMenu.label, "Palette");
        for (int family = 0; family < numPaletteFamilies; ++family)
        {
            juce::PopupMenu inFamily;
            for (int i = 0; i < numPalettes; ++i)
            {
                if ((int) palettes[i].family != family)
                    continue;
                auto chips = std::make_unique<juce::DrawableComposite>();
                for (int c = 0; c < 5; ++c)
                {
                    auto chip = std::make_unique<juce::DrawableRectangle>();
                    chip->setRectangle(juce::Parallelogram<float>(juce::Rectangle<float>((float) c * 11.0f, 0.0f, 9.0f, 9.0f)));
                    chip->setFill(juce::Colour(0xff000000u | palettes[i].colours[c]));
                    chip->setStrokeFill(colours::outline);
                    chip->setStrokeThickness(0.8f);
                    chips->addAndMakeVisible(chip.release());
                }
                juce::PopupMenu::Item entry(palettes[i].name);
                entry.setID(i + 1);
                entry.setImage(std::move(chips));
                inFamily.addItem(entry);
            }
            paletteMenu.box.getRootMenu()->addSubMenu(paletteFamilyNames[family], inFamily);
        }
        addAndMakeVisible(paletteMenu.box);
        paletteAttachment = std::make_unique<juce::ParameterAttachment>(
            *parameters.getParameter(ParamID::palette),
            [this](float value)
            {
                paletteMenu.box.setSelectedId(juce::roundToInt(value) + 1, juce::dontSendNotification);
                repaint(); // the colour chips beside its caption
            });
        paletteMenu.box.onChange = [this]
        {
            if (paletteMenu.box.getSelectedId() > 0)
                paletteAttachment->setValueAsCompleteGesture((float) (paletteMenu.box.getSelectedId() - 1));
            repaint();
        };
        paletteAttachment->sendInitialUpdate();

        rebuildPresetMenu();
        refresh();
    }

    void FotosynthEditor::ControlsStrip::rebuildPresetMenu()
    {
        presetBox.clear(juce::dontSendNotification);
        menuNames.clear();
        auto* root = presetBox.getRootMenu();

        // Your own presets first, then the built-in ones under the group
        // their scene belongs to. An item's id is its place in menuNames plus one.
        // A favorite carries a star wherever it is listed.
        const auto item = [this](int id, const juce::String& name)
        {
            juce::PopupMenu::Item entry(name);
            entry.setID(id);
            if (presets.isFavourite(name))
            {
                juce::Path star;
                star.addStar({ 0.0f, 0.0f }, 5, 4.2f, 10.0f);
                auto mark = std::make_unique<juce::DrawablePath>();
                mark->setPath(star);
                mark->setFill(colours::notice);
                entry.setImage(std::move(mark));
            }
            return entry;
        };

        const auto addGroup = [this, root, &item](const juce::String& heading, const juce::StringArray& names)
        {
            if (names.isEmpty())
                return;
            juce::PopupMenu group;
            for (const auto& name : names)
            {
                menuNames.add(name);
                group.addItem(item(menuNames.size(), name));
            }
            root->addSubMenu(heading, group);
        };

        // Favourites appear in their own group as well as in their usual place,
        // so an item in that group carries the id of its usual entry.
        const auto favourites = presets.favouriteNames();

        addGroup("Yours", presets.userNames());
        const auto builtIn = presets.factoryNames();
        for (int group = 0; group < numSceneGroups; ++group)
        {
            // Within a group, presets of the same scene sit together.
            juce::StringArray names;
            for (int scene = 0; scene < numScenes; ++scene)
                if ((int) scenes[scene].group == group)
                    for (const auto& name : builtIn)
                        if (presets.factoryScene(name) == scene)
                            names.add(name);
            addGroup(sceneGroupNames[group], names);
        }

        if (! favourites.isEmpty())
        {
            juce::PopupMenu group;
            for (const auto& name : favourites)
                if (const int index = menuNames.indexOf(name); index >= 0)
                    group.addItem(item(index + 1, name));
            // First in the menu: rebuild the root with it at the top.
            juce::PopupMenu rebuilt;
            rebuilt.addSubMenu("Favorites", group);
            rebuilt.addSeparator();
            for (juce::PopupMenu::MenuItemIterator each(*root); each.next();)
                rebuilt.addItem(each.getItem());
            *root = rebuilt;
        }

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
        showFavourite();
    }

    /// The star is filled while the preset now loaded is a favourite.
    void FotosynthEditor::ControlsStrip::showFavourite()
    {
        const auto name = presets.currentName();
        const bool marked = presets.isFavourite(name);
        const auto fill = marked ? colours::notice : colours::panel;
        favouriteButton.setColours(fill, marked ? colours::notice.brighter(0.2f) : colours::surfaceLit, colours::accent);
        favouriteButton.setOutline(marked ? colours::notice : colours::textDim, 1.3f);
        favouriteButton.setEnabled(name.isNotEmpty());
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
                recordButton.setButtonText("Stop  " + clockText(recording.seconds));
                recordButton.setColour(juce::TextButton::buttonColourId, colours::alert);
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
                layoutHeader();
            }
        }
        if (deleteArmedTicks > 0 && --deleteArmedTicks == 0)
            deleteButton.setButtonText("Delete");
        if (messageTicks > 0 && --messageTicks == 0)
            messageLabel.setText({}, juce::dontSendNotification);
    }

    void FotosynthEditor::ControlsStrip::Header::paint(juce::Graphics& g)
    {
        g.fillAll(colours::panel);
        g.setColour(colours::outline);
        g.fillRect(getLocalBounds().removeFromBottom(1));

        // The name, with a small mark in the accent colour.
        auto name = getLocalBounds().reduced(14, 0).removeFromLeft(124);
        const auto mark = name.removeFromLeft(14).toFloat().withSizeKeepingCentre(9.0f, 9.0f);
        g.setColour(colours::accent);
        g.fillEllipse(mark);
        g.setColour(colours::panel);
        g.fillEllipse(mark.reduced(2.6f).translated(1.4f, -1.4f));
        g.setColour(colours::text);
        g.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)).withExtraKerningFactor(0.16f));
        g.drawText("FOTOSYNTH", name.withTrimmedLeft(6), juce::Justification::centredLeft, false);
    }

    void FotosynthEditor::ControlsStrip::layoutHeader()
    {
        auto row = header.getLocalBounds().reduced(14, 0).withSizeKeepingCentre(header.getWidth() - 28, 26);
        row.removeFromLeft(124 + 10); // the name

        previousButton.setBounds(row.removeFromLeft(26));
        row.removeFromLeft(4);
        const auto nameArea = row.removeFromLeft(juce::jlimit(150, 240, header.getWidth() / 5));
        presetBox.setBounds(nameArea);
        nameEditor.setBounds(nameArea);
        row.removeFromLeft(4);
        nextButton.setBounds(row.removeFromLeft(26));
        row.removeFromLeft(4);
        favouriteButton.setBounds(row.removeFromLeft(26));
        row.removeFromLeft(10);
        saveButton.setBounds(row.removeFromLeft(52));
        row.removeFromLeft(4);
        deleteButton.setBounds(row.removeFromLeft(58));
        row.removeFromLeft(14);
        randomizeButton.setBounds(row.removeFromLeft(88));
        row.removeFromLeft(4);
        backButton.setBounds(row.removeFromLeft(50));

        if (outputButton.isVisible())
        {
            outputButton.setBounds(row.removeFromRight(66));
            row.removeFromRight(4);
        }
        if (recordButton.isVisible())
        {
            recordButton.setBounds(row.removeFromRight(92));
            row.removeFromRight(4);
        }
        if (showButton.isVisible())
            showButton.setBounds(row.removeFromRight(52));
        messageLabel.setBounds(row.reduced(10, 0));
    }

    void FotosynthEditor::ControlsStrip::paint(juce::Graphics& g)
    {
        g.fillAll(colours::panel);
        g.setColour(colours::outline);
        g.fillRect(getLocalBounds().removeFromTop(1));

        // The chosen palette's five colours, beside its caption.
        const int index = juce::jlimit(0, numPalettes - 1, paletteMenu.box.getSelectedId() - 1);
        auto chips = paletteMenu.label.getBounds().withTrimmedLeft(paletteMenu.label.getWidth() - 5 * 11).toFloat();
        for (const unsigned int colour : palettes[index].colours)
        {
            const auto chip = chips.removeFromLeft(11.0f).withSizeKeepingCentre(8.0f, 8.0f);
            g.setColour(juce::Colour(0xff000000u | colour));
            g.fillRoundedRectangle(chip, 2.0f);
            g.setColour(colours::outline);
            g.drawRoundedRectangle(chip, 2.0f, 0.8f);
        }
    }

    void FotosynthEditor::ControlsStrip::resized()
    {
        auto area = getLocalBounds().reduced(14, 0).withTrimmedTop(11).withTrimmedBottom(12);

        // The two menus are a little wider than the sliders between them.
        constexpr int gap = 10;
        const int units = knobs.size() * 4 + 2 * 5;
        const int unit = (area.getWidth() - gap * (knobs.size() + 1)) / units;

        const auto place = [&area](int width, juce::Label& label, juce::Component& control)
        {
            auto column = area.removeFromLeft(width);
            area.removeFromLeft(gap);
            label.setBounds(column.removeFromTop(15));
            control.setBounds(column.removeFromBottom(24));
        };
        place(unit * 5, sceneMenu.label, sceneMenu.box);
        for (auto* knob : knobs)
            place(unit * 4, knob->label, knob->slider);
        place(area.getWidth(), paletteMenu.label, paletteMenu.box);
    }

    FotosynthEditor::SettingsStrip::SettingsStrip(juce::AudioProcessorValueTreeState& parameters, FotosynthProcessor& processor)
        : owner(processor)
    {
        const auto styleLabel = [this](juce::Label& label, const juce::String& text)
        {
            styleCaption(label, text);
            addAndMakeVisible(label);
        };
        styleLabel(frameLabel, "Frame");
        styleLabel(sizeLabel, "Recording size");
        styleLabel(rateLabel, "Frame rate");
        styleLabel(qualityLabel, "Recording quality");
        styleNote(estimateLabel, colours::textDim);
        estimateLabel.setJustificationType(juce::Justification::centredRight);
        addAndMakeVisible(estimateLabel);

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
        qualitySlider.textFromValueFunction = [](double value) { return juce::String(juce::roundToInt(value * 100.0)); };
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
        styleNote(changeNote, colours::textDim);
        changeNote.setText("On the downbeat while the host plays; by the clock otherwise.", juce::dontSendNotification);
        addAndMakeVisible(changeNote);

        for (int i = 0; i < FotosynthProcessor::numAutoChangeChoices; ++i)
            changeBox.addItem(FotosynthProcessor::autoChangeNames[i], i + 1);
        changeBox.setSelectedId(juce::jlimit(0, FotosynthProcessor::numAutoChangeChoices - 1, owner.autoChangeEvery.load()) + 1,
                                juce::dontSendNotification);
        changeBox.setTooltip("Moves to a new look by itself, in time with the music.");
        changeBox.onChange = [this] { owner.autoChangeEvery.store(changeBox.getSelectedId() - 1); };
        addAndMakeVisible(changeBox);

        changeModeBox.addItemList({ "Next preset", "A shuffled preset", "A randomized look" }, 1);
        changeModeBox.setSelectedId(juce::jlimit(0, 2, owner.autoChangeMode.load()) + 1, juce::dontSendNotification);
        changeModeBox.setTooltip("Shuffled plays every preset once before any repeats.");

        keepSceneButton.setTooltip("Auto-change stays in the scene now showing: it moves between that scene's presets, "
                                   "or with a randomized look changes the palette and settings only.");
        keepSceneButton.setToggleState(owner.autoChangeKeepScene.load(), juce::dontSendNotification);
        keepSceneButton.onClick = [this] { owner.autoChangeKeepScene.store(keepSceneButton.getToggleState()); };
        addAndMakeVisible(keepSceneButton);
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
            exportButton.setButtonText("Exporting  " + clockText(bounce.seconds));
            exportButton.setColour(juce::TextButton::buttonColourId, colours::alert);
        }
        else if (bounce.armed)
        {
            exportButton.setButtonText("Armed: bounce now");
            exportButton.setColour(juce::TextButton::buttonColourId, colours::notice.darker(0.45f));
        }
        else
        {
            exportButton.setButtonText("Export with bounce");
            exportButton.removeColour(juce::TextButton::buttonColourId);
        }
    }

    void FotosynthEditor::SettingsStrip::paint(juce::Graphics& g)
    {
        g.fillAll(colours::panel);
        g.setColour(colours::outline);
        g.fillRect(getLocalBounds().removeFromTop(1));
        // A faint line between the picture and recording row and the row below it.
        g.setColour(colours::outline.withAlpha(0.5f));
        g.fillRect(getLocalBounds().reduced(14, 0).withY(getHeight() / 2).withHeight(1));
    }

    void FotosynthEditor::SettingsStrip::resized()
    {
        auto area = getLocalBounds().reduced(14, 0).withTrimmedTop(11).withTrimmedBottom(12);
        constexpr int gap = 10;
        const int rowHeight = 39;

        const auto column = [](juce::Rectangle<int>& row, int width, juce::Label& label, juce::Component& control)
        {
            auto c = row.removeFromLeft(width);
            row.removeFromLeft(gap);
            label.setBounds(c.removeFromTop(15));
            control.setBounds(c.removeFromBottom(24));
        };

        // First row: the frame and the recording.
        auto top = area.removeFromTop(rowHeight);
        column(top, 110, frameLabel, frameBox);
        if (customAspectEditor.isVisible())
        {
            customAspectEditor.setBounds(top.removeFromLeft(64).removeFromBottom(24));
            top.removeFromLeft(gap);
        }
        column(top, 110, sizeLabel, sizeBox);
        column(top, 90, rateLabel, rateBox);

        // Quality takes what is left: the slider under its caption, the estimate at the caption's right.
        auto heading = top.removeFromTop(15);
        qualityLabel.setBounds(heading.removeFromLeft(130));
        estimateLabel.setBounds(heading);
        qualitySlider.setBounds(top.removeFromBottom(24));

        // Second row: auto-change, then export and the flash guard at the right.
        auto bottom = area.removeFromBottom(rowHeight);
        column(bottom, 150, changeLabel, changeBox);
        column(bottom, 170, changeModeLabel, changeModeBox);
        keepSceneButton.setBounds(bottom.removeFromLeft(118).removeFromBottom(24));
        bottom.removeFromLeft(gap);
        flashGuardButton.setBounds(bottom.removeFromRight(116).removeFromBottom(24));
        bottom.removeFromRight(gap);
        if (exportButton.isVisible())
        {
            exportButton.setBounds(bottom.removeFromRight(150).removeFromBottom(24));
            bottom.removeFromRight(gap);
        }
        changeNote.setBounds(bottom.removeFromBottom(24));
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

    juce::Rectangle<int> FotosynthEditor::headerArea() const
    {
        return getLocalBounds().removeFromTop(headerHeight);
    }

    juce::Rectangle<int> FotosynthEditor::pictureArea() const
    {
        return getLocalBounds().withTrimmedTop(headerHeight)
                               .withTrimmedBottom(statusHeight + analysisArea().getHeight()
                                                  + settingsArea().getHeight() + controlsArea().getHeight());
    }

    void FotosynthEditor::layoutPicture()
    {
        controls.header.setBounds(headerArea());
        controls.setVisible(fotosynth.showControls.load());
        controls.setBounds(controlsArea());
        settings.setVisible(fotosynth.showSettings.load());
        settings.setBounds(settingsArea());
       #if JUCE_MAC
        metalHost.setBounds(pictureArea());
       #endif
    }

    /// After a strip is shown or hidden.
    void FotosynthEditor::showStrips()
    {
        layoutPicture();
        if (fotosynth.showControls.load())
            controls.refresh();
        repaint();
    }

    void FotosynthEditor::resized()
    {
        layoutPicture();

        // The footer: the three switches at the right, clear of the resize corner.
        auto footer = statusArea();
        resizeGrip.setBounds(footer.removeFromRight(statusHeight));
        footer = footer.withSizeKeepingCentre(footer.getWidth(), 22);
        analysisToggle.setBounds(footer.removeFromRight(72));
        footer.removeFromRight(4);
        settingsToggle.setBounds(footer.removeFromRight(72));
        footer.removeFromRight(4);
        controlsToggle.setBounds(footer.removeFromRight(72));

        if (! sizeIsLive)
            return;
        fotosynth.editorWidth.store(getWidth());
        fotosynth.editorHeight.store(getHeight());
    }

    void FotosynthEditor::paint(juce::Graphics& g)
    {
        g.fillAll(colours::background);

        bool showFallback = true;
       #if JUCE_MAC
        showFallback = nativeView == nullptr;
       #endif
        if (showFallback)
        {
            g.setColour(colours::textDim);
            g.setFont(Look::bodyFont(14.0f));
            g.drawFittedText(rendererNote, pictureArea().reduced(20), juce::Justification::centred, 3);
        }

        if (auto analysis = analysisArea(); ! analysis.isEmpty())
            paintAnalysis(g, analysis);

        const auto status = statusArea();
        g.setColour(colours::panel);
        g.fillRect(status);
        g.setColour(colours::outline);
        g.fillRect(status.withHeight(1));
        g.setColour(colours::textDim);
        g.setFont(Look::bodyFont(11.5f));
        g.drawText(statusText, status.withTrimmedLeft(14).withRight(controlsToggle.getX() - 10), juce::Justification::centredLeft, true);
    }

    void FotosynthEditor::paintAnalysis(juce::Graphics& g, juce::Rectangle<int> area)
    {
        const auto& snapshot = fotosynth.snapshot;
        const auto relaxed = std::memory_order_relaxed;

        g.setColour(colours::panel);
        g.fillRect(area);
        g.setColour(colours::outline);
        g.fillRect(area.withHeight(1));

        auto content = area.reduced(14, 0).withTrimmedTop(11).withTrimmedBottom(11);
        const int rowHeight = content.getHeight() / 4;

        // A rounded bar, filled from the left.
        const auto bar = [&g](juce::Rectangle<int> row, float value, juce::Colour colour)
        {
            const auto track = row.toFloat().withSizeKeepingCentre((float) row.getWidth(), 8.0f);
            g.setColour(colours::surface);
            g.fillRoundedRectangle(track, 4.0f);
            const float width = track.getWidth() * juce::jlimit(0.0f, 1.0f, value);
            if (width > 1.0f)
            {
                g.setColour(colour);
                g.fillRoundedRectangle(track.withWidth(juce::jmax(8.0f, width)), 4.0f);
            }
            return track;
        };

        // Left half: one meter per row.
        auto meters = content.removeFromLeft(content.getWidth() / 2).withTrimmedRight(20);
        const auto meter = [&g, &meters, &bar, rowHeight](const juce::String& label, float value, juce::Colour colour)
        {
            auto row = meters.removeFromTop(rowHeight);
            Look::drawCaption(g, label, row.removeFromLeft(50));
            bar(row, value, colour);
        };
        meter("level", snapshot.level.load(relaxed), juce::Colour(0xffb8c0cc));
        meter("bass", snapshot.bass.load(relaxed), juce::Colour(0xffe8703a));
        meter("mid", snapshot.mid.load(relaxed), colours::accent);
        meter("high", snapshot.high.load(relaxed), juce::Colour(0xff7aa8f0));

        // Right half: hit lamps, then the host's beat and bar position.
        auto lamps = content.removeFromTop(rowHeight * 2);
        const auto lamp = [&g, &lamps](const juce::String& label, const juce::String& count, float brightness, juce::Colour colour)
        {
            auto cell = lamps.removeFromLeft(118);
            const auto dot = cell.removeFromLeft(26).toFloat().withSizeKeepingCentre(14.0f, 14.0f);
            g.setColour(colours::surface);
            g.fillEllipse(dot);
            g.setColour(colours::outline);
            g.drawEllipse(dot, 1.0f);
            const float lit = juce::jlimit(0.0f, 1.0f, brightness);
            if (lit > 0.01f)
            {
                g.setColour(colour.withAlpha(0.25f * lit));
                g.fillEllipse(dot.expanded(4.0f));
                g.setColour(colour.withAlpha(lit));
                g.fillEllipse(dot);
            }
            Look::drawCaption(g, label, cell.removeFromLeft(label.length() * 8 + 8));
            g.setColour(colours::text);
            g.setFont(Look::bodyFont(12.0f));
            g.drawText(count, cell, juce::Justification::centredLeft, false);
        };
        lamp("kick", juce::String(snapshot.kicks.load(relaxed)), kickLamp, juce::Colour(0xffe8703a));
        lamp("accent", juce::String(snapshot.accents.load(relaxed)), accentLamp, juce::Colour(0xfff2d15c));

        // Why the latest hit was or was not an accent, for tuning the detector.
        static const char* const reasons[] = { "no accent", "accent: after a rest", "accent: loudest recent hit" };
        const int reason = juce::jlimit(0, 2, snapshot.lastAccentReason.load(relaxed));
        g.setColour(colours::textDim);
        g.setFont(Look::bodyFont(11.5f));
        g.drawText("last hit " + juce::String(snapshot.lastGapSeconds.load(relaxed), 2) + " s after the one before, " + reasons[reason],
                   lamps, juce::Justification::centredLeft, true);

        const bool timeline = snapshot.hasTimeline.load(relaxed);
        const auto phase = [&g, &content, &bar, rowHeight, timeline](const juce::String& label, float value, int divisions)
        {
            auto row = content.removeFromTop(rowHeight);
            {
                juce::Graphics::ScopedSaveState state(g);
                g.setOpacity(timeline ? 1.0f : 0.5f);
                Look::drawCaption(g, label, row.removeFromLeft(50));
            }
            const auto track = bar(row, timeline ? value : 0.0f, juce::Colour(0xff9a8cf0));
            if (! timeline)
                return;
            g.setColour(colours::panel);
            for (int i = 1; i < divisions; ++i)
                g.fillRect(track.getX() + track.getWidth() * (float) i / (float) divisions - 0.75f, track.getY(), 1.5f, track.getHeight());
        };
        phase("beat", snapshot.beatPhase.load(relaxed), 1);
        phase("bar", snapshot.barPhase.load(relaxed), snapshot.beatsPerBar.load(relaxed));
    }

    void FotosynthEditor::updateStatusText()
    {
        const auto& snapshot = fotosynth.snapshot;
        const auto relaxed = std::memory_order_relaxed;

        juce::String text;
        text << "v" << FOTOSYNTH_VERSION_STRING << "   " << rendererNote;

       #if JUCE_MAC
        if (nativeView != nullptr)
        {
            const auto stats = fotosynth.visualEngine().stats();
            text << "   " << juce::String(stats.framesPerSecond, 1) << " fps  "
                 << stats.pixelWidth << "x" << stats.pixelHeight;
        }
       #endif

        if (ticksSinceAudio > timerHz)
        {
            text << "   waiting for audio";
        }
        else
        {
            text << "   level " << juce::String(snapshot.level.load(relaxed), 2)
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
