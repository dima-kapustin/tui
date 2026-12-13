#pragma once

#include <cstddef>
#include <memory>
#include <span>
#include <string>

namespace tui::chat {

// One Opus decoder: one packet in, canonical 48 kHz float out. is_valid()
// reports a rejected argument or a failed decoder creation; libopus itself is
// a hard requirement of the extension.
//
//   - channels is 1 or 2; frame_samples at 48 kHz is 120, 240, 480, 960, 1920
//     or 2880 (2.5 to 60 ms).
//   - An empty packet runs packet-loss concealment for one frame; decode_fec
//     recovers the previous frame from in-band FEC instead of decoding the
//     packet itself.
//   - decode() writes channels * frame_samples interleaved floats and returns
//     the samples per channel, or 0 on a wrong-sized span or a decoder failure.
//   - The type is one decoder per stream and is not thread-safe.
class OpusDecoder {
public:
  explicit OpusDecoder(int channels = 1, int frame_samples = 960);
  ~OpusDecoder();

  OpusDecoder(OpusDecoder const&) = delete;
  OpusDecoder& operator=(OpusDecoder const&) = delete;

  bool is_valid() const;
  std::string get_error() const;

  int get_channels() const;
  int get_frame_samples() const;

  std::size_t decode(std::span<std::byte const> packet, std::span<float> pcm,
                     bool decode_fec = false);

  struct Impl;

private:
  std::unique_ptr<Impl> impl;
};

}
