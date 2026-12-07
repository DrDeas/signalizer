/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"
#include "UI/Look.h"


namespace fotosynth
{
    class FotosynthEditor final : public juce::AudioProcessorEditor,
                                  private juce::Timer
    {
    public:
        explicit FotosynthEditor(FotosynthProcessor&);
        ~FotosynthEditor() override;

        void paint(juce::Graphics&) override;
        void resized() override;

    private:
        /// The corner grip that resizes the window.
        class ResizeGrip final : public juce::Component
        {
        public:
            explicit ResizeGrip(FotosynthEditor&);
            void paint(juce::Graphics&) override;
            void mouseDown(const juce::MouseEvent&) override;
            void mouseDrag(const juce::MouseEvent&) override;

        private:
            FotosynthEditor& editor;
            juce::Point<int> startMouse;
            int startWidth = 0, startHeight = 0;
        };

        /// The controls: a preset row, then a slider for each look parameter.
        class ControlsStrip final : public juce::Component
        {
        public:
            ControlsStrip(juce::AudioProcessorValueTreeState&, PresetManager&);
            void paint(juce::Graphics&) override;
            void resized() override;

            /// Called a few times a second to keep the preset row up to date.
            void refresh();

            /// The bar across the top of the window: the name, the presets and
            /// the recording buttons. It belongs to this strip, which owns its
            /// controls, but the editor places it and it stays when the strip is hidden.
            struct Header final : public juce::Component
            {
                std::function<void()> onResized;
                void resized() override { if (onResized) onResized(); }
                void paint(juce::Graphics&) override;
            };
            Header header;

            /// Set by the editor where an output window is available.
            std::function<void()> onOutputClicked;
            std::function<bool()> isOutputShowing;

            /// Set by the editor where recording is available.
            struct Recording
            {
                bool active = false;
                double seconds = 0.0;
                juce::String message;
                bool hasFile = false;
            };
            std::function<void()> onRecordClicked;
            std::function<void()> onShowRecording;
            std::function<Recording()> recordingState;

        private:
            struct Knob
            {
                juce::Label label;
                juce::Slider slider;
                std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
            };

            struct Menu
            {
                juce::Label label;
                juce::ComboBox box;
                std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
            };

            void layoutHeader();
            void rebuildPresetMenu();
            void showCurrentPreset();
            void beginNaming();
            void endNaming(bool save);
            void deleteClicked();


            PresetManager& presets;

            juce::Label presetLabel, messageLabel;
            juce::ComboBox presetBox;
            juce::TextEditor nameEditor;
            juce::TextButton saveButton { "Save" }, deleteButton { "Delete" };
            juce::TextButton randomizeButton { "Randomize" }, backButton { "Back" }, outputButton { "Output" };
            juce::TextButton previousButton { "<" }, nextButton { ">" };
            juce::ShapeButton favouriteButton { "Favourite", colours::textDim, colours::text, colours::accent };
            void showFavourite();
            juce::TextButton recordButton { "Record" }, showButton { "Show" };
            juce::String lastRecordingMessage;
            juce::StringArray menuNames;
            juce::String shownText;
            int deleteArmedTicks = 0, messageTicks = 0;

            juce::OwnedArray<Knob> knobs;
            Menu sceneMenu, paletteMenu;
            /// The scene menu is arranged by group, not in the parameter's own order, so it is attached by hand.
            std::unique_ptr<juce::ParameterAttachment> sceneAttachment, paletteAttachment;
        };

        /// Output settings, set once and left: the picture's frame, the
        /// recording's size, frame rate and quality, and the flash guard.
        class SettingsStrip final : public juce::Component
        {
        public:
            SettingsStrip(juce::AudioProcessorValueTreeState&, FotosynthProcessor&);
            void paint(juce::Graphics&) override;
            void resized() override;

            /// Called a few times a second; `recording` locks the recording choices.
            void refresh(bool recording);

        private:
            void showCustomAspect();
            void commitCustomAspect();
            void showEstimate();

            FotosynthProcessor& owner;

            juce::Label frameLabel, sizeLabel, rateLabel, qualityLabel, estimateLabel, changeLabel, changeModeLabel, changeNote;
            juce::ComboBox frameBox, sizeBox, rateBox, changeBox, changeModeBox;
            std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> frameAttachment;
            juce::TextEditor customAspectEditor;
            juce::Slider qualitySlider;
            juce::TextButton exportButton { "Export with bounce" };
            juce::ToggleButton flashGuardButton { "Flash guard" };
            juce::ToggleButton keepSceneButton { "Keep scene" };
            std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> flashGuardAttachment;
            juce::String shownEstimate;
        };

        void timerCallback() override;
        void layoutPicture();
        void paintAnalysis(juce::Graphics&, juce::Rectangle<int>);
        void updateStatusText();

        juce::Rectangle<int> statusArea() const;
        juce::Rectangle<int> analysisArea() const;
        juce::Rectangle<int> controlsArea() const;
        juce::Rectangle<int> settingsArea() const;
        juce::Rectangle<int> headerArea() const;
        void showStrips();
        juce::Rectangle<int> pictureArea() const;

        static constexpr int headerHeight = 46;
        static constexpr int statusHeight = 30;
        static constexpr int analysisHeight = 92;
        static constexpr int controlsHeight = 68;
        static constexpr int settingsHeight = 122;

        FotosynthProcessor& fotosynth;
        Look look; ///< declared before the controls, so it outlives them

       #if JUCE_MAC
        void* nativeView = nullptr; ///< the engine's view for this window
        juce::NSViewComponent metalHost;
       #endif

        ResizeGrip resizeGrip { *this };
        ControlsStrip controls;
        SettingsStrip settings;
        juce::TextButton controlsToggle { "Controls" }, settingsToggle { "Settings" }, analysisToggle { "Analysis" };
        juce::TooltipWindow tooltips { this, 600 };

        int shownBounceMessage = 0;      ///< the number of the last export message seen
        bool newestMessageIsBounce = false;
        juce::String shownTakeMessage;

        juce::String rendererNote;
        juce::String statusText;
        std::uint32_t lastBlocks = 0;
        int ticksSinceAudio = 0;
        int tick = 0;
        bool sizeIsLive = false; ///< false until the constructor has applied the remembered size

        // Lamps in the analysis strip: set to 1 on a hit, then fade.
        std::uint32_t lastKicks = 0, lastAccents = 0;
        bool haveCounts = false;
        float kickLamp = 0.0f, accentLamp = 0.0f;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FotosynthEditor)
    };
}
