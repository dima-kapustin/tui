#include <tui++/audio/VoiceRecorder.h>

#include <tui++/audio/AudioClipCodec.h>
#include <tui++/audio/AudioFormat.h>
#include <tui++/audio/Microphone.h>
#include <tui++/audio/VoiceActivity.h>

#include <algorithm>
#include <array>
#include <cmath>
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

// A take starts after two consecutive voiced 20 ms blocks; a single noisy
// block folds back into the pre-roll.
constexpr auto ONSET_CONFIRM_BLOCKS = std::size_t{2};

// Matches the microphone's capture ring clamp.
constexpr auto MAX_PRE_ROLL_SECONDS = 2.0;

// The microphone's two-second ring bounds the frames one drain can pull.
constexpr auto CAPTURE_RING_FRAMES = std::size_t(2) * AUDIO_SAMPLE_RATE;

VoiceActivityDetector::Options narrow_vad(VoiceRecorder::VadOptions const &vad) {
	return VoiceActivityDetector::Options{vad.silence_threshold_db,
										  vad.silence_seconds};
}

} // namespace

struct VoiceRecorder::Impl {
	enum class ListenPhase { OFF, IDLE, CANDIDATE, TAKE, READY };

	Options options;
	VadOptions vad;
	VadOptions take_vad;
	Microphone microphone;
	VoiceActivityDetector activity;        // take detector
	VoiceActivityDetector listen_activity; // idle onset detector
	std::vector<float> clip;               // canonical interleaved float32
	std::vector<float> listen_pending;     // partial 20 ms block staging
	std::vector<float> candidate;          // pre-roll + unconfirmed onset
	std::vector<float> pre_roll;
	std::size_t pre_roll_capacity = 0; // frames
	std::size_t pre_roll_write = 0;    // next frame slot
	std::size_t pre_roll_frames = 0;   // valid frames, newest at pre_roll_write
	std::size_t confirm_blocks = 0;

	bool listening = false;
	bool listening_owned_arm = false;
	ListenPhase phase = ListenPhase::OFF;
	bool rearm_required = false;
	bool armed = false;
	bool recording = false;
	bool synthetic = false;
	bool truncated = false;
	bool too_short = false;
	bool auto_stop_pending = false;
	StopReason stop_reason = StopReason::NONE;
	TakeStats stats;
	double synthetic_level_db = AUDIO_SILENCE_DB;
	std::string error;

	std::size_t capacity_frames() const {
		auto const seconds = std::max(this->options.max_seconds, 0);
		return std::size_t(seconds) * AUDIO_SAMPLE_RATE;
	}

	std::size_t pre_roll_limit_frames() const {
		auto const seconds =
			std::clamp(this->vad.pre_roll_seconds, 0.0, MAX_PRE_ROLL_SECONDS);
		return std::min<std::size_t>(
			std::size_t(AUDIO_SAMPLE_RATE) * 2,
			std::size_t(seconds * AUDIO_SAMPLE_RATE + 0.5));
	}

	void resize_pre_roll(std::size_t capacity) {
		if (capacity == this->pre_roll_capacity) {
			return;
		}
		auto const keep = std::min(this->pre_roll_frames, capacity);
		auto kept = std::vector<float>(keep * std::size_t(AUDIO_CHANNELS));
		if (this->pre_roll_capacity > 0 and keep > 0) {
			auto const start = (this->pre_roll_write + this->pre_roll_capacity -
								keep) %
							   this->pre_roll_capacity;
			for (auto frame = std::size_t{0}; frame < keep; ++frame) {
				auto const slot = (start + frame) % this->pre_roll_capacity;
				std::copy_n(this->pre_roll.data() +
								slot * std::size_t(AUDIO_CHANNELS),
							AUDIO_CHANNELS,
							kept.data() + frame * std::size_t(AUDIO_CHANNELS));
			}
		}
		this->pre_roll_capacity = capacity;
		this->pre_roll.assign(capacity * std::size_t(AUDIO_CHANNELS), 0.0f);
		this->pre_roll_write = keep % std::max<std::size_t>(capacity, 1);
		this->pre_roll_frames = keep;
		if (keep > 0) {
			std::copy(kept.begin(), kept.end(), this->pre_roll.begin());
		}
	}

	void clear_pre_roll() {
		this->pre_roll_write = 0;
		this->pre_roll_frames = 0;
	}

