#pragma once

#include <atomic>

class TransportSync
{
public:
    void setDawTimeSeconds(double seconds) noexcept;
    double getDawTimeSeconds() const noexcept;

    void setPlaying(bool shouldBePlaying) noexcept;
    bool getIsPlaying() const noexcept;

    void setSampleRate(double newSampleRate) noexcept;
    double getSampleRate() const noexcept;

    void setBpm(double newBpm) noexcept;
    double getBpm() const noexcept;

    void setPpqPosition(double newPpq) noexcept;
    double getPpqPosition() const noexcept;

    void setTimelineAvailable(bool available) noexcept;
    bool getTimelineAvailable() const noexcept;

    std::atomic<double> dawTimeSeconds { 0.0 };
    std::atomic<bool> isPlaying { false };
    std::atomic<double> sampleRate { 44100.0 };
    std::atomic<double> bpm { 120.0 };
    std::atomic<double> ppqPosition { 0.0 };
    std::atomic<bool> hasTimeline { false };
};
