#include <tui++/audio/Sound.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#if defined(TUI_ENABLE_VIDEO) && TUI_ENABLE_VIDEO
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libswresample/swresample.h>
}
#endif

namespace tui {

#if defined(TUI_ENABLE_VIDEO) && TUI_ENABLE_VIDEO

namespace {

// A clip is held whole: ten minutes of the canonical format is about 230 MB,
// beyond what a terminal program should keep resident for one file.
constexpr auto MAX_SOUND_SECONDS = 600.0;

struct FormatCloser {
  void operator()(AVFormatContext *format) const {
    if (format) {
      auto *closing = format;
      avformat_close_input(&closing);
    }
  }
};

struct CodecCloser {
  void operator()(AVCodecContext *codec) const {
    avcodec_free_context(&codec);
  }
};

struct FrameCloser {
  void operator()(AVFrame *frame) const { av_frame_free(&frame); }
};

struct PacketCloser {
  void operator()(AVPacket *packet) const { av_packet_free(&packet); }
};

struct SwrCloser {
  void operator()(SwrContext *swr) const { swr_free(&swr); }
};

// Appends the frame's samples converted to the canonical format.
bool append_frame(SwrContext *swr, AVFrame *frame,
                  std::vector<float> &samples) {
  auto const out_count = swr_get_out_samples(swr, frame->nb_samples);
  if (out_count < 0) {
    return false;
  }
  auto const old_size = samples.size();
  samples.resize(old_size + std::size_t(out_count) * AUDIO_CHANNELS);
  uint8_t *destination =
      reinterpret_cast<uint8_t *>(samples.data() + old_size);
  auto const converted = swr_convert(
      swr, &destination, out_count,
      const_cast<uint8_t const **>(frame->extended_data), frame->nb_samples);
  if (converted < 0) {
    samples.resize(old_size);
    return false;
  }
  samples.resize(old_size + std::size_t(converted) * AUDIO_CHANNELS);
  return double(samples.size() / AUDIO_CHANNELS) / AUDIO_SAMPLE_RATE <=
         MAX_SOUND_SECONDS;
}

// Drains the resampler's delay after the decoder's last frame.
bool flush_resampler(SwrContext *swr, std::vector<float> &samples) {
  while (true) {
    auto const out_count = swr_get_out_samples(swr, 0);
    if (out_count <= 0) {
      return true;
    }
    auto const old_size = samples.size();
    samples.resize(old_size + std::size_t(out_count) * AUDIO_CHANNELS);
    uint8_t *destination =
        reinterpret_cast<uint8_t *>(samples.data() + old_size);
    auto const converted =
        swr_convert(swr, &destination, out_count, nullptr, 0);
    if (converted < 0) {
      samples.resize(old_size);
      return false;
    }
    samples.resize(old_size + std::size_t(converted) * AUDIO_CHANNELS);
    if (converted == 0) {
      return true;
    }
  }
}

}

#endif

Sound::Sound(std::vector<float> samples) :
    samples(std::move(samples)) {}

bool Sound::is_decoding_available() {
#if defined(TUI_ENABLE_VIDEO) && TUI_ENABLE_VIDEO
  return true;
#else
  return false;
#endif
}

std::shared_ptr<Sound> Sound::load(std::string const &path) {
#if defined(TUI_ENABLE_VIDEO) && TUI_ENABLE_VIDEO
  AVFormatContext *raw_format = nullptr;
  if (avformat_open_input(&raw_format, path.c_str(), nullptr, nullptr) < 0) {
    return {};
  }
  auto format = std::unique_ptr<AVFormatContext, FormatCloser>(raw_format);

  if (avformat_find_stream_info(format.get(), nullptr) < 0) {
    return {};
  }

  auto const stream_index = av_find_best_stream(
      format.get(), AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
  if (stream_index < 0) {
    return {};
  }
  auto *stream = format->streams[stream_index];
  auto const *decoder = avcodec_find_decoder(stream->codecpar->codec_id);
  if (not decoder) {
    return {};
  }

  auto codec = std::unique_ptr<AVCodecContext, CodecCloser>(
      avcodec_alloc_context3(decoder));
  if (not codec) {
    return {};
  }
  if (avcodec_parameters_to_context(codec.get(), stream->codecpar) < 0 or
      avcodec_open2(codec.get(), decoder, nullptr) < 0) {
    return {};
  }

  auto out_layout = AVChannelLayout{};
  av_channel_layout_default(&out_layout, AUDIO_CHANNELS);
  SwrContext *raw_swr = nullptr;
  auto const swr_result = swr_alloc_set_opts2(
      &raw_swr, &out_layout, AV_SAMPLE_FMT_FLT, AUDIO_SAMPLE_RATE,
      &codec->ch_layout, codec->sample_fmt, codec->sample_rate, 0, nullptr);
  av_channel_layout_uninit(&out_layout);
  if (swr_result < 0 or not raw_swr) {
    return {};
  }
  auto swr = std::unique_ptr<SwrContext, SwrCloser>(raw_swr);
  if (swr_init(swr.get()) < 0) {
    return {};
  }

  auto packet = std::unique_ptr<AVPacket, PacketCloser>(av_packet_alloc());
  auto frame = std::unique_ptr<AVFrame, FrameCloser>(av_frame_alloc());
  if (not packet or not frame) {
    return {};
  }

  std::vector<float> samples;
  auto decode_ready_frames = [&] {
    while (true) {
      auto const result = avcodec_receive_frame(codec.get(), frame.get());
      if (result == AVERROR(EAGAIN) or result == AVERROR_EOF) {
        return true;
      }
      if (result < 0) {
        return false;
      }
      auto const append_result =
          append_frame(swr.get(), frame.get(), samples);
      av_frame_unref(frame.get());
      if (not append_result) {
        return false;
      }
    }
  };

  while (true) {
    auto const result = av_read_frame(format.get(), packet.get());
    if (result == AVERROR_EOF) {
      avcodec_send_packet(codec.get(), nullptr);
      if (not decode_ready_frames()) {
        return {};
      }
      break;
    }
    if (result < 0) {
      return {};
    }
    if (packet->stream_index == stream_index) {
      auto const send_result =
          avcodec_send_packet(codec.get(), packet.get());
      av_packet_unref(packet.get());
      if (send_result < 0) {
        return {};
      }
      if (not decode_ready_frames()) {
        return {};
      }
    } else {
      av_packet_unref(packet.get());
    }
  }

  if (not flush_resampler(swr.get(), samples) or samples.empty()) {
    return {};
  }
  return std::shared_ptr<Sound>(new Sound(std::move(samples)));
#else
  (void)path;
  return {};
#endif
}

double Sound::get_duration() const {
  return double(this->samples.size()) / (AUDIO_CHANNELS * AUDIO_SAMPLE_RATE);
}

}
