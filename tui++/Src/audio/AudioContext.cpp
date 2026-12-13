#include "AudioContext.h"

#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO

#include <mutex>

namespace tui::detail {

namespace {

// One context for every device type: a context owns the backend's device list,
// so the IDs copied from it stay valid for as long as the device does.
struct ContextHolder {
  ma_context context{};
  bool initialized = false;

  ~ContextHolder() {
    if (this->initialized) {
      ma_context_uninit(&this->context);
    }
  }
};

ContextHolder &context_holder() {
  static ContextHolder holder;
  static std::once_flag once;
  std::call_once(once, [] {
    holder.initialized =
        ma_context_init(nullptr, 0, nullptr, &holder.context) == MA_SUCCESS;
  });
  return holder;
}

}

ma_context *shared_audio_context() {
  auto &holder = context_holder();
  return holder.initialized ? &holder.context : nullptr;
}

bool find_audio_device(bool capture, std::string_view name,
                       ma_device_info &info) {
  auto *context = shared_audio_context();
  if (not context or name.empty()) {
    return false;
  }
  ma_device_info *playback = nullptr;
  ma_device_info *capture_infos = nullptr;
  ma_uint32 playback_count = 0;
  ma_uint32 capture_count = 0;
  if (ma_context_get_devices(context, &playback, &playback_count,
                             &capture_infos, &capture_count) != MA_SUCCESS) {
    return false;
  }
  auto const *infos = capture ? capture_infos : playback;
  auto const count = capture ? capture_count : playback_count;
  for (auto i = ma_uint32{0}; i < count; ++i) {
    if (name == std::string_view(infos[i].name)) {
      info = infos[i];
      return true;
    }
  }
  return false;
}

}

#endif
