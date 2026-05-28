#include "VideoDecoder.h"

#include <cmath>
#include <cstring>
#include <vector>

namespace
{
constexpr double kFrameToleranceSeconds = 1.0 / 30.0;
constexpr int kWorkerSleepMs = 4;

template <typename FloatType>
void copyDecodedAudioToBuffer(const juce::AudioBuffer<float>& source,
                              juce::AudioBuffer<FloatType>& destination,
                              double playbackSourceSampleRate,
                              double startSeconds,
                              double destinationSampleRate)
{
    destination.clear();

    if (playbackSourceSampleRate <= 0.0 || destinationSampleRate <= 0.0 || source.getNumSamples() <= 0)
        return;

    const auto sourceSampleCount = source.getNumSamples();
    const auto firstSourcePosition = startSeconds * playbackSourceSampleRate;
    if (firstSourcePosition < 0.0 || firstSourcePosition >= static_cast<double>(sourceSampleCount))
        return;

    const auto sourceChannels = juce::jmax(1, source.getNumChannels());
    const auto sourceStepPerOutputSample = playbackSourceSampleRate / destinationSampleRate;

    for (int channel = 0; channel < destination.getNumChannels(); ++channel)
    {
        const auto sourceChannel = sourceChannels == 1 ? 0 : juce::jmin(channel, sourceChannels - 1);
        const auto* sourceSamples = source.getReadPointer(sourceChannel);
        auto* destinationSamples = destination.getWritePointer(channel);

        for (int sample = 0; sample < destination.getNumSamples(); ++sample)
        {
            const auto sourcePosition = firstSourcePosition + (static_cast<double>(sample) * sourceStepPerOutputSample);
            const auto sourceIndex = static_cast<int>(std::floor(sourcePosition));

            if (sourceIndex < 0 || sourceIndex >= sourceSampleCount)
                break;

            const auto nextSourceIndex = juce::jmin(sourceIndex + 1, sourceSampleCount - 1);
            const auto fractional = static_cast<FloatType>(sourcePosition - static_cast<double>(sourceIndex));
            const auto sampleA = static_cast<FloatType>(sourceSamples[sourceIndex]);
            const auto sampleB = static_cast<FloatType>(sourceSamples[nextSourceIndex]);

            destinationSamples[sample] = sampleA + ((sampleB - sampleA) * fractional);
        }
    }
}
}

void VideoDecoder::FormatContextDeleter::operator()(AVFormatContext* context) const noexcept
{
    if (context != nullptr)
        avformat_close_input(&context);
}

void VideoDecoder::CodecContextDeleter::operator()(AVCodecContext* context) const noexcept
{
    if (context != nullptr)
        avcodec_free_context(&context);
}

void VideoDecoder::PacketDeleter::operator()(AVPacket* packetToFree) const noexcept
{
    if (packetToFree != nullptr)
        av_packet_free(&packetToFree);
}

void VideoDecoder::FrameDeleter::operator()(AVFrame* frameToFree) const noexcept
{
    if (frameToFree != nullptr)
        av_frame_free(&frameToFree);
}

VideoDecoder::VideoDecoder()
    : juce::Thread("NoCapVideoVST Video Decoder")
{
}

VideoDecoder::~VideoDecoder()
{
    close();
}

bool VideoDecoder::openFile(const juce::File& file)
{
    stopThread(2000);

    juce::String errorMessage;

    {
        const std::scoped_lock lock(stateMutex);
        closeInternal();

        if (! openInternal(file, errorMessage))
        {
            updateStatus(errorMessage);
            return false;
        }

        requestedTimeSeconds.store(0.0, std::memory_order_relaxed);
        lastRequestedTimeSeconds = 0.0;
        seekPending = true;
        requestPending.store(true, std::memory_order_relaxed);
    }

    updateStatus("Ready");
    startThread();
    return true;
}

void VideoDecoder::close()
{
    stopThread(2000);

    const std::scoped_lock lock(stateMutex);
    closeInternal();
    updateStatus("No file loaded");
}

bool VideoDecoder::isOpen() const noexcept
{
    const std::scoped_lock lock(stateMutex);
    return decoderOpen;
}

double VideoDecoder::getDurationSeconds() const noexcept
{
    const std::scoped_lock lock(stateMutex);
    return durationSeconds;
}

double VideoDecoder::getFrameRate() const noexcept
{
    const std::scoped_lock lock(stateMutex);
    return frameRate;
}

