/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#include "Look.h"

namespace fotosynth
{
    namespace
    {
        constexpr float corner = 5.0f;

        juce::TextLayout tooltipLayout(const juce::String& text)
        {
            juce::AttributedString string;
            string.setJustification(juce::Justification::centredLeft);
            string.append(text, Look::bodyFont(12.5f), colours::text);
            juce::TextLayout layout;
            layout.createLayoutWithBalancedLineLengths(string, 300.0f);
            return layout;
        }
    }

    Look::Look()
    {
        setColour(juce::ResizableWindow::backgroundColourId, colours::background);
        setColour(juce::Label::textColourId, colours::text);

        setColour(juce::TextButton::buttonColourId, colours::surface);
        setColour(juce::TextButton::buttonOnColourId, colours::accent);
        setColour(juce::TextButton::textColourOffId, colours::text);
        setColour(juce::TextButton::textColourOnId, juce::Colour(0xff06110f));

        setColour(juce::ComboBox::backgroundColourId, colours::surface);
        setColour(juce::ComboBox::outlineColourId, colours::outline);
        setColour(juce::ComboBox::textColourId, colours::text);
        setColour(juce::ComboBox::arrowColourId, colours::textDim);

        setColour(juce::PopupMenu::backgroundColourId, colours::surface);
        setColour(juce::PopupMenu::textColourId, colours::text);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, colours::accent);
        setColour(juce::PopupMenu::highlightedTextColourId, juce::Colour(0xff06110f));

        setColour(juce::TextEditor::backgroundColourId, colours::surface);
        setColour(juce::TextEditor::textColourId, colours::text);
        setColour(juce::TextEditor::highlightColourId, colours::accent.withAlpha(0.35f));
        setColour(juce::TextEditor::outlineColourId, colours::outline);
        setColour(juce::TextEditor::focusedOutlineColourId, colours::accent);
        setColour(juce::CaretComponent::caretColourId, colours::accent);

