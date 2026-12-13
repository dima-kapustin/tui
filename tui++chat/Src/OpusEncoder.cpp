#include <tui++/chat/OpusEncoder.h>

#include "OpusCommon.h"

#include <tui++/audio/AudioFormat.h>

#include <algorithm>
#include <limits>

#include <opus.h>

namespace tui::chat {

namespace {

int opus_application(OpusApplication application) {
  switch (application) {
    case OpusApplication::MUSIC:
      return OPUS_APPLICATION_AUDIO;
    case OpusApplication::LOW_LATENCY:
      return OPUS_APPLICATION_RESTRICTED_LOWDELAY;
    case OpusApplication::VOICE:
      break;
  }
  return OPUS_APPLICATION_VOIP;
}

}

struct OpusEncoder::Impl {
  ::OpusEncoder* encoder = nullptr;
  int channels = 0;
  int frame_samples = 0;
  std::string error;
};

OpusEncoder::OpusEncoder(int channels, int frame_samples,
                         OpusApplication application) :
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
  this->impl->encoder =
      opus_encoder_create(AUDIO_SAMPLE_RATE, channels,
                          opus_application(application), &error);
  if (not this->impl->encoder) {
    this->impl->error = opus_strerror(error);
  }
}

OpusEncoder::~OpusEncoder() {
  if (this->impl->encoder) {
    opus_encoder_destroy(this->impl->encoder);
  }
}

bool OpusEncoder::is_valid() const {
  return this->impl->encoder != nullptr;
}

std::string OpusEncoder::get_error() const {
  return this->impl->error;
}

int OpusEncoder::get_channels() const {
  return this->impl->channels;
}

int OpusEncoder::get_frame_samples() const {
  return this->impl->frame_samples;
}

std::size_t OpusEncoder::encode(std::span<float const> pcm,
                                std::span<std::byte> packet) {
  if (not this->is_valid()) {
    return 0;
  }
  auto const expected = std::size_t(this->impl->channels) *
                        std::size_t(this->impl->frame_samples);
  if (pcm.size() != expected) {
    this->impl->error =
        "encode needs exactly channels * frame_samples samples";
    return 0;
  }
  if (packet.empty()) {
    this->impl->error = "encode needs a non-empty packet buffer";
    return 0;
  }
  auto const capacity =
      std::min<std::size_t>(packet.size(),
                            std::size_t(std::numeric_limits<opus_int32>::max()));
  auto const result = opus_encode_float(
      this->impl->encoder, pcm.data(), this->impl->frame_samples,
      reinterpret_cast<unsigned char*>(packet.data()), opus_int32(capacity));
  if (result < 0) {
    this->impl->error = opus_strerror(result);
    return 0;
  }
  this->impl->error.clear();
  return std::size_t(result);
}

void OpusEncoder::set_bitrate(int bits_per_second) {
  if (this->impl->encoder) {
    opus_encoder_ctl(this->impl->encoder,
                     OPUS_SET_BITRATE(std::clamp(bits_per_second, 6000,
                                                 510000)));
  }
}

int OpusEncoder::get_bitrate() const {
  if (not this->impl->encoder) {
    return 0;
  }
  auto bitrate = opus_int32 {0};
  if (opus_encoder_ctl(this->impl->encoder,
                       OPUS_GET_BITRATE(&bitrate)) != OPUS_OK) {
    return 0;
  }
  return int(bitrate);
}

void OpusEncoder::set_complexity(int complexity) {
  if (this->impl->encoder) {
    opus_encoder_ctl(this->impl->encoder,
                     OPUS_SET_COMPLEXITY(std::clamp(complexity, 0, 10)));
  }
}

void OpusEncoder::set_inband_fec(bool enabled) {
  if (this->impl->encoder) {
    opus_encoder_ctl(this->impl->encoder,
                     OPUS_SET_INBAND_FEC(enabled ? 1 : 0));
  }
}

void OpusEncoder::set_packet_loss_percent(int percent) {
  if (this->impl->encoder) {
    opus_encoder_ctl(this->impl->encoder,
                     OPUS_SET_PACKET_LOSS_PERC(std::clamp(percent, 0, 100)));
  }
}

}
