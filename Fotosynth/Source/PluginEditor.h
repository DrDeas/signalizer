/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

#if JUCE_MAC
 #include "Render/MetalView.h"
#endif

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
        void mouseUp(const juce::MouseEvent&) override;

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

        /// A row of sliders for the look, each attached to its host parameter.
        class ControlsStrip final : public juce::Component
        {
        public:
            explicit ControlsStrip(juce::AudioProcessorValueTreeState&);
            void paint(juce::Graphics&) override;
            void resized() override;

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

            juce::OwnedArray<Knob> knobs;
            Menu sceneMenu, paletteMenu;
        };

        void timerCallback() override;
        void layoutPicture();
        void paintAnalysis(juce::Graphics&, juce::Rectangle<int>);
        void updateStatusText();

        juce::Rectangle<int> statusArea() const;
        juce::Rectangle<int> analysisArea() const;
        juce::Rectangle<int> controlsArea() const;
        juce::Rectangle<int> toggleArea(int index) const;
        juce::Rectangle<int> pictureArea() const;

        static constexpr int statusHeight = 24;
        static constexpr int analysisHeight = 84;
        static constexpr int controlsHeight = 58;

        FotosynthProcessor& fotosynth;

       #if JUCE_MAC
        std::unique_ptr<MetalView> metalView;
        juce::NSViewComponent metalHost;
       #endif

        ResizeGrip resizeGrip { *this };
        ControlsStrip controls;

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
