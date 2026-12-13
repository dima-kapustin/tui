#pragma once

#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO

#include <miniaudio/miniaudio.h>

#include <string_view>

namespace tui::detail {

// The process-wide miniaudio context the device types open through; nullptr
// when the backend cannot be initialized. It lives for the process lifetime,
// so a device initialized with it stays valid until the device is
// uninitialized.
ma_context *shared_audio_context();

// Copies the first capture (or playback) device whose name matches into
// `info`. False means the name is not in the list or the backend is
// unavailable.
bool find_audio_device(bool capture, std::string_view name,
                       ma_device_info &info);

}

#endif
