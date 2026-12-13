#pragma once

#include <cstddef>
#include <memory>
#include <span>
#include <string>

namespace tui::chat {

// One Opus encoder: canonical 48 kHz float in, one Opus frame out. libopus is
// a hard requirement of the extension, so is_valid() reports a rejected
// argument or a failed encoder creation, never a missing library.
//
//   - channels is 1 or 2; frame_samples at 48 kHz is 120, 240, 480, 960, 1920
//     or 2880 (2.5 to 60 ms).
//   - encode() reads channels * frame_samples interleaved floats and writes one
//     packet, returning its size or 0 on a wrong-sized span, an empty packet
//     buffer or an encoder failure. A short non-empty buffer may still fit a
//     one- or two-byte DTX packet, which the caller does not transmit.
//   - The setters clamp to the libopus ranges; the type is one encoder per
//     stream and is not thread-safe.
enum class OpusApplication { VOICE, MUSIC, LOW_LATENCY };

class OpusEncoder {
public:
  explicit OpusEncoder(int channels = 1, int frame_samples = 960,
                       OpusApplication application = OpusApplication::VOICE);
  ~OpusEncoder();

  OpusEncoder(OpusEncoder const&) = delete;
  OpusEncoder& operator=(OpusEncoder const&) = delete;

  bool is_valid() const;
  std::string get_error() const;

  int get_channels() const;
  int get_frame_samples() const;

  std::size_t encode(std::span<float const> pcm, std::span<std::byte> packet);

  void set_bitrate(int bits_per_second);
  int get_bitrate() const;
  void set_complexity(int complexity);
  void set_inband_fec(bool enabled);
  void set_packet_loss_percent(int percent);

  struct Impl;

private:
  std::unique_ptr<Impl> impl;
};

}
