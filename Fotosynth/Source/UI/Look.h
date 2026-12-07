/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    How the controls look: one set of colours, and the drawing of sliders,
    menus, buttons and switches.
*/

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace fotosynth
{
    namespace colours
    {
        const juce::Colour background { 0xff08090d }; ///< behind the picture
        const juce::Colour panel      { 0xff0f1117 }; ///< the strips of controls
        const juce::Colour surface    { 0xff1a1d27 }; ///< a control at rest
        const juce::Colour surfaceLit { 0xff242836 }; ///< a control under the mouse
        const juce::Colour outline    { 0xff2b3040 };
        const juce::Colour text       { 0xffe4e7ee };
        const juce::Colour textDim    { 0xff8a90a2 };
        const juce::Colour accent     { 0xff45d1bf }; ///< values and whatever is switched on
        const juce::Colour notice     { 0xfff0a04a }; ///< messages, and things armed
        const juce::Colour alert      { 0xffe5484d }; ///< recording
    }

    class Look final : public juce::LookAndFeel_V4
    {
    public:
        Look();

        /// The small capitals above each control.
        static juce::Font captionFont();
        static juce::Font bodyFont(float height = 13.0f);
        static void drawCaption(juce::Graphics&, const juce::String&, juce::Rectangle<int>, juce::Justification = juce::Justification::centredLeft);

        void drawLinearSlider(juce::Graphics&, int x, int y, int width, int height, float sliderPos, float minSliderPos,
                              float maxSliderPos, juce::Slider::SliderStyle, juce::Slider&) override;

        void drawComboBox(juce::Graphics&, int width, int height, bool isButtonDown, int buttonX, int buttonY,
                          int buttonW, int buttonH, juce::ComboBox&) override;
        juce::Font getComboBoxFont(juce::ComboBox&) override;
        void positionComboBoxText(juce::ComboBox&, juce::Label&) override;

        void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                                  bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
        juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override;
        void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;

        void drawPopupMenuBackground(juce::Graphics&, int width, int height) override;
        void drawPopupMenuItem(juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                               bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                               const juce::String& shortcutKeyText, const juce::Drawable* icon,
                               const juce::Colour* textColour) override;
        void drawPopupMenuSectionHeader(juce::Graphics&, const juce::Rectangle<int>& area, const juce::String& sectionName) override;
        juce::Font getPopupMenuFont() override;
        void getIdealPopupMenuItemSize(const juce::String& text, bool isSeparator, int standardMenuItemHeight,
                                       int& idealWidth, int& idealHeight) override;

        void fillTextEditorBackground(juce::Graphics&, int width, int height, juce::TextEditor&) override;
        void drawTextEditorOutline(juce::Graphics&, int width, int height, juce::TextEditor&) override;

        juce::Rectangle<int> getTooltipBounds(const juce::String& tipText, juce::Point<int> screenPos,
                                              juce::Rectangle<int> parentArea) override;
        void drawTooltip(juce::Graphics&, const juce::String& text, int width, int height) override;
    };
}
