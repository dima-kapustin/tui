#pragma once

#include <tui++/audio/RecordedAudio.h>

#include <string>

namespace tui {

// Converts an interleaved float32 clip to `target`. miniaudio's data converter
// (f32 in and out) mixes the channels and resamples in one pass; the identity
// format is a copy. An invalid format (a non-positive rate or channel count) or
// a buffer that is not frame-aligned returns an empty clip. In a build without
// TUI_ENABLE_AUDIO only the identity conversion is available and every other
// target returns an empty clip.
auto convert_audio(RecordedAudio const &input, AudioFormat target)
	-> RecordedAudio;

// Encodes the clip as a 16-bit PCM RIFF/WAVE byte string: little-endian,
// interleaved, any sample rate and channel count. Samples are clamped to
// [-1, 1], scaled by 32767 above zero and 32768 below, and rounded. An invalid
// format or a buffer that is not frame-aligned returns an empty string.
auto encode_wav(RecordedAudio const &clip) -> std::string;

// Writes encode_wav(clip) to `path`; false when the clip cannot be encoded or
// the stream fails.
auto save_wav(std::string const &path, RecordedAudio const &clip) -> bool;

} // namespace tui
