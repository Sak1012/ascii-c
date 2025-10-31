#include "AsciiService.hpp"

#include <oatpp/core/Types.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavformat/avio.h>
#include <libavutil/avutil.h>
#include <libavutil/error.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

namespace {

struct ConversionOutcome {
  bool success = false;
  bool isVideo = false;
  std::vector<std::string> frames;
  std::vector<double> frameDurationsMs;
  int frameWidth = 0;
  int frameHeight = 0;
  std::string errorMessage;
};

struct MemoryBuffer {
  const uint8_t* data = nullptr;
  size_t totalSize = 0;
  size_t position = 0;
};

int readPacket(void* opaque, uint8_t* buffer, int bufferSize) {
  auto* source = static_cast<MemoryBuffer*>(opaque);
  if (source == nullptr || buffer == nullptr || bufferSize <= 0) {
    return AVERROR(EINVAL);
  }

  const size_t remaining = (source->position < source->totalSize)
                               ? (source->totalSize - source->position)
                               : 0;
  if (remaining == 0) {
    return AVERROR_EOF;
  }

  const size_t copySize = std::min(static_cast<size_t>(bufferSize), remaining);
  std::memcpy(buffer, source->data + source->position, copySize);
  source->position += copySize;
  return static_cast<int>(copySize);
}

int64_t seekMemory(void* opaque, int64_t offset, int whence) {
  auto* source = static_cast<MemoryBuffer*>(opaque);
  if (source == nullptr) {
    return AVERROR(EINVAL);
  }

  if (whence == AVSEEK_SIZE) {
    return static_cast<int64_t>(source->totalSize);
  }

  int64_t newPosition = 0;

  switch (whence) {
  case SEEK_SET:
    newPosition = offset;
    break;
  case SEEK_CUR:
    newPosition = static_cast<int64_t>(source->position) + offset;
    break;
  case SEEK_END:
    newPosition = static_cast<int64_t>(source->totalSize) + offset;
    break;
  default:
    return AVERROR(EINVAL);
  }

  if (newPosition < 0 || static_cast<size_t>(newPosition) > source->totalSize) {
    return AVERROR(EINVAL);
  }

  source->position = static_cast<size_t>(newPosition);
  return newPosition;
}

std::string ffmpegErrorString(int errorCode) {
  std::array<char, AV_ERROR_MAX_STRING_SIZE> buffer{};
  buffer.fill(0);
  av_strerror(errorCode, buffer.data(), buffer.size());
  return std::string(buffer.data());
}

std::string frameToAscii(const uint8_t* grayscaleData,
                         int lineSize,
                         int width,
                         int height,
                         const std::string& palette) {
  if (grayscaleData == nullptr || lineSize <= 0 || width <= 0 || height <= 0 || palette.empty()) {
    return {};
  }

  std::string ascii;
  ascii.reserve(static_cast<size_t>(height) * static_cast<size_t>(width + 1));
  const size_t paletteLastIndex = palette.size() - 1;

  for (int y = 0; y < height; ++y) {
    const uint8_t* row = grayscaleData + static_cast<size_t>(y) * static_cast<size_t>(lineSize);
    for (int x = 0; x < width; ++x) {
      const uint8_t value = row[x];
      const size_t paletteIndex = (static_cast<size_t>(value) * paletteLastIndex + 127) / 255;
      ascii.push_back(palette[paletteIndex]);
    }
    ascii.push_back('\n');
  }

  return ascii;
}

int computeTargetWidth(int originalWidth) {
  constexpr int maxWidth = 240;
  if (originalWidth <= 0) {
    return 0;
  }
  return std::max(1, std::min(originalWidth, maxWidth));
}

int computeTargetHeight(int originalWidth, int originalHeight, int targetWidth) {
  if (originalWidth <= 0 || originalHeight <= 0 || targetWidth <= 0) {
    return 0;
  }

  const double scale = static_cast<double>(originalWidth) / static_cast<double>(targetWidth);
  const double aspectCorrection = 0.5; // adjust for character aspect ratio
  const int scaledHeight = static_cast<int>(std::round((static_cast<double>(originalHeight) / scale) * aspectCorrection));
  return std::max(1, scaledHeight);
}

ConversionOutcome convertBufferToAscii(const std::string& palette,
                                       const uint8_t* mediaBytes,
                                       size_t mediaSize) {
  ConversionOutcome outcome;

  if (mediaBytes == nullptr || mediaSize == 0) {
    outcome.errorMessage = "Media payload is empty.";
    return outcome;
  }

  MemoryBuffer memoryBuffer{mediaBytes, mediaSize, 0};

  constexpr int avioBufferSize = 4 * 1024;
  unsigned char* avioBuffer = static_cast<unsigned char*>(av_malloc(avioBufferSize));
  if (avioBuffer == nullptr) {
    outcome.errorMessage = "Failed to allocate buffer for media decoding.";
    return outcome;
  }

  AVIOContext* avioContext = avio_alloc_context(avioBuffer,
                                                avioBufferSize,
                                                0,
                                                &memoryBuffer,
                                                &readPacket,
                                                nullptr,
                                                &seekMemory);
  if (avioContext == nullptr) {
    av_free(avioBuffer);
    outcome.errorMessage = "Failed to allocate AVIO context for media decoding.";
    return outcome;
  }

  AVFormatContext* formatContext = avformat_alloc_context();
  if (formatContext == nullptr) {
    av_free(avioContext->buffer);
    avioContext->buffer = nullptr;
    avio_context_free(&avioContext);
    outcome.errorMessage = "Failed to allocate AVFormatContext.";
    return outcome;
  }

  formatContext->pb = avioContext;
  formatContext->flags |= AVFMT_FLAG_CUSTOM_IO;

  int result = avformat_open_input(&formatContext, nullptr, nullptr, nullptr);
  if (result < 0) {
    avformat_free_context(formatContext);
    formatContext = nullptr;
    av_free(avioContext->buffer);
    avioContext->buffer = nullptr;
    avio_context_free(&avioContext);
    outcome.errorMessage = "Failed to open media input: " + ffmpegErrorString(result);
    return outcome;
  }

  result = avformat_find_stream_info(formatContext, nullptr);
  if (result < 0) {
    avformat_close_input(&formatContext);
    av_free(avioContext->buffer);
    avioContext->buffer = nullptr;
    avio_context_free(&avioContext);
    outcome.errorMessage = "Failed to read media stream info: " + ffmpegErrorString(result);
    return outcome;
  }

  const int streamIndex = av_find_best_stream(formatContext, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
  if (streamIndex < 0) {
    avformat_close_input(&formatContext);
    av_free(avioContext->buffer);
    avioContext->buffer = nullptr;
    avio_context_free(&avioContext);
    outcome.errorMessage = "Unable to locate a video stream in the provided media.";
    return outcome;
  }

  AVStream* videoStream = formatContext->streams[streamIndex];
  const AVCodec* decoder = avcodec_find_decoder(videoStream->codecpar->codec_id);
  if (decoder == nullptr) {
    avformat_close_input(&formatContext);
    av_free(avioContext->buffer);
    avioContext->buffer = nullptr;
    avio_context_free(&avioContext);
    outcome.errorMessage = "No suitable decoder found for the provided media.";
    return outcome;
  }

  AVCodecContext* codecContext = avcodec_alloc_context3(decoder);
  if (codecContext == nullptr) {
    avformat_close_input(&formatContext);
    av_free(avioContext->buffer);
    avioContext->buffer = nullptr;
    avio_context_free(&avioContext);
    outcome.errorMessage = "Failed to allocate codec context.";
    return outcome;
  }

  result = avcodec_parameters_to_context(codecContext, videoStream->codecpar);
  if (result < 0) {
    avcodec_free_context(&codecContext);
    avformat_close_input(&formatContext);
    av_free(avioContext->buffer);
    avioContext->buffer = nullptr;
    avio_context_free(&avioContext);
    outcome.errorMessage = "Failed to load codec parameters: " + ffmpegErrorString(result);
    return outcome;
  }

  result = avcodec_open2(codecContext, decoder, nullptr);
  if (result < 0) {
    avcodec_free_context(&codecContext);
    avformat_close_input(&formatContext);
    av_free(avioContext->buffer);
    avioContext->buffer = nullptr;
    avio_context_free(&avioContext);
    outcome.errorMessage = "Failed to open codec: " + ffmpegErrorString(result);
    return outcome;
  }

  AVFrame* frame = av_frame_alloc();
  AVPacket* packet = av_packet_alloc();
  if (frame == nullptr || packet == nullptr) {
    if (packet != nullptr) {
      av_packet_free(&packet);
    }
    if (frame != nullptr) {
      av_frame_free(&frame);
    }
    avcodec_free_context(&codecContext);
    avformat_close_input(&formatContext);
    av_free(avioContext->buffer);
    avioContext->buffer = nullptr;
    avio_context_free(&avioContext);
    outcome.errorMessage = "Failed to allocate frame or packet for decoding.";
    return outcome;
  }

  SwsContext* swsContext = nullptr;
  uint8_t* convertedData[4] = {nullptr, nullptr, nullptr, nullptr};
  int convertedLineSize[4] = {0, 0, 0, 0};

  int currentSourceWidth = 0;
  int currentSourceHeight = 0;
  AVPixelFormat currentSourceFormat = AV_PIX_FMT_NONE;
  int targetWidth = 0;
  int targetHeight = 0;

  size_t frameCounter = 0;
  int scaledFrameWidth = 0;
  int scaledFrameHeight = 0;
  std::vector<std::string> frameTexts;
  std::vector<double> frameTimestamps;
  const double timeBase = av_q2d(videoStream->time_base);
  double fallbackFrameDurationSec = 0.0;
  if (videoStream->avg_frame_rate.num > 0 && videoStream->avg_frame_rate.den > 0) {
    const double fps = av_q2d(videoStream->avg_frame_rate);
    if (fps > 0.0) {
      fallbackFrameDurationSec = 1.0 / fps;
    }
  }

  auto cleanupScalingResources = [&]() {
    if (convertedData[0] != nullptr) {
      av_freep(&convertedData[0]);
    }
    if (swsContext != nullptr) {
      sws_freeContext(swsContext);
      swsContext = nullptr;
    }
    currentSourceWidth = 0;
    currentSourceHeight = 0;
    currentSourceFormat = AV_PIX_FMT_NONE;
    targetWidth = 0;
    targetHeight = 0;
  };

  auto ensureScaler = [&](int sourceWidth, int sourceHeight, AVPixelFormat sourceFormat) -> bool {
    if (sourceWidth <= 0 || sourceHeight <= 0) {
      outcome.errorMessage = "Invalid frame dimensions encountered during decoding.";
      return false;
    }

    if (sourceWidth == currentSourceWidth &&
        sourceHeight == currentSourceHeight &&
        sourceFormat == currentSourceFormat &&
        swsContext != nullptr &&
        convertedData[0] != nullptr) {
      return true;
    }

    cleanupScalingResources();

    currentSourceWidth = sourceWidth;
    currentSourceHeight = sourceHeight;
    currentSourceFormat = sourceFormat;

    targetWidth = computeTargetWidth(sourceWidth);
    targetHeight = computeTargetHeight(sourceWidth, sourceHeight, targetWidth);

    swsContext = sws_getContext(
        sourceWidth,
        sourceHeight,
        sourceFormat,
        targetWidth,
        targetHeight,
        AV_PIX_FMT_GRAY8,
        SWS_BILINEAR,
        nullptr,
        nullptr,
        nullptr);

    if (swsContext == nullptr) {
      outcome.errorMessage = "Failed to initialise scaler for frame conversion.";
      return false;
    }

    const int allocationResult = av_image_alloc(convertedData,
                                                convertedLineSize,
                                                targetWidth,
                                                targetHeight,
                                                AV_PIX_FMT_GRAY8,
                                                1);
    if (allocationResult < 0) {
      outcome.errorMessage = "Failed to allocate grayscale frame buffer: " + ffmpegErrorString(allocationResult);
      cleanupScalingResources();
      return false;
    }

    return true;
  };

  auto processFrame = [&](AVFrame* decodedFrame) -> bool {
    if (!ensureScaler(decodedFrame->width, decodedFrame->height, static_cast<AVPixelFormat>(decodedFrame->format))) {
      return false;
    }

    scaledFrameWidth = targetWidth;
    scaledFrameHeight = targetHeight;

    const int scaled = sws_scale(
        swsContext,
        decodedFrame->data,
        decodedFrame->linesize,
        0,
        decodedFrame->height,
        convertedData,
        convertedLineSize);

    if (scaled <= 0) {
      outcome.errorMessage = "Failed to scale frame for ASCII conversion.";
      return false;
    }

    ++frameCounter;
    frameTexts.push_back(frameToAscii(convertedData[0], convertedLineSize[0], targetWidth, targetHeight, palette));

    double timestampSec = 0.0;
    if (decodedFrame->best_effort_timestamp != AV_NOPTS_VALUE) {
      timestampSec = decodedFrame->best_effort_timestamp * timeBase;
    } else if (decodedFrame->pts != AV_NOPTS_VALUE) {
      timestampSec = decodedFrame->pts * timeBase;
    } else if (fallbackFrameDurationSec > 0.0) {
      timestampSec = static_cast<double>(frameCounter - 1) * fallbackFrameDurationSec;
    } else if (!frameTimestamps.empty()) {
      timestampSec = frameTimestamps.back();
    }
    frameTimestamps.push_back(timestampSec);
    return true;
  };

  auto drainDecoder = [&]() -> bool {
    while (true) {
      const int receiveResult = avcodec_receive_frame(codecContext, frame);
      if (receiveResult == AVERROR(EAGAIN) || receiveResult == AVERROR_EOF) {
        return true;
      }
      if (receiveResult < 0) {
        outcome.errorMessage = "Error while decoding frame: " + ffmpegErrorString(receiveResult);
        return false;
      }
      if (!processFrame(frame)) {
        return false;
      }
    }
  };

  while (av_read_frame(formatContext, packet) >= 0) {
    if (packet->stream_index == streamIndex) {
      result = avcodec_send_packet(codecContext, packet);
      if (result == AVERROR(EAGAIN)) {
        if (!drainDecoder()) {
          av_packet_unref(packet);
          break;
        }
        result = avcodec_send_packet(codecContext, packet);
      }
      if (result < 0) {
        outcome.errorMessage = "Failed to send packet to decoder: " + ffmpegErrorString(result);
        av_packet_unref(packet);
        break;
      }
      if (!drainDecoder()) {
        av_packet_unref(packet);
        break;
      }
    }
    av_packet_unref(packet);
    if (!outcome.errorMessage.empty()) {
      break;
    }
  }

  if (outcome.errorMessage.empty()) {
    result = avcodec_send_packet(codecContext, nullptr);
    if (result >= 0 || result == AVERROR_EOF) {
      drainDecoder();
    } else if (result != AVERROR_EOF) {
      outcome.errorMessage = "Failed to flush decoder: " + ffmpegErrorString(result);
    }
  }

  if (frameCounter == 0 && outcome.errorMessage.empty()) {
    outcome.errorMessage = "No decodable frames were found in the media.";
  }

  if (!outcome.errorMessage.empty()) {
    outcome.success = false;
  } else {
    outcome.success = true;
    outcome.frames = std::move(frameTexts);
    outcome.isVideo = outcome.frames.size() > 1;
    outcome.frameWidth = scaledFrameWidth;
    outcome.frameHeight = scaledFrameHeight;
    if (outcome.frameWidth == 0 && !outcome.frames.empty()) {
      auto pos = outcome.frames.front().find('\n');
      if (pos != std::string::npos) {
        outcome.frameWidth = static_cast<int>(pos);
      } else {
        outcome.frameWidth = static_cast<int>(outcome.frames.front().size());
      }
    }
    if (outcome.frameHeight == 0 && !outcome.frames.empty()) {
      outcome.frameHeight = static_cast<int>(std::count(outcome.frames.front().begin(), outcome.frames.front().end(), '\n'));
      if (outcome.frameHeight == 0 && outcome.frameWidth > 0) {
        outcome.frameHeight = 1;
      }
    }

    if (!frameTimestamps.empty() && outcome.frames.size() == frameTimestamps.size() && outcome.isVideo) {
      std::vector<double> durations;
      durations.reserve(outcome.frames.size());
      for (std::size_t i = 0; i < outcome.frames.size(); ++i) {
        double durationSec = fallbackFrameDurationSec > 0.0 ? fallbackFrameDurationSec : 0.1;
        if (i + 1 < frameTimestamps.size()) {
          const double delta = frameTimestamps[i + 1] - frameTimestamps[i];
          if (delta > 1e-6) {
            durationSec = delta;
          }
        } else if (!durations.empty()) {
          durationSec = durations.back() / 1000.0;
        }
        if (durationSec <= 1e-6) {
          durationSec = fallbackFrameDurationSec > 0.0 ? fallbackFrameDurationSec : 0.1;
        }
        durations.push_back(durationSec * 1000.0);
      }
      if (durations.size() < outcome.frames.size()) {
        const double fallbackMs = fallbackFrameDurationSec > 0.0 ? fallbackFrameDurationSec * 1000.0 : 100.0;
        durations.resize(outcome.frames.size(), fallbackMs);
      }
      outcome.frameDurationsMs = std::move(durations);
    } else if (outcome.isVideo) {
      const double fallbackMs = fallbackFrameDurationSec > 0.0 ? fallbackFrameDurationSec * 1000.0 : 100.0;
      outcome.frameDurationsMs.assign(outcome.frames.size(), fallbackMs);
    } else if (outcome.frames.size() == 1) {
      outcome.frameDurationsMs.clear();
    }
  }

  cleanupScalingResources();

  av_packet_free(&packet);
  av_frame_free(&frame);
  avcodec_free_context(&codecContext);
  avformat_close_input(&formatContext);
  if (avioContext != nullptr) {
    if (avioContext->buffer != nullptr) {
      av_free(avioContext->buffer);
      avioContext->buffer = nullptr;
    }
    avio_context_free(&avioContext);
  }

  return outcome;
}

} // namespace

oatpp::Object<AsciiResponseDto> AsciiService::convertToAscii(
    const oatpp::String& palette,
    const oatpp::String& mediaType,
    const oatpp::String& mediaData) const {
  auto response = AsciiResponseDto::createShared();

  if (!palette || palette->size() < 5) {
    response->mediaType = "text/plain";
    response->asciiArt = "Palette must contain at least 5 characters.";
    return response;
  }

  const std::string paletteString = palette ? static_cast<std::string>(palette) : std::string();
  const uint8_t* mediaBytes = mediaData ? reinterpret_cast<const uint8_t*>(mediaData->data()) : nullptr;
  const size_t mediaSize = mediaData ? static_cast<size_t>(mediaData->size()) : 0;

  const ConversionOutcome outcome = convertBufferToAscii(paletteString, mediaBytes, mediaSize);

  if (!outcome.success) {
    response->mediaType = "text/plain";
    response->asciiArt = oatpp::String(outcome.errorMessage.c_str());
    return response;
  }

  response->mediaType = outcome.isVideo
      ? oatpp::String("text/plain; profile=ascii-video")
      : oatpp::String("text/plain; profile=ascii-image");

  if (!outcome.frames.empty()) {
    response->asciiArt = oatpp::String(outcome.frames.front().c_str());
  } else {
    response->asciiArt = oatpp::String("");
  }

  auto framesList = oatpp::List<oatpp::String>::createShared();
  for (const auto& frameText : outcome.frames) {
    framesList->push_back(oatpp::String(frameText.c_str()));
  }
  response->frames = framesList;

  auto durationsList = oatpp::List<oatpp::Float64>::createShared();
  for (double durationMs : outcome.frameDurationsMs) {
    durationsList->push_back(oatpp::Float64(durationMs));
  }
  response->frameDurationsMs = durationsList;
  response->frameWidth = outcome.frameWidth;
  response->frameHeight = outcome.frameHeight;

  return response;
}
