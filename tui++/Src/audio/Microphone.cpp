#include <tui++/audio/Microphone.h>

#include <tui++/audio/AudioFormat.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <vector>

#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO
#include "AudioContext.h"
#endif

namespace tui {

#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO

namespace {

// Two seconds of the canonical format, enough for a 30 Hz consumer to drain
// without the callback ever blocking.
constexpr auto CAPTURE_CAPACITY_FRAMES = 96000;

// The largest capture callback the scratch buffer handles; a backend that
// asks for more simply loses the tail of that callback.
constexpr auto MAX_CALLBACK_FRAMES = 16384;

// The meter's decay time constant.
constexpr auto LEVEL_DECAY_SECONDS = 0.25;

}

struct Microphone::Impl {
  mutable std::mutex mutex;
  std::string error;

  ma_device device{};
  bool device_initialized = false;
  ma_pcm_rb ring{};
  bool ring_initialized = false;

  std::vector<float> scratch;
  std::atomic<double> gain{1.0};
  std::atomic<double> level{0};
  std::atomic<bool> active{false};

  static void data_callback(ma_device *device, void *output,
                            void const *input, ma_uint32 frame_count) {
    (void)output;
    auto *self = static_cast<Impl *>(device->pUserData);
    auto const *source = static_cast<float const *>(input);
    if (not source or frame_count == 0) {
      return;
    }
    auto const frames =
        std::min<std::size_t>(frame_count, MAX_CALLBACK_FRAMES);
    auto const samples = frames * AUDIO_CHANNELS;
    if (samples > self->scratch.size()) {
      return;
    }

    auto const gain = self->gain.load(std::memory_order_relaxed);
    if (gain == 1.0) {
      std::memcpy(self->scratch.data(), source, samples * sizeof(float));
    } else {
      for (auto i = std::size_t{0}; i < samples; ++i) {
        self->scratch[i] =
            std::clamp(float(source[i] * gain), -1.0f, 1.0f);
      }
    }

    if (self->ring_initialized) {
      auto to_write = ma_uint32(frames);
      void *buffer = nullptr;
      if (ma_pcm_rb_acquire_write(&self->ring, &to_write, &buffer) ==
              MA_SUCCESS and
          to_write > 0 and buffer) {
        std::memcpy(buffer, self->scratch.data(),
                    std::size_t(to_write) * AUDIO_CHANNELS *
                        sizeof(float));
        ma_pcm_rb_commit_write(&self->ring, to_write);
      }
    }

    auto sum = 0.0;
    for (auto i = std::size_t{0}; i < samples; ++i) {
      sum += double(self->scratch[i]) * self->scratch[i];
    }
    auto const rms = std::sqrt(sum / double(samples));
    auto const decibels = 20.0 * std::log10(std::max(rms, 1e-7));
    auto const normalized = std::clamp((decibels + 60.0) / 60.0, 0.0, 1.0);
    auto const decay = std::exp(-(double(frames) / AUDIO_SAMPLE_RATE) /
                                LEVEL_DECAY_SECONDS);
    auto const previous = self->level.load(std::memory_order_relaxed);
    self->level.store(std::max(normalized, previous * decay),
                      std::memory_order_relaxed);
  }
};

Microphone::Microphone() :
    impl(std::make_unique<Impl>()) {}

Microphone::~Microphone() { close(); }

bool Microphone::is_available() { return true; }

bool Microphone::open(std::string const &device) {
  std::lock_guard lock(this->impl->mutex);
  if (this->impl->device_initialized) {
    return true;
  }

  auto config = ma_device_config_init(ma_device_type_capture);
  config.capture.format = ma_format_f32;
  config.capture.channels = AUDIO_CHANNELS;
  config.sampleRate = AUDIO_SAMPLE_RATE;
  config.dataCallback = &Impl::data_callback;
  config.pUserData = this->impl.get();

  auto info = ma_device_info {};
  if (not device.empty()) {
    if (not detail::find_audio_device(true, device, info)) {
      this->impl->error = "input device '" + device + "' was not found";
      return false;
    }
    config.capture.pDeviceID = &info.id;
  }

  auto const result = ma_device_init(detail::shared_audio_context(), &config,
                                     &this->impl->device);
  if (result != MA_SUCCESS) {
    this->impl->error = ma_result_description(result);
    return false;
  }
  this->impl->device_initialized = true;

  auto const ring_result =
      ma_pcm_rb_init(ma_format_f32, AUDIO_CHANNELS, CAPTURE_CAPACITY_FRAMES,
                     nullptr, nullptr, &this->impl->ring);
  if (ring_result != MA_SUCCESS) {
    this->impl->error = ma_result_description(ring_result);
    ma_device_uninit(&this->impl->device);
    this->impl->device_initialized = false;
    return false;
  }
  this->impl->ring_initialized = true;
  this->impl->scratch.resize(std::size_t(MAX_CALLBACK_FRAMES) *
                             AUDIO_CHANNELS);
  this->impl->error.clear();
  return true;
}

void Microphone::close() {
  stop();
  std::lock_guard lock(this->impl->mutex);
  if (this->impl->ring_initialized) {
    ma_pcm_rb_uninit(&this->impl->ring);
    this->impl->ring_initialized = false;
  }
  if (this->impl->device_initialized) {
    ma_device_uninit(&this->impl->device);
    this->impl->device_initialized = false;
  }
}

bool Microphone::is_open() const {
  std::lock_guard lock(this->impl->mutex);
  return this->impl->device_initialized;
}

std::string Microphone::get_error() const {
  std::lock_guard lock(this->impl->mutex);
  return this->impl->error;
}

std::string Microphone::get_device() const {
  std::lock_guard lock(this->impl->mutex);
  if (not this->impl->device_initialized) {
    return {};
  }
  auto name = std::array<char, MA_MAX_DEVICE_NAME_LENGTH + 1>{ };
  auto length = std::size_t { };
  if (ma_device_get_name(&this->impl->device, ma_device_type_capture,
                         name.data(), name.size(), &length) != MA_SUCCESS) {
    return {};
  }
  return std::string(name.data(), length);
}

bool Microphone::start() {
  std::lock_guard lock(this->impl->mutex);
  if (not this->impl->device_initialized) {
    this->impl->error = "the input device is not open";
    return false;
  }
  if (this->impl->active.load(std::memory_order_relaxed)) {
    return true;
  }
  this->impl->level.store(0, std::memory_order_relaxed);
  if (this->impl->ring_initialized) {
    ma_pcm_rb_reset(&this->impl->ring);
  }
  auto const result = ma_device_start(&this->impl->device);
  if (result != MA_SUCCESS) {
    this->impl->error = ma_result_description(result);
    return false;
  }
  this->impl->active.store(true, std::memory_order_relaxed);
  this->impl->error.clear();
  return true;
}

void Microphone::stop() {
  std::lock_guard lock(this->impl->mutex);
  if (not this->impl->device_initialized or
      not this->impl->active.load(std::memory_order_relaxed)) {
    return;
  }
  ma_device_stop(&this->impl->device);
  this->impl->active.store(false, std::memory_order_relaxed);
  this->impl->level.store(0, std::memory_order_relaxed);
}

bool Microphone::is_active() const {
  return this->impl->active.load(std::memory_order_relaxed);
}

std::size_t Microphone::read(std::span<float> interleaved) {
  std::lock_guard lock(this->impl->mutex);
  if (not this->impl->ring_initialized or interleaved.empty()) {
    return 0;
  }
  auto available = ma_uint32(interleaved.size() / AUDIO_CHANNELS);
  if (available == 0) {
    return 0;
  }
  void *buffer = nullptr;
  if (ma_pcm_rb_acquire_read(&this->impl->ring, &available, &buffer) !=
          MA_SUCCESS or
      available == 0 or not buffer) {
    return 0;
  }
  std::memcpy(interleaved.data(), buffer,
              std::size_t(available) * AUDIO_CHANNELS * sizeof(float));
  ma_pcm_rb_commit_read(&this->impl->ring, available);
  return available;
}

double Microphone::get_level() const {
  return this->impl->level.load(std::memory_order_relaxed);
}

void Microphone::set_gain(double gain) {
  this->impl->gain.store(std::clamp(gain, 0.0, 4.0),
                         std::memory_order_relaxed);
}

double Microphone::get_gain() const {
  return this->impl->gain.load(std::memory_order_relaxed);
}

#else

struct Microphone::Impl {};

Microphone::Microphone() :
    impl(std::make_unique<Impl>()) {}

Microphone::~Microphone() = default;

bool Microphone::is_available() { return false; }

bool Microphone::open(std::string const &) { return false; }

void Microphone::close() {}

bool Microphone::is_open() const { return false; }

std::string Microphone::get_error() const {
  return "audio support was not compiled in";
}

std::string Microphone::get_device() const {
  return {};
}

bool Microphone::start() { return false; }

void Microphone::stop() {}

bool Microphone::is_active() const { return false; }

std::size_t Microphone::read(std::span<float>) { return 0; }

double Microphone::get_level() const { return 0; }

void Microphone::set_gain(double) {}

double Microphone::get_gain() const { return 0; }

#endif

}
