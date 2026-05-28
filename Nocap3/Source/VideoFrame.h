#pragma once

#include <JuceHeader.h>

struct VideoFrame
{
    juce::Image image;
    double timeSeconds = 0.0;
    bool valid = false;
};
