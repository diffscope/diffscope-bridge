#include "PluginProcessor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>

#include <PluginEditor.h>

namespace DiffScopeBridge {

    namespace {

        constexpr int channelsPerTrack = 2;
        constexpr int outputBusCount = BridgeMaxAudioChannels / channelsPerTrack;
        static_assert(BridgeMaxAudioChannels % channelsPerTrack == 0);
        static_assert(outputBusCount <= std::numeric_limits<int>::digits);

    }

    PluginProcessor::PluginProcessor()
        : AudioProcessor([] {
              BusesProperties buses;
              for (int bus = 0; bus < outputBusCount; ++bus)
                  buses.addBus(false, juce::String("Track ") + juce::String(bus + 1), juce::AudioChannelSet::stereo(), true);
              return buses;
          }()) {
        setLatencySamples(0);
    }

    const juce::String PluginProcessor::getName() const {
        return JucePlugin_Name;
    }

    bool PluginProcessor::acceptsMidi() const {
        return false;
    }

    bool PluginProcessor::producesMidi() const {
        return false;
    }

    double PluginProcessor::getTailLengthSeconds() const {
        return 0.0;
    }

    void PluginProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
        m_sampleRate = sampleRate;
        m_enabledOutputs.store(-1, std::memory_order_relaxed);
        m_bridge.prepare(sampleRate, samplesPerBlock);
    }

    void PluginProcessor::releaseResources() {
        m_enabledOutputs.store(-1, std::memory_order_relaxed);
        m_bridge.release();
    }

    bool PluginProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const {
        return layouts.inputBuses.isEmpty() && layouts.outputBuses.size() == outputBusCount &&
               std::all_of(layouts.outputBuses.begin(), layouts.outputBuses.end(), [](const auto &layout) {
                   return layout.isDisabled() || layout == juce::AudioChannelSet::stereo();
               });
    }

    void PluginProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midiMessages) {
        const auto start = BridgeClient::Clock::now();
        midiMessages.clear();
        buffer.clear();
        const auto frames = buffer.getNumSamples();
        if (frames == 0)
            return;

        std::array<float *, BridgeMaxAudioChannels> outputs{};
        int enabledOutputs = 0;
        for (int bus = 0; bus < outputBusCount; ++bus) {
            if (!getBus(false, bus)->isEnabled())
                continue;
            enabledOutputs |= 1 << bus;
            const auto firstChannel = getChannelIndexInProcessBlockBuffer(false, bus, 0);
            for (int channel = 0; channel < channelsPerTrack; ++channel)
                outputs[bus * channelsPerTrack + channel] = buffer.getWritePointer(firstChannel + channel);
        }
        m_enabledOutputs.store(enabledOutputs, std::memory_order_relaxed);

        auto host = HostTransportState::Unknown;
        std::optional<std::int64_t> frame;
        if (const auto *playHead = getPlayHead()) {
            if (const auto position = playHead->getPosition()) {
                host = position->getIsPlaying() ? HostTransportState::Playing : HostTransportState::Stopped;
                if (const auto samples = position->getTimeInSamples()) {
                    frame = *samples;
                } else if (const auto seconds = position->getTimeInSeconds()) {
                    const auto samples = std::round(*seconds * m_sampleRate);
                    if (std::isfinite(samples) && samples >= double(std::numeric_limits<std::int64_t>::min()) &&
                        samples < double(std::numeric_limits<std::int64_t>::max()))
                        frame = static_cast<std::int64_t>(samples);
                }
            }
        }
        m_bridge.process(outputs, frames, m_sampleRate, host, frame, isNonRealtime(), start);
    }

    bool PluginProcessor::hasEditor() const {
        return true;
    }

    juce::AudioProcessorEditor *PluginProcessor::createEditor() {
        return new PluginEditor(*this);
    }

    int PluginProcessor::getNumPrograms() {
        return 1;
    }

    int PluginProcessor::getCurrentProgram() {
        return 0;
    }

    void PluginProcessor::setCurrentProgram(int) {
    }

    const juce::String PluginProcessor::getProgramName(int) {
        return {};
    }

    void PluginProcessor::changeProgramName(int, const juce::String &) {
    }

    void PluginProcessor::getStateInformation(juce::MemoryBlock &destData) {
        m_bridge.getState(destData);
    }

    void PluginProcessor::setStateInformation(const void *data, int sizeInBytes) {
        m_bridge.setState(data, sizeInBytes);
    }

    BridgeClient &PluginProcessor::bridgeClient() {
        return m_bridge;
    }

    std::optional<std::uint32_t> PluginProcessor::enabledOutputs() const {
        const auto outputs = m_enabledOutputs.load(std::memory_order_relaxed);
        if (outputs < 0)
            return std::nullopt;
        return static_cast<std::uint32_t>(outputs);
    }

}

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() {
    return new DiffScopeBridge::PluginProcessor;
}
