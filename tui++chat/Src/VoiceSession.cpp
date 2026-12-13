#include <tui++/chat/VoiceSession.h>

#include <tui++/audio/AudioDuplex.h>
#include <tui++/audio/AudioFormat.h>
#include <tui++/chat/AudioJitterBuffer.h>
#include <tui++/chat/OpusDecoder.h>
#include <tui++/chat/OpusEncoder.h>
#include <tui++/chat/VoicePacket.h>
#include <tui++/chat/VoiceTransport.h>

#include <algorithm>
#include <array>
#include <optional>
#include <random>
#include <span>
#include <vector>

namespace tui::chat {

namespace {

// One tick never drains more than this many datagrams or emits more than this
// many frames, so a flood or a long stall cannot starve the UI thread.
constexpr auto MAX_DATAGRAMS_PER_TICK = 32;
constexpr auto MAX_FRAMES_PER_TICK = 16;

// One Opus frame and the 16-byte header fit well under the 1200-byte MTU the
// call targets; a larger datagram is truncated by the socket and rejected by
// the decoder.
constexpr auto DATAGRAM_BYTES = 1200;

// 100 ms of capture per tick, the same order as the duplex ring.
constexpr auto CAPTURE_SCRATCH_FRAMES = 4800;

}

struct VoiceSession::Impl {
  tui::AudioDuplex* audio = nullptr;
  VoiceTransport* transport = nullptr;
  int channels = 0;
  int frame_samples = 0;

  std::unique_ptr<OpusEncoder> encoder;
  std::unique_ptr<OpusDecoder> decoder;
  std::unique_ptr<AudioJitterBuffer> jitter;

  std::vector<float> capture;
  std::vector<float> scratch;
  std::vector<float> pcm;
  std::array<std::byte, DATAGRAM_BYTES> datagram{};

  std::uint32_t stream_id = 0;
  std::optional<std::uint32_t> remote_stream;
  std::uint32_t sequence = 0;
  std::uint32_t timestamp = 0;

  bool valid = false;
  std::string error;
  std::uint64_t packets_sent = 0;
  std::uint64_t packets_received = 0;
  std::uint64_t frames_lost = 0;
};

VoiceSession::VoiceSession(tui::AudioDuplex& audio, VoiceTransport& transport,
                           int channels, int frame_samples) :
    impl(std::make_unique<Impl>()) {
  this->impl->audio = &audio;
  this->impl->transport = &transport;
  this->impl->channels = channels;
  this->impl->frame_samples = frame_samples;

  this->impl->encoder = std::make_unique<OpusEncoder>(channels, frame_samples);
  if (not this->impl->encoder->is_valid()) {
    this->impl->error = this->impl->encoder->get_error();
    return;
  }
  this->impl->decoder = std::make_unique<OpusDecoder>(channels, frame_samples);
  if (not this->impl->decoder->is_valid()) {
    this->impl->error = this->impl->decoder->get_error();
    return;
  }

  this->impl->jitter = std::make_unique<AudioJitterBuffer>(
      double(frame_samples) / AUDIO_SAMPLE_RATE, 3);
  this->impl->jitter->set_adaptive(true);
  // The call targets the plan's 24 kbps mono voice (64 kbps for stereo),
  // leaving the frame size and application at Opus's 20 ms voice defaults.
  this->impl->encoder->set_bitrate(channels == 1 ? 24000 : 64000);
  auto const frame_size =
      std::size_t(channels) * std::size_t(frame_samples);
  this->impl->pcm.resize(frame_size);
  this->impl->scratch.resize(CAPTURE_SCRATCH_FRAMES *
                             std::size_t(channels));
  this->impl->capture.reserve(frame_size * 4);

