#include "BridgeButton.h"

#include <cmath>

namespace DiffScopeBridge {

    BridgeButton::BridgeButton(const juce::String &text, Style style, EditorIcon icon)
        : juce::Button(text), m_style(style), m_icon(icon) {
    }

    void BridgeButton::focusGained(juce::Component::FocusChangeType cause) {
        m_visualFocus = cause == juce::Component::focusChangedByTabKey;
        juce::Button::focusGained(cause);
    }

    void BridgeButton::focusLost(juce::Component::FocusChangeType cause) {
        m_visualFocus = false;
        juce::Button::focusLost(cause);
    }

    void BridgeButton::paintButton(juce::Graphics &g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) {
        auto baseColour = m_style == Style::Accent ? EditorStyle::accentColor : EditorStyle::buttonColor;
        if (!isEnabled())
            baseColour = baseColour.overlaidWith(EditorStyle::controlDisabledOverlay);
        else if (!shouldDrawButtonAsDown && shouldDrawButtonAsHighlighted)
            baseColour = baseColour.overlaidWith(EditorStyle::controlHoverOverlay);

        const auto bounds = getLocalBounds().toFloat();
        g.setColour(baseColour);
        g.fillRoundedRectangle(bounds, EditorStyle::buttonRadius);

        g.setColour(m_visualFocus ? EditorStyle::navigationColor : EditorStyle::borderColor);
        g.drawRoundedRectangle(bounds.reduced(m_visualFocus ? 1.0f : 0.5f), EditorStyle::buttonRadius,
                               m_visualFocus ? 2.0f : 1.0f);

        auto foreground = m_style == Style::Accent ? EditorStyle::accentForegroundColor
                                                   : EditorStyle::foregroundPrimaryColor;
        if (!isEnabled())
            foreground = foreground.withMultipliedAlpha(0.5f);
        else if (shouldDrawButtonAsDown)
            foreground = foreground.withMultipliedAlpha(0.8f);

        const auto font = EditorStyle::font(14.0f);
        const auto text = getButtonText();
        const auto textWidth = font.getStringWidthFloat(text);
        const auto iconWidth = m_icon != EditorIcon::None ? EditorStyle::iconSize + EditorStyle::iconSpacing : 0.0f;
        const auto contentWidth = iconWidth + textWidth;
        auto x = bounds.getCentreX() - contentWidth / 2.0f;

        if (m_icon != EditorIcon::None) {
            const juce::Rectangle<float> iconBounds(x, bounds.getCentreY() - EditorStyle::iconSize / 2.0f,
                                                    EditorStyle::iconSize, EditorStyle::iconSize);
            auto iconPath = EditorStyle::icon(m_icon);
            iconPath.applyTransform(juce::AffineTransform::scale(EditorStyle::iconSize / 16.0f)
                                        .translated(iconBounds.getX(), iconBounds.getY()));
            g.setColour(foreground);
            g.fillPath(iconPath);
            x += iconWidth;
        }

        g.setColour(foreground);
        g.setFont(font);
        g.drawText(text, juce::Rectangle<int>(static_cast<int>(std::round(x)), getLocalBounds().getY(),
                                             static_cast<int>(std::ceil(textWidth)) + 2, getLocalBounds().getHeight()),
                   juce::Justification::centredLeft, false);
    }

}
