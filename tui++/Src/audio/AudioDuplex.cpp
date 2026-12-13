#include <tui++/audio/AudioDuplex.h>

#include <tui++/audio/AudioFormat.h>

#include <algorithm>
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

// Two seconds of capture, enough for a 30 Hz consumer to drain without the
// callback ever blocking; one second of playback, so a producer that stalls
// does not add latency to the call.
constexpr auto CAPTURE_CAPACITY_FRAMES = 96000;
constexpr auto PLAYBACK_CAPACITY_FRAMES = 48000;

// The largest capture callback the scratch buffer handles; a backend that
// asks for more simply loses the tail of that callback.
constexpr auto MAX_CALLBACK_FRAMES = 16384;

// The meter's decay time constant.
constexpr auto LEVEL_DECAY_SECONDS = 0.25;

}

struct AudioDuplex::Impl {
  mutable std::mutex mutex;
  std::string error;

  ma_device device{};
  bool device_initialized = false;
  ma_pcm_rb capture_ring{};
  ma_pcm_rb playback_ring{};
  bool rings_initialized = false;

  std::vector<float> scratch;
  std::atomic<double> gain{1.0};
  std::atomic<double> level{0};
  std::atomic<double> volume{1.0};
  std::atomic<std::uint64_t> played_frames{0};
  std::atomic<bool> active{false};

  static void data_callback(ma_device *device, void *output,
                            void const *input, ma_uint32 frame_count) {
    auto *self = static_cast<Impl *>(device->pUserData);

    // Capture: gain into the scratch buffer, write what the ring takes and
    // update the meter from the same scaled samples.
    auto const *source = static_cast<float const *>(input);
    if (source and frame_count > 0) {
      auto const frames =
          std::min<std::size_t>(frame_count, MAX_CALLBACK_FRAMES);
      auto const samples = frames * AUDIO_CHANNELS;
      if (samples <= self->scratch.size()) {
        auto const gain = self->gain.load(std::memory_order_relaxed);
        if (gain == 1.0) {
          std::memcpy(self->scratch.data(), source, samples * sizeof(float));
        } else {
          for (auto i = std::size_t{0}; i < samples; ++i) {
            self->scratch[i] =
                std::clamp(float(source[i] * gain), -1.0f, 1.0f);
          }
        }

        if (self->rings_initialized) {
          auto to_write = ma_uint32(frames);
          void *buffer = nullptr;
          if (ma_pcm_rb_acquire_write(&self->capture_ring, &to_write,
                                      &buffer) == MA_SUCCESS and
              to_write > 0 and buffer) {
            std::memcpy(buffer, self->scratch.data(),
                        std::size_t(to_write) * AUDIO_CHANNELS *
                            sizeof(float));
            ma_pcm_rb_commit_write(&self->capture_ring, to_write);
          }
        }

        auto sum = 0.0;
        for (auto i = std::size_t{0}; i < samples; ++i) {
          sum += double(self->scratch[i]) * self->scratch[i];
        }
        auto const rms = std::sqrt(sum / double(samples));
        auto const decibels = 20.0 * std::log10(std::max(rms, 1e-7));
        auto const normalized =
            std::clamp((decibels + 60.0) / 60.0, 0.0, 1.0);
        auto const decay = std::exp(-(double(frames) / AUDIO_SAMPLE_RATE) /
                                    LEVEL_DECAY_SECONDS);
        auto const previous = self->level.load(std::memory_order_relaxed);
        self->level.store(std::max(normalized, previous * decay),
                          std::memory_order_relaxed);
      }
    }

    // Playback: drain the ring, pad a shortfall with silence, then apply the
    // volume and advance the one clock the session paces itself by.
    auto *out = static_cast<float *>(output);
    if (out) {
      auto written = std::size_t{0};
      if (self->rings_initialized) {
        auto available = frame_count;
        void *buffer = nullptr;
        if (ma_pcm_rb_acquire_read(&self->playback_ring, &available,
                                   &buffer) == MA_SUCCESS and
            available > 0 and buffer) {
          std::memcpy(out, buffer,
                      std::size_t(available) * AUDIO_CHANNELS * sizeof(float));
          ma_pcm_rb_commit_read(&self->playback_ring, available);
          written = available;
        }
      }
      if (written < frame_count) {
        std::memset(out + written * AUDIO_CHANNELS, 0,
                    (std::size_t(frame_count) - written) * AUDIO_CHANNELS *
                        sizeof(float));
      }

      auto const volume = self->volume.load(std::memory_order_relaxed);
      if (volume != 1.0) {
        auto const scale = float(volume);
        for (auto i = std::size_t{0};
             i < std::size_t(frame_count) * AUDIO_CHANNELS; ++i) {
          out[i] *= scale;
        }
      }
      self->played_frames.fetch_add(frame_count, std::memory_order_relaxed);
    }
  }
};

