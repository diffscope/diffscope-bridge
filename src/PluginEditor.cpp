#include "PluginEditor.h"

#include <array>

#include <BinaryData.h>
#include <PluginProcessor.h>

namespace DiffScopeBridge {

    namespace {

        constexpr int refreshFrequencyHz = 10;
        constexpr int editorWidth = 560;
        constexpr int editorHeight = 300;
        constexpr int contentMargin = 12;
        constexpr int statusBarHeight = 52;
        constexpr int logoHeight = 108;
        constexpr int logoGap = 12;
        constexpr int buttonGap = 12;
        constexpr int gridGap = 8;
        constexpr int buttonHeight = 28;
        constexpr int diagnosticsButtonWidth = 96;

        const char *connectionText(BridgeClient::ConnectionState state) {
            switch (state) {
                case BridgeClient::ConnectionState::Connecting: return "Connecting";
                case BridgeClient::ConnectionState::Connected: return "Connected";
                case BridgeClient::ConnectionState::Disconnected: return "Waiting for DiffScope";
                case BridgeClient::ConnectionState::Incompatible: return "Incompatible DiffScope version";
            }
            return "Unknown";
        }

        const char *audioText(AudioPortState state) {
            switch (state) {
                case AudioPortState::Unconfigured: return "Waiting for audio configuration";
                case AudioPortState::Idle: return "Waiting for render session";
                case AudioPortState::RealtimeReady: return "Realtime ready";
                case AudioPortState::OfflinePreparing: return "Preparing offline render";
                case AudioPortState::OfflineReady: return "Offline render ready";
            }
            return "Unknown";
        }

        const char *projectText(ProjectLoadState state) {
            switch (state) {
                case ProjectLoadState::Ready: return "Ready";
                case ProjectLoadState::Loading: return "Loading";
                case ProjectLoadState::LoadFailed: return "Load failed";
            }
            return "Unknown";
        }

        juce::Image rescaleImage(const juce::Image &source, int targetWidth, int targetHeight) {
            auto image = source;
            while (image.getWidth() / 2 >= targetWidth && image.getHeight() / 2 >= targetHeight)
                image = image.rescaled(image.getWidth() / 2, image.getHeight() / 2,
                                       juce::Graphics::highResamplingQuality);
            return image.rescaled(targetWidth, targetHeight, juce::Graphics::highResamplingQuality);
        }

        const char *errorText(ControlErrorCode error) {
            switch (error) {
                case ControlErrorCode::None: return "";
                case ControlErrorCode::InvalidRequest: return "Invalid request";
                case ControlErrorCode::Incompatible: return "Incompatible protocol or audio format";
                case ControlErrorCode::Busy: return "DiffScope is busy";
                case ControlErrorCode::InvalidState: return "Operation unavailable in the current state";
                case ControlErrorCode::TransportOwnedByHost: return "The DAW controls playback";
                case ControlErrorCode::NeedsProjectPath: return "Choose a project file";
                case ControlErrorCode::StateTooLarge: return "Project state exceeds the size limit";
                case ControlErrorCode::PathInUse: return "The project file is open in another window";
                case ControlErrorCode::NeedsConfirmation: return "The operation requires confirmation in DiffScope";
                case ControlErrorCode::ReadFailed: return "Could not read the project file";
                case ControlErrorCode::LoadFailed: return "Could not load the project";
                case ControlErrorCode::WriteFailed: return "Could not save the project";
                case ControlErrorCode::PreparationFailed: return "Could not prepare the offline render";
                case ControlErrorCode::SourceUnavailable: return "An audio source is unavailable";
                case ControlErrorCode::Cancelled: return "Operation canceled";
                case ControlErrorCode::AudioUnavailable: return "Could not open the audio connection";
            }
            return "Unknown error";
        }

