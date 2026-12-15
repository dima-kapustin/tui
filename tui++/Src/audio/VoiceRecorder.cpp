#include <tui++/audio/VoiceRecorder.h>

#include <tui++/audio/AudioClipCodec.h>
#include <tui++/audio/AudioFormat.h>
#include <tui++/audio/Microphone.h>
#include <tui++/audio/VoiceActivity.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace tui {

std::vector<AudioDevice> VoiceRecorder::devices() {
	return get_input_devices();
}

#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO

namespace {

// One poll's chunk: a 30 Hz timer drains this many times over.
constexpr auto DRAIN_FRAMES = std::size_t{4096};

} // namespace

struct VoiceRecorder::Impl {
	Options options;
	Microphone microphone;
	VoiceActivityDetector activity;
	std::vector<float> clip; // canonical interleaved float32
	bool armed = false;
	bool recording = false;
	bool synthetic = false;
	bool truncated = false;
	bool too_short = false;
	bool auto_stop_pending = false;
	StopReason stop_reason = StopReason::NONE;
	std::string error;

	std::size_t capacity_frames() const {
		auto const seconds = std::max(this->options.max_seconds, 0);
		return std::size_t(seconds) * AUDIO_SAMPLE_RATE;
	}

	bool vad_enabled() const {
		return this->options.silence_seconds > 0.0 or
			   this->options.min_voiced_seconds > 0.0;
	}

	void reset_take() {
		this->clip.clear();
		this->activity.reset();
		this->truncated = false;
		this->too_short = false;
		this->auto_stop_pending = false;
		this->stop_reason = StopReason::NONE;
	}

	void stop_device() {
		if (not this->synthetic) {
			this->microphone.stop();
		}
		this->recording = false;
		this->synthetic = false;
	}

	// Appends canonical frames up to the cap. `auto_stop` is true for poll()
	// and feed(); the drain an explicit stop() performs passes false so the
	// final partial block never turns into an automatic stop. Returns true when
	// an automatic stop ended the take.
	bool append_frames(std::span<float const> frames, bool auto_stop) {
		auto const cap = this->capacity_frames();
		auto const have = this->clip.size() / AUDIO_CHANNELS;
		auto const room = cap > have ? cap - have : 0;
		auto const available = frames.size() / AUDIO_CHANNELS;
		auto const take = std::min(available, room);
		auto const sample_count = take * AUDIO_CHANNELS;
		this->clip.insert(this->clip.end(), frames.begin(),
						  frames.begin() + std::ptrdiff_t(sample_count));
		if (take < available) {
			this->truncated = true;
		}
		auto const appended = frames.first(sample_count);
		auto const silence_reached =
			this->vad_enabled() and this->activity.append(appended);
		if (not auto_stop) {
			return false;
		}
		if (this->clip.size() / AUDIO_CHANNELS >= cap) {
			this->truncated = true;
			this->stop_reason = StopReason::MAX_SECONDS;
			this->stop_device();
			this->auto_stop_pending = true;
			return true;
		}
		if (silence_reached) {
			this->stop_reason = StopReason::SILENCE;
			this->stop_device();
			this->auto_stop_pending = true;
			return true;
		}
		return false;
	}

	void drain(bool auto_stop) {
		auto chunk = std::array<float, DRAIN_FRAMES * AUDIO_CHANNELS>{};
		while (this->recording) {
			auto const read = this->microphone.read(chunk);
			if (read == 0) {
				return;
			}
			auto const samples = std::span<float const>{
				chunk.data(), read * std::size_t(AUDIO_CHANNELS)};
			if (this->append_frames(samples, auto_stop)) {
				return;
			}
		}
	}

	void finish_take(StopReason reason) {
		if (this->vad_enabled()) {
			this->activity.finish();
			this->too_short = this->options.min_voiced_seconds > 0.0 and
							  this->activity.get_voiced_seconds() + 1e-9 <
								  this->options.min_voiced_seconds;
		} else {
			this->too_short = false;
		}
		this->recording = false;
		this->synthetic = false;
		this->stop_reason = reason;
	}

	void complete_auto_stop() {
		if (not this->auto_stop_pending) {
			return;
		}
		this->auto_stop_pending = false;
		this->finish_take(this->stop_reason);
		if (this->options.on_auto_stop) {
			// Copy first: the callback may reset this recorder.
			auto callback = this->options.on_auto_stop;
			callback();
		}
	}
};

VoiceRecorder::VoiceRecorder() :
	VoiceRecorder(Options{}) {}

VoiceRecorder::VoiceRecorder(Options options) :
	impl(std::make_unique<Impl>()) {
	this->impl->options = std::move(options);
	this->impl->activity = VoiceActivityDetector{
		VoiceActivityDetector::Options{this->impl->options.silence_threshold_db,
									   this->impl->options.silence_seconds}};
}

VoiceRecorder::~VoiceRecorder() { close(); }

bool VoiceRecorder::is_available() { return Microphone::is_available(); }

std::string VoiceRecorder::get_device() const {
	if (auto name = this->impl->microphone.get_device(); not name.empty()) {
		return name;
	}
	return this->impl->options.device;
}

