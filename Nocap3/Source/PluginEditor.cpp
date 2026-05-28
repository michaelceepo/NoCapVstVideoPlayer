#include "PluginEditor.h"

#include <cmath>

namespace
{
constexpr int kHeaderHeight = 48;
constexpr int kStatusHeight = 170;
constexpr int kOuterMargin = 16;
constexpr int kTimerHz = 30;
const auto kBackground = juce::Colour::fromRGB(12, 16, 22);
const auto kPanel = juce::Colour::fromRGB(20, 26, 36);
const auto kAccent = juce::Colour::fromRGB(28, 88, 184);
const auto kBlue = juce::Colour::fromRGB(72, 164, 255);

juce::Colour getBadgeColour(const juce::String& text)
{
    if (text.containsIgnoreCase("playing"))
        return juce::Colour::fromRGB(33, 140, 88);
    if (text.containsIgnoreCase("preview"))
        return juce::Colour::fromRGB(180, 124, 25);
    return juce::Colour::fromRGB(95, 104, 118);
}
}

NoCapVideoVSTAudioProcessorEditor::NoCapVideoVSTAudioProcessorEditor(NoCapVideoVSTAudioProcessor& processor)
    : AudioProcessorEditor(processor), audioProcessor(processor)
{
    loadButton.onClick = [this] { launchFileChooser(); };
    addAndMakeVisible(loadButton);
    addAndMakeVisible(fitModeBox);
    addAndMakeVisible(previewAudioButton);
    addAndMakeVisible(infoPanelButton);
    addAndMakeVisible(audioRateBox);
    addAndMakeVisible(volumeSlider);
    addAndMakeVisible(volumeLabel);
    addAndMakeVisible(fitModeLabel);
    addAndMakeVisible(audioRateLabel);

    loadButton.setColour(juce::TextButton::buttonColourId, kAccent);
    loadButton.setColour(juce::TextButton::textColourOffId, juce::Colours::white);

    fitModeLabel.setText("Fit", juce::dontSendNotification);
    fitModeLabel.setColour(juce::Label::textColourId, juce::Colours::white);
    fitModeLabel.setJustificationType(juce::Justification::centredLeft);

    fitModeBox.addItem("Fit", 1);
    fitModeBox.addItem("Fill", 2);
    fitModeBox.addItem("Stretch", 3);
    fitModeBox.setSelectedId(1, juce::dontSendNotification);
    fitModeBox.onChange = [this]
    {
        switch (fitModeBox.getSelectedId())
        {
            case 2: videoFitMode = VideoFitMode::fill; break;
            case 3: videoFitMode = VideoFitMode::stretch; break;
            default: videoFitMode = VideoFitMode::fit; break;
        }
        repaint();
    };

    audioRateLabel.setText("Rate", juce::dontSendNotification);
    audioRateLabel.setColour(juce::Label::textColourId, juce::Colours::white);
    audioRateLabel.setJustificationType(juce::Justification::centredLeft);

    audioRateBox.addItem("Auto", 1);
    audioRateBox.addItem("44.1 kHz", 2);
    audioRateBox.addItem("48 kHz", 3);
    audioRateBox.addItem("96 kHz", 4);

    const auto sourceRateOverride = audioProcessor.getAudioSourceSampleRateOverride();
    if (juce::approximatelyEqual(sourceRateOverride, 44100.0))
        audioRateBox.setSelectedId(2, juce::dontSendNotification);
    else if (juce::approximatelyEqual(sourceRateOverride, 48000.0))
        audioRateBox.setSelectedId(3, juce::dontSendNotification);
    else if (juce::approximatelyEqual(sourceRateOverride, 96000.0))
        audioRateBox.setSelectedId(4, juce::dontSendNotification);
    else
        audioRateBox.setSelectedId(1, juce::dontSendNotification);

    audioRateBox.onChange = [this]
    {
        switch (audioRateBox.getSelectedId())
        {
            case 2: audioProcessor.setAudioSourceSampleRateOverride(44100.0); break;
            case 3: audioProcessor.setAudioSourceSampleRateOverride(48000.0); break;
            case 4: audioProcessor.setAudioSourceSampleRateOverride(96000.0); break;
            default: audioProcessor.setAudioSourceSampleRateOverride(0.0); break;
        }
    };

    previewAudioButton.setToggleState(audioProcessor.getPreviewAudioWhenStopped(), juce::dontSendNotification);
    previewAudioButton.setColour(juce::ToggleButton::textColourId, juce::Colours::white);
    previewAudioButton.onClick = [this]
    {
        audioProcessor.setPreviewAudioWhenStopped(previewAudioButton.getToggleState());
    };

    infoPanelButton.setColour(juce::TextButton::buttonColourId, kPanel.brighter(0.15f));
    infoPanelButton.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    infoPanelButton.onClick = [this]
    {
        infoPanelExpanded = ! infoPanelExpanded;
        infoPanelButton.setButtonText(infoPanelExpanded ? "Hide info" : "Show info");
        resized();
        repaint();
    };

    volumeLabel.setText("Vol", juce::dontSendNotification);
    volumeLabel.setColour(juce::Label::textColourId, juce::Colours::white);
    volumeLabel.setJustificationType(juce::Justification::centredLeft);

    volumeSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    volumeSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 56, 24);
    volumeSlider.setRange(0.0, 2.0, 0.01);
    volumeSlider.setValue(audioProcessor.getOutputGainLinear(), juce::dontSendNotification);
    volumeSlider.onValueChange = [this]
    {
        audioProcessor.setOutputGainLinear(volumeSlider.getValue());
    };

    auto configureCaption = [](juce::Label& label, const juce::String& text)
    {
        label.setText(text, juce::dontSendNotification);
        label.setColour(juce::Label::textColourId, juce::Colours::white);
        label.setJustificationType(juce::Justification::centredLeft);
    };

    auto configureEditor = [](juce::Label& label)
    {
        label.setEditable(true, true, false);
        label.setColour(juce::Label::backgroundColourId, kPanel.brighter(0.15f));
        label.setColour(juce::Label::textColourId, juce::Colours::white);
        label.setColour(juce::Label::outlineColourId, kBlue.withAlpha(0.45f));
        label.setJustificationType(juce::Justification::centredLeft);
    };

    configureCaption(offsetLabel, "Offset (sec)");
    configureCaption(startTimecodeLabel, "Start TC");
    configureEditor(offsetValueLabel);
    configureEditor(startTimecodeValueLabel);

    offsetValueLabel.setText(juce::String(audioProcessor.getVideoOffsetSeconds(), 3), juce::dontSendNotification);
    startTimecodeValueLabel.setText(formatTimecode(audioProcessor.getStartTimecodeSeconds()), juce::dontSendNotification);

    offsetValueLabel.onTextChange = [this]
    {
        audioProcessor.setVideoOffsetSeconds(offsetValueLabel.getText().trim().getDoubleValue());
    };

    startTimecodeValueLabel.onTextChange = [this]
    {
        audioProcessor.setStartTimecodeSeconds(parseTimeStringToSeconds(startTimecodeValueLabel.getText()));
        startTimecodeValueLabel.setText(formatTimecode(audioProcessor.getStartTimecodeSeconds()), juce::dontSendNotification);
    };

    addAndMakeVisible(offsetLabel);
    addAndMakeVisible(offsetValueLabel);
    addAndMakeVisible(startTimecodeLabel);
    addAndMakeVisible(startTimecodeValueLabel);

    setResizable(true, true);
    setResizeLimits(640, 420, 1600, 1000);
    setSize(980, 620);

    startTimerHz(kTimerHz);
}

