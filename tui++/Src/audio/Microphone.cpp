#include <tui++/audio/Microphone.h>

#include <tui++/audio/AudioFormat.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>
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

// Keeps every frame of the capture ring writable from the pre-roll copy.
constexpr auto MAX_PRE_ROLL_SECONDS =
    double(CAPTURE_CAPACITY_FRAMES) / AUDIO_SAMPLE_RATE;

struct CallbackGuard {
  std::atomic<int> &depth;
  explicit CallbackGuard(std::atomic<int> &depth) : depth(depth) {
    this->depth.fetch_add(1, std::memory_order_acq_rel);
  }
  ~CallbackGuard() { this->depth.fetch_sub(1, std::memory_order_release); }
};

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
  std::atomic<double> level_db{AUDIO_SILENCE_DB};
  std::atomic<bool> active{false};
  std::atomic<bool> armed{false};
  std::atomic<bool> capturing{false};
  std::atomic<int> callbacks{0};

  mutable std::mutex pre_roll_mutex;
  std::vector<float> pre_roll;
  std::size_t pre_roll_capacity = 0; // frames
  std::size_t pre_roll_write = 0;    // next frame slot
  std::size_t pre_roll_frames = 0;   // valid frames, newest at pre_roll_write

  static void append_pre_roll(Impl &self, float const *samples,
                              std::size_t frames) {
    auto const capacity = self.pre_roll_capacity;
    if (capacity == 0 or frames == 0) {
      return;
    }
    if (frames > capacity) {
      samples += (frames - capacity) * AUDIO_CHANNELS;
      frames = capacity;
    }
    for (auto frame = std::size_t{0}; frame < frames; ++frame) {
      auto const slot = self.pre_roll_write;
      std::memcpy(self.pre_roll.data() + slot * AUDIO_CHANNELS,
                  samples + frame * AUDIO_CHANNELS,
                  AUDIO_CHANNELS * sizeof(float));
      self.pre_roll_write = (slot + 1) % capacity;
      if (self.pre_roll_frames < capacity) {
        ++self.pre_roll_frames;
      }
    }
  }

  static void data_callback(ma_device *device, void *output,
                            void const *input, ma_uint32 frame_count) {
    (void)output;
    auto *self = static_cast<Impl *>(device->pUserData);
    auto const guard = CallbackGuard{self->callbacks};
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

    if (self->capturing.load(std::memory_order_acquire)) {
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
    } else if (self->armed.load(std::memory_order_acquire)) {
      // try_lock keeps the audio thread non-blocking: a callback that races a
      // start() or disarm() drops this block from the pre-roll only.
      auto lock = std::unique_lock{self->pre_roll_mutex, std::try_to_lock};
      if (lock.owns_lock() and
          self->armed.load(std::memory_order_acquire) and
          not self->capturing.load(std::memory_order_acquire) and
          self->pre_roll_capacity > 0) {
        append_pre_roll(*self, self->scratch.data(), frames);
      }
    }

    auto sum = 0.0;
    for (auto i = std::size_t{0}; i < samples; ++i) {
      sum += double(self->scratch[i]) * self->scratch[i];
    }
    auto const rms = std::sqrt(sum / double(samples));
    auto const decibels = 20.0 * std::log10(std::max(rms, 1e-7));
    self->level_db.store(decibels, std::memory_order_relaxed);
    auto const normalized = std::clamp((decibels + 60.0) / 60.0, 0.0, 1.0);
    auto const decay = std::exp(-(double(frames) / AUDIO_SAMPLE_RATE) /
                                LEVEL_DECAY_SECONDS);
    auto const previous = self->level.load(std::memory_order_relaxed);
    self->level.store(std::max(normalized, previous * decay),
                      std::memory_order_relaxed);
  }
};

