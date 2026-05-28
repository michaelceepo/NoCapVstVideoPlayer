#include "TransportSync.h"

void TransportSync::setDawTimeSeconds(double seconds) noexcept
{
    dawTimeSeconds.store(seconds, std::memory_order_relaxed);
}

double TransportSync::getDawTimeSeconds() const noexcept
{
    return dawTimeSeconds.load(std::memory_order_relaxed);
}

void TransportSync::setPlaying(bool shouldBePlaying) noexcept
{
    isPlaying.store(shouldBePlaying, std::memory_order_relaxed);
}

bool TransportSync::getIsPlaying() const noexcept
{
    return isPlaying.load(std::memory_order_relaxed);
}

void TransportSync::setSampleRate(double newSampleRate) noexcept
{
    sampleRate.store(newSampleRate, std::memory_order_relaxed);
}

double TransportSync::getSampleRate() const noexcept
{
    return sampleRate.load(std::memory_order_relaxed);
}

void TransportSync::setBpm(double newBpm) noexcept
{
    bpm.store(newBpm, std::memory_order_relaxed);
}

double TransportSync::getBpm() const noexcept
{
    return bpm.load(std::memory_order_relaxed);
}

void TransportSync::setPpqPosition(double newPpq) noexcept
{
    ppqPosition.store(newPpq, std::memory_order_relaxed);
}

double TransportSync::getPpqPosition() const noexcept
{
    return ppqPosition.load(std::memory_order_relaxed);
}

void TransportSync::setTimelineAvailable(bool available) noexcept
{
    hasTimeline.store(available, std::memory_order_relaxed);
}

bool TransportSync::getTimelineAvailable() const noexcept
{
    return hasTimeline.load(std::memory_order_relaxed);
}