        const char *operationText(const BridgeClient::ProjectOperation &operation) {
            if (operation.action) {
                switch (*operation.action) {
                    case ProjectAction::LinkFile: return "Link External File";
                    case ProjectAction::ImportToHost: return "Import into Host";
                    case ProjectAction::SaveToFile: return "Save to External File";
                    case ProjectAction::StoreInHost: return "Save to Host";
                }
            }
            return operation.opcode == ControlOpcode::SaveState ? "Send Project State to DAW" : "Restore Project from DAW";
        }

        const char *operationResultText(const BridgeClient::ProjectResult &result) {
            using Outcome = BridgeClient::ProjectResult::Outcome;
            switch (result.outcome) {
                case Outcome::Succeeded:
                    return result.operation.opcode == ControlOpcode::SaveState ? "Current state returned" : "Succeeded";
                case Outcome::Failed: return "Failed";
                case Outcome::Canceled: return "Canceled";
                case Outcome::CachedState: return "Cached state returned";
                case Outcome::NoState: return "No state returned";
            }
            return "Unknown";
        }

        const char *transportText(const BridgeClient::Status &status) {
            if (!status.audioRequested)
                return "Waiting for DAW audio";
            if (status.wantsOffline)
                return status.hasPosition ? "DAW offline render" : "DAW offline render, position unavailable";
            if (status.host == HostTransportState::Unknown)
                return "DAW transport unavailable";
            if (status.host == HostTransportState::Playing && !status.hasPosition)
                return "DAW playing, position unavailable";
            if (!status.hostAcknowledged)
                return status.host == HostTransportState::Playing
                    ? "DAW playing, waiting for transport sync" : "DAW stopped, waiting for transport sync";
            if (status.host == HostTransportState::Playing)
                return "DAW playing";
            if (status.audioFormat && status.audio == AudioPortState::RealtimeReady)
                return "DAW stopped, DiffScope playback available";
            return "DAW stopped";
        }

        juce::String diagnosticsText(const BridgeClient::Status &status, const BridgeClient &client,
                                     std::optional<std::uint32_t> outputs) {
            juce::StringArray lines;
            lines.add("Version: " DIFFSCOPE_BRIDGE_SEMVER);
            if (status.connection == BridgeClient::ConnectionState::Connected) {
                juce::String project = juce::String("Project: ") + projectText(status.project);
                const bool external = status.storage == BridgeStateKind::ExternalFile;
                project += external ? " - Linked to external file" : " - Stored in DAW project";
                lines.add(project);
                if (external && status.externalPath.isNotEmpty())
                    lines.add("File: " + status.externalPath);

                const auto &audioError = status.audioError.code != ControlErrorCode::None ? status.audioError : status.serverAudioError;
                juce::String audio = "Audio: ";
                if (audioError.code != ControlErrorCode::None) {
                    audio += errorText(audioError.code);
                } else if (!status.audioRequested) {
                    audio += "Waiting for DAW audio";
                } else if (!status.audioFormat) {
                    audio += "Waiting for audio connection";
                } else {
                    audio += audioText(status.audio);
                }
                if (status.audioRequested && status.audioFormat) {
                    audio += " - " + juce::String(status.audioFormat->sampleRate, 0) + " Hz";
                    audio += " - up to " + juce::String(status.audioFormat->maxFrames) + " frames per transfer";
                }
                lines.add(audio);
                if (audioError.detail.isNotEmpty())
                    lines.add(audioError.detail);
                lines.add(juce::String("Transport: ") + transportText(status));
            } else {
                lines.add("Project: Unavailable");
                lines.add("Audio: Unavailable");
            }

            if (outputs) {
                juce::StringArray tracks;
                for (unsigned bus = 0; bus < BridgeMaxAudioChannels / 2; ++bus) {
                    if ((*outputs & (std::uint32_t{1} << bus)) != 0)
                        tracks.add("Track " + juce::String(bus + 1));
                }
                lines.add(tracks.isEmpty() ? juce::String("Enabled outputs: None") : "Enabled outputs: " + tracks.joinIntoString(", "));
            }
            lines.add("Audio counters (this instance): Deadline misses: " + juce::String(client.missedDeadlines()) +
                      " - Transfer failures: " + juce::String(client.audioTransferErrors()));
            if (status.connection == BridgeClient::ConnectionState::Connected)
                lines.add(status.windowVisible ? "DiffScope window: Reported visible" : "DiffScope window: Reported hidden");

            if (status.pendingProjectOperation) {
                lines.add(juce::String("Project operation: ") + operationText(*status.pendingProjectOperation) + " - In progress");
            } else if (const auto &result = status.lastProjectOperation) {
                lines.add(juce::String("Last project operation: ") + operationText(result->operation) + " - " + operationResultText(*result));
                using Outcome = BridgeClient::ProjectResult::Outcome;
                if (result->outcome != Outcome::Canceled && result->error.code != ControlErrorCode::None)
                    lines.add(errorText(result->error.code));
                if (result->error.detail.isNotEmpty())
                    lines.add(result->error.detail);
            }
            return lines.joinIntoString("\n");
        }

    }