namespace {

void wait_callbacks(Microphone::Impl &impl) {
  while (impl.callbacks.load(std::memory_order_acquire) != 0) {
    std::this_thread::yield();
  }
}

bool open_device(Microphone::Impl &impl, std::string const &device) {
  auto config = ma_device_config_init(ma_device_type_capture);
  config.capture.format = ma_format_f32;
  config.capture.channels = AUDIO_CHANNELS;
  config.sampleRate = AUDIO_SAMPLE_RATE;
  config.dataCallback = &Microphone::Impl::data_callback;
  config.pUserData = &impl;

  auto info = ma_device_info {};
  if (not device.empty()) {
    if (not detail::find_audio_device(true, device, info)) {
      impl.error = "input device '" + device + "' was not found";
      return false;
    }
    config.capture.pDeviceID = &info.id;
  }

  auto const result =
      ma_device_init(detail::shared_audio_context(), &config, &impl.device);
  if (result != MA_SUCCESS) {
    impl.error = ma_result_description(result);
    return false;
  }
  impl.device_initialized = true;

  auto const ring_result =
      ma_pcm_rb_init(ma_format_f32, AUDIO_CHANNELS, CAPTURE_CAPACITY_FRAMES,
                     nullptr, nullptr, &impl.ring);
  if (ring_result != MA_SUCCESS) {
    impl.error = ma_result_description(ring_result);
    ma_device_uninit(&impl.device);
    impl.device_initialized = false;
    return false;
  }
  impl.ring_initialized = true;
  impl.scratch.resize(std::size_t(MAX_CALLBACK_FRAMES) * AUDIO_CHANNELS);
  impl.error.clear();
  return true;
}

bool write_ring(ma_pcm_rb &ring, float const *samples, std::size_t frames) {
  auto offset = std::size_t{0};
  while (offset < frames) {
    auto chunk = ma_uint32(frames - offset);
    void *buffer = nullptr;
    if (ma_pcm_rb_acquire_write(&ring, &chunk, &buffer) != MA_SUCCESS or
        chunk == 0 or not buffer) {
      return false;
    }
    std::memcpy(buffer,
                samples + offset * AUDIO_CHANNELS,
                std::size_t(chunk) * AUDIO_CHANNELS * sizeof(float));
    ma_pcm_rb_commit_write(&ring, chunk);
    offset += chunk;
  }
  return true;
}

}

Microphone::Microphone() :
    impl(std::make_unique<Impl>()) {}

Microphone::~Microphone() { close(); }

bool Microphone::is_available() { return true; }

bool Microphone::open(std::string const &device) {
  std::lock_guard lock(this->impl->mutex);
  if (this->impl->device_initialized) {
    return true;
  }
  return open_device(*this->impl, device);
}