        setColour(juce::Slider::trackColourId, colours::accent);
        setColour(juce::Slider::backgroundColourId, colours::surface);
        setColour(juce::ToggleButton::textColourId, colours::text);
        setColour(juce::ToggleButton::tickColourId, colours::accent);
    }

    juce::Font Look::captionFont()
    {
        return juce::Font(juce::FontOptions(10.0f, juce::Font::bold)).withExtraKerningFactor(0.09f);
    }

    juce::Font Look::bodyFont(float height)
    {
        return juce::Font(juce::FontOptions(height));
    }

    void Look::drawCaption(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area, juce::Justification justification)
    {
        g.setFont(captionFont());
        g.setColour(colours::textDim);
        g.drawText(text.toUpperCase(), area, justification, true);
    }

    void Look::drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height, float sliderPos, float,
                                float, juce::Slider::SliderStyle, juce::Slider& slider)
    {
        // A filled bar with its value written at the right.
        const auto bounds = juce::Rectangle<int>(x, y, width, height).toFloat();
        const bool lit = slider.isMouseOverOrDragging() && slider.isEnabled();
        const float alpha = slider.isEnabled() ? 1.0f : 0.4f;

        g.setColour((lit ? colours::surfaceLit : colours::surface).withMultipliedAlpha(alpha));
        g.fillRoundedRectangle(bounds, corner);

        const float fill = juce::jlimit(0.0f, bounds.getWidth(), sliderPos - bounds.getX());
        if (fill > 0.5f)
        {
            juce::Graphics::ScopedSaveState state(g);
            juce::Path shape;
            shape.addRoundedRectangle(bounds, corner);
            g.reduceClipRegion(shape);
            const auto colour = slider.findColour(juce::Slider::trackColourId);
            g.setGradientFill(juce::ColourGradient(colour.withMultipliedAlpha(0.55f * alpha), bounds.getX(), 0.0f,
                                                   colour.withMultipliedAlpha((lit ? 1.0f : 0.85f) * alpha), bounds.getX() + fill, 0.0f, false));
            g.fillRect(bounds.withWidth(fill));
            // A bright edge where the value is.
            g.setColour(juce::Colours::white.withAlpha(0.75f * alpha));
            g.fillRect(juce::Rectangle<float>(bounds.getX() + fill - 1.5f, bounds.getY(), 1.5f, bounds.getHeight()));
        }

        g.setColour(colours::outline.withMultipliedAlpha(alpha));
        g.drawRoundedRectangle(bounds.reduced(0.5f), corner, 1.0f);

        g.setFont(bodyFont(12.0f));
        g.setColour(colours::text.withMultipliedAlpha(alpha));
        g.drawText(slider.getTextFromValue(slider.getValue()), bounds.reduced(8.0f, 0.0f).toNearestInt(),
                   juce::Justification::centredRight, false);
    }

    void Look::drawComboBox(juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
    {
        const auto bounds = juce::Rectangle<int>(0, 0, width, height).toFloat();
        const bool lit = box.isMouseOver(true) && box.isEnabled();
        const float alpha = box.isEnabled() ? 1.0f : 0.4f;

        g.setColour((lit ? colours::surfaceLit : colours::surface).withMultipliedAlpha(alpha));
        g.fillRoundedRectangle(bounds, corner);
        g.setColour((box.hasKeyboardFocus(true) ? colours::accent.withAlpha(0.6f) : colours::outline).withMultipliedAlpha(alpha));
        g.drawRoundedRectangle(bounds.reduced(0.5f), corner, 1.0f);

        // A small chevron.
        const float cx = bounds.getRight() - 13.0f, cy = bounds.getCentreY();
        juce::Path chevron;
        chevron.startNewSubPath(cx - 3.5f, cy - 1.5f);
        chevron.lineTo(cx, cy + 2.0f);
        chevron.lineTo(cx + 3.5f, cy - 1.5f);
        g.setColour(colours::textDim.withMultipliedAlpha(alpha));
        g.strokePath(chevron, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    juce::Font Look::getComboBoxFont(juce::ComboBox&)
    {
        return bodyFont(13.0f);
    }

    void Look::positionComboBoxText(juce::ComboBox& box, juce::Label& label)
    {
        label.setBounds(8, 0, box.getWidth() - 30, box.getHeight());
        label.setFont(getComboBoxFont(box));
    }

    void Look::drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour& backgroundColour,
                                    bool highlighted, bool down)
    {
        const auto bounds = button.getLocalBounds().toFloat();
        const float alpha = button.isEnabled() ? 1.0f : 0.35f;

        auto fill = backgroundColour;
        if (down)
            fill = fill.brighter(0.18f);
        else if (highlighted)
            fill = fill.brighter(0.09f);

        g.setColour(fill.withMultipliedAlpha(alpha));
        g.fillRoundedRectangle(bounds, corner);

        // Plain buttons carry a hairline; coloured ones do not need it.
        if (backgroundColour == colours::surface)
        {
            g.setColour(colours::outline.withMultipliedAlpha(alpha));
            g.drawRoundedRectangle(bounds.reduced(0.5f), corner, 1.0f);
        }
    }

    juce::Font Look::getTextButtonFont(juce::TextButton&, int)
    {
        return bodyFont(12.5f);
    }

    void Look::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button, bool highlighted, bool)
    {
        // A switch, then its name.
        const auto bounds = button.getLocalBounds().toFloat();
        const bool on = button.getToggleState();
        const auto track = juce::Rectangle<float>(0.0f, 0.0f, 30.0f, 16.0f).withCentre({ 15.0f, bounds.getCentreY() });

        g.setColour(on ? colours::accent.withAlpha(highlighted ? 1.0f : 0.9f) : (highlighted ? colours::surfaceLit : colours::surface));
        g.fillRoundedRectangle(track, 8.0f);
        if (! on)
        {
            g.setColour(colours::outline);
            g.drawRoundedRectangle(track.reduced(0.5f), 8.0f, 1.0f);
        }
        g.setColour(on ? juce::Colour(0xff06110f) : colours::textDim);
        g.fillEllipse(juce::Rectangle<float>(12.0f, 12.0f).withCentre({ on ? track.getRight() - 8.0f : track.getX() + 8.0f, track.getCentreY() }));

        g.setFont(bodyFont(13.0f));
        g.setColour(button.findColour(juce::ToggleButton::textColourId));
        g.drawText(button.getButtonText(), bounds.withTrimmedLeft(38.0f).toNearestInt(), juce::Justification::centredLeft, true);
    }

    void Look::drawPopupMenuBackground(juce::Graphics& g, int width, int height)
    {
        g.fillAll(colours::surface);
        g.setColour(colours::outline);
        g.drawRect(0, 0, width, height, 1);
    }

    void Look::drawPopupMenuItem(juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                                 bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text, const juce::String&,
                                 const juce::Drawable* icon, const juce::Colour*)
    {
        if (isSeparator)
        {
            g.setColour(colours::outline);
            g.fillRect(area.reduced(8, 0).withSizeKeepingCentre(area.getWidth() - 16, 1));
            return;
        }

        const auto row = area.reduced(4, 1);
        const bool lit = isHighlighted && isActive;
        if (lit)
        {
            g.setColour(colours::accent);
            g.fillRoundedRectangle(row.toFloat(), 4.0f);
        }

        const auto ink = lit ? juce::Colour(0xff06110f) : colours::text.withMultipliedAlpha(isActive ? 1.0f : 0.4f);
        if (isTicked)
        {
            g.setColour(lit ? ink : colours::accent);
            g.fillEllipse(juce::Rectangle<float>(5.0f, 5.0f).withCentre({ (float) row.getX() + 9.0f, (float) row.getCentreY() }));
        }
        g.setColour(ink);
        g.setFont(getPopupMenuFont());
        g.drawText(text, row.withTrimmedLeft(20).withTrimmedRight(hasSubMenu ? 22 : icon != nullptr ? 70 : 6), juce::Justification::centredLeft, true);

        if (icon != nullptr && ! hasSubMenu)
        {
            // A mark at the end of the row: a star, for a favorite.
            // As tall as the text and as wide as its own shape asks: a star is square, a row of colour chips long.
            const auto shape = icon->getDrawableBounds();
            const float wide = 10.0f * (shape.getHeight() > 0.0f ? shape.getWidth() / shape.getHeight() : 1.0f);
            icon->drawWithin(g, juce::Rectangle<float>((float) row.getRight() - 7.0f - wide, (float) row.getCentreY() - 5.0f, wide, 10.0f),
                             juce::RectanglePlacement::centred, 1.0f);
        }

        if (hasSubMenu)
        {
            // A chevron: this row opens a further menu.
            const float cx = (float) row.getRight() - 10.0f, cy = (float) row.getCentreY();
            juce::Path chevron;
            chevron.startNewSubPath(cx - 2.0f, cy - 3.5f);
            chevron.lineTo(cx + 1.5f, cy);
            chevron.lineTo(cx - 2.0f, cy + 3.5f);
            g.setColour(lit ? ink : colours::textDim);
            g.strokePath(chevron, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    void Look::drawPopupMenuSectionHeader(juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& sectionName)
    {
        drawCaption(g, sectionName, area.withTrimmedLeft(12).withTrimmedTop(4));
    }

    void Look::getIdealPopupMenuItemSize(const juce::String& text, bool isSeparator, int, int& idealWidth, int& idealHeight)
    {
        if (isSeparator)
        {
            idealWidth = 50;
            idealHeight = 9;
            return;
        }
        // Room for the whole name, plus whatever sits at the end of a row:
        // a chevron, a favorite's star, or a palette's five colours.
        juce::AttributedString string;
        string.append(text, getPopupMenuFont());
        juce::TextLayout layout;
        layout.createLayout(string, 10000.0f);
        idealWidth = 20 + (int) std::ceil(layout.getWidth()) + 78;
        idealHeight = 24;
    }

    juce::Font Look::getPopupMenuFont()
    {
        return bodyFont(13.0f);
    }

    void Look::fillTextEditorBackground(juce::Graphics& g, int width, int height, juce::TextEditor&)
    {
        g.setColour(colours::surface);
        g.fillRoundedRectangle(0.0f, 0.0f, (float) width, (float) height, corner);
    }

    void Look::drawTextEditorOutline(juce::Graphics& g, int width, int height, juce::TextEditor& editor)
    {
        g.setColour(editor.hasKeyboardFocus(true) ? colours::accent : colours::outline);
        g.drawRoundedRectangle(0.5f, 0.5f, (float) width - 1.0f, (float) height - 1.0f, corner, 1.0f);
    }

    juce::Rectangle<int> Look::getTooltipBounds(const juce::String& tipText, juce::Point<int> screenPos, juce::Rectangle<int> parentArea)
    {
        const auto layout = tooltipLayout(tipText);
        const int w = (int) std::ceil(layout.getWidth()) + 20, h = (int) std::ceil(layout.getHeight()) + 14;
        return juce::Rectangle<int>(screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                    screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6) : screenPos.y + 6, w, h)
            .constrainedWithin(parentArea);
    }

    void Look::drawTooltip(juce::Graphics& g, const juce::String& text, int width, int height)
    {
        const auto bounds = juce::Rectangle<int>(width, height).toFloat();
        g.setColour(colours::surfaceLit);
        g.fillRoundedRectangle(bounds, corner);
        g.setColour(colours::outline.brighter(0.2f));
        g.drawRoundedRectangle(bounds.reduced(0.5f), corner, 1.0f);
        tooltipLayout(text).draw(g, bounds.reduced(10.0f, 7.0f));
    }
}
