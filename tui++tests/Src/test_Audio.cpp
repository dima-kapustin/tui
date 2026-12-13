// Exercises the audio resources without opening a device: the decode of a
// synthesized WAV into Sound (FFmpeg in a video build, miniaudio otherwise),
// the recorded-clip factory, and the default states and clamps of AudioPlayer
// and Microphone. Devices are only opened by the demo programs.
#include <tui++/audio/AudioPlayer.h>
#include <tui++/audio/Microphone.h>
#include <tui++/audio/Sound.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <span>
#include <string>
#include <vector>

using namespace tui;

#define CHECK(cond)                                                \
  do {                                                             \
    if (not(cond)) {                                               \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, \
                   #cond);                                         \
      std::abort();                                                \
    }                                                              \
  } while (0)

namespace {

// A one-second 440 Hz sine, 44.1 kHz mono 16-bit PCM in a RIFF WAVE file.
// Both decoders must convert it to the canonical 48 kHz stereo format.
std::vector<char> make_tone_wav() {
  constexpr std::uint32_t rate = 44100;
  constexpr std::uint16_t channels = 1;
  constexpr std::uint16_t bits = 16;
  constexpr std::uint32_t frames = rate;

  auto wav = std::vector<char>{};
  auto append = [&wav](char const *data, std::size_t size) {
    wav.insert(wav.end(), data, data + size);
  };
  auto append16 = [&append](std::uint16_t value) {
    char bytes[2]{char(value & 0xFF), char((value >> 8) & 0xFF)};
    append(bytes, 2);
  };
  auto append32 = [&append](std::uint32_t value) {
    char bytes[4]{char(value & 0xFF), char((value >> 8) & 0xFF),
                  char((value >> 16) & 0xFF), char((value >> 24) & 0xFF)};
    append(bytes, 4);
  };

  auto const data_size = frames * channels * (bits / 8);
  append("RIFF", 4);
  append32(36 + data_size);
  append("WAVE", 4);
  append("fmt ", 4);
  append32(16);
  append16(1);
  append16(channels);
  append32(rate);
  append32(rate * channels * (bits / 8));
  append16(channels * (bits / 8));
  append16(bits);
  append("data", 4);
  append32(data_size);
  for (std::uint32_t i = 0; i < frames; ++i) {
    auto const sample = std::int16_t(
        std::sin(2.0 * 3.141592653589793 * 440.0 * i / rate) * 0.5 * 32767);
    append16(std::uint16_t(sample));
  }
  return wav;
}

}

void test_Audio() {
  std::fprintf(stderr, "test_Audio: Sound decoding and device-less "
                       "player/microphone defaults\n");

  auto const path = std::string{"test_audio_tone.wav"};
  {
    auto const bytes = make_tone_wav();
    auto out = std::ofstream{path, std::ios::binary};
    out.write(bytes.data(), std::streamsize(bytes.size()));
  }

  auto const canonical_second =
      std::vector<float>(AUDIO_SAMPLE_RATE * AUDIO_CHANNELS, 0.0f);
  auto const made = Sound::from_samples(canonical_second);
  CHECK(made);
  CHECK(std::abs(made->get_duration() - 1.0) < 0.001);
  CHECK(made->get_frame_count() == AUDIO_SAMPLE_RATE);
  CHECK(not Sound::from_samples(std::vector<float> { }));
  CHECK(not Sound::from_samples(
      std::vector<float>(AUDIO_CHANNELS + 1, 0.0f)));

  if (Sound::is_decoding_available()) {
    auto sound = Sound::load(path);
    CHECK(sound);
    CHECK(sound->get_sample_rate() == AUDIO_SAMPLE_RATE);
    CHECK(sound->get_channels() == AUDIO_CHANNELS);
    CHECK(std::abs(sound->get_duration() - 1.0) < 0.01);
    CHECK(sound->get_frame_count() > AUDIO_SAMPLE_RATE - 100);
    CHECK(not sound->get_samples().empty());
  } else {
    CHECK(not Sound::load(path));
  }
  std::remove(path.c_str());
  CHECK(not Sound::load("test_audio_missing.wav"));

  AudioPlayer player;
  CHECK(not player.is_open());
  CHECK(not player.is_playing());
  CHECK(player.get_position() == 0);
  CHECK(player.get_duration() == 0);
  CHECK(not player.play(nullptr));
  auto const empty = std::span<float const>{};
  CHECK(player.enqueue(empty) == 0);
  player.pause();
  player.resume();
  player.seek(1.0);
  player.stop();
  player.flush_stream();
  if (AudioPlayer::is_available()) {
    CHECK(not player.is_playing());
    CHECK(player.get_volume() == 1.0);
    player.set_volume(2.0);
    CHECK(player.get_volume() == 1.0);
    player.set_volume(-1.0);
    CHECK(player.get_volume() == 0.0);
  }

  Microphone microphone;
  CHECK(not microphone.is_open());
  CHECK(not microphone.is_active());
  CHECK(microphone.get_level() == 0);
  microphone.stop();
  microphone.close();
  CHECK(not microphone.start());
  auto frames = std::array<float, 32>{};
  CHECK(microphone.read(frames) == 0);
  if (Microphone::is_available()) {
    CHECK(microphone.get_gain() == 1.0);
    microphone.set_gain(-1.0);
    CHECK(microphone.get_gain() == 0.0);
    microphone.set_gain(9.0);
    CHECK(microphone.get_gain() == 4.0);
  }

  std::fprintf(stderr, "test_Audio: ok\n");
}