    PluginEditor::VisibilityWatcher::VisibilityWatcher(PluginEditor &editor)
        : ComponentMovementWatcher(&editor), m_editor(editor) {
    }

    void PluginEditor::VisibilityWatcher::componentPeerChanged() {
        m_editor.updateEditorVisibility();
    }

    void PluginEditor::VisibilityWatcher::componentVisibilityChanged() {
        m_editor.updateEditorVisibility();
    }

    PluginEditor::PluginEditor(PluginProcessor &processor)
        : AudioProcessorEditor(processor), m_processor(processor), m_visibilityWatcher(*this) {
        const std::array<juce::Component *, 8> controls{
            &m_diagnosticsText,
            &m_reveal, &m_linkFile, &m_importToHost, &m_saveToFile, &m_storeInHost,
            &m_statusText, &m_diagnostics
        };
        for (auto *control : controls)
            addAndMakeVisible(control);

        m_diagnosticsText.setTitle("Diagnostics");
        m_diagnosticsText.setMultiLine(true);
        m_diagnosticsText.setReadOnly(true);
        m_diagnosticsText.setCaretVisible(false);
        m_diagnosticsText.setScrollbarsShown(true);
        m_diagnosticsText.setColour(juce::TextEditor::textColourId, EditorStyle::foregroundPrimaryColor);
        m_diagnosticsText.setColour(juce::TextEditor::backgroundColourId, EditorStyle::backgroundPrimaryColor);
        m_diagnosticsText.setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        m_diagnosticsText.setColour(juce::TextEditor::focusedOutlineColourId, EditorStyle::borderColor);
        m_diagnosticsText.setFont(EditorStyle::font(14.0f));
        m_diagnosticsText.setVisible(false);

        m_statusText.setColour(juce::Label::textColourId, EditorStyle::foregroundSecondaryColor);
        m_statusText.setFont(EditorStyle::font(14.0f));
        m_statusText.setJustificationType(juce::Justification::centredLeft);

        m_linkFile.setTooltip("Link an external project file to this instance.");
        m_importToHost.setTooltip("Import an external project file into the host storage.");
        m_saveToFile.setTooltip("Save current project to an external file.");
        m_storeInHost.setTooltip("Save current project into the host storage.");

        m_reveal.onClick = [this] { m_processor.bridgeClient().revealProject(); };
        m_linkFile.onClick = [this] { m_processor.bridgeClient().projectAction(ProjectAction::LinkFile); };
        m_importToHost.onClick = [this] { m_processor.bridgeClient().projectAction(ProjectAction::ImportToHost); };
        m_saveToFile.onClick = [this] { m_processor.bridgeClient().projectAction(ProjectAction::SaveToFile); };
        m_storeInHost.onClick = [this] { m_processor.bridgeClient().projectAction(ProjectAction::StoreInHost); };
        m_diagnostics.onClick = [this] { setDiagnosticsOpen(!m_diagnosticsOpen); };

        m_logo = juce::ImageFileFormat::loadFrom(BinaryData::BannerLight_png,
                                                 static_cast<size_t>(BinaryData::BannerLight_pngSize));

        m_tooltip = std::make_unique<juce::TooltipWindow>(this, 1000);
        m_tooltip->setLookAndFeel(&m_lookAndFeel);
        m_tooltip->setColour(juce::TooltipWindow::backgroundColourId, EditorStyle::backgroundQuaternaryColor);
        m_tooltip->setColour(juce::TooltipWindow::textColourId, EditorStyle::foregroundPrimaryColor);
        m_tooltip->setColour(juce::TooltipWindow::outlineColourId, EditorStyle::borderColor);

        setSize(editorWidth, editorHeight);
        startTimerHz(refreshFrequencyHz);
        timerCallback();
    }