	void append_pre_roll(std::span<float const> frames) {
		auto const capacity = this->pre_roll_capacity;
		if (capacity == 0) {
			return;
		}
		auto const samples =
			frames.size() - frames.size() % std::size_t(AUDIO_CHANNELS);
		auto const available = samples / std::size_t(AUDIO_CHANNELS);
		if (available == 0) {
			return;
		}
		auto *source = frames.data();
		auto count = available;
		if (count > capacity) {
			source += (count - capacity) * std::size_t(AUDIO_CHANNELS);
			count = capacity;
		}
		for (auto frame = std::size_t{0}; frame < count; ++frame) {
			auto const slot = this->pre_roll_write;
			std::copy_n(source + frame * std::size_t(AUDIO_CHANNELS),
						AUDIO_CHANNELS,
						this->pre_roll.data() +
							slot * std::size_t(AUDIO_CHANNELS));
			this->pre_roll_write = (slot + 1) % capacity;
			if (this->pre_roll_frames < capacity) {
				++this->pre_roll_frames;
			}
		}
	}

	void copy_pre_roll_to(std::vector<float> &out) const {
		if (this->pre_roll_capacity == 0 or this->pre_roll_frames == 0) {
			return;
		}
		auto const count = this->pre_roll_frames;
		auto const start = (this->pre_roll_write + this->pre_roll_capacity -
							count) %
						   this->pre_roll_capacity;
		out.reserve(out.size() + count * std::size_t(AUDIO_CHANNELS));
		for (auto frame = std::size_t{0}; frame < count; ++frame) {
			auto const slot = (start + frame) % this->pre_roll_capacity;
			auto const *source = this->pre_roll.data() +
								 slot * std::size_t(AUDIO_CHANNELS);
			out.insert(out.end(), source, source + AUDIO_CHANNELS);
		}
	}

	void begin_take() {
		this->take_vad = this->vad;
		this->activity = VoiceActivityDetector{narrow_vad(this->take_vad)};
		this->clip.clear();
		this->stats = TakeStats{};
		this->truncated = false;
		this->too_short = false;
		this->auto_stop_pending = false;
		this->stop_reason = StopReason::NONE;
		this->synthetic_level_db = AUDIO_SILENCE_DB;
	}

	void update_synthetic_level(std::span<float const> frames) {
		auto const samples =
			frames.size() - frames.size() % std::size_t(AUDIO_CHANNELS);
		if (samples == 0) {
			return;
		}
		auto sum = 0.0;
		for (auto i = std::size_t{0}; i < samples; ++i) {
			auto const value = double(frames[i]);
			sum += value * value;
		}
		auto const rms = std::sqrt(sum / double(samples));
		this->synthetic_level_db = 20.0 * std::log10(std::max(rms, 1e-7));
	}

	// Resets the listening-only state; an earlier take stays readable until the
	// next take actually starts.
	void reset_listening() {
		this->listening = false;
		this->listening_owned_arm = false;
		this->phase = ListenPhase::OFF;
		this->rearm_required = false;
		this->candidate.clear();
		this->listen_pending.clear();
		this->confirm_blocks = 0;
		this->clear_pre_roll();
		this->synthetic_level_db = AUDIO_SILENCE_DB;
		this->listen_activity = VoiceActivityDetector{narrow_vad(this->vad)};
		this->resize_pre_roll(this->pre_roll_limit_frames());
	}

	void stop_device() {
		if (not this->synthetic and this->phase != ListenPhase::TAKE) {
			this->microphone.stop();
		}
		this->recording = false;
		this->synthetic = false;
	}

	void emit_audio(std::span<float const> frames) {
		if (frames.empty() or not this->options.on_audio) {
			return;
		}
		// Copy first so the callback may call back into this recorder.
		auto callback = this->options.on_audio;
		callback(frames);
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
		auto const silence_reached = this->activity.append(appended);
		auto stopped = false;
		if (auto_stop) {
			if (this->clip.size() / AUDIO_CHANNELS >= cap) {
				this->truncated = true;
				this->stop_reason = StopReason::MAX_SECONDS;
				this->stop_device();
				this->auto_stop_pending = true;
				stopped = true;
			} else if (silence_reached) {
				this->stop_reason = StopReason::SILENCE;
				this->stop_device();
				this->auto_stop_pending = true;
				stopped = true;
			}
		}
		this->emit_audio(appended);
		return stopped;
	}

