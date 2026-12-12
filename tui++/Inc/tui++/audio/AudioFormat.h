#pragma once

namespace tui {

// The one format every audio sample in the toolkit uses: 48 kHz, stereo,
// float32, interleaved. A file, the capture device and the output device are
// all converted to this shape once, so playback, capture and analysis never
// carry a format matrix.
inline constexpr int AUDIO_SAMPLE_RATE = 48000;
inline constexpr int AUDIO_CHANNELS = 2;

}
