#include <tui++/audio/AudioPlayer.h>

#include <tui++/audio/AudioFormat.h>
#include <tui++/audio/Sound.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <limits>
#include <mutex>
#include <utility>

#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO
#include "AudioContext.h"
#endif

namespace tui {

#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO

namespace {

enum class Mode { IDLE,
                  CLIP,
                  STREAM };

// Four seconds of the canonical format: longer than the interleave chunk of
// the containers a terminal plays, so a demuxer feeding audio in chunks never
// overruns the ring and drops a piece of the timeline.
constexpr auto STREAM_CAPACITY_FRAMES = 4 * AUDIO_SAMPLE_RATE;

}

struct AudioPlayer::Impl {
  mutable std::mutex mutex;
  std::string error;

  ma_device device{};
  bool device_initialized = false;
  ma_pcm_rb ring{};
  bool ring_initialized = false;

  std::atomic<Mode> mode{Mode::IDLE};
  std::atomic<bool> playing{false};
  std::atomic<bool> paused{false};
  std::atomic<bool> looping{false};
  std::atomic<double> volume{1.0};

  // The clip pointer is a raw pointer so the callback never touches a
  // shared_ptr's control block. `clip` keeps the Sound alive while the device
  // runs; both change only while the device is stopped.
  std::shared_ptr<Sound const> clip;
  std::atomic<Sound const *> clip_pointer{nullptr};
  std::atomic<std::uint64_t> clip_cursor{0};
  std::atomic<std::uint64_t> clip_frames{0};

  std::atomic<double> stream_origin{0};
  std::atomic<std::uint64_t> stream_frames{0};

