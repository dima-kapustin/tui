#pragma once

#include <tui++/audio/AudioFormat.h>
#include <tui++/audio/RecordedAudio.h>

#include <memory>
#include <string>

namespace tui {

// Records a voice note from the default capture device into memory. The device
// stays open between takes; the application drives capture with poll() from a
// UI timer, so no user code runs on the audio thread and no drain thread is
// spawned. The microphone's two-second ring is the buffer between polls.
//
//   - start() clears the previous take, opens the configured device if needed
//     and starts capture. Starting while already recording keeps the take and
//     returns true.
//   - poll() copies every frame currently in the microphone ring, capped at
//     Options::max_seconds. Reaching the cap stops capture and sets
//     is_truncated().
//   - stop() stops capture and drains the remaining ring into the take.
//   - take_clip() requires a stopped recorder. It converts the canonical
//     48 kHz stereo take to Options::target, returns it and clears the samples.
//     is_truncated() stays readable until the next start().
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
	};

	VoiceRecorder();
	explicit VoiceRecorder(Options options);
	~VoiceRecorder();

	VoiceRecorder(VoiceRecorder const &) = delete;
	VoiceRecorder &operator=(VoiceRecorder const &) = delete;

	static bool is_available();

	bool start();
	void poll();
	void stop();

	bool is_recording() const;
	bool is_truncated() const;
	double get_level() const;
	double get_duration() const;

	RecordedAudio take_clip();
	void close();
	std::string get_error() const;

private:
	struct Impl;
	std::unique_ptr<Impl> impl;
};

} // namespace tui
