#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
constexpr const char* kStateType = "NoCap2State";
constexpr const char* kVideoPathProperty = "videoPath";
constexpr const char* kVideoOffsetProperty = "videoOffsetSeconds";
constexpr const char* kStartTimecodeProperty = "startTimecodeSeconds";
constexpr const char* kOutputGainProperty = "outputGainLinear";
constexpr const char* kAudioSourceSampleRateOverrideProperty = "audioSourceSampleRateOverride";
constexpr const char* kPreviewWhenStoppedProperty = "previewAudioWhenStopped";
}

NoCapVideoVSTAudioProcessor::NoCapVideoVSTAudioProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
}

NoCapVideoVSTAudioProcessor::~NoCapVideoVSTAudioProcessor() = default;

const juce::String NoCapVideoVSTAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool NoCapVideoVSTAudioProcessor::acceptsMidi() const
{
    return false;
}

bool NoCapVideoVSTAudioProcessor::producesMidi() const
{
    return false;
}

bool NoCapVideoVSTAudioProcessor::isMidiEffect() const
{
    return false;
}

double NoCapVideoVSTAudioProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

int NoCapVideoVSTAudioProcessor::getNumPrograms()
{
    return 1;
}

int NoCapVideoVSTAudioProcessor::getCurrentProgram()
{
    return 0;
}

void NoCapVideoVSTAudioProcessor::setCurrentProgram(int)
{
}

const juce::String NoCapVideoVSTAudioProcessor::getProgramName(int)
{
    return {};
}

void NoCapVideoVSTAudioProcessor::changeProgramName(int, const juce::String&)
{
}

void NoCapVideoVSTAudioProcessor::prepareToPlay(double sampleRate, int)
{
    transportSync.setSampleRate(sampleRate);
}

void NoCapVideoVSTAudioProcessor::releaseResources()
{
}

#if ! JucePlugin_IsMidiEffect
bool NoCapVideoVSTAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto mainInput = layouts.getMainInputChannelSet();
    const auto mainOutput = layouts.getMainOutputChannelSet();

    if (mainInput.isDisabled() || mainOutput.isDisabled())
        return false;

    return mainInput == mainOutput;
}
#endif

void NoCapVideoVSTAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    processBlockInternal(buffer, midiMessages);
}

void NoCapVideoVSTAudioProcessor::processBlock(juce::AudioBuffer<double>& buffer, juce::MidiBuffer& midiMessages)
{
    processBlockInternal(buffer, midiMessages);
}

template <typename FloatType>
void NoCapVideoVSTAudioProcessor::processBlockInternal(juce::AudioBuffer<FloatType>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    updatePlayheadState();
    const auto shouldRenderAudio = transportSync.getTimelineAvailable()
                                && (transportSync.getIsPlaying() || getPreviewAudioWhenStopped())
                                && videoDecoder.hasAudio();

    if (shouldRenderAudio)
    {
        videoDecoder.fillAudioBuffer(buffer,
                                    getEffectiveVideoTimeSeconds(),
                                    getEffectiveAudioSourceSampleRate(),
                                    getSampleRate());
        buffer.applyGain(static_cast<FloatType>(getOutputGainLinear()));
        return;
    }

    const auto totalNumInputChannels = getTotalNumInputChannels();
    const auto totalNumOutputChannels = getTotalNumOutputChannels();

    if (videoDecoder.hasAudio())
        buffer.clear();

    for (auto channel = totalNumInputChannels; channel < totalNumOutputChannels; ++channel)
        buffer.clear(channel, 0, buffer.getNumSamples());
}

