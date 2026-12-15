// Exercises the clip codec, the voice activity detector and the recorder:
// format conversion (identity, channel mixing and 48 kHz to 16 kHz), the
// 16-bit PCM WAV writer, a Sound::load() round trip, and the stopped and
// synthetic-feed states of VoiceRecorder. No test opens a capture device.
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
	auto recorder = VoiceRecorder{};
	CHECK(VoiceRecorder::is_available() == Microphone::is_available());
	CHECK(VoiceRecorder::Options{}.pre_roll_seconds == 0.0);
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
	}

	std::fprintf(stderr, "test_VoiceRecorder: ok\n");
}
