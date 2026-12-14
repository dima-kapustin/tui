// Exercises the clip codec and the device-less VoiceRecorder defaults: format
// conversion (identity, channel mixing and 48 kHz to 16 kHz), the 16-bit PCM
// WAV writer, a Sound::load() round trip, and the stopped recorder state. No
// test opens a capture device.
#include <tui++/audio/AudioClipCodec.h>
#include <tui++/audio/AudioFormat.h>
#include <tui++/audio/Microphone.h>
#include <tui++/audio/RecordedAudio.h>
#include <tui++/audio/Sound.h>
#include <tui++/audio/VoiceRecorder.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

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

} // namespace

void test_VoiceRecorder() {
	std::fprintf(stderr,
				 "test_VoiceRecorder: clip conversion, WAV encoding and "
				 "device-less defaults\n");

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
	}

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

	// The recorder is safe to drive while stopped and available matches the
	// underlying capture device.
	auto recorder = VoiceRecorder{};
	CHECK(VoiceRecorder::is_available() == Microphone::is_available());
	CHECK(not recorder.is_recording());
	CHECK(not recorder.is_truncated());
	CHECK(recorder.get_level() == 0.0);
	CHECK(recorder.get_duration() == 0.0);
	CHECK(recorder.take_clip().samples.empty());
	recorder.poll();
	recorder.stop();
	recorder.close();

	if (VoiceRecorder::is_available()) {
		auto options = VoiceRecorder::Options{};
		options.device = "tui++ device that does not exist";
		auto missing = VoiceRecorder{options};
		CHECK(not missing.start());
		CHECK(not missing.get_error().empty());
		CHECK(not missing.is_recording());
		CHECK(missing.get_duration() == 0.0);
		CHECK(missing.take_clip().samples.empty());
		missing.stop();
		missing.close();
	} else {
		auto offline = VoiceRecorder{};
		CHECK(not offline.start());
		CHECK(offline.get_error() == "audio support was not compiled in");
	}

	std::fprintf(stderr, "test_VoiceRecorder: ok\n");
}