juce::String VideoDecoder::getLoadedFileName() const
{
    const std::scoped_lock lock(stateMutex);
    return loadedFile.existsAsFile() ? loadedFile.getFileName() : juce::String("No file loaded");
}

juce::File VideoDecoder::getLoadedFile() const
{
    const std::scoped_lock lock(stateMutex);
    return loadedFile;
}

juce::String VideoDecoder::getStatusString() const
{
    const std::scoped_lock lock(stateMutex);
    return statusString;
}

juce::String VideoDecoder::getAudioStatusString() const
{
    const std::scoped_lock lock(stateMutex);
    return audioStatusString;
}

bool VideoDecoder::hasAudio() const noexcept
{
    const std::scoped_lock lock(stateMutex);
    return audioAvailable;
}

int VideoDecoder::getAudioChannelCount() const noexcept
{
    const std::scoped_lock lock(stateMutex);
    return audioChannelCount;
}

double VideoDecoder::getAudioSampleRate() const noexcept
{
    const std::scoped_lock lock(stateMutex);
    return audioSampleRate;
}

void VideoDecoder::seekToSeconds(double seconds)
{
    requestedTimeSeconds.store(seconds, std::memory_order_relaxed);
    requestPending.store(true, std::memory_order_relaxed);
}

VideoFrame VideoDecoder::getFrameNearTime(double seconds)
{
    seekToSeconds(seconds);

    const std::scoped_lock lock(stateMutex);
    return cachedFrame;
}

void VideoDecoder::fillAudioBuffer(juce::AudioBuffer<float>& buffer, double startSeconds, double playbackSourceSampleRate, double destinationSampleRate) const
{
    const std::scoped_lock lock(stateMutex);
    copyDecodedAudioToBuffer(audioBuffer, buffer, playbackSourceSampleRate, startSeconds, destinationSampleRate);
}

void VideoDecoder::fillAudioBuffer(juce::AudioBuffer<double>& buffer, double startSeconds, double playbackSourceSampleRate, double destinationSampleRate) const
{
    const std::scoped_lock lock(stateMutex);
    copyDecodedAudioToBuffer(audioBuffer, buffer, playbackSourceSampleRate, startSeconds, destinationSampleRate);
}

