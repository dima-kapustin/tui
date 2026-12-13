#pragma once

namespace tui::chat::detail {

// The frame sizes Opus accepts at 48 kHz: 2.5, 5, 10, 20, 40 and 60 ms.
constexpr bool is_frame_samples(int samples) {
  return samples == 120 or samples == 240 or samples == 480 or
         samples == 960 or samples == 1920 or samples == 2880;
}

constexpr bool is_channel_count(int channels) {
  return channels == 1 or channels == 2;
}

}