AudioDuplex::AudioDuplex() :
    impl(std::make_unique<Impl>()) {
}

AudioDuplex::~AudioDuplex() { close(); }

bool AudioDuplex::is_available() { return true; }

bool AudioDuplex::open(std::string const &input, std::string const &output) {
  std::lock_guard lock(this->impl->mutex);
  if (this->impl->device_initialized) {
    return true;
  }

  auto config = ma_device_config_init(ma_device_type_duplex);
  config.capture.format = ma_format_f32;
  config.capture.channels = AUDIO_CHANNELS;
  config.playback.format = ma_format_f32;
  config.playback.channels = AUDIO_CHANNELS;
  config.sampleRate = AUDIO_SAMPLE_RATE;
  config.dataCallback = &Impl::data_callback;
  config.pUserData = this->impl.get();

  auto input_info = ma_device_info {};
  if (not input.empty()) {
    if (not detail::find_audio_device(true, input, input_info)) {
      this->impl->error = "input device '" + input + "' was not found";
      return false;
    }
    config.capture.pDeviceID = &input_info.id;
  }
  auto output_info = ma_device_info {};
  if (not output.empty()) {
    if (not detail::find_audio_device(false, output, output_info)) {
      this->impl->error = "output device '" + output + "' was not found";
      return false;
    }
    config.playback.pDeviceID = &output_info.id;
  }

  auto const result = ma_device_init(detail::shared_audio_context(), &config,
                                     &this->impl->device);
  if (result != MA_SUCCESS) {
    this->impl->error = ma_result_description(result);
    return false;
  }
  this->impl->device_initialized = true;

  auto const capture_result =
      ma_pcm_rb_init(ma_format_f32, AUDIO_CHANNELS, CAPTURE_CAPACITY_FRAMES,
                     nullptr, nullptr, &this->impl->capture_ring);
  auto const playback_result =
      capture_result == MA_SUCCESS
          ? ma_pcm_rb_init(ma_format_f32, AUDIO_CHANNELS,
                           PLAYBACK_CAPACITY_FRAMES, nullptr, nullptr,
                           &this->impl->playback_ring)
          : capture_result;
  if (capture_result != MA_SUCCESS or playback_result != MA_SUCCESS) {
    auto const ring_result = capture_result != MA_SUCCESS ? capture_result
                                                          : playback_result;
    this->impl->error = ma_result_description(ring_result);
    if (capture_result == MA_SUCCESS) {
      ma_pcm_rb_uninit(&this->impl->capture_ring);
    }
    ma_device_uninit(&this->impl->device);
    this->impl->device_initialized = false;
    return false;
  }
  this->impl->rings_initialized = true;
  this->impl->scratch.resize(std::size_t(MAX_CALLBACK_FRAMES) *
                             AUDIO_CHANNELS);
  this->impl->error.clear();
  return true;
}

void AudioDuplex::close() {
  stop();
  std::lock_guard lock(this->impl->mutex);
  if (this->impl->rings_initialized) {
    ma_pcm_rb_uninit(&this->impl->playback_ring);
    ma_pcm_rb_uninit(&this->impl->capture_ring);
    this->impl->rings_initialized = false;
  }
  if (this->impl->device_initialized) {
    ma_device_uninit(&this->impl->device);
    this->impl->device_initialized = false;
  }
}

bool AudioDuplex::is_open() const {
  std::lock_guard lock(this->impl->mutex);
  return this->impl->device_initialized;
}

std::string AudioDuplex::get_error() const {
  std::lock_guard lock(this->impl->mutex);
  return this->impl->error;
}

bool AudioDuplex::start() {
  std::lock_guard lock(this->impl->mutex);
  if (not this->impl->device_initialized) {
    this->impl->error = "the duplex device is not open";
    return false;
  }
  if (this->impl->active.load(std::memory_order_relaxed)) {
    return true;
  }
  this->impl->level.store(0, std::memory_order_relaxed);
  this->impl->played_frames.store(0, std::memory_order_relaxed);
  ma_pcm_rb_reset(&this->impl->capture_ring);
  ma_pcm_rb_reset(&this->impl->playback_ring);
  auto const result = ma_device_start(&this->impl->device);
  if (result != MA_SUCCESS) {
    this->impl->error = ma_result_description(result);
    return false;
  }
  this->impl->active.store(true, std::memory_order_relaxed);
  this->impl->error.clear();
  return true;
}

