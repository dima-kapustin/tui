#include <tui++/video/VideoView.h>

#include <tui++/Screen.h>
#include <tui++/audio/AudioFormat.h>
#include <tui++/audio/AudioPlayer.h>
#include <tui++/event/KeyEvent.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}
#endif

namespace tui {

namespace {

using Clock = std::chrono::steady_clock;

#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO

std::string error_text(int code) {
  auto buffer = std::array<char, AV_ERROR_MAX_STRING_SIZE> { };
  av_strerror(code, buffer.data(), buffer.size());
  return buffer.data();
}

#endif

}

struct VideoView::Impl {
#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO
  mutable std::mutex mutex;
  std::condition_variable cv;
  std::jthread worker;
  std::weak_ptr<VideoView> view;
  std::uint64_t generation = 0;

  bool stopping = false;
  bool paused = false;
  bool looping = false;
  double seek_target = -1;

  State state = State::CLOSED;
  std::string error;
  double duration = 0;
  double position = 0;
  std::shared_ptr<const Image> frame;
  std::atomic<bool> post_pending { false };

  // Owned and freed by the worker.
  AVFormatContext *format = nullptr;
  AVCodecContext *codec = nullptr;
  AVPacket *packet = nullptr;
  AVFrame *decoded = nullptr;
  SwsContext *sws = nullptr;
  int stream_index = -1;

  // The audio track beside the video stream. All of it is optional: a file
  // without audio, or a failed output device, leaves the picture silent.
  int audio_stream_index = -1;
  AVCodecContext *audio_codec = nullptr;
  AVFrame *audio_decoded = nullptr;
  SwrContext *audio_swr = nullptr;
  std::atomic<bool> audio_active { false };
  std::atomic<bool> audio_origin_pending { false };
#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO
  AudioPlayer player;
#endif