NoCapVideoVSTAudioProcessorEditor::~NoCapVideoVSTAudioProcessorEditor()
{
    stopTimer();
}

void NoCapVideoVSTAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(kBackground);

    g.setColour(kPanel);
    g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(8.0f), 12.0f);

    g.setColour(kBlue.withAlpha(0.75f));
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(8.0f), 12.0f, 2.0f);

    g.setColour(kAccent.withAlpha(0.7f));
    g.drawRoundedRectangle(videoBounds.toFloat().expanded(2.0f), 10.0f, 2.0f);

    g.setColour(juce::Colours::black);
    g.fillRoundedRectangle(videoBounds.toFloat(), 8.0f);

    auto drawBounds = videoBounds;
    auto badgeBounds = drawBounds.removeFromTop(36).removeFromRight(170).reduced(6, 4);

    g.setColour(getBadgeColour(audioBadgeText));
    g.fillRoundedRectangle(badgeBounds.toFloat(), 8.0f);
    g.setColour(juce::Colours::white);
    g.setFont(14.0f);
    g.drawFittedText(audioBadgeText, badgeBounds, juce::Justification::centred, 1);

    if (displayedFrame.valid && displayedFrame.image.isValid())
    {
        auto imageArea = drawBounds;

        if (videoFitMode == VideoFitMode::fit)
        {
            imageArea = juce::RectanglePlacement(juce::RectanglePlacement::centred | juce::RectanglePlacement::onlyReduceInSize)
                            .appliedTo(displayedFrame.image.getBounds().toFloat(), drawBounds.toFloat())
                            .toNearestInt();
        }
        else if (videoFitMode == VideoFitMode::fill)
        {
            const auto source = displayedFrame.image.getBounds().toFloat();
            const auto sourceAspect = source.getWidth() / juce::jmax(1.0f, source.getHeight());
            const auto targetAspect = static_cast<float>(drawBounds.getWidth()) / juce::jmax(1, drawBounds.getHeight());

            if (sourceAspect > targetAspect)
            {
                const auto scaledWidth = static_cast<int>(std::round(drawBounds.getHeight() * sourceAspect));
                imageArea = juce::Rectangle<int>(0, drawBounds.getY(), scaledWidth, drawBounds.getHeight()).withCentre(drawBounds.getCentre());
            }
            else
            {
                const auto scaledHeight = static_cast<int>(std::round(drawBounds.getWidth() / juce::jmax(0.0001f, sourceAspect)));
                imageArea = juce::Rectangle<int>(drawBounds.getX(), 0, drawBounds.getWidth(), scaledHeight).withCentre(drawBounds.getCentre());
            }
        }

        g.saveState();
        g.reduceClipRegion(drawBounds);
        g.drawImage(displayedFrame.image, imageArea.toFloat());
        g.restoreState();
    }
    else
    {
        g.setColour(juce::Colours::darkgrey);
        g.setFont(22.0f);
        g.drawFittedText("No video loaded", drawBounds, juce::Justification::centred, 1);
    }

    if (! infoPanelExpanded)
        return;

    auto footerBounds = getLocalBounds().reduced(kOuterMargin);
    const auto statusArea = footerBounds.removeFromBottom(kStatusHeight).translated(0, -8);

    g.setColour(juce::Colours::white);
    g.setFont(16.0f);

    const auto& decoder = audioProcessor.getVideoDecoder();
    const auto fileName = decoder.getLoadedFileName();
    const auto decoderStatus = decoder.getStatusString();
    const auto audioStatus = decoder.getAudioStatusString();
    const auto frameRate = decoder.getFrameRate();
    const auto displayedTimecodeSeconds = audioProcessor.getDisplayedTimecodeSeconds();

    juce::StringArray lines;
    lines.add("File: " + fileName);
    lines.add("DAW Time (s): " + juce::String(currentDawTimeSeconds, 3));
    lines.add("Video Time (s): " + juce::String(currentVideoTimeSeconds, 3) + " | Offset: " + juce::String(audioProcessor.getVideoOffsetSeconds(), 3));
    lines.add("Video Timecode: " + formatTimecode(displayedTimecodeSeconds));
    lines.add("SMPTE: " + formatSmpteTimecode(displayedTimecodeSeconds, frameRate) + " | FPS: " + juce::String(frameRate, 3));
    lines.add("Host Status: " + hostStatusText + " | " + timelineStatusText);
    lines.add("Mode: " + getFitModeText() + " | Preview stopped: " + juce::String(audioProcessor.getPreviewAudioWhenStopped() ? "On" : "Off"));
    const auto effectiveAudioRate = audioProcessor.getEffectiveAudioSourceSampleRate();
    const auto audioRateMode = audioProcessor.getAudioSourceSampleRateOverride() > 0.0 ? "Forced" : "Auto";
    lines.add("Audio: " + audioStatus + " | Source Rate: " + juce::String(effectiveAudioRate, 0) + " Hz (" + audioRateMode + ") | Gain: " + juce::String(audioProcessor.getOutputGainLinear(), 2) + "x");
    lines.add("Decoder Status: " + decoderStatus);

    auto lineArea = statusArea;
    for (const auto& line : lines)
    {
        auto row = lineArea.removeFromTop(20);
        g.drawFittedText(line, row, juce::Justification::centredLeft, 1);
    }
}

void NoCapVideoVSTAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds().reduced(kOuterMargin);
    auto header = bounds.removeFromTop(kHeaderHeight);

    loadButton.setBounds(header.removeFromLeft(140).reduced(0, 6));
    header.removeFromLeft(10);
    fitModeLabel.setBounds(header.removeFromLeft(28).reduced(0, 6));
    fitModeBox.setBounds(header.removeFromLeft(92).reduced(0, 6));
    header.removeFromLeft(8);
    audioRateLabel.setBounds(header.removeFromLeft(38).reduced(0, 6));
    audioRateBox.setBounds(header.removeFromLeft(96).reduced(0, 6));
    header.removeFromLeft(8);
    previewAudioButton.setBounds(header.removeFromLeft(140).reduced(0, 6));
    header.removeFromLeft(8);
    infoPanelButton.setBounds(header.removeFromLeft(100).reduced(0, 6));
    header.removeFromLeft(10);
    volumeLabel.setBounds(header.removeFromLeft(30).reduced(0, 6));
    volumeSlider.setBounds(header.removeFromLeft(150).reduced(0, 6));
    header.removeFromLeft(12);
    offsetLabel.setBounds(header.removeFromLeft(90).reduced(0, 6));
    offsetValueLabel.setBounds(header.removeFromLeft(120).reduced(0, 6));
    header.removeFromLeft(12);
    startTimecodeLabel.setBounds(header.removeFromLeft(70).reduced(0, 6));
    startTimecodeValueLabel.setBounds(header.removeFromLeft(150).reduced(0, 6));

    bounds.removeFromTop(8);
    if (infoPanelExpanded)
        bounds.removeFromBottom(kStatusHeight);

    videoBounds = bounds.reduced(6);
}

