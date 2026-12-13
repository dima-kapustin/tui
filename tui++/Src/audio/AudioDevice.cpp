#include <tui++/audio/AudioDevice.h>

#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO
#include "AudioContext.h"
#endif

namespace tui {

namespace {

std::vector<AudioDevice> enumerate_devices(bool capture) {
#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO
  auto result = std::vector<AudioDevice>{};
  auto *context = detail::shared_audio_context();
  if (not context) {
    return result;
  }
  ma_device_info *playback = nullptr;
  ma_device_info *capture_infos = nullptr;
  ma_uint32 playback_count = 0;
  ma_uint32 capture_count = 0;
  if (ma_context_get_devices(context, &playback, &playback_count,
                             &capture_infos, &capture_count) != MA_SUCCESS) {
    return result;
  }
  auto const *infos = capture ? capture_infos : playback;
  auto const count = capture ? capture_count : playback_count;
  result.reserve(count);
  for (auto i = ma_uint32{0}; i < count; ++i) {
    result.push_back(
        AudioDevice {infos[i].name, infos[i].isDefault != MA_FALSE});
  }
  return result;
#else
  (void)capture;
  return {};
#endif
}

}

std::vector<AudioDevice> get_input_devices() {
  return enumerate_devices(true);
}

std::vector<AudioDevice> get_output_devices() {
  return enumerate_devices(false);
}

}
