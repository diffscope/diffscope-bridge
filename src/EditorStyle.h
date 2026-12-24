#ifndef DIFFSCOPE_BRIDGE_EDITORSTYLE_H
#define DIFFSCOPE_BRIDGE_EDITORSTYLE_H

#include <juce_graphics/juce_graphics.h>

namespace DiffScopeBridge {

    enum class EditorIcon {
        None,
        ArrowEnter,
        Link,
        ArrowExit,
        Cube,
    };

    struct EditorStyle {
        static constexpr float buttonHeight = 28.0f;
        static constexpr float buttonRadius = 4.0f;
        static constexpr float iconSize = 16.0f;
        static constexpr float iconSpacing = 4.0f;

        inline static const juce::Colour accentColor{0xff5566ff};
        inline static const juce::Colour accentForegroundColor{0xfffcfcfc};
        inline static const juce::Colour errorColor{0xffcc4455};
        inline static const juce::Colour buttonColor{0xff333437};
        inline static const juce::Colour borderColor{0xff4a4b4c};
        inline static const juce::Colour backgroundPrimaryColor{0xff212124};
        inline static const juce::Colour backgroundSecondaryColor{0xff232427};
        inline static const juce::Colour backgroundQuaternaryColor{0xff313235};
        inline static const juce::Colour paneSeparatorColor{0xff343538};
        inline static const juce::Colour foregroundPrimaryColor{0xffdadada};
        inline static const juce::Colour foregroundSecondaryColor{0xa0dadada};
        inline static const juce::Colour navigationColor{0xffffffff};
        inline static const juce::Colour controlHoverOverlay{0x1affffff};
        inline static const juce::Colour controlDisabledOverlay{0x33000000};

        static juce::Font font(float height);
        static const juce::Path &icon(EditorIcon icon);
    };

}

#endif
