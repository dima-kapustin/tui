#pragma once

#include <tui++/audio/AudioFormat.h>

#include <memory>
#include <span>
#include <string>
#include <vector>

namespace tui {

// A decoded audio clip in the canonical format (see AudioFormat.h): the whole
// file in memory, shared and immutable, so a player reads the same samples
// without copying them.
//
//   - load() decodes through FFmpeg. A file longer than ten minutes is
//     rejected rather than held in memory.
//   - is_decoding_available() says whether the build carries that decoder;
//     load() returns null when it does not.
class Sound {
  std::vector<float> samples;

  explicit Sound(std::vector<float> samples);

public:
  static std::shared_ptr<Sound> load(std::string const &path);

  static bool is_decoding_available();

  // Interleaved float32, AUDIO_CHANNELS samples per frame.
  std::span<float const> get_samples() const { return this->samples; }

  std::size_t get_frame_count() const {
    return this->samples.size() / AUDIO_CHANNELS;
  }

  int get_sample_rate() const { return AUDIO_SAMPLE_RATE; }

  int get_channels() const { return AUDIO_CHANNELS; }

  double get_duration() const;
};

}