  auto device = std::random_device{};
  this->impl->stream_id = device();
  this->impl->valid = true;
}

VoiceSession::~VoiceSession() = default;

bool VoiceSession::is_valid() const {
  return this->impl->valid;
}

std::string VoiceSession::get_error() const {
  return this->impl->error;
}

std::uint32_t VoiceSession::get_stream_id() const {
  return this->impl->stream_id;
}

bool VoiceSession::has_remote_stream() const {
  return this->impl->remote_stream.has_value();
}

std::uint32_t VoiceSession::get_remote_stream() const {
  return this->impl->remote_stream.value_or(0);
}

void VoiceSession::tick(double now_seconds) {
  if (not this->impl->valid) {
    return;
  }
  this->pump_capture();
  this->receive(now_seconds);
  this->play(now_seconds);
}

void VoiceSession::pump_capture() {
  auto &impl = *this->impl;
  auto const got = impl.audio->read(impl.scratch);
  if (got > 0) {
    auto const samples = got * std::size_t(impl.channels);
    impl.capture.insert(impl.capture.end(), impl.scratch.begin(),
                        impl.scratch.begin() + samples);
  }

  auto const frame_size =
      std::size_t(impl.channels) * std::size_t(impl.frame_samples);
  auto packet = std::array<std::byte, 4000> {};
  auto offset = std::size_t{0};
  while (impl.capture.size() - offset >= frame_size) {
    auto const encoded = impl.encoder->encode(
        std::span<float const>(impl.capture).subspan(offset, frame_size),
        packet);

    // The sender clock advances with every captured frame, whether or not the
    // encoder produced a packet: a skipped sequence is a loss the receiver
    // runs PLC for.
    if (encoded == 0) {
      impl.error = impl.encoder->get_error();
    } else {
      // Opus returns at most two bytes for a frame that need not be
      // transmitted (DTX); the packet still carries it so the timeline stays
      // continuous.
      auto const flags = encoded <= 2 ? VoicePacketFlags::DTX
                                      : VoicePacketFlags::NONE;
      VoicePacket const voice {
          VoicePacketHeader {
              .stream = impl.stream_id,
              .sequence = impl.sequence,
              .timestamp = impl.timestamp,
              .flags = flags,
              .reserved = 0,
          },
          std::span<std::byte const>(packet).first(encoded),
      };
      auto const written = write_voice_packet(voice, impl.datagram);
      if (written == 0) {
        impl.error = "the voice packet does not fit the datagram";
      } else if (impl.transport->send(
                     std::span<std::byte const>(impl.datagram).first(
                         written)) != written) {
        impl.error = "the transport did not send the packet";
      } else {
        ++impl.packets_sent;
      }
    }
    ++impl.sequence;
    impl.timestamp += std::uint32_t(impl.frame_samples);
    offset += frame_size;
  }

  if (offset > 0) {
    impl.capture.erase(impl.capture.begin(), impl.capture.begin() + offset);
  }
}

void VoiceSession::receive(double now_seconds) {
  auto &impl = *this->impl;
  for (auto i = 0; i < MAX_DATAGRAMS_PER_TICK; ++i) {
    auto const bytes = impl.transport->receive(impl.datagram);
    if (bytes == 0) {
      break;
    }
    auto const packet = parse_voice_packet(
        std::span<std::byte const>(impl.datagram).first(bytes));
    if (not packet) {
      impl.error = "a datagram is not a voice packet";
      continue;
    }
    if (not impl.remote_stream) {
      impl.remote_stream = packet->header.stream;
    }
    if (*impl.remote_stream != packet->header.stream) {
      continue;
    }
    impl.jitter->insert(*packet, now_seconds);
    ++impl.packets_received;
  }
}

void VoiceSession::play(double now_seconds) {
  auto &impl = *this->impl;
  for (auto i = 0; i < MAX_FRAMES_PER_TICK; ++i) {
    auto frame = AudioJitterBuffer::Frame{};
    if (not impl.jitter->read(now_seconds, frame)) {
      break;
    }
    if (frame.lost) {
      ++impl.frames_lost;
    }
    auto const packet =
        frame.lost
            ? std::span<std::byte const>{}
            : std::span<std::byte const>(frame.payload);
    if (impl.decoder->decode(packet, impl.pcm) == 0) {
      impl.error = impl.decoder->get_error();
      continue;
    }
    impl.audio->write(impl.pcm);
  }
}

std::uint64_t VoiceSession::get_packets_sent() const {
  return this->impl->packets_sent;
}

std::uint64_t VoiceSession::get_packets_received() const {
  return this->impl->packets_received;
}

std::uint64_t VoiceSession::get_frames_lost() const {
  return this->impl->frames_lost;
}

}