void NoCapVideoVSTAudioProcessor::updatePlayheadState() noexcept
{
    transportSync.setTimelineAvailable(false);

    if (auto* playHead = getPlayHead())
    {
#if JUCE_VERSION >= 0x080000
        if (const auto position = playHead->getPosition())
        {
            transportSync.setTimelineAvailable(true);
            transportSync.setPlaying(position->getIsPlaying());

            if (const auto timeInSeconds = position->getTimeInSeconds())
                transportSync.setDawTimeSeconds(*timeInSeconds);
            else if (const auto samplePos = position->getTimeInSamples())
                transportSync.setDawTimeSeconds(static_cast<double>(*samplePos) / juce::jmax(1.0, getSampleRate()));
            else
                transportSync.setTimelineAvailable(false);

            if (const auto bpm = position->getBpm())
                transportSync.setBpm(*bpm);

            if (const auto ppq = position->getPpqPosition())
                transportSync.setPpqPosition(*ppq);

            return;
        }
#else
        juce::AudioPlayHead::CurrentPositionInfo info;
        if (playHead->getCurrentPosition(info))
        {
            transportSync.setTimelineAvailable(true);
            transportSync.setPlaying(info.isPlaying);
            transportSync.setDawTimeSeconds(info.timeInSeconds);
            transportSync.setBpm(info.bpm);
            transportSync.setPpqPosition(info.ppqPosition);
            return;
        }
#endif
    }

    transportSync.setPlaying(false);
}

juce::AudioProcessorEditor* NoCapVideoVSTAudioProcessor::createEditor()
{
    return new NoCapVideoVSTAudioProcessorEditor(*this);
}

bool NoCapVideoVSTAudioProcessor::hasEditor() const
{
    return true;
}

void NoCapVideoVSTAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    state.setProperty(kVideoPathProperty, getLoadedFilePath(), nullptr);
    state.setProperty(kVideoOffsetProperty, getVideoOffsetSeconds(), nullptr);
    state.setProperty(kStartTimecodeProperty, getStartTimecodeSeconds(), nullptr);
    state.setProperty(kOutputGainProperty, getOutputGainLinear(), nullptr);
    state.setProperty(kAudioSourceSampleRateOverrideProperty, getAudioSourceSampleRateOverride(), nullptr);
    state.setProperty(kPreviewWhenStoppedProperty, getPreviewAudioWhenStopped(), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void NoCapVideoVSTAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xmlState = getXmlFromBinary(data, sizeInBytes))
    {
        if (xmlState->hasTagName(kStateType))
        {
            state = juce::ValueTree::fromXml(*xmlState);
            setVideoOffsetSeconds(static_cast<double>(state.getProperty(kVideoOffsetProperty, 0.0)));
            setStartTimecodeSeconds(static_cast<double>(state.getProperty(kStartTimecodeProperty, 0.0)));
            setOutputGainLinear(static_cast<double>(state.getProperty(kOutputGainProperty, 1.0)));
            setAudioSourceSampleRateOverride(static_cast<double>(state.getProperty(kAudioSourceSampleRateOverrideProperty, 0.0)));
            setPreviewAudioWhenStopped(static_cast<bool>(state.getProperty(kPreviewWhenStoppedProperty, false)));

            const auto savedPath = state.getProperty(kVideoPathProperty).toString();
            if (savedPath.isNotEmpty())
            {
                const juce::File restoredFile(savedPath);
                if (restoredFile.existsAsFile())
                {
                    loadVideoFile(restoredFile);
                    lastStateMessage = "Restored previous video file";
                }
                else
                {
                    lastStateMessage = "File missing";
                }
            }
        }
    }
}

TransportSync& NoCapVideoVSTAudioProcessor::getTransportSync() noexcept
{
    return transportSync;
}

const TransportSync& NoCapVideoVSTAudioProcessor::getTransportSync() const noexcept
{
    return transportSync;
}

VideoDecoder& NoCapVideoVSTAudioProcessor::getVideoDecoder() noexcept
{
    return videoDecoder;
}

const VideoDecoder& NoCapVideoVSTAudioProcessor::getVideoDecoder() const noexcept
{
    return videoDecoder;
}

bool NoCapVideoVSTAudioProcessor::loadVideoFile(const juce::File& file)
{
    const auto opened = videoDecoder.openFile(file);

    if (opened)
    {
        state.setProperty(kVideoPathProperty, file.getFullPathName(), nullptr);
        lastStateMessage = "Loaded video file";
    }
    else
    {
        lastStateMessage = videoDecoder.getStatusString();
    }

    return opened;
}