void NoCapVideoVSTAudioProcessorEditor::timerCallback()
{
    updateVideoFrame();
    repaint();
}

void NoCapVideoVSTAudioProcessorEditor::updateVideoFrame()
{
    const auto& sync = audioProcessor.getTransportSync();

    currentDawTimeSeconds = sync.getDawTimeSeconds();
    currentVideoTimeSeconds = audioProcessor.getEffectiveVideoTimeSeconds();
    hostStatusText = sync.getIsPlaying() ? "Playing" : "Stopped";
    timelineStatusText = sync.getTimelineAvailable() ? "Host timeline available" : "No host timeline available";

    if (! audioProcessor.getVideoDecoder().hasAudio())
        audioBadgeText = "Muted";
    else if (sync.getIsPlaying())
        audioBadgeText = "Audio playing";
    else if (audioProcessor.getPreviewAudioWhenStopped())
        audioBadgeText = "Preview stop";
    else
        audioBadgeText = "Stopped";

    if (audioProcessor.getVideoDecoder().isOpen() && sync.getTimelineAvailable())
        displayedFrame = audioProcessor.getVideoDecoder().getFrameNearTime(currentVideoTimeSeconds);
}

void NoCapVideoVSTAudioProcessorEditor::launchFileChooser()
{
    fileChooser = std::make_unique<juce::FileChooser>("Select an MP4 video", juce::File(), "*.mp4");
    const auto chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;

    fileChooser->launchAsync(chooserFlags, [this](const juce::FileChooser& chooser)
    {
        const auto selected = chooser.getResult();
        if (selected.existsAsFile())
            loadVideoFromPath(selected);
    });
}