bool VideoDecoder::openInternal(const juce::File& file, juce::String& errorMessage)
{
    if (! file.existsAsFile())
    {
        errorMessage = "File missing";
        return false;
    }

    AVFormatContext* rawFormatContext = nullptr;
    const auto fullPath = file.getFullPathName();
    const auto* utf8Path = fullPath.toRawUTF8();

    if (avformat_open_input(&rawFormatContext, utf8Path, nullptr, nullptr) < 0)
    {
        errorMessage = "Could not open MP4 file";
        return false;
    }

    formatContext.reset(rawFormatContext);

    if (avformat_find_stream_info(formatContext.get(), nullptr) < 0)
    {
        errorMessage = "Could not read stream info";
        closeInternal();
        return false;
    }

    videoStreamIndex = av_find_best_stream(formatContext.get(), AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (videoStreamIndex < 0)
    {
        errorMessage = "No video stream found";
        closeInternal();
        return false;
    }

    AVStream* videoStream = formatContext->streams[videoStreamIndex];
    const AVCodecParameters* codecParameters = videoStream->codecpar;
    const AVCodec* codec = avcodec_find_decoder(codecParameters->codec_id);

    if (codec == nullptr)
    {
        errorMessage = "Unsupported video codec";
        closeInternal();
        return false;
    }

    codecContext.reset(avcodec_alloc_context3(codec));
    if (codecContext == nullptr)
    {
        errorMessage = "Could not allocate codec context";
        closeInternal();
        return false;
    }

    if (avcodec_parameters_to_context(codecContext.get(), codecParameters) < 0)
    {
        errorMessage = "Could not copy codec parameters";
        closeInternal();
        return false;
    }

    if (avcodec_open2(codecContext.get(), codec, nullptr) < 0)
    {
        errorMessage = "Could not open video decoder";
        closeInternal();
        return false;
    }

    packet.reset(av_packet_alloc());
    decodedFrame.reset(av_frame_alloc());

    if (packet == nullptr || decodedFrame == nullptr)
    {
        errorMessage = "Could not allocate FFmpeg packet/frame";
        closeInternal();
        return false;
    }

    frameWidth = codecContext->width;
    frameHeight = codecContext->height;
    videoTimeBase = videoStream->time_base;

    if (formatContext->duration != AV_NOPTS_VALUE)
        durationSeconds = static_cast<double>(formatContext->duration) / static_cast<double>(AV_TIME_BASE);
    else if (videoStream->duration != AV_NOPTS_VALUE)
        durationSeconds = videoStream->duration * av_q2d(videoTimeBase);
    else
        durationSeconds = 0.0;

    if (videoStream->avg_frame_rate.den != 0 && videoStream->avg_frame_rate.num != 0)
        frameRate = av_q2d(videoStream->avg_frame_rate);
    else if (videoStream->r_frame_rate.den != 0 && videoStream->r_frame_rate.num != 0)
        frameRate = av_q2d(videoStream->r_frame_rate);
    else
        frameRate = 30.0;

    decodeAudioInternal();

    swsContext = sws_getCachedContext(nullptr,
                                      frameWidth,
                                      frameHeight,
                                      codecContext->pix_fmt,
                                      frameWidth,
                                      frameHeight,
                                      AV_PIX_FMT_BGRA,
                                      SWS_BILINEAR,
                                      nullptr,
                                      nullptr,
                                      nullptr);

    if (swsContext == nullptr)
    {
        errorMessage = "Could not create pixel conversion context";
        closeInternal();
        return false;
    }

    convertedStride = frameWidth * 4;
    convertedPixels.malloc(static_cast<size_t>(convertedStride * frameHeight), true);

    cachedFrame = {};
    loadedFile = file;
    lastDecodedTimeSeconds = 0.0;
    decoderOpen = true;
    return true;
}

void VideoDecoder::closeInternal()
{
    if (swsContext != nullptr)
    {
        sws_freeContext(swsContext);
        swsContext = nullptr;
    }

    convertedPixels.free();
    convertedStride = 0;
    packet.reset();
    decodedFrame.reset();
    codecContext.reset();
    formatContext.reset();

    videoStreamIndex = -1;
    videoTimeBase = { 0, 1 };
    frameWidth = 0;
    frameHeight = 0;
    durationSeconds = 0.0;
    frameRate = 0.0;
    lastDecodedTimeSeconds = 0.0;
    lastRequestedTimeSeconds = 0.0;
    seekPending = false;
    decoderOpen = false;
    audioAvailable = false;
    audioChannelCount = 0;
    audioSampleRate = 0.0;
    cachedFrame = {};
    audioBuffer.setSize(0, 0);
    loadedFile = {};
    audioStatusString = "No audio stream";
}

void VideoDecoder::decodeAudioInternal()
{
    audioAvailable = false;
    audioChannelCount = 0;
    audioSampleRate = 0.0;
    audioBuffer.setSize(0, 0);
    audioStatusString = "No audio stream";

    const auto audioStreamIndex = av_find_best_stream(formatContext.get(), AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (audioStreamIndex < 0)
        return;

    AVStream* audioStream = formatContext->streams[audioStreamIndex];
    const AVCodecParameters* codecParameters = audioStream->codecpar;
    const AVCodec* codec = avcodec_find_decoder(codecParameters->codec_id);

    if (codec == nullptr)
    {
        audioStatusString = "Unsupported audio codec";
        return;
    }

    CodecContextPtr audioCodecContext(avcodec_alloc_context3(codec));
    if (audioCodecContext == nullptr)
    {
        audioStatusString = "Could not allocate audio decoder";
        return;
    }

    if (avcodec_parameters_to_context(audioCodecContext.get(), codecParameters) < 0)
    {
        audioStatusString = "Could not copy audio codec parameters";
        return;
    }

    if (avcodec_open2(audioCodecContext.get(), codec, nullptr) < 0)
    {
        audioStatusString = "Could not open audio decoder";
        return;
    }

    const int targetChannels = 2;
    const int targetSampleRate = audioCodecContext->sample_rate > 0 ? audioCodecContext->sample_rate : 48000;
    if (targetSampleRate <= 0)
    {
        audioStatusString = "Invalid audio sample rate";
        return;
    }

    AVChannelLayout outputLayout {};
    av_channel_layout_default(&outputLayout, targetChannels);

    SwrContext* resampler = nullptr;
    if (swr_alloc_set_opts2(&resampler,
                            &outputLayout,
                            AV_SAMPLE_FMT_FLT,
                            targetSampleRate,
                            &audioCodecContext->ch_layout,
                            audioCodecContext->sample_fmt,
                            audioCodecContext->sample_rate,
                            0,
                            nullptr) < 0 || resampler == nullptr)
    {
        av_channel_layout_uninit(&outputLayout);
        audioStatusString = "Could not create audio resampler";
        return;
    }

    if (swr_init(resampler) < 0)
    {
        swr_free(&resampler);
        av_channel_layout_uninit(&outputLayout);
        audioStatusString = "Could not initialize audio resampler";
        return;
    }

    PacketPtr audioPacket(av_packet_alloc());
    FramePtr audioFrame(av_frame_alloc());

    if (audioPacket == nullptr || audioFrame == nullptr)
    {
        swr_free(&resampler);
        av_channel_layout_uninit(&outputLayout);
        audioStatusString = "Could not allocate audio packet/frame";
        return;
    }

    std::vector<float> leftChannel;
    std::vector<float> rightChannel;
    juce::String decodeError;

    auto appendResampledFrame = [&](AVFrame* frame)
    {
        const auto delayedSamples = swr_get_delay(resampler, audioCodecContext->sample_rate);
        const auto outputCapacity = static_cast<int>(av_rescale_rnd(delayedSamples + frame->nb_samples,
                                                                    targetSampleRate,
                                                                    audioCodecContext->sample_rate,
                                                                    AV_ROUND_UP));

        if (outputCapacity <= 0)
            return;

        std::vector<float> interleaved(static_cast<size_t>(outputCapacity * targetChannels), 0.0f);
        uint8_t* destinationData[1] = { reinterpret_cast<uint8_t*>(interleaved.data()) };

        const auto convertedSamples = swr_convert(resampler,
                                                  destinationData,
                                                  outputCapacity,
                                                  const_cast<const uint8_t**>(frame->extended_data),
                                                  frame->nb_samples);

        if (convertedSamples <= 0)
            return;

        const auto startingSize = leftChannel.size();
        leftChannel.resize(startingSize + static_cast<size_t>(convertedSamples));
        rightChannel.resize(startingSize + static_cast<size_t>(convertedSamples));

        for (int sample = 0; sample < convertedSamples; ++sample)
        {
            leftChannel[startingSize + static_cast<size_t>(sample)] = interleaved[static_cast<size_t>(sample * 2)];
            rightChannel[startingSize + static_cast<size_t>(sample)] = interleaved[static_cast<size_t>(sample * 2 + 1)];
        }
    };

    while (av_read_frame(formatContext.get(), audioPacket.get()) >= 0)
    {
        if (audioPacket->stream_index != audioStreamIndex)
        {
            av_packet_unref(audioPacket.get());
            continue;
        }

        if (avcodec_send_packet(audioCodecContext.get(), audioPacket.get()) < 0)
        {
            av_packet_unref(audioPacket.get());
            decodeError = "Could not send audio packet";
            break;
        }

        av_packet_unref(audioPacket.get());

        for (;;)
        {
            const auto receiveResult = avcodec_receive_frame(audioCodecContext.get(), audioFrame.get());

            if (receiveResult == AVERROR(EAGAIN) || receiveResult == AVERROR_EOF)
                break;

            if (receiveResult < 0)
            {
                decodeError = "Could not decode audio frame";
                break;
            }

            appendResampledFrame(audioFrame.get());
            av_frame_unref(audioFrame.get());
        }

        if (decodeError.isNotEmpty())
            break;
    }

    if (decodeError.isEmpty())
    {
        avcodec_send_packet(audioCodecContext.get(), nullptr);

        for (;;)
        {
            const auto receiveResult = avcodec_receive_frame(audioCodecContext.get(), audioFrame.get());

            if (receiveResult == AVERROR(EAGAIN) || receiveResult == AVERROR_EOF)
                break;

            if (receiveResult < 0)
            {
                decodeError = "Could not flush audio decoder";
                break;
            }

            appendResampledFrame(audioFrame.get());
            av_frame_unref(audioFrame.get());
        }
    }

    if (decodeError.isEmpty())
    {
        for (;;)
        {
            const auto outputCapacity = static_cast<int>(av_rescale_rnd(swr_get_delay(resampler, targetSampleRate),
                                                                        targetSampleRate,
                                                                        targetSampleRate,
                                                                        AV_ROUND_UP));

            if (outputCapacity <= 0)
                break;

            std::vector<float> interleaved(static_cast<size_t>(outputCapacity * targetChannels), 0.0f);
            uint8_t* destinationData[1] = { reinterpret_cast<uint8_t*>(interleaved.data()) };
            const auto convertedSamples = swr_convert(resampler, destinationData, outputCapacity, nullptr, 0);

            if (convertedSamples <= 0)
                break;

            const auto startingSize = leftChannel.size();
            leftChannel.resize(startingSize + static_cast<size_t>(convertedSamples));
            rightChannel.resize(startingSize + static_cast<size_t>(convertedSamples));

            for (int sample = 0; sample < convertedSamples; ++sample)
            {
                leftChannel[startingSize + static_cast<size_t>(sample)] = interleaved[static_cast<size_t>(sample * 2)];
                rightChannel[startingSize + static_cast<size_t>(sample)] = interleaved[static_cast<size_t>(sample * 2 + 1)];
            }
        }
    }

    swr_free(&resampler);
    av_channel_layout_uninit(&outputLayout);

    if (decodeError.isNotEmpty())
    {
        audioStatusString = decodeError;
        return;
    }

    if (leftChannel.empty())
    {
        audioStatusString = "Audio stream loaded but silent";
        return;
    }

    audioBuffer.setSize(targetChannels, static_cast<int>(leftChannel.size()));
    std::memcpy(audioBuffer.getWritePointer(0), leftChannel.data(), leftChannel.size() * sizeof(float));
    std::memcpy(audioBuffer.getWritePointer(1), rightChannel.data(), rightChannel.size() * sizeof(float));

    audioAvailable = true;
    audioChannelCount = targetChannels;
    audioSampleRate = static_cast<double>(targetSampleRate);
    audioStatusString = "Ready (" + juce::String(targetChannels) + " ch @ " + juce::String(targetSampleRate) + " Hz)";

    av_seek_frame(formatContext.get(), videoStreamIndex, 0, AVSEEK_FLAG_BACKWARD);
    if (codecContext != nullptr)
        avcodec_flush_buffers(codecContext.get());
}

bool VideoDecoder::seekInternal(double seconds, bool flushCodec, juce::String& errorMessage)
{
    if (! decoderOpen || formatContext == nullptr)
        return false;

    const auto clampedTime = clampTime(seconds);
    const int64_t targetPts = av_rescale_q(static_cast<int64_t>(clampedTime * AV_TIME_BASE),
                                           AVRational { 1, AV_TIME_BASE },
                                           videoTimeBase);

    if (av_seek_frame(formatContext.get(), videoStreamIndex, targetPts, AVSEEK_FLAG_BACKWARD) < 0)
    {
        errorMessage = "Seek failed";
        return false;
    }

    if (flushCodec && codecContext != nullptr)
        avcodec_flush_buffers(codecContext.get());

    lastDecodedTimeSeconds = clampedTime;
    return true;
}

bool VideoDecoder::decodeUntilTarget(double targetSeconds, VideoFrame& outFrame, juce::String& errorMessage)
{
    const auto clampedTarget = clampTime(targetSeconds);
    const auto delta = clampedTarget - lastDecodedTimeSeconds;

    if (seekPending || delta < -kFrameToleranceSeconds || delta > 1.0)
    {
        if (! seekInternal(clampedTarget, true, errorMessage))
            return false;

        seekPending = false;
    }

    if (cachedFrame.valid && std::abs(cachedFrame.timeSeconds - clampedTarget) <= kFrameToleranceSeconds)
    {
        outFrame = cachedFrame;
        return true;
    }

    VideoFrame mostRecentFrame = cachedFrame;

    while (! threadShouldExit())
    {
        VideoFrame decoded;
        if (! decodeOneFrame(decoded, errorMessage))
        {
            if (decoded.valid)
                mostRecentFrame = decoded;

            break;
        }

        mostRecentFrame = decoded;

        if (decoded.timeSeconds + kFrameToleranceSeconds >= clampedTarget)
            break;
    }

    if (mostRecentFrame.valid)
    {
        outFrame = mostRecentFrame;
        return true;
    }

    errorMessage = errorMessage.isNotEmpty() ? errorMessage : "No frame available";
    return false;
}

bool VideoDecoder::decodeOneFrame(VideoFrame& outFrame, juce::String& errorMessage)
{
    while (! threadShouldExit())
    {
        const int readResult = av_read_frame(formatContext.get(), packet.get());

        if (readResult == AVERROR_EOF)
        {
            avcodec_send_packet(codecContext.get(), nullptr);
        }
        else if (readResult < 0)
        {
            errorMessage = "Could not read video packet";
            return false;
        }
        else if (packet->stream_index != videoStreamIndex)
        {
            av_packet_unref(packet.get());
            continue;
        }

        if (readResult >= 0)
        {
            if (avcodec_send_packet(codecContext.get(), packet.get()) < 0)
            {
                av_packet_unref(packet.get());
                errorMessage = "Could not send packet to decoder";
                return false;
            }

            av_packet_unref(packet.get());
        }

        for (;;)
        {
            const int receiveResult = avcodec_receive_frame(codecContext.get(), decodedFrame.get());

            if (receiveResult == AVERROR(EAGAIN))
                break;

            if (receiveResult == AVERROR_EOF)
                return false;

            if (receiveResult < 0)
            {
                errorMessage = "Could not receive decoded frame";
                return false;
            }

            if (! convertFrameToImage(*decodedFrame, outFrame, errorMessage))
                return false;

            lastDecodedTimeSeconds = outFrame.timeSeconds;
            return true;
        }
    }

    return false;
}

bool VideoDecoder::convertFrameToImage(const AVFrame& sourceFrame, VideoFrame& outFrame, juce::String& errorMessage)
{
    if (swsContext == nullptr || frameWidth <= 0 || frameHeight <= 0)
    {
        errorMessage = "Video scaler not ready";
        return false;
    }

    uint8_t* destinationData[4] = { convertedPixels.getData(), nullptr, nullptr, nullptr };
    int destinationLinesize[4] = { convertedStride, 0, 0, 0 };

    const int scaledHeight = sws_scale(swsContext,
                                       sourceFrame.data,
                                       sourceFrame.linesize,
                                       0,
                                       frameHeight,
                                       destinationData,
                                       destinationLinesize);

    if (scaledHeight <= 0)
    {
        errorMessage = "Could not convert decoded frame";
        return false;
    }

    juce::Image image(juce::Image::ARGB, frameWidth, frameHeight, true);
    juce::Image::BitmapData bitmapData(image, juce::Image::BitmapData::writeOnly);

    for (int y = 0; y < frameHeight; ++y)
    {
        std::memcpy(bitmapData.getLinePointer(y),
                    convertedPixels.getData() + static_cast<size_t>(y * convertedStride),
                    static_cast<size_t>(convertedStride));
    }

    outFrame.image = std::move(image);
    outFrame.timeSeconds = frameToSeconds(sourceFrame);
    outFrame.valid = true;
    return true;
}

void VideoDecoder::run()
{
    while (! threadShouldExit())
    {
        if (! requestPending.exchange(false, std::memory_order_acq_rel))
        {
            wait(kWorkerSleepMs);
            continue;
        }

        juce::String errorMessage;
        VideoFrame nextFrame;
        const auto targetTime = requestedTimeSeconds.load(std::memory_order_relaxed);

        {
            const std::scoped_lock lock(stateMutex);

            if (! decoderOpen)
                continue;

            if (std::abs(targetTime - lastRequestedTimeSeconds) > 1.0)
                seekPending = true;
            else if (targetTime + kFrameToleranceSeconds < lastDecodedTimeSeconds)
                seekPending = true;

            if (decodeUntilTarget(targetTime, nextFrame, errorMessage))
            {
                cachedFrame = nextFrame;
                lastRequestedTimeSeconds = targetTime;
                statusString = "Ready";
            }
            else if (errorMessage.isNotEmpty())
            {
                statusString = errorMessage;
            }
        }

        if (errorMessage.isNotEmpty())
            wait(10);
    }
}

void VideoDecoder::updateStatus(const juce::String& newStatus)
{
    statusString = newStatus;
}

double VideoDecoder::clampTime(double seconds) const noexcept
{
    if (seconds < 0.0)
        return 0.0;

    if (durationSeconds > 0.0)
        return juce::jlimit(0.0, durationSeconds, seconds);

    return seconds;
}

double VideoDecoder::ptsToSeconds(int64_t pts) const noexcept
{
    if (pts == AV_NOPTS_VALUE)
        return lastDecodedTimeSeconds;

    return static_cast<double>(pts) * av_q2d(videoTimeBase);
}

double VideoDecoder::frameToSeconds(const AVFrame& frame) const noexcept
{
    if (frame.best_effort_timestamp != AV_NOPTS_VALUE)
        return ptsToSeconds(frame.best_effort_timestamp);

    if (frame.pts != AV_NOPTS_VALUE)
        return ptsToSeconds(frame.pts);

    return lastDecodedTimeSeconds;
}
