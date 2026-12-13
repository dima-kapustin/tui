#include <tui++/chat/OpusDecoder.h>

#include "OpusCommon.h"

#include <tui++/audio/AudioFormat.h>

#include <algorithm>
#include <limits>

#include <opus.h>

namespace tui::chat {

struct OpusDecoder::Impl {
  ::OpusDecoder* decoder = nullptr;
  int channels = 0;
  int frame_samples = 0;
  std::string error;
};

OpusDecoder::OpusDecoder(int channels, int frame_samples) :
    impl(std::make_unique<Impl>()) {
  this->impl->channels = channels;
  this->impl->frame_samples = frame_samples;
  if (not detail::is_channel_count(channels)) {
    this->impl->error = "Opus supports one or two channels";
    return;
  }
  if (not detail::is_frame_samples(frame_samples)) {
    this->impl->error =
        "frame_samples must be 120, 240, 480, 960, 1920 or 2880 at 48 kHz";
    return;
  }
  auto error = int {0};
  this->impl->decoder =
      opus_decoder_create(AUDIO_SAMPLE_RATE, channels, &error);
  if (not this->impl->decoder) {
    this->impl->error = opus_strerror(error);
  }
}

OpusDecoder::~OpusDecoder() {
  if (this->impl->decoder) {
    opus_decoder_destroy(this->impl->decoder);
  }
}

bool OpusDecoder::is_valid() const {
  return this->impl->decoder != nullptr;
}

std::string OpusDecoder::get_error() const {
  return this->impl->error;
}

int OpusDecoder::get_channels() const {
  return this->impl->channels;
}

int OpusDecoder::get_frame_samples() const {
  return this->impl->frame_samples;
}

std::size_t OpusDecoder::decode(std::span<std::byte const> packet,
                                std::span<float> pcm, bool decode_fec) {
  if (not this->is_valid()) {
    return 0;
  }
  auto const expected = std::size_t(this->impl->channels) *
                        std::size_t(this->impl->frame_samples);
  if (pcm.size() != expected) {
    this->impl->error =
        "decode needs exactly channels * frame_samples samples";
    return 0;
  }
  auto *const data =
      packet.empty()
          ? nullptr
          : reinterpret_cast<unsigned char const*>(packet.data());
  auto const length =
      packet.empty()
          ? 0
          : opus_int32(std::min<std::size_t>(
                packet.size(),
                std::size_t(std::numeric_limits<opus_int32>::max())));
  auto const result =
      opus_decode_float(this->impl->decoder, data, length, pcm.data(),
                        this->impl->frame_samples, decode_fec ? 1 : 0);
  if (result < 0) {
    this->impl->error = opus_strerror(result);
    return 0;
  }
  this->impl->error.clear();
  return std::size_t(result);
}

}