void Microphone::close() {
  std::lock_guard lock(this->impl->mutex);
  this->impl->capturing.store(false, std::memory_order_release);
  this->impl->armed.store(false, std::memory_order_release);
  if (this->impl->device_initialized) {
    if (this->impl->active.load(std::memory_order_relaxed)) {
      ma_device_stop(&this->impl->device);
      this->impl->active.store(false, std::memory_order_relaxed);
    }
    wait_callbacks(*this->impl);
  }
  this->impl->level.store(0, std::memory_order_relaxed);
  this->impl->level_db.store(AUDIO_SILENCE_DB, std::memory_order_relaxed);
  {
    std::lock_guard pre_lock(this->impl->pre_roll_mutex);
    this->impl->pre_roll_capacity = 0;
    this->impl->pre_roll_write = 0;
    this->impl->pre_roll_frames = 0;
    this->impl->pre_roll = {};
  }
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

bool Microphone::arm(std::string const &device, double pre_roll_seconds) {
  std::lock_guard lock(this->impl->mutex);
  if (this->impl->armed.load(std::memory_order_relaxed)) {
    return true;
  }
  if (this->impl->active.load(std::memory_order_relaxed)) {
    this->impl->error = "the input device is already capturing";
    return false;
  }
  if (not this->impl->device_initialized) {
    if (not open_device(*this->impl, device)) {
      return false;
    }
  }

  auto const seconds = std::clamp(pre_roll_seconds, 0.0, MAX_PRE_ROLL_SECONDS);
  auto const frames = std::min<std::size_t>(
      CAPTURE_CAPACITY_FRAMES,
      std::size_t(seconds * AUDIO_SAMPLE_RATE + 0.5));
  {
    std::lock_guard pre_lock(this->impl->pre_roll_mutex);
    this->impl->pre_roll_capacity = frames;
    this->impl->pre_roll_write = 0;
    this->impl->pre_roll_frames = 0;
    this->impl->pre_roll.assign(frames * AUDIO_CHANNELS, 0.0f);
  }
  this->impl->capturing.store(false, std::memory_order_release);
  if (this->impl->ring_initialized) {
    ma_pcm_rb_reset(&this->impl->ring);
  }
  this->impl->level.store(0, std::memory_order_relaxed);
  this->impl->level_db.store(AUDIO_SILENCE_DB, std::memory_order_relaxed);
  this->impl->armed.store(true, std::memory_order_release);
  auto const result = ma_device_start(&this->impl->device);
  if (result != MA_SUCCESS) {
    this->impl->armed.store(false, std::memory_order_release);
    this->impl->error = ma_result_description(result);
    return false;
  }
  this->impl->active.store(true, std::memory_order_relaxed);
  this->impl->error.clear();
  return true;
}

void Microphone::disarm() {
  std::lock_guard lock(this->impl->mutex);
  if (not this->impl->armed.load(std::memory_order_relaxed)) {
    return;
  }
  this->impl->capturing.store(false, std::memory_order_release);
  this->impl->armed.store(false, std::memory_order_release);
  wait_callbacks(*this->impl);
  if (this->impl->device_initialized and
      this->impl->active.load(std::memory_order_relaxed)) {
    ma_device_stop(&this->impl->device);
    this->impl->active.store(false, std::memory_order_relaxed);
  }
  this->impl->level.store(0, std::memory_order_relaxed);
  this->impl->level_db.store(AUDIO_SILENCE_DB, std::memory_order_relaxed);
  {
    std::lock_guard pre_lock(this->impl->pre_roll_mutex);
    this->impl->pre_roll_capacity = 0;
    this->impl->pre_roll_write = 0;
    this->impl->pre_roll_frames = 0;
    this->impl->pre_roll = {};
  }
}

bool Microphone::is_armed() const {
  return this->impl->armed.load(std::memory_order_acquire);
}

bool Microphone::start() {
  std::lock_guard lock(this->impl->mutex);
  if (not this->impl->device_initialized) {
    this->impl->error = "the input device is not open";
    return false;
  }
  if (this->impl->armed.load(std::memory_order_relaxed)) {
    if (this->impl->capturing.load(std::memory_order_relaxed)) {
      return true;
    }
    if (not this->impl->active.load(std::memory_order_relaxed)) {
      this->impl->error = "the capture stream is not running";
      return false;
    }
    auto lock_pre = std::unique_lock{this->impl->pre_roll_mutex};
    auto count = std::min(this->impl->pre_roll_frames,
                          this->impl->pre_roll_capacity);
    auto pre_roll = std::vector<float>(
        count * std::size_t(AUDIO_CHANNELS));
    auto const capacity = this->impl->pre_roll_capacity;
    if (capacity > 0) {
      auto const start =
          (this->impl->pre_roll_write + capacity - count) % capacity;
      for (auto frame = std::size_t{0}; frame < count; ++frame) {
        auto const slot = (start + frame) % capacity;
        std::memcpy(pre_roll.data() + frame * AUDIO_CHANNELS,
                    this->impl->pre_roll.data() + slot * AUDIO_CHANNELS,
                    AUDIO_CHANNELS * sizeof(float));
      }
    }
    this->impl->pre_roll_frames = 0;
    this->impl->pre_roll_write = 0;
    if (this->impl->ring_initialized) {
      ma_pcm_rb_reset(&this->impl->ring);
      if (count > 0) {
        write_ring(this->impl->ring, pre_roll.data(), count);
      }
    }
    this->impl->level.store(0, std::memory_order_relaxed);
    this->impl->level_db.store(AUDIO_SILENCE_DB, std::memory_order_relaxed);
    this->impl->capturing.store(true, std::memory_order_release);
    this->impl->error.clear();
    return true;
  }
  if (this->impl->active.load(std::memory_order_relaxed)) {
    return true;
  }
  this->impl->level.store(0, std::memory_order_relaxed);
  this->impl->level_db.store(AUDIO_SILENCE_DB, std::memory_order_relaxed);
  if (this->impl->ring_initialized) {
    ma_pcm_rb_reset(&this->impl->ring);
  }
  this->impl->capturing.store(true, std::memory_order_release);
  auto const result = ma_device_start(&this->impl->device);
  if (result != MA_SUCCESS) {
    this->impl->capturing.store(false, std::memory_order_release);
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
  if (this->impl->armed.load(std::memory_order_relaxed)) {
    if (not this->impl->capturing.load(std::memory_order_relaxed)) {
      return;
    }
    this->impl->capturing.store(false, std::memory_order_release);
    wait_callbacks(*this->impl);
    return;
  }
  this->impl->capturing.store(false, std::memory_order_release);
  ma_device_stop(&this->impl->device);
  wait_callbacks(*this->impl);
  this->impl->active.store(false, std::memory_order_relaxed);
  this->impl->level.store(0, std::memory_order_relaxed);
  this->impl->level_db.store(AUDIO_SILENCE_DB, std::memory_order_relaxed);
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

double Microphone::get_level_db() const {
  return this->impl->level_db.load(std::memory_order_relaxed);
}

void Microphone::set_pre_roll(double seconds) {
  auto const clamped = std::clamp(seconds, 0.0, MAX_PRE_ROLL_SECONDS);
  auto const frames = std::min<std::size_t>(
      CAPTURE_CAPACITY_FRAMES,
      std::size_t(clamped * AUDIO_SAMPLE_RATE + 0.5));
  auto old = std::vector<float>{};
  {
    std::lock_guard lock(this->impl->mutex);
    std::lock_guard pre_lock(this->impl->pre_roll_mutex);
    auto const capacity = this->impl->pre_roll_capacity;
    if (frames == capacity) {
      return;
    }
    auto buffer = std::vector<float>(frames * AUDIO_CHANNELS, 0.0f);
    auto const existing = std::min(this->impl->pre_roll_frames, capacity);
    auto const count = std::min(existing, frames);
    if (count > 0 and capacity > 0) {
      auto const start =
          (this->impl->pre_roll_write + capacity - count) % capacity;
      for (auto frame = std::size_t{0}; frame < count; ++frame) {
        auto const slot = (start + frame) % capacity;
        std::memcpy(buffer.data() + frame * AUDIO_CHANNELS,
                    this->impl->pre_roll.data() + slot * AUDIO_CHANNELS,
                    AUDIO_CHANNELS * sizeof(float));
      }
    }
    buffer.swap(this->impl->pre_roll);
    old.swap(buffer);
    this->impl->pre_roll_capacity = frames;
    this->impl->pre_roll_write = frames == 0 ? 0 : count % frames;
    this->impl->pre_roll_frames = count;
  }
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

bool Microphone::arm(std::string const &, double) { return false; }

void Microphone::disarm() {}

bool Microphone::is_armed() const { return false; }

std::size_t Microphone::read(std::span<float>) { return 0; }

double Microphone::get_level() const { return 0; }

double Microphone::get_level_db() const { return AUDIO_SILENCE_DB; }

void Microphone::set_pre_roll(double) {}

void Microphone::set_gain(double) {}

double Microphone::get_gain() const { return 0; }

#endif

}
