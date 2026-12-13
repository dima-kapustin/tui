#pragma once

#include <tui++/audio/AudioFormat.h>

#include <memory>
#include <span>
#include <string>
#include <vector>

namespace tui {

// An audio clip in the canonical format (see AudioFormat.h): the whole clip
// in memory, shared and immutable, so a player reads the same samples without
// copying them.
//
//   - load() decodes a file through FFmpeg in a video build and through
//     miniaudio's WAV/MP3/FLAC decoder in an audio-only build. A file longer
//     than ten minutes is rejected rather than held in memory.
//   - from_samples() wraps PCM that is already canonical, such as a recording;
//     an empty or non-frame-aligned buffer, or one longer than ten minutes,
//     returns null.
//   - is_decoding_available() says whether the build carries a file decoder;
//     load() returns null when it does not.
class Sound {
  std::vector<float> samples;

  explicit Sound(std::vector<float> samples);

public:
  static std::shared_ptr<Sound> load(std::string const &path);

  static std::shared_ptr<Sound> from_samples(std::vector<float> samples);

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
