#pragma once

#include <tui++/audio/AudioDevice.h>
#include <tui++/audio/AudioFormat.h>
#include <tui++/audio/RecordedAudio.h>

#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace tui {

// Records a voice note from the default capture device into memory. The device
// stays open between takes; the application drives capture with poll() from a
// UI timer, so no user code runs on the audio thread and no drain thread is
// spawned. The microphone's two-second ring is the buffer between polls.
//
//   - arm() opens the configured device if needed and starts the capture
//     stream once, so start() does not pay the wake-up delay. While armed and
//     idle the meter stays live, idle samples are discarded and the last
//     Options::pre_roll_seconds are kept for the next take. disarm() stops the
//     stream while keeping the device open; close() and the destructor stop
//     and close it. The stream is live while armed.
//   - start() clears the previous take, opens the configured device if needed
//     (or just seeds the take from an armed stream's pre-roll) and starts
//     capture. Starting while already recording keeps the take and returns
//     true.
//   - poll() copies every frame currently in the microphone ring, capped at
//     Options::max_seconds. Reaching the cap stops capture and sets
//     is_truncated(); trailing silence longer than Options::silence_seconds
//     stops capture with StopReason::SILENCE. Either automatic stop sets
//     is_too_short() when the voiced time is below Options::min_voiced_seconds
//     and then invokes Options::on_auto_stop once.
//   - stop() stops capture and drains the remaining ring into the take; it
//     never invokes on_auto_stop. stop() and close() record
//     StopReason::USER and still compute is_too_short().
//   - take_clip() requires a stopped recorder. It converts the canonical
//     48 kHz stereo take to Options::target, returns it and clears the samples.
//     A too-short take returns an empty clip. is_truncated(), is_too_short()
//     and get_stop_reason() stay readable until the next start().
//   - start_listening() turns on always-listening VAD: poll() drains idle
//     microphone audio through the block-level detector, keeps the last
//     pre-roll_seconds and starts a take when two consecutive voiced 20 ms
//     blocks confirm an onset. Trailing silence or max_seconds stops the take,
//     invokes on_auto_stop and waits in a ready state until take_clip(); after
//     the clip is taken it requires one unvoiced block before the next onset.
//     stop_listening() ends listening; if start_listening() armed the stream it
//     also disarms it, while a previously armed stream stays armed.
//   - feed() appends canonical interleaved frames to a synthetic take without
//     touching a capture device; a stopped recorder starts one on the first
//     call. It drives the same cap, VAD, conversion and stop rules as poll(),
//     so callers that already hold PCM and tests can use it. While listening,
//     feed() drives the listening pipeline instead. It is ignored while a
//     device take is recording.
//   - Options::on_audio receives every canonical 48 kHz stereo interleaved
//     chunk appended to the active take, in capture order and frame aligned:
//     manual poll()/stop() drains, synthetic feed() and listening takes alike.
//     A promoted VAD candidate is emitted once at take start; idle pre-roll or
//     candidate audio and frames dropped by max_seconds are not emitted. It
//     runs on the poll()/feed()/stop() caller before on_auto_stop, and the
//     span is valid only during the call.
//   - close() stops and closes the device; the take remains available. The
//     destructor does the same.
//
// With TUI_ENABLE_AUDIO off, is_available() is false, start() fails with the
// same error as Microphone and every other call is a no-op.
class VoiceRecorder {
public:
	struct Options {
		std::string device; // empty: the backend default
		int max_seconds = 120;
		AudioFormat target{16000, 1}; // the format take_clip() returns

		// Trailing silence longer than this stops the take; 0 disables it.
		double silence_seconds = 0.0;
		// A take with less voiced time than this reports take_clip() as empty;
		// 0 disables the too-short report.
		double min_voiced_seconds = 0.0;
		// Block level at or below this is silence, in dBFS.
		double silence_threshold_db = -45.0;
		// Called on the dispatch thread after the recorder stops itself for
		// silence or max_seconds, never after an explicit stop() or close().
		// The take is stopped and is_too_short() is settled when it runs.
		std::function<void()> on_auto_stop;
		// Called on the thread driving the recorder (the poll()/feed()/stop()
		// caller) for canonical 48 kHz stereo interleaved frames appended to
		// the active take, in capture order and frame aligned. The span is
		// valid only during the call. A promoted VAD candidate is emitted once
		// at take start; idle listening audio that is not promoted and frames
		// dropped by max_seconds are not emitted. feed() emits the same way.
		// The final frames precede on_auto_stop.
		std::function<void(std::span<float const>)> on_audio;

		// Seconds of armed idle audio seeded into the next take; clamped to the
		// microphone's two-second ring. 0 disables the pre-roll. Pre-roll frames
		// count toward the take's VAD and is_too_short() like captured audio.
		double pre_roll_seconds = 0.0;

		// When true, start_listening() does not open a device and feed() provides
		// every frame, for tests or offline replay. No microphone stream is live.
		bool synthetic_input = false;
	};

	struct VadOptions {
		double silence_threshold_db = -45.0;
		double silence_seconds = 0.0;
		double min_voiced_seconds = 0.0;
		double pre_roll_seconds = 0.0;
	};

	struct TakeStats {
		double peak_db = AUDIO_SILENCE_DB;
		double mean_db = AUDIO_SILENCE_DB;
		double voiced_seconds = 0.0;
		double take_seconds = 0.0;
		double noise_db = AUDIO_SILENCE_DB;
		double onset_db = AUDIO_SILENCE_DB;
	};

	enum class StopReason {
		NONE,
		USER,
		MAX_SECONDS,
		SILENCE,
	};

	VoiceRecorder();
	explicit VoiceRecorder(Options options);
	~VoiceRecorder();

	VoiceRecorder(VoiceRecorder const &) = delete;
	VoiceRecorder &operator=(VoiceRecorder const &) = delete;

	static bool is_available();

	// The capture devices the backend reports; each name is accepted by
	// Options::device and is_default marks the backend default. Duplicate
	// names open the first match. Empty in a build without TUI_ENABLE_AUDIO.
	static std::vector<AudioDevice> devices();
	// The opened device's name, or the configured name before start(); empty
	// means the backend default.
	std::string get_device() const;

	bool arm();
	void disarm();
	bool is_armed() const;

	bool start_listening();
	void stop_listening();
	bool is_listening() const;

	bool start();
	void poll();
	void stop();
	void feed(std::span<float const> interleaved);

	// Runtime VAD settings; an in-progress take keeps the settings it started
	// with. Silence and voiced times are clamped at 0; pre-roll at 2 seconds.
	// Changes apply immediately while listening idle and without re-arming.
	void set_vad_options(VadOptions options);
	void set_silence_threshold_db(double threshold_db);
	void set_gain(double gain);
	double get_gain() const;

	bool is_recording() const;
	// True when the take reached Options::max_seconds.
	bool is_truncated() const;
	bool is_too_short() const;
	StopReason get_stop_reason() const;
	double get_level() const;
	// Raw input level in dBFS; the floor is AUDIO_SILENCE_DB.
	double get_level_db() const;
	double get_duration() const;
	TakeStats get_take_stats() const;

	RecordedAudio take_clip();
	void close();
	std::string get_error() const;

private:
	struct Impl;
	std::unique_ptr<Impl> impl;
};

} // namespace tui
