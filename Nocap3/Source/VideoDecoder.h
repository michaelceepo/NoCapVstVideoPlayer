#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <mutex>

#include "VideoFrame.h"

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

class VideoDecoder : private juce::Thread
{
public:
    VideoDecoder();
    ~VideoDecoder() override;

    bool openFile(const juce::File& file);
    void close();

    bool isOpen() const noexcept;
    double getDurationSeconds() const noexcept;
    double getFrameRate() const noexcept;
    juce::String getLoadedFileName() const;
    juce::File getLoadedFile() const;
    juce::String getStatusString() const;
    juce::String getAudioStatusString() const;
    bool hasAudio() const noexcept;
    int getAudioChannelCount() const noexcept;
    double getAudioSampleRate() const noexcept;

    void seekToSeconds(double seconds);
    VideoFrame getFrameNearTime(double seconds);
    void fillAudioBuffer(juce::AudioBuffer<float>& buffer, double startSeconds, double playbackSourceSampleRate, double destinationSampleRate) const;
    void fillAudioBuffer(juce::AudioBuffer<double>& buffer, double startSeconds, double playbackSourceSampleRate, double destinationSampleRate) const;

private:
    struct FormatContextDeleter
    {
        void operator()(AVFormatContext* context) const noexcept;
    };

    struct CodecContextDeleter
    {
        void operator()(AVCodecContext* context) const noexcept;
    };

    struct PacketDeleter
    {
        void operator()(AVPacket* packet) const noexcept;
    };

    struct FrameDeleter
    {
        void operator()(AVFrame* frame) const noexcept;
    };

    using FormatContextPtr = std::unique_ptr<AVFormatContext, FormatContextDeleter>;
    using CodecContextPtr = std::unique_ptr<AVCodecContext, CodecContextDeleter>;
    using PacketPtr = std::unique_ptr<AVPacket, PacketDeleter>;
    using FramePtr = std::unique_ptr<AVFrame, FrameDeleter>;

    void run() override;

    bool openInternal(const juce::File& file, juce::String& errorMessage);
    void closeInternal();
    bool seekInternal(double seconds, bool flushCodec, juce::String& errorMessage);
    bool decodeUntilTarget(double targetSeconds, VideoFrame& outFrame, juce::String& errorMessage);
    bool decodeOneFrame(VideoFrame& outFrame, juce::String& errorMessage);
    bool convertFrameToImage(const AVFrame& sourceFrame, VideoFrame& outFrame, juce::String& errorMessage);
    void decodeAudioInternal();

    void updateStatus(const juce::String& newStatus);
    double clampTime(double seconds) const noexcept;
    double ptsToSeconds(int64_t pts) const noexcept;
    double frameToSeconds(const AVFrame& frame) const noexcept;

    mutable std::mutex stateMutex;
    FormatContextPtr formatContext;
    CodecContextPtr codecContext;
    PacketPtr packet;
    FramePtr decodedFrame;
    SwsContext* swsContext = nullptr;
    juce::HeapBlock<uint8_t> convertedPixels;
    int convertedStride = 0;

    int videoStreamIndex = -1;
    AVRational videoTimeBase { 0, 1 };
    int frameWidth = 0;
    int frameHeight = 0;
    double durationSeconds = 0.0;
    double frameRate = 0.0;
    double lastDecodedTimeSeconds = 0.0;
    double lastRequestedTimeSeconds = 0.0;
    bool seekPending = false;
    bool decoderOpen = false;
    bool audioAvailable = false;
    int audioChannelCount = 0;
    double audioSampleRate = 0.0;

    VideoFrame cachedFrame;
    juce::AudioBuffer<float> audioBuffer;
    juce::File loadedFile;
    juce::String statusString { "No file loaded" };
    juce::String audioStatusString { "No audio stream" };

    std::atomic<double> requestedTimeSeconds { 0.0 };
    std::atomic<bool> requestPending { false };
};
