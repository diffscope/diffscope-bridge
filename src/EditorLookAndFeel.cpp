#include "EditorLookAndFeel.h"

#include <cmath>

#include <EditorStyle.h>

namespace DiffScopeBridge {

    juce::Rectangle<int> EditorLookAndFeel::getTooltipBounds(const juce::String &tipText,
                                                             juce::Point<int> screenPos,
                                                             juce::Rectangle<int> parentArea) {
        const auto font = EditorStyle::font(14.0f);
        const auto width = static_cast<int>(std::ceil(font.getStringWidthFloat(tipText))) + 8;
        const auto height = static_cast<int>(std::ceil(font.getHeight())) + 8;
        return juce::Rectangle<int>(screenPos.x, screenPos.y + 24, width, height).constrainedWithin(parentArea);
    }

    void EditorLookAndFeel::drawTooltip(juce::Graphics &g, const juce::String &text, int width, int height) {
        const juce::Rectangle<float> bounds(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
        g.setColour(EditorStyle::backgroundQuaternaryColor);
        g.fillRoundedRectangle(bounds, 2.0f);
        g.setColour(EditorStyle::borderColor);
        g.drawRoundedRectangle(bounds.reduced(0.5f), 2.0f, 1.0f);
        g.setColour(EditorStyle::foregroundPrimaryColor);
        g.setFont(EditorStyle::font(14.0f));
        g.drawText(text, juce::Rectangle<int>(4, 4, width - 8, height - 8), juce::Justification::centredLeft, false);
    }

}
