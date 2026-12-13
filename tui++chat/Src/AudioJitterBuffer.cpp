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
