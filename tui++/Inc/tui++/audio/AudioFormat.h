#pragma once

namespace tui {

// The canonical device format: 48 kHz, stereo, float32, interleaved. A file,
// the capture device and the output device are converted to this shape once,
// so playback, capture and analysis never carry a format matrix. A clip that
// leaves the toolkit names its own AudioFormat instead (see RecordedAudio.h).
inline constexpr int AUDIO_SAMPLE_RATE = 48000;
inline constexpr int AUDIO_CHANNELS = 2;

// An explicit interleaved float32 format, such as a voice note's 16 kHz mono.
struct AudioFormat {
	int sample_rate = AUDIO_SAMPLE_RATE;
	int channels = AUDIO_CHANNELS;
};

} // namespace tui
