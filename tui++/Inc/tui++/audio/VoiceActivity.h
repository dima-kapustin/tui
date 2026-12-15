#pragma once

#include <tui++/audio/AudioFormat.h>

#include <cstddef>
#include <span>
#include <vector>

namespace tui {

// Measures voice activity on canonical 48 kHz stereo frames (see
// AudioFormat.h). Every 20 ms block is voiced when its root-mean-square level
// is above Options::threshold_db; the detector tracks the total voiced time
// and the trailing silence, so the decision uses the captured audio rather
// than the microphone's decayed meter.
//
//   - append() takes interleaved canonical frames and returns true once the
//     trailing silence has reached Options::silence_seconds; a non-positive
//     timeout disables the automatic stop.
//   - finish() accounts for the final partial block, for the voiced time of a
//     take that ended between block boundaries; it does not report an
//     automatic stop.
//   - get_voiced_seconds() is the total voiced time so far.
class VoiceActivityDetector {
public:
	struct Options {
		double threshold_db = -45.0;
		double silence_seconds = 1.5;
	};

	VoiceActivityDetector();
	explicit VoiceActivityDetector(Options options);

	// One 20 ms analysis block in canonical frames.
	static constexpr std::size_t get_block_frames() {
		return std::size_t(AUDIO_SAMPLE_RATE) / 50;
	}

	bool append(std::span<float const> interleaved);
	void finish();
	double get_voiced_seconds() const;
	double get_silent_seconds() const;
	void set_options(Options options);
	void reset();
	double get_last_block_db() const;
	bool is_last_block_voiced() const;
	double get_onset_db() const;
	double get_noise_db() const;

private:
	void process_block(float const *block, std::size_t frames);

	double threshold_db = -45.0;
	std::size_t silence_limit_frames = 0;
	std::size_t voiced_frames = 0;
	std::size_t silent_frames = 0;
	double last_block_db = AUDIO_SILENCE_DB;
	bool last_block_voiced = false;
	bool onset_seen = false;
	double onset_db = AUDIO_SILENCE_DB;
	double noise_db = AUDIO_SILENCE_DB;
	double last_unvoiced_db = AUDIO_SILENCE_DB;
	std::vector<float> pending;
};

} // namespace tui
