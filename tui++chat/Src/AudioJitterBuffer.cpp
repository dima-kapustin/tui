#include <tui++/chat/AudioJitterBuffer.h>

#include <tui++/audio/AudioFormat.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <utility>

namespace tui::chat {

namespace {

// Ten seconds of frames: a packet further ahead than this is a corrupt or
// hostile sender, not a reordered one, and the bound keeps the buffer small.
constexpr int MAX_AHEAD_FRAMES = 500;

// RFC 3550's gain on the smoothed transit-time difference.
constexpr auto ADAPT_GAIN = 16.0;

// One second of 20 ms packets before the estimate may move the target, so a
// burst during call setup does not delay the first word.
constexpr auto ADAPT_WARMUP_PACKETS = 50;

// The target covers the base delay plus twice the estimated jitter.
constexpr auto ADAPT_JITTER_FACTOR = 2.0;

// A raised target holds before it may shrink by one frame; two seconds is long
// enough that a late burst cannot make the playout pump.
constexpr auto ADAPT_LOWER_INTERVAL_SECONDS = 2.0;

// The adaptive target tops out at two seconds; a manual target may be larger.
constexpr int MAX_ADAPTIVE_TARGET_FRAMES = 100;

// Signed distance between two wrapping sequence numbers, positive when `left`
// is newer than `right`.
std::int32_t sequence_distance(std::uint32_t left, std::uint32_t right) {
  return std::bit_cast<std::int32_t>(left - right);
}

}

AudioJitterBuffer::AudioJitterBuffer(double frame_seconds, int target_frames) :
    frame_samples(std::uint32_t(std::lround(
        std::clamp(frame_seconds, 0.0025, 0.12) * AUDIO_SAMPLE_RATE))),
    target_frames(std::clamp(target_frames, 0, MAX_AHEAD_FRAMES)) {
  this->base_frames = this->target_frames;
}

double AudioJitterBuffer::frame_duration() const {
  return double(this->frame_samples) / AUDIO_SAMPLE_RATE;
}

void AudioJitterBuffer::insert(VoicePacket const& packet, double now_seconds) {
  if (not this->anchored) {
    this->cursor = packet.header.sequence;
    this->next_timestamp = packet.header.timestamp;
    this->next_due =
        now_seconds + double(this->target_frames) * this->frame_duration();
    this->anchored = true;
  }

  auto const delta = sequence_distance(packet.header.sequence, this->cursor);
  if (delta < 0) {
    ++this->late;
    return;
  }
  if (delta >= MAX_AHEAD_FRAMES) {
    ++this->dropped;
    return;
  }
  auto const duplicate =
      std::ranges::any_of(this->buffer, [&packet](Entry const& entry) {
        return entry.header.sequence == packet.header.sequence;
      });
  if (duplicate) {
    ++this->duplicates;
    return;
  }
  this->update_depth(packet.header.timestamp, now_seconds);
  this->buffer.push_back(Entry {
      packet.header,
      std::vector<std::byte>(packet.payload.begin(), packet.payload.end()),
  });
}

bool AudioJitterBuffer::read(double now_seconds, Frame& frame) {
  if (not this->anchored or now_seconds < this->next_due) {
    return false;
  }

  frame = Frame {};
  auto const found =
      std::ranges::find_if(this->buffer, [this](Entry const& entry) {
        return entry.header.sequence == this->cursor;
      });
  if (found != this->buffer.end()) {
    frame.sequence = found->header.sequence;
    frame.timestamp = found->header.timestamp;
    frame.flags = found->header.flags;
    frame.payload = std::move(found->payload);
    this->next_timestamp = found->header.timestamp + this->frame_samples;
    this->buffer.erase(found);
  } else {
    frame.sequence = this->cursor;
    frame.timestamp = this->next_timestamp;
    frame.lost = true;
    this->next_timestamp += this->frame_samples;
    ++this->lost;
  }
  this->cursor += 1;
  this->next_due += this->frame_duration();
  return true;
}

void AudioJitterBuffer::reset() {
  this->buffer.clear();
  this->anchored = false;
  this->cursor = 0;
  this->next_timestamp = 0;
  this->next_due = 0;
  this->late = 0;
  this->duplicates = 0;
  this->lost = 0;
  this->dropped = 0;
  this->last_transit.reset();
  this->jitter_seconds = 0;
  this->observed_packets = 0;
  this->lower_deadline = 0;
}

void AudioJitterBuffer::update_depth(std::uint32_t timestamp,
                                     double now_seconds) {
  if (not this->adaptive) {
    return;
  }

  // Transit is the arrival time minus the sender's sample clock; its
  // variation is the network jitter, independent of the clock offset between
  // the two machines.
  auto const transit = now_seconds - double(timestamp) / AUDIO_SAMPLE_RATE;
  if (this->last_transit) {
    auto const delta = std::abs(transit - *this->last_transit);
    this->jitter_seconds += (delta - this->jitter_seconds) / ADAPT_GAIN;
  }
  this->last_transit = transit;
  ++this->observed_packets;
  if (this->observed_packets < ADAPT_WARMUP_PACKETS) {
    return;
  }

  auto const frame_seconds = this->frame_duration();
  auto const base_seconds = double(this->base_frames) * frame_seconds;
  auto const desired = std::clamp(
      int(std::lround((base_seconds + ADAPT_JITTER_FACTOR *
                                            this->jitter_seconds) /
                      frame_seconds)),
      this->base_frames, std::max(this->base_frames,
                                  MAX_ADAPTIVE_TARGET_FRAMES));
  if (desired > this->target_frames) {
    this->set_target_frames(desired);
    this->lower_deadline = now_seconds + ADAPT_LOWER_INTERVAL_SECONDS;
  } else if (desired < this->target_frames and
             now_seconds >= this->lower_deadline) {
    this->set_target_frames(this->target_frames - 1);
    this->lower_deadline = now_seconds + ADAPT_LOWER_INTERVAL_SECONDS;
  }
}

void AudioJitterBuffer::set_target_frames(int frames) {
  frames = std::clamp(frames, 0, MAX_AHEAD_FRAMES);
  if (this->anchored and frames != this->target_frames) {
    this->next_due +=
        double(frames - this->target_frames) * this->frame_duration();
  }
  this->target_frames = frames;
}

int AudioJitterBuffer::get_target_frames() const {
  return this->target_frames;
}

void AudioJitterBuffer::set_adaptive(bool adaptive) {
  if (this->adaptive == adaptive) {
    return;
  }
  this->adaptive = adaptive;
  this->last_transit.reset();
  this->jitter_seconds = 0;
  this->observed_packets = 0;
  this->lower_deadline = 0;
}

bool AudioJitterBuffer::is_adaptive() const {
  return this->adaptive;
}

double AudioJitterBuffer::get_observed_jitter() const {
  return this->jitter_seconds;
}

int AudioJitterBuffer::get_buffered() const {
  return int(this->buffer.size());
}

int AudioJitterBuffer::get_late() const {
  return this->late;
}

int AudioJitterBuffer::get_duplicates() const {
  return this->duplicates;
}

int AudioJitterBuffer::get_lost() const {
  return this->lost;
}

int AudioJitterBuffer::get_dropped() const {
  return this->dropped;
}

}
