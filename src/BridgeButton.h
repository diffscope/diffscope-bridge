#ifndef DIFFSCOPE_BRIDGE_BRIDGEBUTTON_H
#define DIFFSCOPE_BRIDGE_BRIDGEBUTTON_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <EditorStyle.h>

namespace DiffScopeBridge {

    class BridgeButton : public juce::Button {
    public:
        enum class Style {
            Normal,
            Accent,
        };

        BridgeButton(const juce::String &text, Style style, EditorIcon icon = EditorIcon::None);

        void paintButton(juce::Graphics &g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    private:
        void focusGained(juce::Component::FocusChangeType cause) override;
        void focusLost(juce::Component::FocusChangeType cause) override;

        Style m_style;
        EditorIcon m_icon;
        bool m_visualFocus{};
    };

}

#endif
