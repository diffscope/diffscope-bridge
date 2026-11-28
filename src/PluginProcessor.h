#ifndef DIFFSCOPE_BRIDGE_PLUGINPROCESSOR_H
#define DIFFSCOPE_BRIDGE_PLUGINPROCESSOR_H

#include <atomic>
#include <cstdint>
#include <optional>

#include <juce_audio_processors/juce_audio_processors.h>

#include <BridgeClient.h>

namespace DiffScopeBridge {

    class PluginProcessor : public juce::AudioProcessor {
    public:
        PluginProcessor();

        const juce::String getName() const override;
        bool acceptsMidi() const override;
        bool producesMidi() const override;
        double getTailLengthSeconds() const override;
        void prepareToPlay(double sampleRate, int samplesPerBlock) override;
        void releaseResources() override;
        bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
        using juce::AudioProcessor::processBlock;
        void processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midiMessages) override;
        bool hasEditor() const override;
        juce::AudioProcessorEditor *createEditor() override;
        int getNumPrograms() override;
        int getCurrentProgram() override;
        void setCurrentProgram(int index) override;
        const juce::String getProgramName(int index) override;
        void changeProgramName(int index, const juce::String &name) override;
        void getStateInformation(juce::MemoryBlock &destData) override;
        void setStateInformation(const void *data, int sizeInBytes) override;

        BridgeClient &bridgeClient();
        std::optional<std::uint32_t> enabledOutputs() const;

    private:
        BridgeClient m_bridge;
        std::atomic<int> m_enabledOutputs{-1};
        double m_sampleRate{};
    };

}

#endif