  static void data_callback(ma_device *device, void *output,
                            void const *input, ma_uint32 frame_count) {
    (void)input;
    auto *self = static_cast<Impl *>(device->pUserData);
    auto *out = static_cast<float *>(output);
    auto const channels = std::size_t(AUDIO_CHANNELS);
    auto written = std::size_t{0};
    auto const mode = self->mode.load(std::memory_order_acquire);

    if (mode == Mode::CLIP) {
      auto const *clip =
          self->clip_pointer.load(std::memory_order_acquire);
      auto const total =
          self->clip_frames.load(std::memory_order_relaxed);
      if (clip and total > 0) {
        auto const looping =
            self->looping.load(std::memory_order_relaxed);
        auto const *samples = clip->get_samples().data();
        auto cursor = self->clip_cursor.load(std::memory_order_relaxed);
        while (written < frame_count) {
          if (cursor >= total) {
            if (looping) {
              cursor = 0;
            } else {
              self->playing.store(false,
                                  std::memory_order_relaxed);
              break;
            }
          }
          auto const remaining = total - cursor;
          auto const n = std::min<std::uint64_t>(
              remaining, frame_count - written);
          std::memcpy(out + written * channels,
                      samples + cursor * channels,
                      std::size_t(n) * channels * sizeof(float));
          cursor += n;
          written += std::size_t(n);
          self->clip_cursor.store(cursor, std::memory_order_relaxed);
        }
      }
    } else if (mode == Mode::STREAM and self->ring_initialized) {
      auto available = ma_uint32(frame_count);
      void *buffer = nullptr;
      if (ma_pcm_rb_acquire_read(&self->ring, &available, &buffer) ==
              MA_SUCCESS and
          available > 0) {
        std::memcpy(out, buffer,
                    std::size_t(available) * channels * sizeof(float));
        ma_pcm_rb_commit_read(&self->ring, available);
        self->stream_frames.fetch_add(available,
                                      std::memory_order_relaxed);
        written = available;
      }
    }

    if (written < frame_count) {
      std::memset(out + written * channels, 0,
                  (std::size_t(frame_count) - written) * channels *
                      sizeof(float));
    }

    auto const volume = self->volume.load(std::memory_order_relaxed);
    if (volume != 1.0) {
      auto const scale = float(volume);
      for (auto i = std::size_t{0};
           i < std::size_t(frame_count) * channels; ++i) {
        out[i] *= scale;
      }
    }
  }
};

AudioPlayer::AudioPlayer() :
    impl(std::make_unique<Impl>()) {}

AudioPlayer::~AudioPlayer() { close(); }

bool AudioPlayer::is_available() { return true; }

bool AudioPlayer::open(std::string const &device) {
  std::lock_guard lock(this->impl->mutex);
  if (this->impl->device_initialized) {
    return true;
  }

  auto config = ma_device_config_init(ma_device_type_playback);
  config.playback.format = ma_format_f32;
  config.playback.channels = AUDIO_CHANNELS;
  config.sampleRate = AUDIO_SAMPLE_RATE;
  config.dataCallback = &Impl::data_callback;
  config.pUserData = this->impl.get();

  auto info = ma_device_info {};
  if (not device.empty()) {
    if (not detail::find_audio_device(false, device, info)) {
      this->impl->error = "output device '" + device + "' was not found";
      return false;
    }
    config.playback.pDeviceID = &info.id;
  }

  auto const result = ma_device_init(detail::shared_audio_context(), &config,
                                     &this->impl->device);
  if (result != MA_SUCCESS) {
    this->impl->error = ma_result_description(result);
    return false;
  }
  this->impl->device_initialized = true;

  auto const ring_result =
      ma_pcm_rb_init(ma_format_f32, AUDIO_CHANNELS, STREAM_CAPACITY_FRAMES,
                     nullptr, nullptr, &this->impl->ring);
  if (ring_result != MA_SUCCESS) {
    this->impl->error = ma_result_description(ring_result);
    ma_device_uninit(&this->impl->device);
    this->impl->device_initialized = false;
    return false;
  }
  this->impl->ring_initialized = true;
  this->impl->error.clear();
  return true;
}

void AudioPlayer::close() {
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

bool AudioPlayer::is_open() const {
  std::lock_guard lock(this->impl->mutex);
  return this->impl->device_initialized;
}

std::string AudioPlayer::get_error() const {
  std::lock_guard lock(this->impl->mutex);
  return this->impl->error;
}

bool AudioPlayer::play(std::shared_ptr<Sound const> sound, bool looping) {
  if (not sound) {
    return false;
  }
  std::lock_guard lock(this->impl->mutex);
  if (not this->impl->device_initialized) {
    this->impl->error = "the output device is not open";
    return false;
  }

  // The callback reads the published fields; stop it before changing them.
  ma_device_stop(&this->impl->device);
  this->impl->clip = std::move(sound);
  this->impl->clip_pointer.store(this->impl->clip.get(),
                                 std::memory_order_release);
  this->impl->clip_frames.store(this->impl->clip->get_frame_count(),
                                std::memory_order_relaxed);
  this->impl->clip_cursor.store(0, std::memory_order_relaxed);
  this->impl->looping.store(looping, std::memory_order_relaxed);
  this->impl->mode.store(Mode::CLIP, std::memory_order_release);
  this->impl->playing.store(true, std::memory_order_relaxed);
  this->impl->paused.store(false, std::memory_order_relaxed);
  if (this->impl->ring_initialized) {
    ma_pcm_rb_reset(&this->impl->ring);
  }

  if (ma_device_start(&this->impl->device) != MA_SUCCESS) {
    this->impl->playing.store(false, std::memory_order_relaxed);
    this->impl->mode.store(Mode::IDLE, std::memory_order_relaxed);
    this->impl->clip_pointer.store(nullptr, std::memory_order_relaxed);
    this->impl->clip.reset();
    this->impl->error = "cannot start the output device";
    return false;
  }
  this->impl->error.clear();
  return true;
}

void AudioPlayer::stop() {
  std::lock_guard lock(this->impl->mutex);
  if (not this->impl->device_initialized) {
    return;
  }
  ma_device_stop(&this->impl->device);
  this->impl->mode.store(Mode::IDLE, std::memory_order_release);
  this->impl->playing.store(false, std::memory_order_relaxed);
  this->impl->paused.store(false, std::memory_order_relaxed);
  this->impl->clip_pointer.store(nullptr, std::memory_order_release);
  this->impl->clip.reset();
  this->impl->clip_frames.store(0, std::memory_order_relaxed);
  this->impl->clip_cursor.store(0, std::memory_order_relaxed);
  if (this->impl->ring_initialized) {
    ma_pcm_rb_reset(&this->impl->ring);
  }
}

bool AudioPlayer::is_playing() const {
  return this->impl->playing.load(std::memory_order_relaxed) and
         not this->impl->paused.load(std::memory_order_relaxed);
}

double AudioPlayer::get_position() const {
  switch (this->impl->mode.load(std::memory_order_acquire)) {
  case Mode::CLIP:
    return double(this->impl->clip_cursor.load(std::memory_order_relaxed)) /
           AUDIO_SAMPLE_RATE;
  case Mode::STREAM:
    return this->impl->stream_origin.load(std::memory_order_relaxed) +
           double(
               this->impl->stream_frames.load(std::memory_order_relaxed)) /
               AUDIO_SAMPLE_RATE;
  default:
    return 0;
  }
}

double AudioPlayer::get_duration() const {
  if (this->impl->mode.load(std::memory_order_acquire) != Mode::CLIP) {
    return 0;
  }
  return double(this->impl->clip_frames.load(std::memory_order_relaxed)) /
         AUDIO_SAMPLE_RATE;
}

void AudioPlayer::seek(double seconds) {
  std::lock_guard lock(this->impl->mutex);
  if (this->impl->mode.load(std::memory_order_acquire) != Mode::CLIP) {
    return;
  }
  auto const frames = this->impl->clip_frames.load(std::memory_order_relaxed);
  auto const duration = double(frames) / AUDIO_SAMPLE_RATE;
  auto const target = std::clamp(seconds, 0.0, duration);
  this->impl->clip_cursor.store(std::uint64_t(target * AUDIO_SAMPLE_RATE),
                                std::memory_order_relaxed);
}

void AudioPlayer::set_looping(bool looping) {
  this->impl->looping.store(looping, std::memory_order_relaxed);
}

bool AudioPlayer::is_looping() const {
  return this->impl->looping.load(std::memory_order_relaxed);
}

void AudioPlayer::pause() {
  std::lock_guard lock(this->impl->mutex);
  if (not this->impl->device_initialized or
      not this->impl->playing.load(std::memory_order_relaxed) or
      this->impl->paused.load(std::memory_order_relaxed)) {
    return;
  }
  ma_device_stop(&this->impl->device);
  this->impl->paused.store(true, std::memory_order_relaxed);
}

void AudioPlayer::resume() {
  std::lock_guard lock(this->impl->mutex);
  if (not this->impl->device_initialized or
      not this->impl->playing.load(std::memory_order_relaxed) or
      not this->impl->paused.load(std::memory_order_relaxed)) {
    return;
  }
  this->impl->paused.store(false, std::memory_order_relaxed);
  ma_device_start(&this->impl->device);
}

void AudioPlayer::toggle_pause() {
  if (this->impl->paused.load(std::memory_order_relaxed)) {
    resume();
  } else {
    pause();
  }
}

bool AudioPlayer::is_paused() const {
  return this->impl->paused.load(std::memory_order_relaxed);
}

void AudioPlayer::set_volume(double volume) {
  this->impl->volume.store(std::clamp(volume, 0.0, 1.0),
                           std::memory_order_relaxed);
}

double AudioPlayer::get_volume() const {
  return this->impl->volume.load(std::memory_order_relaxed);
}

bool AudioPlayer::begin_stream(double origin_seconds) {
  std::lock_guard lock(this->impl->mutex);
  if (not this->impl->device_initialized) {
    this->impl->error = "the output device is not open";
    return false;
  }

  ma_device_stop(&this->impl->device);
  this->impl->clip_pointer.store(nullptr, std::memory_order_release);
  this->impl->clip.reset();
  this->impl->clip_frames.store(0, std::memory_order_relaxed);
  this->impl->clip_cursor.store(0, std::memory_order_relaxed);
  if (this->impl->ring_initialized) {
    ma_pcm_rb_reset(&this->impl->ring);
  }
  this->impl->stream_origin.store(origin_seconds, std::memory_order_relaxed);
  this->impl->stream_frames.store(0, std::memory_order_relaxed);
  this->impl->mode.store(Mode::STREAM, std::memory_order_release);
  this->impl->playing.store(true, std::memory_order_relaxed);
  this->impl->paused.store(false, std::memory_order_relaxed);

  if (ma_device_start(&this->impl->device) != MA_SUCCESS) {
    this->impl->playing.store(false, std::memory_order_relaxed);
    this->impl->mode.store(Mode::IDLE, std::memory_order_relaxed);
    this->impl->error = "cannot start the output device";
    return false;
  }
  this->impl->error.clear();
  return true;
}

std::size_t AudioPlayer::enqueue(std::span<float const> interleaved) {
  std::lock_guard lock(this->impl->mutex);
  if (this->impl->mode.load(std::memory_order_acquire) != Mode::STREAM or
      not this->impl->ring_initialized or interleaved.empty()) {
    return 0;
  }
  auto const frames = interleaved.size() / AUDIO_CHANNELS;
  if (frames == 0) {
    return 0;
  }
  auto to_write = ma_uint32(
      std::min<std::size_t>(frames, std::numeric_limits<ma_uint32>::max()));
  void *buffer = nullptr;
  if (ma_pcm_rb_acquire_write(&this->impl->ring, &to_write, &buffer) !=
          MA_SUCCESS or
      to_write == 0 or not buffer) {
    return 0;
  }
  std::memcpy(buffer, interleaved.data(),
              std::size_t(to_write) * AUDIO_CHANNELS * sizeof(float));
  ma_pcm_rb_commit_write(&this->impl->ring, to_write);
  return to_write;
}

void AudioPlayer::flush_stream() {
  std::lock_guard lock(this->impl->mutex);
  if (this->impl->mode.load(std::memory_order_acquire) != Mode::STREAM or
      not this->impl->ring_initialized) {
    return;
  }
  auto const was_playing =
      this->impl->playing.load(std::memory_order_relaxed) and
      not this->impl->paused.load(std::memory_order_relaxed);
  ma_device_stop(&this->impl->device);
  ma_pcm_rb_reset(&this->impl->ring);
  this->impl->stream_frames.store(0, std::memory_order_relaxed);
  if (was_playing) {
    ma_device_start(&this->impl->device);
  }
}

#else

struct AudioPlayer::Impl {};

AudioPlayer::AudioPlayer() :
    impl(std::make_unique<Impl>()) {}

AudioPlayer::~AudioPlayer() = default;

bool AudioPlayer::is_available() { return false; }

bool AudioPlayer::open(std::string const &) { return false; }

void AudioPlayer::close() {}

bool AudioPlayer::is_open() const { return false; }

std::string AudioPlayer::get_error() const {
  return "audio support was not compiled in";
}

bool AudioPlayer::play(std::shared_ptr<Sound const>, bool) { return false; }

void AudioPlayer::stop() {}

bool AudioPlayer::is_playing() const { return false; }

double AudioPlayer::get_position() const { return 0; }

double AudioPlayer::get_duration() const { return 0; }

void AudioPlayer::seek(double) {}

void AudioPlayer::set_looping(bool) {}

bool AudioPlayer::is_looping() const { return false; }

void AudioPlayer::pause() {}

void AudioPlayer::resume() {}

void AudioPlayer::toggle_pause() {}

bool AudioPlayer::is_paused() const { return false; }

void AudioPlayer::set_volume(double) {}

double AudioPlayer::get_volume() const { return 0; }

bool AudioPlayer::begin_stream(double) { return false; }

std::size_t AudioPlayer::enqueue(std::span<float const>) { return 0; }

void AudioPlayer::flush_stream() {}

#endif

}
