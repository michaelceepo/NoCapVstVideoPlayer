#pragma once

#include <JuceHeader.h>

#include "PluginProcessor.h"

class NoCapVideoVSTAudioProcessorEditor : public juce::AudioProcessorEditor,
                                          private juce::Timer,
                                          public juce::FileDragAndDropTarget
{
public:
    explicit NoCapVideoVSTAudioProcessorEditor(NoCapVideoVSTAudioProcessor&);
    ~NoCapVideoVSTAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    enum class VideoFitMode
    {
        fit,
        fill,
        stretch
    };

    void timerCallback() override;
    void updateVideoFrame();
    void launchFileChooser();
    bool loadVideoFromPath(const juce::File& file);
    static double parseTimeStringToSeconds(const juce::String& text);
    static juce::String formatTimecode(double seconds);
    static juce::String formatSmpteTimecode(double seconds, double frameRate);
    juce::String getFitModeText() const;

    NoCapVideoVSTAudioProcessor& audioProcessor;
    juce::TextButton loadButton { "Load MP4" };
    juce::ComboBox fitModeBox;
    juce::ToggleButton previewAudioButton { "Preview stopped" };
    juce::TextButton infoPanelButton { "Hide info" };
    juce::ComboBox audioRateBox;
    juce::Slider volumeSlider;
    juce::Label volumeLabel;
    juce::Label fitModeLabel;
    juce::Label audioRateLabel;
    juce::Label offsetLabel;
    juce::Label offsetValueLabel;
    juce::Label startTimecodeLabel;
    juce::Label startTimecodeValueLabel;
    std::unique_ptr<juce::FileChooser> fileChooser;

    VideoFrame displayedFrame;
    juce::Rectangle<int> videoBounds;
    juce::String hostStatusText { "Stopped" };
    juce::String timelineStatusText { "No host timeline available" };
    juce::String audioBadgeText { "Stopped" };
    double currentDawTimeSeconds = 0.0;
    double currentVideoTimeSeconds = 0.0;
    bool infoPanelExpanded = true;
    VideoFitMode videoFitMode = VideoFitMode::fit;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NoCapVideoVSTAudioProcessorEditor)
};
