#ifndef DIFFSCOPE_BRIDGE_EDITORLOOKANDFEEL_H
#define DIFFSCOPE_BRIDGE_EDITORLOOKANDFEEL_H

#include <juce_gui_basics/juce_gui_basics.h>

namespace DiffScopeBridge {

    class EditorLookAndFeel : public juce::LookAndFeel_V4 {
    public:
        juce::Rectangle<int> getTooltipBounds(const juce::String &tipText, juce::Point<int> screenPos,
                                              juce::Rectangle<int> parentArea) override;
        void drawTooltip(juce::Graphics &g, const juce::String &text, int width, int height) override;
    };

}

#endif
