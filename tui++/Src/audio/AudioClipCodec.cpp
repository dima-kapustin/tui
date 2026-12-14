#include <tui++/audio/AudioClipCodec.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <limits>

#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO
#include <miniaudio/miniaudio.h>
#endif

namespace tui {

namespace {

bool is_valid(AudioFormat format) {
	return format.sample_rate > 0 and format.channels > 0;
}

bool is_frame_aligned(RecordedAudio const &clip) {
	return clip.format.channels > 0 and
		   clip.samples.size() % std::size_t(clip.format.channels) == 0;
}

void append_u16(std::string &bytes, std::uint16_t value) {
	bytes.push_back(char(value & 0xFF));
	bytes.push_back(char((value >> 8) & 0xFF));
}

void append_u32(std::string &bytes, std::uint32_t value) {
	bytes.push_back(char(value & 0xFF));
	bytes.push_back(char((value >> 8) & 0xFF));
	bytes.push_back(char((value >> 16) & 0xFF));
	bytes.push_back(char((value >> 24) & 0xFF));
}

auto to_pcm16(float sample) -> std::int16_t {
	auto const clamped = std::clamp(sample, -1.0f, 1.0f);
	auto const scaled =
		clamped < 0.0f ? clamped * 32768.0f : clamped * 32767.0f;
	return std::int16_t(std::lround(scaled));
}

} // namespace

auto convert_audio(RecordedAudio const &input, AudioFormat target)
	-> RecordedAudio {
	if (not is_valid(input.format) or not is_valid(target) or
		not is_frame_aligned(input)) {
		return {};
	}
	if (input.format.sample_rate == target.sample_rate and
		input.format.channels == target.channels) {
		return input;
	}
	if (input.samples.empty()) {
		auto empty = RecordedAudio{};
		empty.format = target;
		return empty;
	}

#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO
	auto const config = ma_data_converter_config_init(
		ma_format_f32, ma_format_f32, ma_uint32(input.format.channels),
		ma_uint32(target.channels), ma_uint32(input.format.sample_rate),
		ma_uint32(target.sample_rate));
	auto converter = ma_data_converter{};
	if (ma_data_converter_init(&config, nullptr, &converter) != MA_SUCCESS) {
		return {};
	}
	struct ConverterCloser {
		ma_data_converter *converter;

		~ConverterCloser() {
			ma_data_converter_uninit(this->converter, nullptr);
		}
	} closer{&converter};

	auto const input_frames = ma_uint64(input.frame_count());
	auto expected_frames = ma_uint64{0};
	if (ma_data_converter_get_expected_output_frame_count(
			&converter, input_frames, &expected_frames) != MA_SUCCESS) {
		return {};
	}

	auto clip = RecordedAudio{};
	clip.format = target;
	clip.samples.resize(std::size_t(expected_frames) *
						std::size_t(target.channels));
	auto frames_in = input_frames;
	auto frames_out = expected_frames;
	if (ma_data_converter_process_pcm_frames(&converter, input.samples.data(),
											 &frames_in, clip.samples.data(),
											 &frames_out) != MA_SUCCESS) {
		return {};
	}
	clip.samples.resize(std::size_t(frames_out) * std::size_t(target.channels));
	return clip;
#else
	return {};
#endif
}

auto encode_wav(RecordedAudio const &clip) -> std::string {
	if (not is_valid(clip.format) or not is_frame_aligned(clip)) {
		return {};
	}

	// The RIFF fields are 32-bit and the channel and block-alignment fields are
	// 16-bit; a clip that cannot name its sizes is rejected rather than
	// wrapped.
	auto const channels = std::uint64_t(clip.format.channels);
	auto const block_align = channels * sizeof(std::int16_t);
	auto const byte_rate = std::uint64_t(clip.format.sample_rate) * block_align;
	auto const data_size = std::uint64_t(clip.frame_count()) * block_align;
	if (channels > 0xFFFF or block_align > 0xFFFF or byte_rate > 0xFFFFFFFF or
		data_size > 0xFFFFFFFF - 36) {
		return {};
	}

	auto wav = std::string{};
	wav.reserve(44 + std::size_t(data_size));
	wav.append("RIFF", 4);
	append_u32(wav, std::uint32_t(36 + data_size));
	wav.append("WAVE", 4);
	wav.append("fmt ", 4);
	append_u32(wav, 16);
	append_u16(wav, 1);
	append_u16(wav, std::uint16_t(channels));
	append_u32(wav, std::uint32_t(clip.format.sample_rate));
	append_u32(wav, std::uint32_t(byte_rate));
	append_u16(wav, std::uint16_t(block_align));
	append_u16(wav, 16);
	wav.append("data", 4);
	append_u32(wav, std::uint32_t(data_size));
	for (auto const sample : clip.samples) {
		append_u16(wav, std::uint16_t(to_pcm16(sample)));
	}
	return wav;
}

auto save_wav(std::string const &path, RecordedAudio const &clip) -> bool {
	auto const wav = encode_wav(clip);
	if (wav.empty()) {
		return false;
	}
	auto stream = std::ofstream{path, std::ios::binary};
	if (not stream) {
		return false;
	}
	stream.write(wav.data(), std::streamsize(wav.size()));
	stream.close();
	return bool(stream);
}

} // namespace tui