bool VoiceRecorder::arm() {
	if (this->impl->armed or this->impl->recording) {
		return true;
	}
	if (not this->impl->microphone.arm(
			this->impl->options.device, this->impl->options.pre_roll_seconds)) {
		this->impl->error = this->impl->microphone.get_error();
		return false;
	}
	this->impl->armed = true;
	this->impl->error.clear();
	return true;
}

void VoiceRecorder::disarm() {
	if (this->impl->recording) {
		this->stop();
	}
	if (this->impl->armed) {
		this->impl->microphone.disarm();
		this->impl->armed = false;
	}
}

bool VoiceRecorder::is_armed() const { return this->impl->armed; }

bool VoiceRecorder::start() {
	if (this->impl->recording) {
		return true;
	}
	this->impl->reset_take();
	if (this->impl->armed) {
		if (not this->impl->microphone.start()) {
			this->impl->error = this->impl->microphone.get_error();
			return false;
		}
	} else {
		if (not this->impl->microphone.is_open()) {
			if (not this->impl->microphone.open(this->impl->options.device)) {
				this->impl->error = this->impl->microphone.get_error();
				return false;
			}
		}
		if (not this->impl->microphone.start()) {
			this->impl->error = this->impl->microphone.get_error();
			return false;
		}
	}
	this->impl->recording = true;
	this->impl->synthetic = false;
	this->impl->error.clear();
	return true;
}

void VoiceRecorder::poll() {
	if (not this->impl->recording or this->impl->synthetic) {
		return;
	}
	this->impl->drain(true);
	this->impl->complete_auto_stop();
}

void VoiceRecorder::stop() {
	if (not this->impl->recording) {
		return;
	}
	if (not this->impl->synthetic) {
		this->impl->microphone.stop();
		this->impl->drain(false);
	}
	this->impl->finish_take(StopReason::USER);
}

void VoiceRecorder::feed(std::span<float const> interleaved) {
	if (not this->impl->recording) {
		this->impl->reset_take();
		this->impl->recording = true;
		this->impl->synthetic = true;
		this->impl->error.clear();
	} else if (not this->impl->synthetic) {
		return;
	}
	this->impl->append_frames(interleaved, true);
	this->impl->complete_auto_stop();
}

bool VoiceRecorder::is_recording() const { return this->impl->recording; }

bool VoiceRecorder::is_truncated() const { return this->impl->truncated; }

bool VoiceRecorder::is_too_short() const { return this->impl->too_short; }

VoiceRecorder::StopReason VoiceRecorder::get_stop_reason() const {
	return this->impl->stop_reason;
}

double VoiceRecorder::get_level() const {
	return this->impl->microphone.get_level();
}

double VoiceRecorder::get_duration() const {
	return double(this->impl->clip.size() / AUDIO_CHANNELS) / AUDIO_SAMPLE_RATE;
}

RecordedAudio VoiceRecorder::take_clip() {
	if (this->impl->recording or this->impl->clip.empty()) {
		return {};
	}
	if (this->impl->too_short) {
		this->impl->clip = {};
		return {};
	}
	auto input = RecordedAudio{std::move(this->impl->clip),
							   {AUDIO_SAMPLE_RATE, AUDIO_CHANNELS}};
	this->impl->clip = {};
	return convert_audio(input, this->impl->options.target);
}

void VoiceRecorder::close() {
	if (this->impl->recording) {
		this->stop();
	}
	if (this->impl->armed) {
		this->impl->microphone.disarm();
		this->impl->armed = false;
	}
	this->impl->microphone.stop();
	this->impl->microphone.close();
}

std::string VoiceRecorder::get_error() const { return this->impl->error; }

#else

struct VoiceRecorder::Impl {
	std::string error;
};

VoiceRecorder::VoiceRecorder() :
	VoiceRecorder(Options{}) {}

VoiceRecorder::VoiceRecorder(Options) :
	impl(std::make_unique<Impl>()) {}

VoiceRecorder::~VoiceRecorder() { close(); }

bool VoiceRecorder::is_available() { return false; }

std::string VoiceRecorder::get_device() const { return {}; }

bool VoiceRecorder::arm() {
	this->impl->error = "audio support was not compiled in";
	return false;
}

void VoiceRecorder::disarm() {}

bool VoiceRecorder::is_armed() const { return false; }

bool VoiceRecorder::start() {
	this->impl->error = "audio support was not compiled in";
	return false;
}

void VoiceRecorder::poll() {}

void VoiceRecorder::stop() {}

void VoiceRecorder::feed(std::span<float const>) {}

bool VoiceRecorder::is_recording() const { return false; }

bool VoiceRecorder::is_truncated() const { return false; }

bool VoiceRecorder::is_too_short() const { return false; }

VoiceRecorder::StopReason VoiceRecorder::get_stop_reason() const {
	return StopReason::NONE;
}

double VoiceRecorder::get_level() const { return 0; }

double VoiceRecorder::get_duration() const { return 0; }

RecordedAudio VoiceRecorder::take_clip() { return {}; }

void VoiceRecorder::close() {}

std::string VoiceRecorder::get_error() const { return this->impl->error; }

#endif

} // namespace tui
