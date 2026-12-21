// Exercises the clip codec, the voice activity detector and the recorder:
// format conversion (identity, channel mixing and 48 kHz to 16 kHz), the
// 16-bit PCM WAV writer, a Sound::load() round trip, the stopped and
// synthetic-feed states, and feed-driven always-listening takes with runtime
// VAD options and measurements. No test opens a capture device.
#include <tui++/audio/AudioClipCodec.h>
#include <tui++/audio/AudioFormat.h>
#include <tui++/audio/Microphone.h>
#include <tui++/audio/RecordedAudio.h>
#include <tui++/audio/Sound.h>
#include <tui++/audio/VoiceActivity.h>
#include <tui++/audio/VoiceRecorder.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <span>
#include <string>
#include <vector>

using namespace tui;

#define CHECK(cond)                                                            \
	do {                                                                       \
		if (not(cond)) {                                                       \
			std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__,       \
						 #cond);                                               \
			std::abort();                                                      \
		}                                                                      \
	} while (0)

namespace {

constexpr auto PI = 3.14159265358979323846;

auto make_tone(int sample_rate, int channels, double frequency, double seconds)
	-> RecordedAudio {
	auto clip = RecordedAudio{};
	clip.format = {sample_rate, channels};
	auto const frames = std::size_t(seconds * sample_rate);
	clip.samples.resize(frames * std::size_t(channels));
	for (auto frame = std::size_t{0}; frame < frames; ++frame) {
		auto const value =
			float(0.5 * std::sin(2.0 * PI * frequency * double(frame) /
								 double(sample_rate)));
		for (auto channel = 0; channel < channels; ++channel) {
			clip.samples[frame * std::size_t(channels) + std::size_t(channel)] =
				value;
		}
	}
	return clip;
}

// A stereo 440 Hz tone whose right channel is scaled by `right_sign`: 1 for an
// equal pair, -1 for an opposite pair that mono mixing cancels.
auto make_stereo_tone(int sample_rate, double seconds, float right_sign)
	-> RecordedAudio {
	auto clip = RecordedAudio{};
	clip.format = {sample_rate, 2};
	auto const frames = std::size_t(seconds * sample_rate);
	clip.samples.resize(frames * 2);
	for (auto frame = std::size_t{0}; frame < frames; ++frame) {
		auto const value =
			float(0.5 * std::sin(2.0 * PI * 440.0 * double(frame) /
								 double(sample_rate)));
		clip.samples[frame * 2] = value;
		clip.samples[frame * 2 + 1] = value * right_sign;
	}
	return clip;
}

auto silence(std::size_t frames) -> std::vector<float> {
	return std::vector<float>(frames * AUDIO_CHANNELS, 0.0f);
}

auto level_signal(float amplitude, std::size_t frames) -> std::vector<float> {
	return std::vector<float>(frames * AUDIO_CHANNELS, amplitude);
}

auto zero_crossings(RecordedAudio const &clip) -> int {
	auto previous = 0.0f;
	auto count = 0;
	for (auto const sample : clip.samples) {
		if ((previous < 0.0f and sample >= 0.0f) or
			(previous > 0.0f and sample <= 0.0f)) {
			++count;
		}
		previous = sample;
	}
	return count;
}

auto read_u16(std::string const &bytes, std::size_t offset) -> std::uint16_t {
	return std::uint16_t(std::uint8_t(bytes[offset]) |
						 (std::uint16_t(std::uint8_t(bytes[offset + 1])) << 8));
}

auto read_u32(std::string const &bytes, std::size_t offset) -> std::uint32_t {
	return std::uint32_t(std::uint8_t(bytes[offset])) |
		   (std::uint32_t(std::uint8_t(bytes[offset + 1])) << 8) |
		   (std::uint32_t(std::uint8_t(bytes[offset + 2])) << 16) |
		   (std::uint32_t(std::uint8_t(bytes[offset + 3])) << 24);
}

auto read_sample(std::string const &wav, std::size_t frame, int channel,
				 int channels) -> std::int16_t {
	auto const offset =
		44 + (frame * std::size_t(channels) + std::size_t(channel)) * 2;
	return std::bit_cast<std::int16_t>(read_u16(wav, offset));
}

void test_voice_activity() {
	// The default timeout is 1.5 s of trailing silence.
	{
		auto detector = VoiceActivityDetector{};
		CHECK(not detector.append(silence(AUDIO_SAMPLE_RATE / 2)));
		CHECK(detector.append(silence(AUDIO_SAMPLE_RATE)));
		CHECK(detector.get_voiced_seconds() == 0.0);
	}

	// Voice accrues voiced time and resets the trailing silence.
	{
		auto detector = VoiceActivityDetector{};
		auto const tone =
			make_tone(AUDIO_SAMPLE_RATE, AUDIO_CHANNELS, 440.0, 0.5);
		CHECK(not detector.append(tone.samples));
		CHECK(detector.get_voiced_seconds() >= 0.5 - 0.021);
		CHECK(not detector.append(silence(AUDIO_SAMPLE_RATE)));
		CHECK(detector.append(silence(AUDIO_SAMPLE_RATE / 2)));
	}

	// A level below the threshold is silence, not voice.
	{
		auto detector =
			VoiceActivityDetector{VoiceActivityDetector::Options{-45.0, 0.5}};
		auto const quiet = std::vector<float>(
			std::size_t(AUDIO_SAMPLE_RATE / 4) * AUDIO_CHANNELS, 0.001f);
		CHECK(not detector.append(quiet));
		CHECK(detector.append(quiet));
		CHECK(detector.get_voiced_seconds() == 0.0);
	}

	// A partial final block counts only when finish() is called, and reset()
	// clears the meter.
	{
		auto detector =
			VoiceActivityDetector{VoiceActivityDetector::Options{-45.0, 10.0}};
		auto const partial = std::vector<float>(
			std::size_t(AUDIO_SAMPLE_RATE / 100) * AUDIO_CHANNELS, 0.5f);
		CHECK(not detector.append(partial));
		CHECK(detector.get_voiced_seconds() == 0.0);
		detector.finish();
		CHECK(std::abs(detector.get_voiced_seconds() - 0.01) < 1e-6);
		detector.reset();
		CHECK(detector.get_voiced_seconds() == 0.0);
	}

	// Block dBFS, onset and noise levels, and runtime option updates.
	{
		auto detector =
			VoiceActivityDetector{VoiceActivityDetector::Options{-45.0, 0.5}};
		auto const block = VoiceActivityDetector::get_block_frames();
		CHECK(detector.get_last_block_db() == AUDIO_SILENCE_DB);
		CHECK(not detector.is_last_block_voiced());
		CHECK(detector.get_onset_db() == AUDIO_SILENCE_DB);
		CHECK(detector.get_noise_db() == AUDIO_SILENCE_DB);

		CHECK(not detector.append(level_signal(0.0f, block)));
		CHECK(std::abs(detector.get_last_block_db() - AUDIO_SILENCE_DB) <
			  1e-6);
		CHECK(not detector.is_last_block_voiced());

		CHECK(not detector.append(level_signal(0.001f, block))); // -60 dBFS noise
		CHECK(not detector.is_last_block_voiced());
		CHECK(std::abs(detector.get_last_block_db() - (-60.0)) < 0.01);

		CHECK(not detector.append(level_signal(0.01f, block))); // -40 dBFS
		CHECK(detector.is_last_block_voiced());
		CHECK(std::abs(detector.get_onset_db() - (-40.0)) < 0.01);
		CHECK(std::abs(detector.get_noise_db() - (-60.0)) < 0.01);
		CHECK(std::abs(detector.get_last_block_db() - (-40.0)) < 0.01);

		CHECK(not detector.append(level_signal(0.1f, block))); // -20 dBFS
		CHECK(std::abs(detector.get_last_block_db() - (-20.0)) < 0.01);
		CHECK(std::abs(detector.get_onset_db() - (-40.0)) < 0.01);

		detector.set_options({-45.0, 0.02});
		CHECK(detector.append(level_signal(0.0f, block)));
		CHECK(detector.get_silent_seconds() >= 0.02 - 1e-9);
		detector.reset();
		CHECK(detector.get_onset_db() == AUDIO_SILENCE_DB);
		CHECK(detector.get_noise_db() == AUDIO_SILENCE_DB);
		CHECK(detector.get_last_block_db() == AUDIO_SILENCE_DB);
		CHECK(not detector.is_last_block_voiced());

		// A threshold change applies to the next block without clearing the
		// detector's counters.
		detector.set_options({-10.0, 0.5});
		CHECK(not detector.append(level_signal(0.02f, block))); // -34 dBFS
		CHECK(not detector.is_last_block_voiced());
		detector.set_options({-50.0, 0.5});
		CHECK(not detector.append(level_signal(0.02f, block)));
		CHECK(detector.is_last_block_voiced());
	}
}

void test_recorder_synthetic() {
	// A silent take auto-stops at the silence timeout and reports too short.
	{
		auto *recorder = static_cast<VoiceRecorder *>(nullptr);
		auto auto_stops = 0;
		auto callback_too_short = false;
		auto callback_reason = VoiceRecorder::StopReason::NONE;
		auto options = VoiceRecorder::Options{};
		options.silence_seconds = 1.5;
		options.min_voiced_seconds = 0.3;
		options.on_auto_stop = [&] {
			++auto_stops;
			callback_too_short = recorder->is_too_short();
			callback_reason = recorder->get_stop_reason();
			CHECK(not recorder->is_recording());
		};
		auto owned = std::make_unique<VoiceRecorder>(options);
		recorder = owned.get();
		auto const chunk = silence(AUDIO_SAMPLE_RATE / 4);
		for (auto i = 0; i < 8; ++i) {
			recorder->feed(chunk);
			if (not recorder->is_recording()) {
				break;
			}
		}
		CHECK(auto_stops == 1);
		CHECK(callback_too_short);
		CHECK(callback_reason == VoiceRecorder::StopReason::SILENCE);
		CHECK(not recorder->is_recording());
		CHECK(recorder->get_stop_reason() ==
			  VoiceRecorder::StopReason::SILENCE);
		CHECK(not recorder->is_truncated());
		CHECK(recorder->is_too_short());
		CHECK(std::abs(recorder->get_duration() - 1.5) < 0.001);
		CHECK(recorder->take_clip().samples.empty());
		CHECK(recorder->is_too_short()); // stays readable until the next start
	}

	// With no minimum duration the auto-stopped take converts; take_clip() is
	// safe inside the auto-stop callback.
	{
		auto *recorder = static_cast<VoiceRecorder *>(nullptr);
		auto auto_stops = 0;
		auto taken = RecordedAudio{};
		auto options = VoiceRecorder::Options{};
		options.silence_seconds = 1.0;
		options.on_auto_stop = [&] {
			++auto_stops;
			taken = recorder->take_clip();
		};
		auto owned = std::make_unique<VoiceRecorder>(options);
		recorder = owned.get();
		auto const chunk = silence(AUDIO_SAMPLE_RATE / 4);
		for (auto i = 0; i < 8; ++i) {
			recorder->feed(chunk);
			if (not recorder->is_recording()) {
				break;
			}
		}
		CHECK(auto_stops == 1);
		CHECK(not recorder->is_too_short());
		CHECK(recorder->get_stop_reason() ==
			  VoiceRecorder::StopReason::SILENCE);
		CHECK(taken.format.sample_rate == 16000);
		CHECK(taken.format.channels == 1);
		CHECK(taken.frame_count() + 2 >= std::size_t(16000));
		CHECK(taken.frame_count() <= std::size_t(16000) + 2);
		CHECK(recorder->take_clip().samples.empty());
	}

	// An explicit stop whose final partial block crosses silence_seconds never
	// fires on_auto_stop; it reports USER and computes is_too_short().
	{
		auto auto_stops = 0;
		auto options = VoiceRecorder::Options{};
		options.silence_seconds = 0.49;
		options.min_voiced_seconds = 0.3;
		options.on_auto_stop = [&] { ++auto_stops; };
		auto recorder = VoiceRecorder{options};
		recorder.feed(silence(std::size_t(0.499 * AUDIO_SAMPLE_RATE)));
		CHECK(recorder.is_recording());
		CHECK(auto_stops == 0);
		recorder.stop();
		CHECK(auto_stops == 0);
		CHECK(recorder.get_stop_reason() == VoiceRecorder::StopReason::USER);
		CHECK(recorder.is_too_short());
		CHECK(not recorder.is_truncated());
		CHECK(recorder.take_clip().samples.empty());
	}

	// An explicit stop with enough voiced time yields the converted clip and
	// still does not fire on_auto_stop.
	{
		auto auto_stops = 0;
		auto options = VoiceRecorder::Options{};
		options.min_voiced_seconds = 0.3;
		options.on_auto_stop = [&] { ++auto_stops; };
		auto recorder = VoiceRecorder{options};
		auto const tone =
			make_tone(AUDIO_SAMPLE_RATE, AUDIO_CHANNELS, 440.0, 0.5);
		recorder.feed(tone.samples);
		recorder.stop();
		CHECK(auto_stops == 0);
		CHECK(recorder.get_stop_reason() == VoiceRecorder::StopReason::USER);
		CHECK(not recorder.is_too_short());
		auto const clip = recorder.take_clip();
		CHECK(clip.format.sample_rate == 16000);
		CHECK(clip.format.channels == 1);
		CHECK(clip.frame_count() + 1 >= std::size_t(8000));
		CHECK(clip.frame_count() <= std::size_t(8000) + 1);
	}

	// The max_seconds cap is its own automatic stop reason.
	{
		auto *recorder = static_cast<VoiceRecorder *>(nullptr);
		auto auto_stops = 0;
		auto callback_reason = VoiceRecorder::StopReason::NONE;
		auto options = VoiceRecorder::Options{};
		options.max_seconds = 1;
		options.min_voiced_seconds = 0.3;
		options.on_auto_stop = [&] {
			++auto_stops;
			callback_reason = recorder->get_stop_reason();
		};
		auto owned = std::make_unique<VoiceRecorder>(options);
		recorder = owned.get();
		auto const tone =
			make_tone(AUDIO_SAMPLE_RATE, AUDIO_CHANNELS, 440.0, 1.25);
		recorder->feed(tone.samples);
		CHECK(auto_stops == 1);
		CHECK(callback_reason == VoiceRecorder::StopReason::MAX_SECONDS);
		CHECK(recorder->is_truncated());
		CHECK(recorder->get_stop_reason() ==
			  VoiceRecorder::StopReason::MAX_SECONDS);
		CHECK(not recorder->is_too_short());
		CHECK(std::abs(recorder->get_duration() - 1.0) < 0.001);
		auto const clip = recorder->take_clip();
		CHECK(clip.format.sample_rate == 16000);
		CHECK(clip.frame_count() + 2 >= std::size_t(16000));
	}

	// take_clip() requires a stopped recorder.
	{
		auto recorder = VoiceRecorder{};
		recorder.feed(silence(AUDIO_SAMPLE_RATE / 4));
		CHECK(recorder.is_recording());
		CHECK(recorder.take_clip().samples.empty());
		CHECK(recorder.is_recording());
		recorder.stop();
		CHECK(not recorder.is_recording());
		CHECK(recorder.get_stop_reason() == VoiceRecorder::StopReason::USER);
	}
}

void test_listening_synthetic() {
	auto const block = VoiceActivityDetector::get_block_frames();

	// ---- onset confirmation, cancel and explicit stop ----
	{
		auto auto_stops = 0;
		auto options = VoiceRecorder::Options{};
		options.synthetic_input = true;
		options.pre_roll_seconds = 0.05;
		options.silence_seconds = 5.0;
		options.on_auto_stop = [&] { ++auto_stops; };
		auto recorder = VoiceRecorder{options};
		CHECK(recorder.start_listening());
		CHECK(recorder.is_listening());
		CHECK(not recorder.is_recording());
		CHECK(not recorder.is_armed());
		CHECK(not recorder.start());
		CHECK(not recorder.get_error().empty());

		// One voiced block is not enough; an unvoiced block cancels it.
		recorder.feed(level_signal(0.2f, block));
		CHECK(not recorder.is_recording());
		recorder.feed(level_signal(0.0f, block));
		CHECK(not recorder.is_recording());

		recorder.feed(level_signal(0.2f, block * 2));
		CHECK(recorder.is_recording());
		recorder.stop();
		CHECK(not recorder.is_recording());
		CHECK(recorder.get_stop_reason() == VoiceRecorder::StopReason::USER);
		CHECK(auto_stops == 0);
		CHECK(recorder.is_listening());
		auto const clip = recorder.take_clip();
		CHECK(clip.format.sample_rate == 16000);
		CHECK(clip.format.channels == 1);
		CHECK(not clip.samples.empty());
		CHECK(recorder.is_listening());
		recorder.stop_listening();
		CHECK(not recorder.is_listening());
		recorder.stop_listening();
		recorder.close();
	}

	// ---- pre-roll promotion, auto-stop, measurements and return to listening ----
	{
		auto *recorder_ptr = static_cast<VoiceRecorder *>(nullptr);
		auto auto_stops = 0;
		auto callback_reason = VoiceRecorder::StopReason::NONE;
		auto callback_too_short = true;
		auto options = VoiceRecorder::Options{};
		options.synthetic_input = true;
		options.pre_roll_seconds = 0.2;
		options.silence_seconds = 0.4;
		options.min_voiced_seconds = 0.3;
		options.silence_threshold_db = -45.0;
		options.max_seconds = 10;
		options.on_auto_stop = [&] {
			++auto_stops;
			callback_reason = recorder_ptr->get_stop_reason();
			callback_too_short = recorder_ptr->is_too_short();
			CHECK(not recorder_ptr->is_recording());
		};
		auto owned = std::make_unique<VoiceRecorder>(options);
		recorder_ptr = owned.get();
		auto &recorder = *owned;
		CHECK(recorder.start_listening());
		recorder.feed(level_signal(0.0f, std::size_t(0.2 * AUDIO_SAMPLE_RATE)));
		recorder.feed(level_signal(0.2f, std::size_t(0.4 * AUDIO_SAMPLE_RATE)));
		CHECK(recorder.is_recording());
		CHECK(std::abs(recorder.get_duration() - 0.6) < 1e-6);
		CHECK(std::abs(recorder.get_level_db() -
						20.0 * std::log10(0.2)) < 0.01);
		recorder.feed(level_signal(0.0f, std::size_t(0.4 * AUDIO_SAMPLE_RATE)));
		CHECK(auto_stops == 1);
		CHECK(callback_reason == VoiceRecorder::StopReason::SILENCE);
		CHECK(not callback_too_short);
		CHECK(not recorder.is_recording());
		CHECK(recorder.get_stop_reason() == VoiceRecorder::StopReason::SILENCE);
		CHECK(not recorder.is_too_short());
		CHECK(not recorder.is_truncated());
		CHECK(std::abs(recorder.get_duration() - 1.0) < 1e-6);
		CHECK(std::abs(recorder.get_level_db() - AUDIO_SILENCE_DB) < 0.01);

		auto const stats = recorder.get_take_stats();
		CHECK(std::abs(stats.take_seconds - 1.0) < 1e-6);
		CHECK(std::abs(stats.voiced_seconds - 0.4) < 1e-6);
		CHECK(std::abs(stats.peak_db - 20.0 * std::log10(0.2)) < 0.01);
		auto const expected_mean =
			20.0 * std::log10(std::sqrt(0.4 * 0.04 / 1.0));
		CHECK(std::abs(stats.mean_db - expected_mean) < 0.05);
		CHECK(std::abs(stats.onset_db - 20.0 * std::log10(0.2)) < 0.01);
		CHECK(std::abs(stats.noise_db - AUDIO_SILENCE_DB) < 0.01);

		// Waiting for take_clip() suppresses new takes.
		recorder.feed(level_signal(0.2f, std::size_t(0.1 * AUDIO_SAMPLE_RATE)));
		CHECK(auto_stops == 1);
		CHECK(not recorder.is_recording());
		auto const clip = recorder.take_clip();
		CHECK(clip.format.sample_rate == 16000);
		CHECK(clip.format.channels == 1);
		CHECK(clip.frame_count() + 2 >= std::size_t(16000));
		CHECK(clip.frame_count() <= std::size_t(16000) + 2);
		CHECK(std::abs(recorder.get_take_stats().take_seconds - 1.0) <
			  1e-6);
		CHECK(recorder.is_listening());

		// Re-arm hysteresis: voiced audio alone does not start a new take.
		recorder.feed(level_signal(0.2f, block * 2));
		CHECK(not recorder.is_recording());
		recorder.feed(level_signal(0.0f, block));
		recorder.feed(level_signal(0.2f, std::size_t(0.4 * AUDIO_SAMPLE_RATE)));
		CHECK(recorder.is_recording());
		recorder.stop();
		CHECK(not recorder.is_recording());
		CHECK(recorder.get_stop_reason() == VoiceRecorder::StopReason::USER);
		recorder.stop_listening();
		CHECK(not recorder.is_listening());
	}

	// ---- runtime threshold changes between takes ----
	{
		auto options = VoiceRecorder::Options{};
		options.synthetic_input = true;
		options.silence_threshold_db = -60.0;
		options.silence_seconds = 4.0;
		options.pre_roll_seconds = 0.0;
		auto recorder = VoiceRecorder{options};
		CHECK(recorder.start_listening());
		recorder.feed(level_signal(0.02f, std::size_t(0.2 * AUDIO_SAMPLE_RATE)));
		CHECK(recorder.is_recording());
		// A threshold change mid-take leaves the take on its starting threshold.
		recorder.set_silence_threshold_db(-10.0);
		recorder.feed(level_signal(0.02f, std::size_t(0.2 * AUDIO_SAMPLE_RATE)));
		recorder.stop();
		CHECK(recorder.get_stop_reason() == VoiceRecorder::StopReason::USER);
		CHECK(recorder.get_take_stats().voiced_seconds >=
			  0.4 - 1e-6);
		CHECK(not recorder.take_clip().samples.empty());

		// The same quiet signal is now below the raised threshold.
		recorder.feed(level_signal(0.0f, block));
		recorder.feed(level_signal(0.02f, std::size_t(0.2 * AUDIO_SAMPLE_RATE)));
		CHECK(not recorder.is_recording());

		recorder.set_silence_threshold_db(-50.0);
		recorder.feed(level_signal(0.02f, std::size_t(0.2 * AUDIO_SAMPLE_RATE)));
		CHECK(recorder.is_recording());
		recorder.stop_listening();
	}

	// ---- runtime VadOptions, in-progress snapshot and pre-roll resize ----
	{
		auto auto_stops = 0;
		auto options = VoiceRecorder::Options{};
		options.synthetic_input = true;
		options.silence_threshold_db = -45.0;
		options.silence_seconds = 1.0;
		options.min_voiced_seconds = 0.3;
		options.pre_roll_seconds = 0.0;
		options.max_seconds = 10;
		options.on_auto_stop = [&] { ++auto_stops; };
		auto owned = std::make_unique<VoiceRecorder>(options);
		auto &recorder = *owned;
		CHECK(recorder.start_listening());
		recorder.feed(level_signal(0.2f, std::size_t(0.3 * AUDIO_SAMPLE_RATE)));
		CHECK(recorder.is_recording());

		auto updated = VoiceRecorder::VadOptions{};
		updated.silence_threshold_db = -45.0;
		updated.silence_seconds = 0.2;
		updated.min_voiced_seconds = 0.5;
		updated.pre_roll_seconds = 0.1;
		recorder.set_vad_options(updated);

		// The take keeps the starting 1.0 s silence timeout.
		recorder.feed(level_signal(0.0f, std::size_t(0.4 * AUDIO_SAMPLE_RATE)));
		CHECK(recorder.is_recording());
		recorder.feed(level_signal(0.0f, std::size_t(0.6 * AUDIO_SAMPLE_RATE)));
		CHECK(auto_stops == 1);
		CHECK(recorder.get_stop_reason() == VoiceRecorder::StopReason::SILENCE);
		CHECK(not recorder.is_too_short()); // starting min_voiced was 0.3 s
		CHECK(std::abs(recorder.get_duration() - 1.3) < 1e-6);
		CHECK(not recorder.take_clip().samples.empty());

		// The next take uses the updated timeout, minimum and pre-roll.
		recorder.feed(level_signal(0.0f, std::size_t(0.3 * AUDIO_SAMPLE_RATE)));
		recorder.feed(level_signal(0.2f, std::size_t(0.3 * AUDIO_SAMPLE_RATE)));
		CHECK(recorder.is_recording());
		recorder.feed(level_signal(0.0f, std::size_t(0.2 * AUDIO_SAMPLE_RATE)));
		CHECK(auto_stops == 2);
		CHECK(recorder.get_stop_reason() == VoiceRecorder::StopReason::SILENCE);
		CHECK(recorder.is_too_short());
		CHECK(std::abs(recorder.get_duration() - 0.6) < 1e-6);
		CHECK(recorder.take_clip().samples.empty());
		CHECK(recorder.is_listening());
		recorder.stop_listening();
	}

	// ---- pre-roll changes while listening idle ----
	{
		auto options = VoiceRecorder::Options{};
		options.synthetic_input = true;
		options.silence_threshold_db = -45.0;
		options.silence_seconds = 5.0;
		options.min_voiced_seconds = 0.0;
		options.pre_roll_seconds = 0.1;
		auto recorder = VoiceRecorder{options};
		CHECK(recorder.start_listening());
		auto updated = VoiceRecorder::VadOptions{};
		updated.silence_threshold_db = -45.0;
		updated.silence_seconds = 5.0;
		updated.min_voiced_seconds = 0.0;
		updated.pre_roll_seconds = 0.3;
		recorder.set_vad_options(updated);
		recorder.feed(level_signal(0.0f, std::size_t(0.3 * AUDIO_SAMPLE_RATE)));
		recorder.feed(level_signal(0.2f, block * 2));
		CHECK(recorder.is_recording());
		CHECK(std::abs(recorder.get_duration() - 0.34) < 1e-6);
		recorder.stop_listening();
	}

	// ---- short burst auto-stops too short instead of recording to max ----
	{
		auto *recorder_ptr = static_cast<VoiceRecorder *>(nullptr);
		auto auto_stops = 0;
		auto callback_too_short = false;
		auto options = VoiceRecorder::Options{};
		options.synthetic_input = true;
		options.silence_seconds = 0.2;
		options.min_voiced_seconds = 0.3;
		options.max_seconds = 10;
		options.on_auto_stop = [&] {
			++auto_stops;
			callback_too_short = recorder_ptr->is_too_short();
		};
		auto owned = std::make_unique<VoiceRecorder>(options);
		recorder_ptr = owned.get();
		CHECK(owned->start_listening());
		owned->feed(level_signal(0.2f, block * 2));
		CHECK(owned->is_recording());
		owned->feed(level_signal(0.0f, std::size_t(0.2 * AUDIO_SAMPLE_RATE)));
		CHECK(auto_stops == 1);
		CHECK(callback_too_short);
		CHECK(owned->get_stop_reason() == VoiceRecorder::StopReason::SILENCE);
		CHECK(owned->is_too_short());
		CHECK(owned->take_clip().samples.empty());
		CHECK(owned->is_listening());
		owned->stop_listening();
	}

	// ---- max_seconds auto-stops a listening take ----
	{
		auto *recorder_ptr = static_cast<VoiceRecorder *>(nullptr);
		auto auto_stops = 0;
		auto callback_reason = VoiceRecorder::StopReason::NONE;
		auto options = VoiceRecorder::Options{};
		options.synthetic_input = true;
		options.silence_seconds = 0.0;
		options.min_voiced_seconds = 0.0;
		options.max_seconds = 1;
		options.on_auto_stop = [&] {
			++auto_stops;
			callback_reason = recorder_ptr->get_stop_reason();
		};
		auto owned = std::make_unique<VoiceRecorder>(options);
		recorder_ptr = owned.get();
		CHECK(owned->start_listening());
		owned->feed(
			level_signal(0.2f, std::size_t(1.25 * AUDIO_SAMPLE_RATE)));
		CHECK(auto_stops == 1);
		CHECK(callback_reason == VoiceRecorder::StopReason::MAX_SECONDS);
		CHECK(owned->get_stop_reason() ==
			  VoiceRecorder::StopReason::MAX_SECONDS);
		CHECK(owned->is_truncated());
		CHECK(not owned->is_too_short());
		CHECK(std::abs(owned->get_duration() - 1.0) < 1e-6);
		auto const clip = owned->take_clip();
		CHECK(clip.format.sample_rate == 16000);
		CHECK(clip.frame_count() + 2 >= std::size_t(16000));
		CHECK(clip.frame_count() <= std::size_t(16000) + 2);
		CHECK(owned->is_listening());
		owned->stop_listening();
	}

	// ---- partial 20 ms block staging across feed chunks ----
	{
		auto options = VoiceRecorder::Options{};
		options.synthetic_input = true;
		options.silence_threshold_db = -45.0;
		options.silence_seconds = 5.0;
		options.min_voiced_seconds = 0.0;
		auto recorder = VoiceRecorder{options};
		CHECK(recorder.start_listening());
		auto const half = block / 2;
		recorder.feed(level_signal(0.2f, half));
		CHECK(not recorder.is_recording());
		recorder.feed(level_signal(0.2f, half));
		CHECK(not recorder.is_recording());
		recorder.feed(level_signal(0.2f, half));
		CHECK(not recorder.is_recording());
		recorder.feed(level_signal(0.2f, half));
		CHECK(recorder.is_recording());
		CHECK(std::abs(recorder.get_duration() -
					   2.0 * double(block) / AUDIO_SAMPLE_RATE) < 1e-6);
		recorder.stop_listening();
	}

	// ---- pre-roll resize preserves existing frames on grow and shrink ----
	{
		auto options = VoiceRecorder::Options{};
		options.synthetic_input = true;
		options.silence_threshold_db = -45.0;
		options.silence_seconds = 5.0;
		options.min_voiced_seconds = 0.0;
		options.pre_roll_seconds = 0.1;
		auto recorder = VoiceRecorder{options};
		CHECK(recorder.start_listening());
		recorder.feed(level_signal(0.0f, std::size_t(0.1 * AUDIO_SAMPLE_RATE)));
		auto updated = VoiceRecorder::VadOptions{};
		updated.silence_threshold_db = -45.0;
		updated.silence_seconds = 5.0;
		updated.min_voiced_seconds = 0.0;
		updated.pre_roll_seconds = 0.2;
		recorder.set_vad_options(updated);
		recorder.feed(level_signal(0.0f, std::size_t(0.1 * AUDIO_SAMPLE_RATE)));
		recorder.feed(level_signal(0.2f, block * 2));
		CHECK(recorder.is_recording());
		CHECK(std::abs(recorder.get_duration() - 0.24) < 1e-6);
		recorder.stop_listening();

		options.pre_roll_seconds = 0.2;
		auto shrink = VoiceRecorder{options};
		CHECK(shrink.start_listening());
		shrink.feed(level_signal(0.0f, std::size_t(0.2 * AUDIO_SAMPLE_RATE)));
		auto shorter = VoiceRecorder::VadOptions{};
		shorter.silence_threshold_db = -45.0;
		shorter.silence_seconds = 5.0;
		shorter.min_voiced_seconds = 0.0;
		shorter.pre_roll_seconds = 0.1;
		shrink.set_vad_options(shorter);
		shrink.feed(level_signal(0.2f, block * 2));
		CHECK(shrink.is_recording());
		CHECK(std::abs(shrink.get_duration() - 0.14) < 1e-6);
		shrink.stop_listening();
	}

	// ---- max_seconds reached during promotion auto-stops immediately ----
	{
		auto *recorder_ptr = static_cast<VoiceRecorder *>(nullptr);
		auto auto_stops = 0;
		auto callback_reason = VoiceRecorder::StopReason::NONE;
		auto options = VoiceRecorder::Options{};
		options.synthetic_input = true;
		options.pre_roll_seconds = 1.0;
		options.silence_seconds = 0.0;
		options.min_voiced_seconds = 0.0;
		options.max_seconds = 1;
		options.on_auto_stop = [&] {
			++auto_stops;
			callback_reason = recorder_ptr->get_stop_reason();
		};
		auto owned = std::make_unique<VoiceRecorder>(options);
		recorder_ptr = owned.get();
		CHECK(owned->start_listening());
		owned->feed(level_signal(0.0f, std::size_t(1.0 * AUDIO_SAMPLE_RATE)));
		owned->feed(level_signal(0.2f, block * 2));
		CHECK(auto_stops == 1);
		CHECK(callback_reason == VoiceRecorder::StopReason::MAX_SECONDS);
		CHECK(not owned->is_recording());
		CHECK(owned->is_truncated());
		CHECK(std::abs(owned->get_duration() - 1.0) < 1e-6);
		CHECK(owned->take_clip().samples.size() > 0);
		owned->stop_listening();
	}

	// ---- an empty ready take does not wedge listening ----
	{
		auto auto_stops = 0;
		auto options = VoiceRecorder::Options{};
		options.synthetic_input = true;
		options.silence_seconds = 0.0;
		options.min_voiced_seconds = 0.0;
		options.max_seconds = 0;
		options.on_auto_stop = [&] { ++auto_stops; };
		auto recorder = VoiceRecorder{options};
		CHECK(recorder.start_listening());
		recorder.feed(level_signal(0.2f, block * 2));
		CHECK(auto_stops == 1);
		CHECK(recorder.get_stop_reason() ==
			  VoiceRecorder::StopReason::MAX_SECONDS);
		CHECK(recorder.take_clip().samples.empty());
		CHECK(recorder.is_listening());
		recorder.feed(level_signal(0.0f, block));
		recorder.feed(level_signal(0.2f, block * 2));
		CHECK(auto_stops == 2);
		recorder.stop_listening();
	}

	// ---- synthetic level is live for manual takes and resets on a session ----
	{
		auto options = VoiceRecorder::Options{};
		options.synthetic_input = true;
		options.silence_seconds = 5.0;
		auto recorder = VoiceRecorder{options};
		CHECK(std::abs(recorder.get_level_db() - AUDIO_SILENCE_DB) < 1e-6);
		CHECK(recorder.start());
		recorder.feed(level_signal(0.02f, block));
		CHECK(std::abs(recorder.get_level_db() -
						20.0 * std::log10(0.02)) < 0.01);
		recorder.stop();
		CHECK(not recorder.take_clip().samples.empty());
		CHECK(recorder.start_listening());
		CHECK(std::abs(recorder.get_level_db() - AUDIO_SILENCE_DB) < 1e-6);
		recorder.stop_listening();
	}
}

void test_recorder_live_frames() {
	auto const block = VoiceActivityDetector::get_block_frames();

	// ---- synthetic take: ordered frame-aligned chunks during feed() ----
	{
		auto emitted = std::vector<float>{};
		auto calls = 0;
		auto options = VoiceRecorder::Options{};
		options.target = {AUDIO_SAMPLE_RATE, AUDIO_CHANNELS};
		options.on_audio = [&](std::span<float const> frames) {
			CHECK(not frames.empty());
			CHECK(frames.size() % AUDIO_CHANNELS == 0);
			++calls;
			emitted.insert(emitted.end(), frames.begin(), frames.end());
		};
		auto recorder = VoiceRecorder{options};
		auto const first_tone =
			make_tone(AUDIO_SAMPLE_RATE, AUDIO_CHANNELS, 440.0, 0.1);
		auto const first = first_tone.samples;
		auto const second = silence(std::size_t(0.05 * AUDIO_SAMPLE_RATE));
		auto const third =
			level_signal(0.25f, std::size_t(0.075 * AUDIO_SAMPLE_RATE));
		auto expected = std::vector<float>{};

		recorder.feed(first);
		expected.insert(expected.end(), first.begin(), first.end());
		CHECK(calls == 1);
		CHECK(emitted == expected);

		recorder.feed(second);
		expected.insert(expected.end(), second.begin(), second.end());
		CHECK(calls == 2);
		CHECK(emitted == expected);

		recorder.feed(third);
		expected.insert(expected.end(), third.begin(), third.end());
		CHECK(calls == 3);
		CHECK(emitted == expected);
		CHECK(recorder.is_recording());

		recorder.stop();
		CHECK(calls == 3);
		auto const clip = recorder.take_clip();
		CHECK(calls == 3);
		CHECK(clip.format.sample_rate == AUDIO_SAMPLE_RATE);
		CHECK(clip.format.channels == AUDIO_CHANNELS);
		CHECK(clip.samples == emitted);
	}

	// ---- max_seconds caps the emitted frames and precedes on_auto_stop ----
	{
		auto emitted = std::vector<float>{};
		auto auto_stops = 0;
		auto emitted_at_stop = std::size_t{0};
		auto options = VoiceRecorder::Options{};
		options.max_seconds = 1;
		options.target = {AUDIO_SAMPLE_RATE, AUDIO_CHANNELS};
		options.on_audio = [&](std::span<float const> frames) {
			emitted.insert(emitted.end(), frames.begin(), frames.end());
		};
		options.on_auto_stop = [&] {
			++auto_stops;
			emitted_at_stop = emitted.size();
		};
		auto recorder = VoiceRecorder{options};
		auto const first_tone =
			make_tone(AUDIO_SAMPLE_RATE, AUDIO_CHANNELS, 440.0, 0.75);
		auto const second_tone =
			make_tone(AUDIO_SAMPLE_RATE, AUDIO_CHANNELS, 880.0, 0.5);
		auto const cap = std::size_t(AUDIO_SAMPLE_RATE) * AUDIO_CHANNELS;
		auto expected = std::vector<float>{};
		expected.insert(expected.end(), first_tone.samples.begin(),
						first_tone.samples.end());

		recorder.feed(first_tone.samples);
		CHECK(auto_stops == 0);
		CHECK(emitted == first_tone.samples);

		auto const remaining = cap - expected.size();
		expected.insert(expected.end(), second_tone.samples.begin(),
						second_tone.samples.begin() +
							std::ptrdiff_t(remaining));
		recorder.feed(second_tone.samples);
		CHECK(auto_stops == 1);
		CHECK(emitted_at_stop == cap);
		CHECK(emitted.size() == cap);
		CHECK(emitted == expected);
		CHECK(recorder.is_truncated());
		auto const clip = recorder.take_clip();
		CHECK(clip.samples == expected);
	}

	// ---- listening: idle audio stays quiet; promotion emits once ----
	{
		auto emitted = std::vector<float>{};
		auto options = VoiceRecorder::Options{};
		options.synthetic_input = true;
		options.pre_roll_seconds = 0.1;
		options.silence_seconds = 5.0;
		options.min_voiced_seconds = 0.0;
		options.max_seconds = 10;
		options.target = {AUDIO_SAMPLE_RATE, AUDIO_CHANNELS};
		options.on_audio = [&](std::span<float const> frames) {
			CHECK(not frames.empty());
			CHECK(frames.size() % AUDIO_CHANNELS == 0);
			emitted.insert(emitted.end(), frames.begin(), frames.end());
		};
		auto recorder = VoiceRecorder{options};
		CHECK(recorder.start_listening());

		auto const idle = silence(block * 5);
		auto const pre_roll_audio = level_signal(0.001f, block * 5);
		recorder.feed(idle);
		recorder.feed(pre_roll_audio);
		CHECK(not recorder.is_recording());
		CHECK(emitted.empty());

		auto const onset = level_signal(0.2f, block * 2);
		auto expected = std::vector<float>{};
		expected.insert(expected.end(), pre_roll_audio.begin(),
						pre_roll_audio.end());
		expected.insert(expected.end(), onset.begin(), onset.end());
		recorder.feed(onset);
		CHECK(recorder.is_recording());
		CHECK(emitted == expected);

		auto const tail_tone =
			make_tone(AUDIO_SAMPLE_RATE, AUDIO_CHANNELS, 440.0, 0.05);
		recorder.feed(tail_tone.samples);
		expected.insert(expected.end(), tail_tone.samples.begin(),
						tail_tone.samples.end());
		CHECK(emitted == expected);

		recorder.stop();
		auto const clip = recorder.take_clip();
		CHECK(clip.format.sample_rate == AUDIO_SAMPLE_RATE);
		CHECK(clip.format.channels == AUDIO_CHANNELS);
		CHECK(clip.samples == emitted);
		CHECK(clip.samples == expected);
		recorder.stop_listening();
	}

	// ---- max_seconds reached at promotion trims the emitted candidate ----
	{
		auto emitted = std::vector<float>{};
		auto auto_stops = 0;
		auto emitted_at_stop = std::size_t{0};
		auto options = VoiceRecorder::Options{};
		options.synthetic_input = true;
		options.pre_roll_seconds = 1.0;
		options.silence_seconds = 0.0;
		options.min_voiced_seconds = 0.0;
		options.max_seconds = 1;
		options.on_audio = [&](std::span<float const> frames) {
			emitted.insert(emitted.end(), frames.begin(), frames.end());
		};
		options.on_auto_stop = [&] {
			++auto_stops;
			emitted_at_stop = emitted.size();
		};
		auto recorder = VoiceRecorder{options};
		CHECK(recorder.start_listening());
		recorder.feed(
			level_signal(0.0f, std::size_t(1.0 * AUDIO_SAMPLE_RATE)));
		CHECK(emitted.empty());

		auto const onset = level_signal(0.2f, block * 2);
		recorder.feed(onset);
		CHECK(auto_stops == 1);
		CHECK(not recorder.is_recording());
		CHECK(recorder.is_truncated());
		auto const cap = std::size_t(AUDIO_SAMPLE_RATE) * AUDIO_CHANNELS;
		auto expected = std::vector<float>(cap - onset.size(), 0.0f);
		expected.insert(expected.end(), onset.begin(), onset.end());
		CHECK(emitted_at_stop == cap);
		CHECK(emitted.size() == cap);
		CHECK(emitted == expected);
		recorder.stop_listening();
	}

	// ---- a new take after take_clip() emits fresh frames ----
	{
		auto emitted = std::vector<float>{};
		auto options = VoiceRecorder::Options{};
		options.target = {AUDIO_SAMPLE_RATE, AUDIO_CHANNELS};
		options.on_audio = [&](std::span<float const> frames) {
			emitted.insert(emitted.end(), frames.begin(), frames.end());
		};
		auto recorder = VoiceRecorder{options};
		auto const first_tone =
			make_tone(AUDIO_SAMPLE_RATE, AUDIO_CHANNELS, 440.0, 0.1);
		recorder.feed(first_tone.samples);
		recorder.stop();
		auto const first_before = emitted.size();
		auto const first_clip = recorder.take_clip();
		CHECK(emitted.size() == first_before);
		CHECK(first_clip.samples == emitted);

		emitted.clear();
		auto const fresh =
			level_signal(0.3f, std::size_t(0.05 * AUDIO_SAMPLE_RATE));
		recorder.feed(fresh);
		CHECK(recorder.is_recording());
		CHECK(emitted == fresh);
		recorder.stop();
		auto const second_before = emitted.size();
		auto const second_clip = recorder.take_clip();
		CHECK(emitted.size() == second_before);
		CHECK(second_clip.samples == fresh);
		CHECK(second_clip.samples == emitted);
	}
}

} // namespace

