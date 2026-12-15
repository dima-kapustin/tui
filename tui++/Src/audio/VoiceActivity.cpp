#include <tui++/audio/VoiceActivity.h>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace tui {

VoiceActivityDetector::VoiceActivityDetector() :
	VoiceActivityDetector(Options{}) {}

VoiceActivityDetector::VoiceActivityDetector(Options options) {
	this->set_options(options);
}

bool VoiceActivityDetector::append(std::span<float const> interleaved) {
	auto const samples =
		interleaved.size() - interleaved.size() % std::size_t(AUDIO_CHANNELS);
	if (samples == 0) {
		return false;
	}
	this->pending.insert(this->pending.end(), interleaved.begin(),
						 interleaved.begin() + std::ptrdiff_t(samples));

	auto const block_frames = get_block_frames();
	auto const block_samples = block_frames * std::size_t(AUDIO_CHANNELS);
	auto offset = std::size_t{0};
	while (this->pending.size() - offset >= block_samples) {
		this->process_block(this->pending.data() + offset, block_frames);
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

double VoiceActivityDetector::get_silent_seconds() const {
	return double(this->silent_frames) / AUDIO_SAMPLE_RATE;
}

void VoiceActivityDetector::set_options(Options options) {
	this->threshold_db = options.threshold_db;
	this->silence_limit_frames =
		options.silence_seconds > 0.0
			? std::size_t(options.silence_seconds * AUDIO_SAMPLE_RATE)
			: 0;
}

void VoiceActivityDetector::reset() {
	this->voiced_frames = 0;
	this->silent_frames = 0;
	this->last_block_db = AUDIO_SILENCE_DB;
	this->last_block_voiced = false;
	this->onset_seen = false;
	this->onset_db = AUDIO_SILENCE_DB;
	this->noise_db = AUDIO_SILENCE_DB;
	this->last_unvoiced_db = AUDIO_SILENCE_DB;
	this->pending.clear();
}

double VoiceActivityDetector::get_last_block_db() const {
	return this->last_block_db;
}

bool VoiceActivityDetector::is_last_block_voiced() const {
	return this->last_block_voiced;
}

double VoiceActivityDetector::get_onset_db() const {
	return this->onset_db;
}

double VoiceActivityDetector::get_noise_db() const {
	return this->noise_db;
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
	this->last_block_db = decibels;
	this->last_block_voiced = decibels > this->threshold_db;
	if (this->last_block_voiced) {
		if (not this->onset_seen) {
			this->onset_seen = true;
			this->onset_db = decibels;
			this->noise_db = this->last_unvoiced_db;
		}
		this->voiced_frames += frames;
		this->silent_frames = 0;
	} else {
		this->last_unvoiced_db = decibels;
		this->silent_frames += frames;
	}
}

} // namespace tui