	void drain(bool auto_stop) {
		auto chunk = std::array<float, DRAIN_FRAMES * AUDIO_CHANNELS>{};
		auto remaining = CAPTURE_RING_FRAMES;
		while (this->recording and remaining > 0) {
			auto const read = this->microphone.read(chunk);
			if (read == 0) {
				return;
			}
			auto const frames = std::min<std::size_t>(read, remaining);
			remaining -= frames;
			auto const samples = std::span<float const>{
				chunk.data(), frames * std::size_t(AUDIO_CHANNELS)};
			if (this->append_frames(samples, auto_stop)) {
				return;
			}
		}
	}

	void promote_candidate() {
		this->take_vad = this->vad;
		this->clip = std::move(this->candidate);
		this->candidate.clear();
		this->clear_pre_roll();
		this->truncated = false;
		this->too_short = false;
		this->auto_stop_pending = false;
		this->stop_reason = StopReason::NONE;
		this->stats = TakeStats{};
		auto const cap = this->capacity_frames();
		auto const clip_frames = this->clip.size() / AUDIO_CHANNELS;
		if (clip_frames > cap) {
			auto const drop = clip_frames - cap;
			this->clip.erase(
				this->clip.begin(),
				this->clip.begin() +
					std::ptrdiff_t(drop * std::size_t(AUDIO_CHANNELS)));
			this->truncated = true;
		}
		this->activity = VoiceActivityDetector{narrow_vad(this->take_vad)};
		if (not this->clip.empty()) {
			// Seed the take VAD with the pre-roll and onset audio; a silent
			// pre-roll must not trigger the take's auto-stop while replaying.
			this->activity.append(
				std::span<float const>{this->clip.data(), this->clip.size()});
		}
		this->phase = ListenPhase::TAKE;
		this->recording = true;
		this->synthetic = false;
		this->confirm_blocks = 0;
		this->rearm_required = false;
		this->error.clear();
		if (this->clip.size() / std::size_t(AUDIO_CHANNELS) >= cap) {
			this->truncated = true;
			this->stop_reason = StopReason::MAX_SECONDS;
			this->stop_device();
			this->auto_stop_pending = true;
		}
		this->emit_audio(
			std::span<float const>{this->clip.data(), this->clip.size()});
	}

	void process_listening_frames(std::span<float const> frames) {
		auto const samples =
			frames.size() - frames.size() % std::size_t(AUDIO_CHANNELS);
		if (samples == 0) {
			return;
		}
		auto const aligned = frames.first(samples);
		if (this->phase == ListenPhase::READY) {
			this->append_pre_roll(aligned);
			return;
		}
		if (this->phase == ListenPhase::TAKE) {
			this->append_frames(aligned, true);
			return;
		}
		this->listen_pending.insert(this->listen_pending.end(), aligned.begin(),
									aligned.end());
		auto const block_samples = VoiceActivityDetector::get_block_frames() *
								   std::size_t(AUDIO_CHANNELS);
		auto offset = std::size_t{0};
		auto promoted = false;
		while (this->listen_pending.size() - offset >= block_samples) {
			auto const *block = this->listen_pending.data() + offset;
			auto const block_span =
				std::span<float const>{block, block_samples};
			offset += block_samples;
			if (this->phase == ListenPhase::CANDIDATE) {
				this->candidate.insert(this->candidate.end(), block_span.begin(),
									   block_span.end());
				this->listen_activity.append(block_span);
				if (this->listen_activity.is_last_block_voiced()) {
					++this->confirm_blocks;
					if (this->confirm_blocks >= ONSET_CONFIRM_BLOCKS) {
						this->promote_candidate();
						promoted = true;
						break;
					}
				} else {
					// Unconfirmed onset: keep its tail as pre-roll.
					this->confirm_blocks = 0;
					this->clear_pre_roll();
					this->append_pre_roll(std::span<float const>{
						this->candidate.data(), this->candidate.size()});
					this->candidate.clear();
					this->phase = ListenPhase::IDLE;
				}
				continue;
			}
			this->listen_activity.append(block_span);
			auto const voiced = this->listen_activity.is_last_block_voiced();
			if (this->rearm_required) {
				if (not voiced) {
					this->rearm_required = false;
				}
				this->append_pre_roll(block_span);
				continue;
			}
			if (not voiced) {
				this->append_pre_roll(block_span);
				continue;
			}
			this->candidate.clear();
			this->copy_pre_roll_to(this->candidate);
			this->clear_pre_roll();
			this->candidate.insert(this->candidate.end(), block_span.begin(),
								   block_span.end());
			this->confirm_blocks = 1;
			this->phase = ListenPhase::CANDIDATE;
			if (this->confirm_blocks >= ONSET_CONFIRM_BLOCKS) {
				this->promote_candidate();
				promoted = true;
				break;
			}
		}
		if (offset > 0) {
			this->listen_pending.erase(
				this->listen_pending.begin(),
				this->listen_pending.begin() + std::ptrdiff_t(offset));
		}
		if (promoted and not this->listen_pending.empty()) {
			if (this->recording) {
				auto const *data = this->listen_pending.data();
				auto const size = this->listen_pending.size();
				auto const remaining = std::span<float const>{data, size};
				this->listen_pending.clear();
				this->append_frames(remaining, true);
			} else {
				this->listen_pending.clear();
			}
		}
	}