void test_VoiceRecorder() {
	std::fprintf(stderr, "test_VoiceRecorder: clip conversion, WAV encoding, "
						 "VAD and device-less defaults\n");

	auto const empty = RecordedAudio{};
	CHECK(empty.format.sample_rate == AUDIO_SAMPLE_RATE);
	CHECK(empty.format.channels == AUDIO_CHANNELS);
	CHECK(empty.frame_count() == 0);
	CHECK(empty.duration() == 0.0);

	auto const second =
		make_tone(AUDIO_SAMPLE_RATE, AUDIO_CHANNELS, 440.0, 1.0);
	CHECK(second.frame_count() == AUDIO_SAMPLE_RATE);
	CHECK(std::abs(second.duration() - 1.0) < 1e-9);

	// Identity conversion copies without touching the samples.
	auto const same = convert_audio(second, second.format);
	CHECK(same.format.sample_rate == AUDIO_SAMPLE_RATE);
	CHECK(same.format.channels == AUDIO_CHANNELS);
	CHECK(same.frame_count() == second.frame_count());
	CHECK(same.samples == second.samples);

	// Invalid formats and misaligned buffers are rejected.
	CHECK(convert_audio(second, {0, 1}).samples.empty());
	CHECK(convert_audio(second, {16000, 0}).samples.empty());
	auto const misaligned =
		RecordedAudio{{0.0f}, {AUDIO_SAMPLE_RATE, AUDIO_CHANNELS}};
	CHECK(convert_audio(misaligned, misaligned.format).samples.empty());

	if (Microphone::is_available()) {
		// 48 kHz stereo to 16 kHz mono: one third of the frames, same duration.
		auto const converted = convert_audio(second, {16000, 1});
		CHECK(converted.format.sample_rate == 16000);
		CHECK(converted.format.channels == 1);
		CHECK(converted.frame_count() + 1 >= std::size_t(16000));
		CHECK(converted.frame_count() <= std::size_t(16000));
		CHECK(std::abs(converted.duration() - second.duration()) <=
			  1.0 / 16000.0 + 1e-9);

		// The 440 Hz tone keeps its frequency through the rate change.
		CHECK(std::abs(zero_crossings(converted) - 880) <= 10);

		// Equal left and right mix to the same signal; opposite phases cancel.
		auto const stereo = make_stereo_tone(AUDIO_SAMPLE_RATE, 0.5, 1.0f);
		auto const mono = convert_audio(stereo, {AUDIO_SAMPLE_RATE, 1});
		CHECK(mono.frame_count() == stereo.frame_count());
		auto equal_error = 0.0f;
		for (auto frame = std::size_t{0}; frame < mono.frame_count(); ++frame) {
			equal_error =
				std::max(equal_error, std::abs(mono.samples[frame] -
											   stereo.samples[frame * 2]));
		}
		CHECK(equal_error < 1e-3f);

		auto const opposite = make_stereo_tone(AUDIO_SAMPLE_RATE, 0.5, -1.0f);
		auto const cancelled = convert_audio(opposite, {AUDIO_SAMPLE_RATE, 1});
		CHECK(cancelled.frame_count() == opposite.frame_count());
		auto cancelled_peak = 0.0f;
		for (auto const sample : cancelled.samples) {
			cancelled_peak = std::max(cancelled_peak, std::abs(sample));
		}
		CHECK(cancelled_peak < 1e-3f);

		test_recorder_synthetic();
		test_listening_synthetic();
		test_recorder_live_frames();
		{
			auto recorder = VoiceRecorder{};
			recorder.set_gain(2.0);
			CHECK(std::abs(recorder.get_gain() - 2.0) < 1e-9);
			recorder.close();
		}
	}

	test_voice_activity();

	// The WAV header names the format and every size; the samples clamp to the
	// 16-bit range with the asymmetric positive/negative scaling.
	auto const known =
		RecordedAudio{{0.0f, 0.5f, -0.5f, 1.5f, -1.5f}, {16000, 1}};
	auto const wav = encode_wav(known);
	CHECK(wav.size() == 44 + 5 * 2);
	CHECK(wav.compare(0, 4, "RIFF") == 0);
	CHECK(read_u32(wav, 4) == 36 + 10);
	CHECK(wav.compare(8, 4, "WAVE") == 0);
	CHECK(wav.compare(12, 4, "fmt ") == 0);
	CHECK(read_u32(wav, 16) == 16);
	CHECK(read_u16(wav, 20) == 1);
	CHECK(read_u16(wav, 22) == 1);
	CHECK(read_u32(wav, 24) == 16000);
	CHECK(read_u32(wav, 28) == 32000);
	CHECK(read_u16(wav, 32) == 2);
	CHECK(read_u16(wav, 34) == 16);
	CHECK(wav.compare(36, 4, "data") == 0);
	CHECK(read_u32(wav, 40) == 10);
	CHECK(read_sample(wav, 0, 0, 1) == 0);
	CHECK(read_sample(wav, 1, 0, 1) == 16384);
	CHECK(read_sample(wav, 2, 0, 1) == -16384);
	CHECK(read_sample(wav, 3, 0, 1) == 32767);
	CHECK(read_sample(wav, 4, 0, 1) == -32768);

	// A second channel count and rate name themselves in the header too.
	auto const stereo_known =
		RecordedAudio{{0.25f, -0.25f, 0.5f, -0.5f}, {44100, 2}};
	auto const stereo_wav = encode_wav(stereo_known);
	CHECK(stereo_wav.size() == 44 + 4 * 2);
	CHECK(read_u32(stereo_wav, 4) == 36 + 8);
	CHECK(read_u16(stereo_wav, 22) == 2);
	CHECK(read_u32(stereo_wav, 24) == 44100);
	CHECK(read_u32(stereo_wav, 28) == 44100 * 4);
	CHECK(read_u16(stereo_wav, 32) == 4);
	CHECK(read_u32(stereo_wav, 40) == 8);
	CHECK(read_sample(stereo_wav, 0, 0, 2) == 8192);
	CHECK(read_sample(stereo_wav, 0, 1, 2) == -8192);
	CHECK(read_sample(stereo_wav, 1, 0, 2) == 16384);
	CHECK(read_sample(stereo_wav, 1, 1, 2) == -16384);

	// A written 16 kHz mono note decodes back through Sound at the canonical
	// format and the same duration.
	auto const path = std::string{"test_voice_note.wav"};
	auto const note = make_tone(16000, 1, 440.0, 1.0);
	CHECK(save_wav(path, note));
	if (Sound::is_decoding_available()) {
		auto const sound = Sound::load(path);
		CHECK(sound);
		CHECK(sound->get_sample_rate() == AUDIO_SAMPLE_RATE);
		CHECK(sound->get_channels() == AUDIO_CHANNELS);
		CHECK(std::abs(sound->get_duration() - 1.0) < 0.01);
		CHECK(not sound->get_samples().empty());
	} else {
		CHECK(not Sound::load(path));
	}
	std::remove(path.c_str());

	// A stream that cannot be opened reports failure rather than throwing.
	CHECK(not save_wav("tui++ no such directory/voice_note.wav", note));

	// The recorder enumerates the same devices the audio layer reports and
	// reports its configured device before one is opened.
	auto const enumerated = get_input_devices();
	auto const devices = VoiceRecorder::devices();
	CHECK(devices.size() == enumerated.size());
	for (auto i = std::size_t{0}; i < devices.size(); ++i) {
		CHECK(devices[i].name == enumerated[i].name);
		CHECK(devices[i].is_default == enumerated[i].is_default);
	}
	auto microphone = Microphone{};
	CHECK(microphone.get_level_db() == AUDIO_SILENCE_DB);
	microphone.set_pre_roll(0.5);
	microphone.set_pre_roll(0.0);

	auto recorder = VoiceRecorder{};
	CHECK(VoiceRecorder::is_available() == Microphone::is_available());
	CHECK(VoiceRecorder::Options{}.pre_roll_seconds == 0.0);
	CHECK(recorder.get_level_db() == AUDIO_SILENCE_DB);
	CHECK(recorder.get_take_stats().take_seconds == 0.0);
	CHECK(recorder.get_device().empty());
	CHECK(recorder.get_stop_reason() == VoiceRecorder::StopReason::NONE);
	CHECK(not recorder.is_armed());
	CHECK(not recorder.is_recording());
	CHECK(not recorder.is_truncated());
	CHECK(not recorder.is_too_short());
	CHECK(recorder.get_level() == 0.0);
	CHECK(recorder.get_duration() == 0.0);
	CHECK(recorder.take_clip().samples.empty());
	recorder.poll();
	recorder.stop();
	recorder.disarm();
	recorder.close();

	auto named_options = VoiceRecorder::Options{};
	named_options.device = "tui++ configured device";
	auto named = VoiceRecorder{named_options};
	if (Microphone::is_available()) {
		CHECK(named.get_device() == named_options.device);
	} else {
		CHECK(named.get_device().empty());
	}

	if (VoiceRecorder::is_available()) {
		auto options = VoiceRecorder::Options{};
		options.device = "tui++ device that does not exist";
		auto missing = VoiceRecorder{options};
		CHECK(not missing.start());
		CHECK(not missing.get_error().empty());
		CHECK(missing.get_device() == options.device);
		CHECK(not missing.is_recording());
		CHECK(missing.get_duration() == 0.0);
		CHECK(missing.take_clip().samples.empty());
		missing.stop();
		missing.close();

		auto listen_missing = VoiceRecorder{options};
		CHECK(not listen_missing.start_listening());
		CHECK(not listen_missing.get_error().empty());
		CHECK(not listen_missing.is_listening());
		listen_missing.close();

		auto arm_options = VoiceRecorder::Options{};
		arm_options.device = "tui++ device that does not exist";
		arm_options.pre_roll_seconds = 0.25;
		auto unarmed = VoiceRecorder{arm_options};
		CHECK(not unarmed.arm());
		CHECK(not unarmed.get_error().empty());
		CHECK(not unarmed.is_armed());
		CHECK(not unarmed.is_recording());
		// A failed arm does not break the synthetic feed path.
		auto const tone =
			make_tone(AUDIO_SAMPLE_RATE, AUDIO_CHANNELS, 440.0, 0.5);
		unarmed.feed(tone.samples);
		CHECK(unarmed.is_recording());
		CHECK(not unarmed.is_armed());
		unarmed.stop();
		CHECK(not unarmed.is_recording());
		auto const clip = unarmed.take_clip();
		CHECK(clip.format.sample_rate == 16000);
		CHECK(clip.format.channels == 1);
		unarmed.disarm();
		unarmed.close();
	} else {
		auto offline = VoiceRecorder{};
		CHECK(not offline.start());
		CHECK(offline.get_error() == "audio support was not compiled in");
		CHECK(VoiceRecorder::devices().empty());
		offline.feed(silence(AUDIO_SAMPLE_RATE / 4));
		CHECK(not offline.is_recording());
		CHECK(offline.get_stop_reason() == VoiceRecorder::StopReason::NONE);
		CHECK(not offline.is_too_short());

		auto arm_offline = VoiceRecorder{};
		CHECK(not arm_offline.arm());
		CHECK(arm_offline.get_error() == "audio support was not compiled in");
		CHECK(not arm_offline.is_armed());
		arm_offline.disarm();

		auto listen_offline = VoiceRecorder{};
		CHECK(not listen_offline.start_listening());
		CHECK(listen_offline.get_error() ==
			  "audio support was not compiled in");
		CHECK(not listen_offline.is_listening());
		listen_offline.stop_listening();
		listen_offline.set_vad_options(VoiceRecorder::VadOptions{});
		listen_offline.set_silence_threshold_db(-40.0);
		listen_offline.set_gain(1.0);
		CHECK(listen_offline.get_gain() == 0.0);
		CHECK(listen_offline.get_level_db() == AUDIO_SILENCE_DB);
		CHECK(listen_offline.get_take_stats().take_seconds == 0.0);
	}

	std::fprintf(stderr, "test_VoiceRecorder: ok\n");
}