void AudioDuplex::stop() {
  std::lock_guard lock(this->impl->mutex);
  if (not this->impl->device_initialized or
      not this->impl->active.load(std::memory_order_relaxed)) {
    return;
  }
  ma_device_stop(&this->impl->device);
  this->impl->active.store(false, std::memory_order_relaxed);
  this->impl->level.store(0, std::memory_order_relaxed);
}

bool AudioDuplex::is_active() const {
  return this->impl->active.load(std::memory_order_relaxed);
}

std::size_t AudioDuplex::read(std::span<float> interleaved) {
  std::lock_guard lock(this->impl->mutex);
  if (not this->impl->rings_initialized or interleaved.empty()) {
    return 0;
  }
  auto available = ma_uint32(interleaved.size() / AUDIO_CHANNELS);
  if (available == 0) {
    return 0;
  }
  void *buffer = nullptr;
  if (ma_pcm_rb_acquire_read(&this->impl->capture_ring, &available, &buffer) !=
          MA_SUCCESS or
      available == 0 or not buffer) {
    return 0;
  }
  std::memcpy(interleaved.data(), buffer,
              std::size_t(available) * AUDIO_CHANNELS * sizeof(float));
  ma_pcm_rb_commit_read(&this->impl->capture_ring, available);
  return available;
}

std::size_t AudioDuplex::write(std::span<float const> interleaved) {
  std::lock_guard lock(this->impl->mutex);
  if (not this->impl->rings_initialized or interleaved.empty()) {
    return 0;
  }
  auto const frames = interleaved.size() / AUDIO_CHANNELS;
  if (frames == 0) {
    return 0;
  }
  auto to_write = ma_uint32(frames);
  void *buffer = nullptr;
  if (ma_pcm_rb_acquire_write(&this->impl->playback_ring, &to_write,
                              &buffer) != MA_SUCCESS or
      to_write == 0 or not buffer) {
    return 0;
  }
  std::memcpy(buffer, interleaved.data(),
              std::size_t(to_write) * AUDIO_CHANNELS * sizeof(float));
  ma_pcm_rb_commit_write(&this->impl->playback_ring, to_write);
  return to_write;
}

std::uint64_t AudioDuplex::get_frame_count() const {
  return this->impl->played_frames.load(std::memory_order_relaxed);
}

double AudioDuplex::get_position() const {
  return double(this->get_frame_count()) / AUDIO_SAMPLE_RATE;
}

double AudioDuplex::get_input_level() const {
  return this->impl->level.load(std::memory_order_relaxed);
}

void AudioDuplex::set_input_gain(double gain) {
  this->impl->gain.store(std::clamp(gain, 0.0, 4.0),
                         std::memory_order_relaxed);
}

double AudioDuplex::get_input_gain() const {
  return this->impl->gain.load(std::memory_order_relaxed);
}

void AudioDuplex::set_volume(double volume) {
  this->impl->volume.store(std::clamp(volume, 0.0, 1.0),
                           std::memory_order_relaxed);
}

double AudioDuplex::get_volume() const {
  return this->impl->volume.load(std::memory_order_relaxed);
}

#else

struct AudioDuplex::Impl {};

AudioDuplex::AudioDuplex() :
    impl(std::make_unique<Impl>()) {
}

AudioDuplex::~AudioDuplex() = default;

bool AudioDuplex::is_available() { return false; }

bool AudioDuplex::open(std::string const &, std::string const &) {
  return false;
}

void AudioDuplex::close() {}

bool AudioDuplex::is_open() const { return false; }

std::string AudioDuplex::get_error() const {
  return "audio support was not compiled in";
}

bool AudioDuplex::start() { return false; }

void AudioDuplex::stop() {}

bool AudioDuplex::is_active() const { return false; }

std::size_t AudioDuplex::read(std::span<float>) { return 0; }

std::size_t AudioDuplex::write(std::span<float const>) { return 0; }

std::uint64_t AudioDuplex::get_frame_count() const { return 0; }

double AudioDuplex::get_position() const { return 0; }

double AudioDuplex::get_input_level() const { return 0; }

void AudioDuplex::set_input_gain(double) {}

double AudioDuplex::get_input_gain() const { return 0; }

void AudioDuplex::set_volume(double) {}

double AudioDuplex::get_volume() const { return 0; }

#endif

}
