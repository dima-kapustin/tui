#include <tui++/audio/VoiceActivity.h>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace tui {

namespace {

constexpr auto BLOCK_FRAMES = std::size_t{AUDIO_SAMPLE_RATE / 50};

}

VoiceActivityDetector::VoiceActivityDetector() :
	VoiceActivityDetector(Options{}) {}

VoiceActivityDetector::VoiceActivityDetector(Options options) :
	threshold_db(options.threshold_db),
	silence_limit_frames(
		options.silence_seconds > 0.0
			? std::size_t(options.silence_seconds * AUDIO_SAMPLE_RATE)
			: 0) {}

bool VoiceActivityDetector::append(std::span<float const> interleaved) {
	auto const samples =
		interleaved.size() - interleaved.size() % std::size_t(AUDIO_CHANNELS);
	if (samples == 0) {
		return false;
	}
	this->pending.insert(this->pending.end(), interleaved.begin(),
						 interleaved.begin() + std::ptrdiff_t(samples));

	auto const block_samples = BLOCK_FRAMES * std::size_t(AUDIO_CHANNELS);
	auto offset = std::size_t{0};
	while (this->pending.size() - offset >= block_samples) {
		this->process_block(this->pending.data() + offset, BLOCK_FRAMES);
		offset += block_samples;
	}
	if (offset > 0) {
		this->pending.erase(this->pending.begin(),
							this->pending.begin() + std::ptrdiff_t(offset));
	}
	return this->silence_limit_frames > 0 and
		   this->silent_frames >= this->silence_limit_frames;
}

void VoiceActivityDetector::finish() {
	auto const samples = this->pending.size() -
						 this->pending.size() % std::size_t(AUDIO_CHANNELS);
	if (samples > 0) {
		this->process_block(this->pending.data(),
							samples / std::size_t(AUDIO_CHANNELS));
	}
	this->pending.clear();
}

double VoiceActivityDetector::get_voiced_seconds() const {
	return double(this->voiced_frames) / AUDIO_SAMPLE_RATE;
}

void VoiceActivityDetector::reset() {
	this->voiced_frames = 0;
	this->silent_frames = 0;
	this->pending.clear();
}

void VoiceActivityDetector::process_block(float const *block,
										  std::size_t frames) {
	auto const sample_count = frames * std::size_t(AUDIO_CHANNELS);
	auto sum = 0.0;
	for (auto i = std::size_t{0}; i < sample_count; ++i) {
		sum += double(block[i]) * block[i];
	}
	auto const rms = std::sqrt(sum / double(sample_count));
	auto const decibels = 20.0 * std::log10(std::max(rms, 1e-7));
	if (decibels > this->threshold_db) {
		this->voiced_frames += frames;
		this->silent_frames = 0;
	} else {
		this->silent_frames += frames;
	}
}

} // namespace tui
