// Exercises libopus through the wrappers: a sine round trip (duration and
// energy, not sample equality), packet-loss concealment, in-band FEC, the
// parameter clamps and the rejected arguments.
#include <tui++/chat/OpusDecoder.h>
#include <tui++/chat/OpusEncoder.h>

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numbers>
#include <span>
#include <vector>

using namespace tui::chat;

#define CHECK(cond)                                                \
  do {                                                             \
    if (not(cond)) {                                               \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, \
                   #cond);                                         \
      std::abort();                                                \
    }                                                              \
  } while (0)

namespace {

std::vector<float> make_sine(std::size_t samples, double frequency) {
  auto tone = std::vector<float>(samples);
  auto const step = 2.0 * std::numbers::pi * frequency / 48000.0;
  for (auto i = std::size_t {0}; i < samples; ++i) {
    tone[i] = float(0.5 * std::sin(step * double(i)));
  }
  return tone;
}

}

void test_Opus() {
  std::fprintf(stderr, "test_Opus: sine round trip, PLC and parameters\n");

  constexpr auto frame_samples = 960;  // 20 ms at 48 kHz
  constexpr auto frame_count = 50;    // one second

  auto const input = make_sine(frame_samples * frame_count, 440.0);

  auto encoder = OpusEncoder {1, frame_samples, OpusApplication::VOICE};
  CHECK(encoder.is_valid());
  CHECK(encoder.get_channels() == 1);
  CHECK(encoder.get_frame_samples() == frame_samples);
  encoder.set_bitrate(24000);
  encoder.set_complexity(5);
  encoder.set_inband_fec(true);
  encoder.set_packet_loss_percent(10);
  CHECK(encoder.get_bitrate() == 24000);

  auto decoder = OpusDecoder {1, frame_samples};
  CHECK(decoder.is_valid());
  CHECK(decoder.get_channels() == 1);
  CHECK(decoder.get_frame_samples() == frame_samples);

  auto packet = std::array<std::byte, 4000> {};
  auto decoded = std::vector<float>(frame_samples * frame_count);
  auto decoded_samples = std::size_t {0};
  auto encoded_bytes = std::size_t {0};
  auto last_packet_size = std::size_t {0};

  for (auto frame = 0; frame < frame_count; ++frame) {
    auto const encoded = encoder.encode(
        std::span(input).subspan(std::size_t(frame) * frame_samples,
                                 frame_samples),
        packet);
    CHECK(encoded > 0);
    CHECK(encoded <= packet.size());
    encoded_bytes += encoded;
    last_packet_size = encoded;

    auto const produced = decoder.decode(
        std::span(packet).first(encoded),
        std::span(decoded).subspan(decoded_samples, frame_samples));
    CHECK(produced == frame_samples);
    decoded_samples += produced;
  }
  CHECK(decoded_samples == input.size());

  auto energy = 0.0;
  for (auto const sample : decoded) {
    energy += double(sample) * double(sample);
  }
  auto const rms = std::sqrt(energy / double(decoded.size()));
  CHECK(rms > 0.05);
  CHECK(rms < 0.6);

  // An empty packet runs packet-loss concealment for exactly one frame.
  auto concealed = std::array<float, frame_samples> {};
  auto const concealed_samples = decoder.decode({}, concealed);
  CHECK(concealed_samples == frame_samples);
  for (auto const sample : concealed) {
    CHECK(std::isfinite(sample));
  }

  // In-band FEC on a real packet produces one frame as well.
  auto recovered = std::array<float, frame_samples> {};
  auto const recovered_samples = decoder.decode(
      std::span(packet).first(last_packet_size), recovered, true);
  CHECK(recovered_samples == frame_samples);

  // The setters clamp to the libopus ranges.
  encoder.set_bitrate(1);
  CHECK(encoder.get_bitrate() == 6000);
  encoder.set_bitrate(1000000);
  CHECK(encoder.get_bitrate() == 510000);
  encoder.set_complexity(-5);
  encoder.set_complexity(99);
  encoder.set_packet_loss_percent(-1);
  encoder.set_packet_loss_percent(200);

  // Rejected arguments leave the wrapper invalid with an explanation.
  auto bad_channels = OpusEncoder {3, frame_samples};
  CHECK(not bad_channels.is_valid());
  CHECK(not bad_channels.get_error().empty());

  auto bad_frame = OpusEncoder {1, 123};
  CHECK(not bad_frame.is_valid());
  CHECK(not bad_frame.get_error().empty());

  auto bad_decoder = OpusDecoder {0, frame_samples};
  CHECK(not bad_decoder.is_valid());
  CHECK(not bad_decoder.get_error().empty());

  auto bad_decoder_frame = OpusDecoder {1, 2890};
  CHECK(not bad_decoder_frame.is_valid());

  // A wrong-sized PCM span or a short packet buffer is refused.
  auto short_input = std::vector<float>(frame_samples - 1);
  CHECK(encoder.encode(short_input, packet) == 0);
  CHECK(not encoder.get_error().empty());

  CHECK(encoder.encode(std::span(input).first(frame_samples), {}) == 0);
  CHECK(not encoder.get_error().empty());

  auto short_output = std::array<float, frame_samples - 1> {};
  CHECK(decoder.decode(std::span(packet).first(last_packet_size),
                       short_output) == 0);
  CHECK(not decoder.get_error().empty());

  // The stereo path is valid too.
  auto stereo = OpusEncoder {2, frame_samples, OpusApplication::MUSIC};
  CHECK(stereo.is_valid());
  CHECK(stereo.get_channels() == 2);

  std::fprintf(stderr, "test_Opus: %zu bytes for %zu samples, rms %.3f\n",
               encoded_bytes, decoded_samples, rms);
  std::fprintf(stderr, "test_Opus: ok\n");
}