  void run(std::uint64_t generation);
  void release();
#else
  State state = State::CLOSED;
  std::string error = "video support was not compiled in";
#endif
};

#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO

void VideoView::Impl::release() {
#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO
  this->player.close();
#endif
  this->audio_active.store(false);
  this->audio_origin_pending.store(false);
  if (this->audio_swr) {
    swr_free(&this->audio_swr);
  }
  if (this->audio_decoded) {
    av_frame_free(&this->audio_decoded);
  }
  if (this->audio_codec) {
    avcodec_free_context(&this->audio_codec);
  }
  this->audio_stream_index = -1;
  if (this->sws) {
    sws_freeContext(this->sws);
    this->sws = nullptr;
  }
  if (this->decoded) {
    av_frame_free(&this->decoded);
  }
  if (this->packet) {
    av_packet_free(&this->packet);
  }
  if (this->codec) {
    avcodec_free_context(&this->codec);
  }
  if (this->format) {
    avformat_close_input(&this->format);
  }
}

void VideoView::Impl::run(std::uint64_t generation) {
  auto *stream = this->format->streams[this->stream_index];
  auto const time_base = stream->time_base;
  auto clock_origin = Clock::now();
  auto clock_started = false;
  auto ended = false;
  auto sws_source_width = 0;
  auto sws_source_height = 0;

  auto fail = [this](std::string message) {
    std::lock_guard lock(this->mutex);
    this->error = std::move(message);
    this->state = State::ERROR;
    this->stopping = true;
  };

  auto pts_seconds = [this, time_base] {
    auto timestamp = this->decoded->best_effort_timestamp;
    if (timestamp == AV_NOPTS_VALUE) {
      timestamp = this->decoded->pts;
    }
    return timestamp == AV_NOPTS_VALUE ? 0.0 : double(timestamp) * av_q2d(time_base);
  };

  // Waits until the frame's presentation time, returns false when a seek or a
  // stop interrupts the wait. The picture paces on the wall clock; the audio
  // track is fed from the same packets and started, paused and flushed with
  // it, so the two run from the same timestamps without the single decode
  // thread ever blocking on the device. A frame more than 300 ms late is
  // dropped.
  auto show = [&]() -> bool {
    auto const seconds = pts_seconds();
    if (not clock_started) {
      clock_origin = Clock::now() - std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
      clock_started = true;
    }

    std::unique_lock lock(this->mutex);
    auto const wake = [this] {
      return this->stopping or this->seek_target >= 0 or this->paused;
    };
    while (true) {
      if (this->stopping or this->seek_target >= 0) {
        return false;
      }
      auto const due = clock_origin + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
      if (not this->cv.wait_until(lock, due, wake)) {
        break;
      }
      if (this->stopping or this->seek_target >= 0) {
        return false;
      }
      // Paused: freeze the clock for as long as the pause lasts.
      auto const paused_at = Clock::now();
      this->cv.wait(lock, [this] {
        return this->stopping or not this->paused or this->seek_target >= 0;
      });
      if (this->stopping or this->seek_target >= 0) {
        return false;
      }
      clock_origin += Clock::now() - paused_at;
    }

    auto const due = clock_origin + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
    if (Clock::now() - due > std::chrono::milliseconds(300)) {
      return true;
    }

    auto const source_format = AVPixelFormat(this->decoded->format);
    // Cap the decoded frame at 960x540: a 4K file otherwise allocates its
    // source size on every frame, while the view scales it down anyway.
    constexpr auto MAX_VIDEO_WIDTH = 960.0;
    constexpr auto MAX_VIDEO_HEIGHT = 540.0;
    auto const source_width = this->decoded->width;
    auto const source_height = this->decoded->height;
    auto const scale = std::min(1.0, std::min(MAX_VIDEO_WIDTH / source_width, MAX_VIDEO_HEIGHT / source_height));
    auto const width = std::max(1, int(std::lround(source_width * scale)));
    auto const height = std::max(1, int(std::lround(source_height * scale)));
    // A stream may change resolution at a keyframe; the cached scaler is
    // rebuilt for the new source size.
    if (this->sws and (source_width != sws_source_width or source_height != sws_source_height)) {
      sws_freeContext(this->sws);
      this->sws = nullptr;
    }
    if (not this->sws) {
      this->sws = sws_getContext(source_width, source_height, source_format,
          width, height, AV_PIX_FMT_RGBA, SWS_BILINEAR, nullptr, nullptr, nullptr);
      if (not this->sws) {
        this->error = "cannot create the video scaler";
        this->state = State::ERROR;
        this->stopping = true;
        return false;
      }
      sws_source_width = source_width;
      sws_source_height = source_height;
    }

    auto pixels = std::vector<uint8_t>(std::size_t(width) * height * 4);
    uint8_t *destination[4] { pixels.data(), nullptr, nullptr, nullptr };
    int strides[4] { width * 4, 0, 0, 0 };
    sws_scale(this->sws, this->decoded->data, this->decoded->linesize, 0, source_height, destination, strides);
    auto image = Image::from_rgba(width, height, std::move(pixels));
    if (not image) {
      return true;
    }

    this->position = seconds;
    this->frame = std::move(image);
    lock.unlock();

    // Coalesce the posts: the UI thread takes the latest frame and the worker
    // never queues more than one repaint at a time.
    if (not this->post_pending.exchange(true)) {
      if (auto view = this->view.lock()) {
        screen.post([weak = std::weak_ptr<VideoView>(view), generation] {
          if (auto view = weak.lock()) {
            view->consume_frame(generation);
          }
        });
      } else {
        this->post_pending = false;
      }
    }
    return true;
  };

  // Drains the decoder's ready frames: 0 when more input is needed, 1 at the
  // end of the stream, 2 when a seek or a stop interrupted the frame.
  auto receive = [&]() -> int {
    while (true) {
      auto result = avcodec_receive_frame(this->codec, this->decoded);
      if (result == AVERROR(EAGAIN)) {
        return 0;
      }
      if (result == AVERROR_EOF) {
        return 1;
      }
      if (result < 0) {
        return result;
      }
      auto const keep_going = show();
      av_frame_unref(this->decoded);
      if (not keep_going) {
        return 2;
      }
    }
  };

  // Decodes the audio packets the demuxer routes here and queues them for the
  // output device. The first frame after open or a seek starts the stream at
  // that frame's timestamp, so the sound runs from the same media timeline as
  // the picture. Without a device the track is decoded and dropped.
  auto feed_audio = [&]() -> bool {
#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO
    if (not this->audio_codec) {
      return true;
    }
    while (true) {
      auto const result = avcodec_receive_frame(this->audio_codec, this->audio_decoded);
      if (result == AVERROR(EAGAIN) or result == AVERROR_EOF) {
        return true;
      }
      if (result < 0) {
        fail("cannot decode the audio track: " + error_text(result));
        return false;
      }

      auto timestamp = this->audio_decoded->best_effort_timestamp;
      if (timestamp == AV_NOPTS_VALUE) {
        timestamp = this->audio_decoded->pts;
      }
      auto const audio_seconds = timestamp == AV_NOPTS_VALUE or this->audio_stream_index < 0
          ? 0.0
          : double(timestamp) * av_q2d(this->format->streams[this->audio_stream_index]->time_base);

      if (this->audio_origin_pending.exchange(false)) {
        if (this->player.begin_stream(audio_seconds)) {
          this->audio_active.store(true, std::memory_order_release);
          auto paused_now = false;
          {
            std::lock_guard lock(this->mutex);
            paused_now = this->paused;
          }
          if (paused_now) {
            this->player.pause();
          }
        }
      }

      if (this->audio_active.load(std::memory_order_acquire)) {
        auto const out_count = swr_get_out_samples(this->audio_swr, this->audio_decoded->nb_samples);
        if (out_count > 0) {
          auto samples = std::vector<float>(std::size_t(out_count) * AUDIO_CHANNELS);
          uint8_t *destination = reinterpret_cast<uint8_t *>(samples.data());
          auto const converted = swr_convert(this->audio_swr, &destination, out_count,
              const_cast<uint8_t const **>(this->audio_decoded->extended_data),
              this->audio_decoded->nb_samples);
          if (converted > 0) {
            this->player.enqueue(std::span<float const>(samples.data(),
                std::size_t(converted) * AUDIO_CHANNELS));
          }
        }
      }
      av_frame_unref(this->audio_decoded);
    }
#else
    return true;
#endif
  };

  while (true) {
    {
      std::unique_lock lock(this->mutex);
      if (this->stopping) {
        break;
      }
      if (this->seek_target >= 0) {
        auto const target = this->seek_target;
        this->seek_target = -1;
        lock.unlock();
        auto const timestamp = std::int64_t(target / av_q2d(time_base));
        if (av_seek_frame(this->format, this->stream_index, timestamp, AVSEEK_FLAG_BACKWARD) < 0) {
          fail("cannot seek in " + std::string(this->format->url));
          break;
        }
        avcodec_flush_buffers(this->codec);
        if (this->audio_codec) {
          avcodec_flush_buffers(this->audio_codec);
          swr_close(this->audio_swr);
          swr_init(this->audio_swr);
          this->audio_origin_pending.store(true);
        }
#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO
        this->audio_active.store(false);
        this->player.flush_stream();
#endif
        clock_started = false;
        ended = false;
        lock.lock();
        this->position = target;
        this->state = this->paused ? State::PAUSED : State::PLAYING;
        lock.unlock();
        continue;
      }
      if (this->paused) {
        this->state = State::PAUSED;
        this->cv.wait(lock, [this] {
          return this->stopping or not this->paused or this->seek_target >= 0;
        });
        if (this->stopping) {
          break;
        }
        continue;
      }
      if (ended) {
        this->state = State::ENDED;
        this->cv.wait(lock, [this] {
          return this->stopping or this->seek_target >= 0;
        });
        if (this->stopping) {
          break;
        }
        continue;
      }
    }

    auto result = av_read_frame(this->format, this->packet);
    if (result == AVERROR_EOF) {
      avcodec_send_packet(this->codec, nullptr);
      auto const drained = receive();
      if (drained < 0) {
        fail("cannot decode " + std::string(this->format->url) + ": " + error_text(drained));
        break;
      }
      if (this->audio_codec) {
        avcodec_send_packet(this->audio_codec, nullptr);
        if (not feed_audio()) {
          break;
        }
      }
      if (this->looping) {
        std::lock_guard lock(this->mutex);
        this->seek_target = 0;
        continue;
      }
      ended = true;
      continue;
    }
    if (result < 0) {
      fail("cannot read " + std::string(this->format->url) + ": " + error_text(result));
      break;
    }
    if (this->packet->stream_index == this->audio_stream_index and this->audio_codec) {
      auto const send_result = avcodec_send_packet(this->audio_codec, this->packet);
      av_packet_unref(this->packet);
      if (send_result < 0) {
        fail("cannot decode the audio track: " + error_text(send_result));
        break;
      }
      if (not feed_audio()) {
        break;
      }
      continue;
    }
    if (this->packet->stream_index != this->stream_index) {
      av_packet_unref(this->packet);
      continue;
    }

    while (true) {
      result = avcodec_send_packet(this->codec, this->packet);
      if (result != AVERROR(EAGAIN)) {
        break;
      }
      auto const drained = receive();
      if (drained < 0) {
        break;
      }
      if (drained == 2) {
        break;
      }
    }
    av_packet_unref(this->packet);
    if (result < 0 and result != AVERROR(EAGAIN)) {
      fail("cannot decode " + std::string(this->format->url) + ": " + error_text(result));
      break;
    }

    auto const drained = receive();
    if (drained < 0) {
      fail("cannot decode " + std::string(this->format->url) + ": " + error_text(drained));
      break;
    }
  }

  this->release();
}

#endif

VideoView::VideoView() :
    impl(std::make_unique<Impl>()) {
}

VideoView::~VideoView() {
  // The last owner is releasing this object here, so close() must not run:
  // its set_image(nullptr) repaints, and repaint() hands out shared_from_this().
  release_decoding();
}

bool VideoView::open(std::string const &path) {
  close();
#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO
  AVFormatContext *format = nullptr;
  auto result = avformat_open_input(&format, path.c_str(), nullptr, nullptr);
  if (result < 0) {
    impl->state = State::ERROR;
    impl->error = "cannot open " + path + ": " + error_text(result);
    return false;
  }
  impl->format = format;

  result = avformat_find_stream_info(format, nullptr);
  if (result < 0) {
    impl->error = "cannot read " + path + ": " + error_text(result);
    impl->state = State::ERROR;
    impl->release();
    return false;
  }

  auto const stream_index = av_find_best_stream(format, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
  if (stream_index < 0) {
    impl->error = path + " has no video stream";
    impl->state = State::ERROR;
    impl->release();
    return false;
  }
  impl->stream_index = stream_index;

  auto *stream = format->streams[stream_index];
  auto const *decoder = avcodec_find_decoder(stream->codecpar->codec_id);
  if (not decoder) {
    impl->error = path + " uses an unsupported video codec";
    impl->state = State::ERROR;
    impl->release();
    return false;
  }
  auto *codec = avcodec_alloc_context3(decoder);
  if (not codec) {
    impl->error = "cannot allocate a video decoder";
    impl->state = State::ERROR;
    impl->release();
    return false;
  }
  impl->codec = codec;
  result = avcodec_parameters_to_context(codec, stream->codecpar);
  if (result < 0 or avcodec_open2(codec, decoder, nullptr) < 0) {
    impl->error = "cannot open the video decoder for " + path;
    impl->state = State::ERROR;
    impl->release();
    return false;
  }
  impl->packet = av_packet_alloc();
  impl->decoded = av_frame_alloc();
  if (not impl->packet or not impl->decoded) {
    impl->error = "cannot allocate the video buffers";
    impl->state = State::ERROR;
    impl->release();
    return false;
  }

#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO
  // The audio track is optional: everything here may fail and leave the video
  // playing silently.
  auto const audio_stream_index = av_find_best_stream(format, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
  if (audio_stream_index >= 0) {
    auto *audio_stream = format->streams[audio_stream_index];
    auto const *audio_decoder = avcodec_find_decoder(audio_stream->codecpar->codec_id);
    auto *audio_codec = audio_decoder ? avcodec_alloc_context3(audio_decoder) : nullptr;
    if (audio_codec
        and avcodec_parameters_to_context(audio_codec, audio_stream->codecpar) >= 0
        and avcodec_open2(audio_codec, audio_decoder, nullptr) >= 0) {
      auto *audio_frame = av_frame_alloc();
      auto out_layout = AVChannelLayout { };
      av_channel_layout_default(&out_layout, AUDIO_CHANNELS);
      SwrContext *audio_swr = nullptr;
      auto const swr_result = swr_alloc_set_opts2(&audio_swr,
          &out_layout, AV_SAMPLE_FMT_FLT, AUDIO_SAMPLE_RATE,
          &audio_codec->ch_layout, audio_codec->sample_fmt, audio_codec->sample_rate,
          0, nullptr);
      av_channel_layout_uninit(&out_layout);
      if (audio_frame and swr_result >= 0 and audio_swr and swr_init(audio_swr) >= 0
          and impl->player.open()) {
        impl->audio_stream_index = audio_stream_index;
        impl->audio_codec = audio_codec;
        impl->audio_decoded = audio_frame;
        impl->audio_swr = audio_swr;
        impl->audio_origin_pending.store(true);
      } else {
        if (audio_swr) {
          swr_free(&audio_swr);
        }
        if (audio_frame) {
          av_frame_free(&audio_frame);
        }
        avcodec_free_context(&audio_codec);
      }
    } else {
      avcodec_free_context(&audio_codec);
    }
  }
#endif

  impl->duration = format->duration > 0 ? double(format->duration) / AV_TIME_BASE : 0;
  impl->position = 0;
  impl->frame.reset();
  impl->error.clear();
  impl->state = State::PLAYING;
  impl->stopping = false;
  impl->paused = false;
  impl->seek_target = -1;
  impl->post_pending = false;
  ++impl->generation;
  auto const generation = impl->generation;
  if (auto self = weak_from_this().lock()) {
    impl->view = std::static_pointer_cast<VideoView>(self);
  }
  set_image(nullptr);

  impl->worker = std::jthread([this, generation] {
    impl->run(generation);
  });
  return true;
#else
  (void)path;
  impl->state = State::ERROR;
  impl->error = "video support was not compiled in";
  return false;
#endif
}

void VideoView::close() {
#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO
  release_decoding();
  set_image(nullptr);
#endif
}

void VideoView::release_decoding() {
#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO
  {
    std::lock_guard lock(impl->mutex);
    impl->stopping = true;
    impl->paused = false;
  }
  impl->cv.notify_all();
  if (impl->worker.joinable()) {
    impl->worker.join();
  }
  impl->worker = std::jthread { };
#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO
  impl->player.close();
#endif
  {
    std::lock_guard lock(impl->mutex);
    ++impl->generation;
    impl->state = State::CLOSED;
    impl->frame.reset();
    impl->position = 0;
    impl->post_pending = false;
    impl->audio_active.store(false);
    impl->audio_origin_pending.store(false);
    impl->view.reset();
  }
#endif
}

void VideoView::consume_frame(std::uint64_t generation) {
#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO
  auto frame = std::shared_ptr<const Image> { };
  {
    std::lock_guard lock(impl->mutex);
    impl->post_pending = false;
    if (generation != impl->generation) {
      return;
    }
    frame = impl->frame;
  }
  if (frame) {
    set_image(std::move(frame));
  }
#else
  (void)generation;
#endif
}

VideoView::State VideoView::get_state() const {
#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO
  std::lock_guard lock(impl->mutex);
#endif
  return impl->state;
}

std::string VideoView::get_error() const {
#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO
  std::lock_guard lock(impl->mutex);
#endif
  return impl->error;
}

double VideoView::get_duration() const {
#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO
  std::lock_guard lock(impl->mutex);
  return impl->duration;
#else
  return 0;
#endif
}

double VideoView::get_position() const {
#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO
  std::lock_guard lock(impl->mutex);
  return impl->position;
#else
  return 0;
#endif
}

void VideoView::play() {
#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO
  auto resume_audio = false;
  {
    std::lock_guard lock(impl->mutex);
    impl->paused = false;
    if (impl->state == State::ENDED) {
      impl->seek_target = 0;
    }
    if (impl->state == State::PAUSED or impl->state == State::ENDED) {
      impl->state = State::PLAYING;
    }
#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO
    // A pending seek re-arms the stream from its first new frame, so only a
    // plain pause asks the device to continue here.
    resume_audio = impl->audio_active.load(std::memory_order_relaxed) and impl->seek_target < 0;
#endif
  }
  impl->cv.notify_all();
#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO
  if (resume_audio) {
    impl->player.resume();
  }
#endif
#endif
}

void VideoView::pause() {
#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO
  {
    std::lock_guard lock(impl->mutex);
    if (impl->state == State::PLAYING) {
      impl->paused = true;
      impl->state = State::PAUSED;
    }
  }
  impl->cv.notify_all();
#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO
  impl->player.pause();
#endif
#endif
}

void VideoView::toggle_pause() {
  if (get_state() == State::PAUSED) {
    play();
  } else {
    pause();
  }
}

void VideoView::seek(double seconds) {
#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO
  {
    std::lock_guard lock(impl->mutex);
    auto target = std::max(0.0, seconds);
    if (impl->duration > 0) {
      target = std::min(target, impl->duration);
    }
    impl->seek_target = target;
    if (impl->state == State::ENDED) {
      impl->state = impl->paused ? State::PAUSED : State::PLAYING;
    }
  }
  impl->cv.notify_all();
#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO
  // Drop the old stream now; the worker re-arms the clock from the first
  // audio frame after the seek. Until then the picture runs on its own.
  impl->audio_active.store(false);
  impl->audio_origin_pending.store(true);
  impl->player.flush_stream();
#endif
#else
  (void)seconds;
#endif
}

void VideoView::set_looping(bool looping) {
#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO
  std::lock_guard lock(impl->mutex);
  impl->looping = looping;
#else
  (void)looping;
#endif
}

bool VideoView::is_looping() const {
#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO
  std::lock_guard lock(impl->mutex);
  return impl->looping;
#else
  return false;
#endif
}

void VideoView::on_key_pressed(KeyEvent &e) {
  switch (e.get_key_code()) {
  case KeyEvent::VK_SPACE:
    toggle_pause();
    break;
  case KeyEvent::VK_LEFT:
    seek(get_position() - 5);
    break;
  case KeyEvent::VK_RIGHT:
    seek(get_position() + 5);
    break;
  case KeyEvent::VK_HOME:
    seek(0);
    break;
  case KeyEvent::VK_L:
    set_looping(not is_looping());
    break;
  default:
    base::on_key_pressed(e);
    return;
  }
  e.consume();
}

}