juce::String NoCapVideoVSTAudioProcessor::getLoadedFilePath() const
{
    const auto file = videoDecoder.getLoadedFile();
    return file.existsAsFile() ? file.getFullPathName() : state.getProperty(kVideoPathProperty).toString();
}

juce::String NoCapVideoVSTAudioProcessor::getLastStateMessage() const
{
    return lastStateMessage;
}

void NoCapVideoVSTAudioProcessor::setVideoOffsetSeconds(double newOffsetSeconds)
{
    videoOffsetSeconds.store(newOffsetSeconds, std::memory_order_relaxed);
    state.setProperty(kVideoOffsetProperty, newOffsetSeconds, nullptr);
}

double NoCapVideoVSTAudioProcessor::getVideoOffsetSeconds() const noexcept
{
    return videoOffsetSeconds.load(std::memory_order_relaxed);
}

void NoCapVideoVSTAudioProcessor::setStartTimecodeSeconds(double newStartTimecodeSeconds)
{
    startTimecodeSeconds.store(newStartTimecodeSeconds, std::memory_order_relaxed);
    state.setProperty(kStartTimecodeProperty, newStartTimecodeSeconds, nullptr);
}

double NoCapVideoVSTAudioProcessor::getStartTimecodeSeconds() const noexcept
{
    return startTimecodeSeconds.load(std::memory_order_relaxed);
}

void NoCapVideoVSTAudioProcessor::setOutputGainLinear(double newGain) noexcept
{
    const auto clampedGain = juce::jlimit(0.0, 2.0, newGain);
    outputGainLinear.store(clampedGain, std::memory_order_relaxed);
    state.setProperty(kOutputGainProperty, clampedGain, nullptr);
}

double NoCapVideoVSTAudioProcessor::getOutputGainLinear() const noexcept
{
    return outputGainLinear.load(std::memory_order_relaxed);
}

void NoCapVideoVSTAudioProcessor::setAudioSourceSampleRateOverride(double newSampleRate) noexcept
{
    const auto sanitizedSampleRate = newSampleRate > 0.0 ? juce::jlimit(8000.0, 192000.0, newSampleRate) : 0.0;
    audioSourceSampleRateOverride.store(sanitizedSampleRate, std::memory_order_relaxed);
    state.setProperty(kAudioSourceSampleRateOverrideProperty, sanitizedSampleRate, nullptr);
}

double NoCapVideoVSTAudioProcessor::getAudioSourceSampleRateOverride() const noexcept
{
    return audioSourceSampleRateOverride.load(std::memory_order_relaxed);
}

double NoCapVideoVSTAudioProcessor::getEffectiveAudioSourceSampleRate() const noexcept
{
    const auto overrideSampleRate = getAudioSourceSampleRateOverride();
    return overrideSampleRate > 0.0 ? overrideSampleRate : videoDecoder.getAudioSampleRate();
}

void NoCapVideoVSTAudioProcessor::setPreviewAudioWhenStopped(bool shouldPreview) noexcept
{
    previewAudioWhenStopped.store(shouldPreview, std::memory_order_relaxed);
    state.setProperty(kPreviewWhenStoppedProperty, shouldPreview, nullptr);
}

bool NoCapVideoVSTAudioProcessor::getPreviewAudioWhenStopped() const noexcept
{
    return previewAudioWhenStopped.load(std::memory_order_relaxed);
}

double NoCapVideoVSTAudioProcessor::getEffectiveVideoTimeSeconds() const noexcept
{
    return juce::jmax(0.0, transportSync.getDawTimeSeconds() + getVideoOffsetSeconds());
}

double NoCapVideoVSTAudioProcessor::getDisplayedTimecodeSeconds() const noexcept
{
    return juce::jmax(0.0, getEffectiveVideoTimeSeconds() + getStartTimecodeSeconds());
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NoCapVideoVSTAudioProcessor();
}
