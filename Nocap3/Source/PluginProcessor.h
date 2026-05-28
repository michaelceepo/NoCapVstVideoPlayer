#pragma once

#include <JuceHeader.h>

#include "TransportSync.h"
#include "VideoDecoder.h"

class NoCapVideoVSTAudioProcessor : public juce::AudioProcessor
{
public:
    NoCapVideoVSTAudioProcessor();
    ~NoCapVideoVSTAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

#if ! JucePlugin_IsMidiEffect
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
#endif

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock(juce::AudioBuffer<double>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    TransportSync& getTransportSync() noexcept;
    const TransportSync& getTransportSync() const noexcept;

    VideoDecoder& getVideoDecoder() noexcept;
    const VideoDecoder& getVideoDecoder() const noexcept;

    bool loadVideoFile(const juce::File& file);
    juce::String getLoadedFilePath() const;
    juce::String getLastStateMessage() const;
    void setVideoOffsetSeconds(double newOffsetSeconds);
    double getVideoOffsetSeconds() const noexcept;
    void setStartTimecodeSeconds(double newStartTimecodeSeconds);
    double getStartTimecodeSeconds() const noexcept;
    void setOutputGainLinear(double newGain) noexcept;
    double getOutputGainLinear() const noexcept;
    void setAudioSourceSampleRateOverride(double newSampleRate) noexcept;
    double getAudioSourceSampleRateOverride() const noexcept;
    double getEffectiveAudioSourceSampleRate() const noexcept;
    void setPreviewAudioWhenStopped(bool shouldPreview) noexcept;
    bool getPreviewAudioWhenStopped() const noexcept;
    double getEffectiveVideoTimeSeconds() const noexcept;
    double getDisplayedTimecodeSeconds() const noexcept;

private:
    template <typename FloatType>
    void processBlockInternal(juce::AudioBuffer<FloatType>& buffer, juce::MidiBuffer& midiMessages);

    void updatePlayheadState() noexcept;

    TransportSync transportSync;
    VideoDecoder videoDecoder;
    juce::ValueTree state { "NoCap2State" };
    juce::String lastStateMessage { "No file loaded" };
    std::atomic<double> videoOffsetSeconds { 0.0 };
    std::atomic<double> startTimecodeSeconds { 0.0 };
    std::atomic<double> outputGainLinear { 1.0 };
    std::atomic<double> audioSourceSampleRateOverride { 0.0 };
    std::atomic<bool> previewAudioWhenStopped { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NoCapVideoVSTAudioProcessor)
};
