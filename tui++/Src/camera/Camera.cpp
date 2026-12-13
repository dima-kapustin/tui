#include <tui++/camera/Camera.h>

#include <tui++/Image.h>

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#if defined(TUI_ENABLE_CAMERA) and TUI_ENABLE_CAMERA
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavdevice/avdevice.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/log.h>
#include <libswscale/swscale.h>
}
#endif

namespace tui::camera {

#if defined(TUI_ENABLE_CAMERA) and TUI_ENABLE_CAMERA

namespace {

std::string error_text(int code) {
  auto buffer = std::array<char, AV_ERROR_MAX_STRING_SIZE> { };
  av_strerror(code, buffer.data(), buffer.size());
  return buffer.data();
}

int interrupt_callback(void *opaque) {
  auto const *running = static_cast<std::atomic<bool> const *>(opaque);
  return running->load(std::memory_order_relaxed) ? 0 : 1;
}

}

struct Camera::Impl {
  mutable std::mutex mutex;
  std::condition_variable cv;
  std::string error;

  AVFormatContext *format = nullptr;
  AVCodecContext *codec = nullptr;
  AVPacket *packet = nullptr;
  AVFrame *decoded = nullptr;
  SwsContext *sws = nullptr;
  int stream_index = -1;
  int width = 0;
  int height = 0;
  double frame_rate = 0;

  std::jthread worker;
  std::atomic<bool> running { false };
  bool active = false;

  std::optional<CameraFrame> latest_frame;
  std::uint64_t sequence = 0;
  std::uint64_t read_sequence = 0;
  std::chrono::steady_clock::time_point started;

  void fail(std::string message) {
    std::lock_guard lock(this->mutex);
    this->error = std::move(message);
  }

