#ifndef DIFFSCOPE_BRIDGE_PLUGINEDITOR_H
#define DIFFSCOPE_BRIDGE_PLUGINEDITOR_H

#include <cstdint>
#include <memory>
#include <optional>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <BridgeButton.h>
#include <EditorLookAndFeel.h>
#include <EditorStyle.h>

namespace DiffScopeBridge {

    class PluginProcessor;

    class PluginEditor : public juce::AudioProcessorEditor, private juce::Timer {
    public:
        explicit PluginEditor(PluginProcessor &processor);
        ~PluginEditor() override;

        void paint(juce::Graphics &g) override;
        void resized() override;

    private:
        class VisibilityWatcher : public juce::ComponentMovementWatcher {
        public:
            explicit VisibilityWatcher(PluginEditor &editor);

        private:
            void componentMovedOrResized(bool, bool) override {}
            void componentPeerChanged() override;
            void componentVisibilityChanged() override;

            PluginEditor &m_editor;
        };

        void timerCallback() override;
        void updateEditorVisibility();
        void setDiagnosticsOpen(bool open);

        PluginProcessor &m_processor;
        juce::TextEditor m_diagnosticsText;
        BridgeButton m_reveal{"Show DiffScope Window", BridgeButton::Style::Accent};
        BridgeButton m_linkFile{"Link External File...", BridgeButton::Style::Normal, EditorIcon::Link};
        BridgeButton m_importToHost{"Import into Host...", BridgeButton::Style::Normal, EditorIcon::ArrowEnter};
        BridgeButton m_saveToFile{"Save to External File...", BridgeButton::Style::Normal, EditorIcon::ArrowExit};
        BridgeButton m_storeInHost{"Save to Host", BridgeButton::Style::Normal, EditorIcon::Cube};
        juce::Label m_statusText;
        BridgeButton m_diagnostics{"Diagnostics", BridgeButton::Style::Normal};
        juce::Image m_logo;
        juce::Image m_logoDisplay;
        juce::Rectangle<int> m_logoBounds;
        juce::Colour m_statusColour{EditorStyle::foregroundSecondaryColor};
        EditorLookAndFeel m_lookAndFeel;
        std::unique_ptr<juce::TooltipWindow> m_tooltip;
        std::optional<int> m_observedStorage;
        juce::String m_observedPath;
        std::uint64_t m_observedProjectActionRevision{};
        bool m_showing{};
        bool m_diagnosticsOpen{};
        VisibilityWatcher m_visibilityWatcher;
    };

}

#endif