    PluginEditor::~PluginEditor() {
        stopTimer();
        if (m_tooltip) {
            m_tooltip->setLookAndFeel(nullptr);
            m_tooltip.reset();
        }
        if (m_showing)
            m_processor.bridgeClient().setEditorVisible(false);
    }

    void PluginEditor::paint(juce::Graphics &g) {
        g.fillAll(EditorStyle::backgroundPrimaryColor);

        if (!m_diagnosticsOpen && m_logo.isValid() && !m_logoBounds.isEmpty()) {
            const auto physicalScale = g.getInternalContext().getPhysicalPixelScaleFactor();
            const auto targetWidth = juce::jmax(1, juce::roundToInt(m_logoBounds.getWidth() * physicalScale));
            const auto targetHeight = juce::jmax(1, juce::roundToInt(m_logoBounds.getHeight() * physicalScale));
            if (m_logoDisplay.getWidth() != targetWidth || m_logoDisplay.getHeight() != targetHeight)
                m_logoDisplay = rescaleImage(m_logo, targetWidth, targetHeight);
            g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
            g.drawImageWithin(m_logoDisplay, m_logoBounds.getX(), m_logoBounds.getY(), m_logoBounds.getWidth(),
                              m_logoBounds.getHeight(), juce::RectanglePlacement::centred, false);
        }

        auto statusBar = getLocalBounds().removeFromBottom(statusBarHeight);
        g.setColour(EditorStyle::backgroundSecondaryColor);
        g.fillRect(statusBar);
        g.setColour(EditorStyle::paneSeparatorColor);
        g.fillRect(statusBar.getX(), statusBar.getY(), statusBar.getWidth(), 1);

        g.setColour(m_statusColour);
        g.fillEllipse(static_cast<float>(statusBar.getX() + contentMargin),
                      static_cast<float>(statusBar.getCentreY() - 4), 8.0f, 8.0f);
    }

    void PluginEditor::resized() {
        auto area = getLocalBounds();
        auto statusArea = area.removeFromBottom(statusBarHeight);
        auto statusContent = statusArea.reduced(contentMargin);
        m_diagnostics.setBounds(statusContent.removeFromRight(diagnosticsButtonWidth));
        statusContent.removeFromRight(8);
        m_statusText.setBounds(statusContent.withTrimmedLeft(16));

        auto content = area.reduced(contentMargin);
        if (m_diagnosticsOpen) {
            m_diagnosticsText.setBounds(content);
        } else {
            auto logoArea = content.removeFromTop(logoHeight);
            m_logoBounds = {};
            if (m_logo.isValid()) {
                const auto scale = juce::jmin(static_cast<float>(logoArea.getWidth()) / m_logo.getWidth(),
                                              static_cast<float>(logoArea.getHeight()) / m_logo.getHeight());
                const auto targetWidth = juce::jmax(1, juce::roundToInt(m_logo.getWidth() * scale));
                const auto targetHeight = juce::jmax(1, juce::roundToInt(m_logo.getHeight() * scale));
                m_logoBounds = logoArea.withSizeKeepingCentre(targetWidth, targetHeight);
            }
            content.removeFromTop(logoGap);
            m_reveal.setBounds(content.removeFromTop(buttonHeight));
            content.removeFromTop(buttonGap);
            auto firstRow = content.removeFromTop(buttonHeight);
            content.removeFromTop(gridGap);
            auto secondRow = content.removeFromTop(buttonHeight);
            const auto cellWidth = (firstRow.getWidth() - gridGap) / 2;
            m_importToHost.setBounds(firstRow.removeFromLeft(cellWidth));
            firstRow.removeFromLeft(gridGap);
            m_linkFile.setBounds(firstRow);
            m_saveToFile.setBounds(secondRow.removeFromLeft(cellWidth));
            secondRow.removeFromLeft(gridGap);
            m_storeInHost.setBounds(secondRow);
        }
    }