juce::String NoCapVideoVSTAudioProcessorEditor::formatTimecode(double seconds)
{
    const auto totalMilliseconds = juce::jmax<int64_t>(0, static_cast<int64_t>(std::llround(seconds * 1000.0)));
    const auto hours = totalMilliseconds / 3600000;
    const auto minutes = (totalMilliseconds / 60000) % 60;
    const auto secs = (totalMilliseconds / 1000) % 60;
    const auto millis = totalMilliseconds % 1000;

    return juce::String::formatted("%02lld:%02lld:%02lld.%03lld", hours, minutes, secs, millis);
}

juce::String NoCapVideoVSTAudioProcessorEditor::formatSmpteTimecode(double seconds, double frameRate)
{
    const auto fps = juce::jmax(1, juce::roundToInt(frameRate > 0.0 ? frameRate : 30.0));
    const auto totalFrames = juce::jmax<int64_t>(0, static_cast<int64_t>(std::floor((seconds * fps) + 0.5)));
    const auto frames = totalFrames % fps;
    const auto totalSeconds = totalFrames / fps;
    const auto secs = totalSeconds % 60;
    const auto minutes = (totalSeconds / 60) % 60;
    const auto hours = totalSeconds / 3600;

    return juce::String::formatted("%02lld:%02lld:%02lld:%02lld", hours, minutes, secs, frames);
}

double NoCapVideoVSTAudioProcessorEditor::parseTimeStringToSeconds(const juce::String& text)
{
    const auto trimmed = text.trim();
    if (trimmed.containsChar(':'))
    {
        juce::StringArray parts;
        parts.addTokens(trimmed, ":", "");
        parts.trim();
        parts.removeEmptyStrings();

        if (parts.size() == 3)
            return parts[0].getDoubleValue() * 3600.0 + parts[1].getDoubleValue() * 60.0 + parts[2].getDoubleValue();
    }

    return trimmed.getDoubleValue();
}

juce::String NoCapVideoVSTAudioProcessorEditor::getFitModeText() const
{
    switch (videoFitMode)
    {
        case VideoFitMode::fill: return "Fill";
        case VideoFitMode::stretch: return "Stretch";
        default: return "Fit";
    }
}

bool NoCapVideoVSTAudioProcessorEditor::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& path : files)
    {
        if (path.endsWithIgnoreCase(".mp4"))
            return true;
    }

    return false;
}

void NoCapVideoVSTAudioProcessorEditor::filesDropped(const juce::StringArray& files, int, int)
{
    for (const auto& path : files)
    {
        if (path.endsWithIgnoreCase(".mp4"))
        {
            loadVideoFromPath(juce::File(path));
            return;
        }
    }
}

bool NoCapVideoVSTAudioProcessorEditor::loadVideoFromPath(const juce::File& file)
{
    if (! file.existsAsFile())
        return false;

    const auto loaded = audioProcessor.loadVideoFile(file);
    if (loaded)
    {
        displayedFrame = {};
        updateVideoFrame();
    }

    return loaded;
}
