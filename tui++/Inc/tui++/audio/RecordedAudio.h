#pragma once

#include <tui++/audio/AudioFormat.h>

#include <cstddef>
#include <vector>

namespace tui {

// An interleaved float32 clip that carries its own format, unlike the
// canonical-format device types (see AudioFormat.h). A capture result and a
// file conversion both use this shape, so neither carries the device format.
//
//   - frame_count() divides by format.channels; a non-positive channel count
//     reports zero rather than dividing by zero.
//   - duration() is frame_count() / format.sample_rate; a non-positive rate
//     reports zero.
struct RecordedAudio {
	std::vector<float> samples;
	AudioFormat format;

	std::size_t frame_count() const {
		if (this->format.channels <= 0) {
			return 0;
		}
		return this->samples.size() / std::size_t(this->format.channels);
	}

	double duration() const {
		if (this->format.sample_rate <= 0) {
			return 0;
		}
		return double(this->frame_count()) / this->format.sample_rate;
	}
};

} // namespace tui