  void publish(AVFrame *frame) {
    auto const width = frame->width;
    auto const height = frame->height;
    if (width <= 0 or height <= 0) {
      return;
    }

    this->sws = sws_getCachedContext(this->sws, width, height,
                                     static_cast<AVPixelFormat>(frame->format),
                                     width, height, AV_PIX_FMT_RGBA,
                                     SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (not this->sws) {
      this->fail("cannot convert the camera frame to RGBA");
      return;
    }

    auto pixels = std::vector<std::uint8_t>(
        std::size_t(width) * std::size_t(height) * 4);
    std::uint8_t *destination[4] = { pixels.data(), nullptr, nullptr, nullptr };
    int linesize[4] = { width * 4, 0, 0, 0 };
    sws_scale(this->sws, frame->data, frame->linesize, 0, height, destination,
              linesize);

    auto image = Image::from_rgba(width, height, std::move(pixels));
    if (not image) {
      return;
    }

    auto const timestamp =
        std::chrono::duration<double>(std::chrono::steady_clock::now() -
                                      this->started)
            .count();
    {
      std::lock_guard lock(this->mutex);
      this->latest_frame = CameraFrame { std::move(image), timestamp };
      this->width = width;
      this->height = height;
      ++this->sequence;
    }
    this->cv.notify_all();
  }

  void run() {
    while (this->running.load(std::memory_order_relaxed)) {
      auto const result = av_read_frame(this->format, this->packet);
      if (result < 0) {
        if (this->running.load(std::memory_order_relaxed)) {
          this->fail("cannot read the camera: " + error_text(result));
        }
        break;
      }

      if (this->packet->stream_index == this->stream_index) {
        auto send = avcodec_send_packet(this->codec, this->packet);
        if (send == AVERROR(EAGAIN)) {
          while (avcodec_receive_frame(this->codec, this->decoded) == 0) {
            this->publish(this->decoded);
            av_frame_unref(this->decoded);
          }
          send = avcodec_send_packet(this->codec, this->packet);
        }
        if (send < 0) {
          this->fail("cannot decode a camera frame: " + error_text(send));
          av_packet_unref(this->packet);
          break;
        }

        while (avcodec_receive_frame(this->codec, this->decoded) == 0) {
          this->publish(this->decoded);
          av_frame_unref(this->decoded);
        }
      }
      av_packet_unref(this->packet);
    }

    {
      std::lock_guard lock(this->mutex);
      this->active = false;
    }
    this->cv.notify_all();
  }
};

Camera::Camera() :
    impl(std::make_unique<Impl>()) {
}

Camera::~Camera() { close(); }

bool Camera::is_available() { return true; }

void Camera::set_log_level(LogLevel level) {
  constexpr int levels[] = {
      AV_LOG_QUIET,
      AV_LOG_PANIC,
      AV_LOG_FATAL,
      AV_LOG_ERROR,
      AV_LOG_WARNING,
      AV_LOG_INFO,
      AV_LOG_VERBOSE,
      AV_LOG_DEBUG,
  };
  av_log_set_level(levels[int(level)]);
}

bool Camera::open(std::string const &device) {
  this->close();

  avdevice_register_all();

  auto const *input_format = static_cast<AVInputFormat const *>(nullptr);
  auto input_name = device;

#if defined(_WIN32)
  input_format = av_find_input_format("dshow");
  if (input_name.empty()) {
    AVDeviceInfoList *list = nullptr;
    if (input_format and
        avdevice_list_input_sources(input_format, nullptr, nullptr, &list) >=
            0 and
        list) {
      for (auto i = 0; i < list->nb_devices and input_name.empty(); ++i) {
        auto const *info = list->devices[i];
        for (auto j = 0; j < info->nb_media_types; ++j) {
          if (info->media_types[j] == AVMEDIA_TYPE_VIDEO) {
            input_name = std::string("video=") + info->device_name;
            break;
          }
        }
      }
      avdevice_free_list_devices(&list);
    }
  }
#elif defined(__APPLE__)
  input_format = av_find_input_format("avfoundation");
  if (input_name.empty()) {
    input_name = "0";
  }
#else
  input_format = av_find_input_format("v4l2");
  if (input_name.empty()) {
    input_name = "/dev/video0";
  }
#endif

  if (not input_format) {
    this->impl->fail("no camera input format is available");
    return false;
  }
  if (input_name.empty()) {
    this->impl->fail("no camera was found");
    return false;
  }

  // DirectShow's default real-time buffer is too small for 1080p frames when
  // the encoder briefly blocks; a larger buffer keeps the capture from
  // dropping frames.
  AVDictionary *options = nullptr;
#if defined(_WIN32)
  av_dict_set(&options, "rtbufsize", "100000000", 0);
#endif
  auto result = avformat_open_input(&this->impl->format, input_name.c_str(),
                                    input_format, &options);
  av_dict_free(&options);
  if (result < 0) {
    this->impl->format = nullptr;
    this->impl->fail("cannot open the camera: " + error_text(result));
    return false;
  }

  result = avformat_find_stream_info(this->impl->format, nullptr);
  if (result < 0) {
    this->impl->fail("cannot read the camera stream: " + error_text(result));
    avformat_close_input(&this->impl->format);
    return false;
  }

  auto const stream_index = av_find_best_stream(
      this->impl->format, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
  if (stream_index < 0) {
    this->impl->fail("the camera has no video stream");
    avformat_close_input(&this->impl->format);
    return false;
  }
  this->impl->stream_index = stream_index;

  auto *stream = this->impl->format->streams[stream_index];
  auto const *decoder = avcodec_find_decoder(stream->codecpar->codec_id);
  if (not decoder) {
    this->impl->fail("the camera codec is not supported");
    avformat_close_input(&this->impl->format);
    return false;
  }

  this->impl->codec = avcodec_alloc_context3(decoder);
  if (not this->impl->codec) {
    this->impl->fail("cannot allocate the camera decoder");
    avformat_close_input(&this->impl->format);
    return false;
  }
  if (avcodec_parameters_to_context(this->impl->codec, stream->codecpar) < 0 or
      avcodec_open2(this->impl->codec, decoder, nullptr) < 0) {
    this->impl->fail("cannot open the camera decoder");
    avcodec_free_context(&this->impl->codec);
    avformat_close_input(&this->impl->format);
    return false;
  }

  this->impl->packet = av_packet_alloc();
  this->impl->decoded = av_frame_alloc();
  if (not this->impl->packet or not this->impl->decoded) {
    this->impl->fail("cannot allocate the camera buffers");
    av_packet_free(&this->impl->packet);
    av_frame_free(&this->impl->decoded);
    avcodec_free_context(&this->impl->codec);
    avformat_close_input(&this->impl->format);
    return false;
  }

  this->impl->width = this->impl->codec->width;
  this->impl->height = this->impl->codec->height;
  auto const frame_rate =
      av_guess_frame_rate(this->impl->format, stream, nullptr);
  this->impl->frame_rate =
      frame_rate.num > 0 and frame_rate.den > 0
          ? double(frame_rate.num) / frame_rate.den
          : 30.0;

  this->impl->format->interrupt_callback.callback = interrupt_callback;
  this->impl->format->interrupt_callback.opaque = &this->impl->running;

  std::lock_guard lock(this->impl->mutex);
  this->impl->error.clear();
  return true;
}

void Camera::close() {
  this->stop();

  if (this->impl->packet) {
    av_packet_free(&this->impl->packet);
  }
  if (this->impl->decoded) {
    av_frame_free(&this->impl->decoded);
  }
  if (this->impl->sws) {
    sws_freeContext(this->impl->sws);
    this->impl->sws = nullptr;
  }
  if (this->impl->codec) {
    avcodec_free_context(&this->impl->codec);
  }
  if (this->impl->format) {
    avformat_close_input(&this->impl->format);
  }

  std::lock_guard lock(this->impl->mutex);
  this->impl->width = 0;
  this->impl->height = 0;
  this->impl->frame_rate = 0;
  this->impl->latest_frame.reset();
  this->impl->sequence = 0;
  this->impl->read_sequence = 0;
  this->impl->active = false;
  this->impl->error.clear();
}

bool Camera::is_open() const {
  std::lock_guard lock(this->impl->mutex);
  return this->impl->format != nullptr;
}

std::string Camera::get_error() const {
  std::lock_guard lock(this->impl->mutex);
  return this->impl->error;
}

bool Camera::start() {
  std::lock_guard lock(this->impl->mutex);
  if (not this->impl->format or this->impl->active) {
    return false;
  }
  this->impl->error.clear();
  this->impl->latest_frame.reset();
  this->impl->sequence = 0;
  this->impl->read_sequence = 0;
  this->impl->started = std::chrono::steady_clock::now();
  this->impl->running.store(true, std::memory_order_relaxed);
  this->impl->active = true;
  this->impl->worker = std::jthread([this] {
    this->impl->run();
  });
  return true;
}

void Camera::stop() {
  this->impl->running.store(false, std::memory_order_relaxed);
  this->impl->cv.notify_all();
  if (this->impl->worker.joinable()) {
    this->impl->worker.join();
  }
  std::lock_guard lock(this->impl->mutex);
  this->impl->active = false;
}

bool Camera::is_active() const {
  std::lock_guard lock(this->impl->mutex);
  return this->impl->active;
}

int Camera::get_width() const {
  std::lock_guard lock(this->impl->mutex);
  return this->impl->width;
}

int Camera::get_height() const {
  std::lock_guard lock(this->impl->mutex);
  return this->impl->height;
}

double Camera::get_frame_rate() const {
  std::lock_guard lock(this->impl->mutex);
  return this->impl->frame_rate;
}

std::optional<CameraFrame> Camera::read() {
  std::unique_lock lock(this->impl->mutex);
  this->impl->cv.wait(lock, [this] {
    return this->impl->sequence != this->impl->read_sequence or
           not this->impl->running.load(std::memory_order_relaxed);
  });
  if (this->impl->sequence == this->impl->read_sequence) {
    return std::nullopt;
  }
  this->impl->read_sequence = this->impl->sequence;
  return this->impl->latest_frame;
}

std::optional<CameraFrame> Camera::latest() {
  std::lock_guard lock(this->impl->mutex);
  return this->impl->latest_frame;
}

#else

struct Camera::Impl { };

Camera::Camera() :
    impl(std::make_unique<Impl>()) {
}

Camera::~Camera() = default;

bool Camera::is_available() { return false; }

void Camera::set_log_level(LogLevel) { }

bool Camera::open(std::string const &) { return false; }

void Camera::close() { }

bool Camera::is_open() const { return false; }

std::string Camera::get_error() const {
  return "camera support was not compiled in";
}

bool Camera::start() { return false; }

void Camera::stop() { }

bool Camera::is_active() const { return false; }

int Camera::get_width() const { return 0; }

int Camera::get_height() const { return 0; }

double Camera::get_frame_rate() const { return 0; }

std::optional<CameraFrame> Camera::read() { return std::nullopt; }

std::optional<CameraFrame> Camera::latest() { return std::nullopt; }

#endif

}