	void finish_take(StopReason reason) {
		this->activity.finish();
		auto const min_voiced = this->take_vad.min_voiced_seconds;
		this->too_short = min_voiced > 0.0 and
						  this->activity.get_voiced_seconds() + 1e-9 <
							  min_voiced;
		auto peak = 0.0;
		auto sum = 0.0;
		for (auto const sample : this->clip) {
			auto const value = double(sample);
			peak = std::max(peak, std::abs(value));
			sum += value * value;
		}
		auto const rms =
			this->clip.empty()
				? 0.0
				: std::sqrt(sum / double(this->clip.size()));
		this->stats.peak_db = 20.0 * std::log10(std::max(peak, 1e-7));
		this->stats.mean_db = 20.0 * std::log10(std::max(rms, 1e-7));
		this->stats.voiced_seconds = this->activity.get_voiced_seconds();
		this->stats.take_seconds = double(this->clip.size() /
										  std::size_t(AUDIO_CHANNELS)) /
								   AUDIO_SAMPLE_RATE;
		this->stats.noise_db = this->activity.get_noise_db();
		this->stats.onset_db = this->activity.get_onset_db();
		this->recording = false;
		this->synthetic = false;
		this->stop_reason = reason;
		if (this->listening and this->phase == ListenPhase::TAKE) {
			this->phase = ListenPhase::READY;
			this->rearm_required = true;
			this->confirm_blocks = 0;
		}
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

	void finish_listening_take() {
		if (not this->listening or this->phase != ListenPhase::READY) {
			return;
		}
		this->phase = ListenPhase::IDLE;
		this->rearm_required = true;
		this->confirm_blocks = 0;
		this->candidate.clear();
		this->listen_pending.clear();
		this->listen_activity = VoiceActivityDetector{narrow_vad(this->vad)};
	}
};

VoiceRecorder::VoiceRecorder() :
	VoiceRecorder(Options{}) {}

VoiceRecorder::VoiceRecorder(Options options) :
	impl(std::make_unique<Impl>()) {
	this->impl->options = std::move(options);
	this->impl->vad.silence_threshold_db =
		this->impl->options.silence_threshold_db;
	this->impl->vad.silence_seconds = this->impl->options.silence_seconds;
	this->impl->vad.min_voiced_seconds =
		this->impl->options.min_voiced_seconds;
	this->impl->vad.pre_roll_seconds = this->impl->options.pre_roll_seconds;
	this->impl->activity =
		VoiceActivityDetector{narrow_vad(this->impl->vad)};
	this->impl->listen_activity =
		VoiceActivityDetector{narrow_vad(this->impl->vad)};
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
	if (this->impl->options.synthetic_input) {
		this->impl->error = "synthetic input has no capture device";
		return false;
	}
	if (this->impl->armed or this->impl->recording) {
		return true;
	}
	if (not this->impl->microphone.arm(
			this->impl->options.device, this->impl->vad.pre_roll_seconds)) {
		this->impl->error = this->impl->microphone.get_error();
		return false;
	}
	this->impl->armed = true;
	this->impl->error.clear();
	return true;
}

void VoiceRecorder::disarm() {
	if (this->impl->listening) {
		this->stop_listening();
	}
	if (this->impl->recording) {
		this->stop();
	}
	if (this->impl->armed) {
		this->impl->microphone.disarm();
		this->impl->armed = false;
	}
}

bool VoiceRecorder::is_armed() const { return this->impl->armed; }

bool VoiceRecorder::start_listening() {
	if (this->impl->listening) {
		return true;
	}
	if (this->impl->recording) {
		this->impl->error = "stop the current take before listening";
		return false;
	}
	if (this->impl->options.synthetic_input) {
		this->impl->reset_listening();
		this->impl->listening = true;
		this->impl->phase = Impl::ListenPhase::IDLE;
		this->impl->error.clear();
		return true;
	}
	auto owned = false;
	if (not this->impl->armed) {
		if (not this->arm()) {
			return false;
		}
		owned = true;
	}
	if (not this->impl->microphone.start()) {
		this->impl->error = this->impl->microphone.get_error();
		if (owned) {
			this->impl->microphone.disarm();
			this->impl->armed = false;
		}
		return false;
	}
	this->impl->reset_listening();
	this->impl->listening = true;
	this->impl->listening_owned_arm = owned;
	this->impl->phase = Impl::ListenPhase::IDLE;
	this->impl->error.clear();
	return true;
}

void VoiceRecorder::stop_listening() {
	if (not this->impl->listening) {
		return;
	}
	if (this->impl->recording) {
		this->stop();
	}
	if (not this->impl->options.synthetic_input) {
		this->impl->microphone.stop();
	}
	if (this->impl->listening_owned_arm and this->impl->armed) {
		this->impl->microphone.disarm();
		this->impl->armed = false;
	}
	this->impl->listening_owned_arm = false;
	this->impl->listening = false;
	this->impl->phase = Impl::ListenPhase::OFF;
	this->impl->candidate.clear();
	this->impl->listen_pending.clear();
	this->impl->confirm_blocks = 0;
	this->impl->clear_pre_roll();
	this->impl->rearm_required = false;
	this->impl->synthetic_level_db = AUDIO_SILENCE_DB;
}

bool VoiceRecorder::is_listening() const { return this->impl->listening; }

bool VoiceRecorder::start() {
	if (this->impl->listening) {
		this->impl->error = "stop listening before recording manually";
		return false;
	}
	if (this->impl->recording) {
		return true;
	}
	this->impl->begin_take();
	if (this->impl->options.synthetic_input) {
		this->impl->recording = true;
		this->impl->synthetic = true;
		this->impl->phase = Impl::ListenPhase::OFF;
		this->impl->error.clear();
		return true;
	}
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
	if (this->impl->listening) {
		if (this->impl->options.synthetic_input) {
			return;
		}
		auto chunk = std::array<float, DRAIN_FRAMES * AUDIO_CHANNELS>{};
		while (this->impl->phase != Impl::ListenPhase::OFF) {
			auto const read = this->impl->microphone.read(chunk);
			if (read == 0) {
				break;
			}
			this->impl->process_listening_frames(
				std::span<float const>{chunk.data(),
									   read * std::size_t(AUDIO_CHANNELS)});
			this->impl->complete_auto_stop();
		}
		this->impl->complete_auto_stop();
		return;
	}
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
	if (this->impl->listening and
		this->impl->phase == Impl::ListenPhase::TAKE) {
		if (not this->impl->options.synthetic_input) {
			this->impl->drain(false);
		}
		this->impl->finish_take(StopReason::USER);
		return;
	}
	if (not this->impl->synthetic) {
		this->impl->microphone.stop();
		this->impl->drain(false);
	}
	this->impl->finish_take(StopReason::USER);
}

void VoiceRecorder::feed(std::span<float const> interleaved) {
	if (this->impl->listening) {
		this->impl->update_synthetic_level(interleaved);
		this->impl->process_listening_frames(interleaved);
		this->impl->complete_auto_stop();
		return;
	}
	if (not this->impl->recording) {
		this->impl->begin_take();
		this->impl->recording = true;
		this->impl->synthetic = true;
		this->impl->error.clear();
	} else if (not this->impl->synthetic) {
		return;
	}
	this->impl->update_synthetic_level(interleaved);
	this->impl->append_frames(interleaved, true);
	this->impl->complete_auto_stop();
}

void VoiceRecorder::set_vad_options(VadOptions options) {
	options.silence_seconds = std::max(0.0, options.silence_seconds);
	options.min_voiced_seconds = std::max(0.0, options.min_voiced_seconds);
	options.pre_roll_seconds =
		std::clamp(options.pre_roll_seconds, 0.0, MAX_PRE_ROLL_SECONDS);
	auto const threshold_changed =
		options.silence_threshold_db != this->impl->vad.silence_threshold_db;
	this->impl->vad = options;
	if (this->impl->armed) {
		this->impl->microphone.set_pre_roll(this->impl->vad.pre_roll_seconds);
	}
	this->impl->resize_pre_roll(this->impl->pre_roll_limit_frames());
	if (this->impl->listening and
		this->impl->phase != Impl::ListenPhase::TAKE) {
		if (this->impl->phase == Impl::ListenPhase::CANDIDATE and
			threshold_changed) {
			// Re-classify the onset under the new threshold.
			this->impl->confirm_blocks = 0;
			this->impl->clear_pre_roll();
			this->impl->append_pre_roll(std::span<float const>{
				this->impl->candidate.data(), this->impl->candidate.size()});
			this->impl->candidate.clear();
			this->impl->phase = Impl::ListenPhase::IDLE;
		}
		this->impl->listen_activity.set_options(narrow_vad(this->impl->vad));
	}
}

void VoiceRecorder::set_silence_threshold_db(double threshold_db) {
	auto options = this->impl->vad;
	options.silence_threshold_db = threshold_db;
	this->set_vad_options(options);
}

void VoiceRecorder::set_gain(double gain) {
	this->impl->microphone.set_gain(gain);
}

double VoiceRecorder::get_gain() const {
	return this->impl->microphone.get_gain();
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

double VoiceRecorder::get_level_db() const {
	if (this->impl->options.synthetic_input or this->impl->synthetic) {
		return this->impl->synthetic_level_db;
	}
	return this->impl->microphone.get_level_db();
}

double VoiceRecorder::get_duration() const {
	return double(this->impl->clip.size() / AUDIO_CHANNELS) /
		   AUDIO_SAMPLE_RATE;
}

VoiceRecorder::TakeStats VoiceRecorder::get_take_stats() const {
	return this->impl->stats;
}

RecordedAudio VoiceRecorder::take_clip() {
	if (this->impl->recording) {
		return {};
	}
	if (this->impl->clip.empty()) {
		this->impl->finish_listening_take();
		return {};
	}
	if (this->impl->too_short) {
		this->impl->clip = {};
		this->impl->finish_listening_take();
		return {};
	}
	auto input = RecordedAudio{std::move(this->impl->clip),
							   {AUDIO_SAMPLE_RATE, AUDIO_CHANNELS}};
	this->impl->clip = {};
	auto result = convert_audio(input, this->impl->options.target);
	this->impl->finish_listening_take();
	return result;
}

void VoiceRecorder::close() {
	if (this->impl->listening) {
		this->stop_listening();
	}
	if (this->impl->recording) {
		this->stop();
	}
	if (this->impl->armed) {
		this->impl->microphone.disarm();
		this->impl->armed = false;
	}
	this->impl->microphone.stop();
	this->impl->microphone.close();
	this->impl->phase = Impl::ListenPhase::OFF;
	this->impl->synthetic_level_db = AUDIO_SILENCE_DB;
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

bool VoiceRecorder::start_listening() {
	this->impl->error = "audio support was not compiled in";
	return false;
}

void VoiceRecorder::stop_listening() {}

bool VoiceRecorder::is_listening() const { return false; }

bool VoiceRecorder::start() {
	this->impl->error = "audio support was not compiled in";
	return false;
}

void VoiceRecorder::poll() {}

void VoiceRecorder::stop() {}

void VoiceRecorder::feed(std::span<float const>) {}

void VoiceRecorder::set_vad_options(VadOptions) {}

void VoiceRecorder::set_silence_threshold_db(double) {}

void VoiceRecorder::set_gain(double) {}

double VoiceRecorder::get_gain() const { return 0; }

bool VoiceRecorder::is_recording() const { return false; }

bool VoiceRecorder::is_truncated() const { return false; }

bool VoiceRecorder::is_too_short() const { return false; }

VoiceRecorder::StopReason VoiceRecorder::get_stop_reason() const {
	return StopReason::NONE;
}

double VoiceRecorder::get_level() const { return 0; }

double VoiceRecorder::get_level_db() const { return AUDIO_SILENCE_DB; }

double VoiceRecorder::get_duration() const { return 0; }

VoiceRecorder::TakeStats VoiceRecorder::get_take_stats() const {
	return TakeStats{};
}

RecordedAudio VoiceRecorder::take_clip() { return {}; }

void VoiceRecorder::close() {}

std::string VoiceRecorder::get_error() const { return this->impl->error; }

#endif

} // namespace tui