    void PluginEditor::updateEditorVisibility() {
        const auto showing = isShowing();
        if (showing != m_showing) {
            m_showing = showing;
            m_processor.bridgeClient().setEditorVisible(showing);
        }
    }

    void PluginEditor::setDiagnosticsOpen(bool open) {
        if (m_diagnosticsOpen == open)
            return;
        m_diagnosticsOpen = open;
        m_diagnostics.setButtonText(open ? "Close" : "Diagnostics");

        m_diagnosticsText.setVisible(open);

        const std::array<juce::Component *, 5> projectControls{
            &m_reveal, &m_linkFile, &m_importToHost, &m_saveToFile, &m_storeInHost
        };
        for (auto *control : projectControls)
            control->setVisible(!open);

        resized();
        repaint();
    }

    void PluginEditor::timerCallback() {
        updateEditorVisibility();
        const auto &client = m_processor.bridgeClient();
        const auto status = client.status();
        const auto connected = status.connection == BridgeClient::ConnectionState::Connected;
        if (m_diagnosticsOpen)
            m_diagnosticsText.setText(diagnosticsText(status, client, m_processor.enabledOutputs()), false);
        m_statusText.setText(connectionText(status.connection), juce::dontSendNotification);

        const auto statusColour = status.connection == BridgeClient::ConnectionState::Connected ? EditorStyle::accentColor
            : status.connection == BridgeClient::ConnectionState::Incompatible ? EditorStyle::errorColor
                                                                                : EditorStyle::foregroundSecondaryColor;
        if (statusColour != m_statusColour) {
            m_statusColour = statusColour;
            repaint(0, getHeight() - statusBarHeight, getWidth(), statusBarHeight);
        }

        const auto storage = static_cast<int>(status.storage);
        if (connected) {
            if (m_observedProjectActionRevision != status.projectActionRevision ||
                (m_observedStorage && (*m_observedStorage != storage || m_observedPath != status.externalPath)))
                m_processor.updateHostDisplay(juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged(true));
            m_observedStorage = storage;
            m_observedPath = status.externalPath;
            m_observedProjectActionRevision = status.projectActionRevision;
        }
        const bool external = status.storage == BridgeStateKind::ExternalFile;
        const bool projectActionPending = status.pendingProjectOperation && status.pendingProjectOperation->opcode == ControlOpcode::ProjectAction;
        const bool canChangeProject = connected && !projectActionPending && status.project != ProjectLoadState::Loading &&
            status.audio != AudioPortState::OfflinePreparing && status.audio != AudioPortState::OfflineReady;
        m_linkFile.setEnabled(canChangeProject);
        m_importToHost.setEnabled(canChangeProject);
        m_saveToFile.setEnabled(canChangeProject && (!external || status.externalPath.isEmpty()));
        m_storeInHost.setEnabled(canChangeProject && external && status.externalPath.isNotEmpty());
        m_reveal.setEnabled(connected);
    }

}
