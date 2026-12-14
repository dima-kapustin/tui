#include <tui++/audio/VoiceRecorder.h>

#include <tui++/audio/AudioClipCodec.h>
#include <tui++/audio/AudioFormat.h>
#include <tui++/audio/Microphone.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace tui {

#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO

namespace {

// One poll's chunk: a 30 Hz timer drains this many times over.
constexpr auto DRAIN_FRAMES = std::size_t{4096};

} // namespace

struct VoiceRecorder::Impl {
	Options options;
	Microphone microphone;
	std::vector<float> clip; // canonical interleaved float32
	bool recording = false;
	bool truncated = false;
	std::string error;

	std::size_t capacity_frames() const {
		auto const seconds = std::max(this->options.max_seconds, 0);
		return std::size_t(seconds) * AUDIO_SAMPLE_RATE;
	}

	// Copies what the ring holds into the take, up to the cap. Reaching the cap
	// stops the device and marks the take truncated; the tail of that poll is
	// dropped.
	void drain() {
		auto const cap = this->capacity_frames();
		auto chunk = std::array<float, DRAIN_FRAMES * AUDIO_CHANNELS>{};
		while (this->recording) {
			auto const read = this->microphone.read(chunk);
			if (read == 0) {
				return;
			}
			auto const frames = this->clip.size() / AUDIO_CHANNELS;
			auto const room = cap > frames ? cap - frames : 0;
			auto const copied = std::min(read, room);
			this->clip.insert(this->clip.end(), chunk.begin(),
							  chunk.begin() + copied * AUDIO_CHANNELS);
			if (copied < read or this->clip.size() / AUDIO_CHANNELS >= cap) {
				this->microphone.stop();
				this->recording = false;
				this->truncated = true;
				return;
			}
		}
	}
};

VoiceRecorder::VoiceRecorder() :
	VoiceRecorder(Options{}) {}

VoiceRecorder::VoiceRecorder(Options options) :
	impl(std::make_unique<Impl>()) {
	this->impl->options = std::move(options);
}

VoiceRecorder::~VoiceRecorder() { close(); }

bool VoiceRecorder::is_available() { return Microphone::is_available(); }

bool VoiceRecorder::start() {
	if (this->impl->recording) {
		return true;
	}
	this->impl->clip.clear();
	this->impl->truncated = false;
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
	this->impl->recording = true;
	this->impl->error.clear();
	return true;
}

void VoiceRecorder::poll() {
	if (this->impl->recording) {
		this->impl->drain();
	}
}

void VoiceRecorder::stop() {
	if (not this->impl->recording) {
		return;
	}
	this->impl->microphone.stop();
	this->impl->drain();
	this->impl->recording = false;
}

bool VoiceRecorder::is_recording() const { return this->impl->recording; }

bool VoiceRecorder::is_truncated() const { return this->impl->truncated; }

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
	auto input = RecordedAudio{std::move(this->impl->clip),
							   {AUDIO_SAMPLE_RATE, AUDIO_CHANNELS}};
	this->impl->clip = {};
	return convert_audio(input, this->impl->options.target);
}

void VoiceRecorder::close() {
	this->impl->microphone.stop();
	this->impl->microphone.close();
	this->impl->recording = false;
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

bool VoiceRecorder::start() {
	this->impl->error = "audio support was not compiled in";
	return false;
}

void VoiceRecorder::poll() {}

void VoiceRecorder::stop() {}

bool VoiceRecorder::is_recording() const { return false; }

bool VoiceRecorder::is_truncated() const { return false; }

double VoiceRecorder::get_level() const { return 0; }

double VoiceRecorder::get_duration() const { return 0; }

RecordedAudio VoiceRecorder::take_clip() { return {}; }

void VoiceRecorder::close() {}

std::string VoiceRecorder::get_error() const { return this->impl->error; }

#endif

} // namespace tui
