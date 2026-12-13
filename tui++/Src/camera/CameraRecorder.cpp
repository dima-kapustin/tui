#include <tui++/camera/CameraRecorder.h>

#include <tui++/Image.h>
#include <tui++/audio/AudioFormat.h>
#include <tui++/audio/Microphone.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#if defined(TUI_ENABLE_CAMERA) and TUI_ENABLE_CAMERA

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/opt.h>
#include <libavutil/rational.h>
#include <libswscale/swscale.h>
}

namespace tui::camera {

namespace {

constexpr auto AUDIO_FRAME_SAMPLES = 1024;
constexpr auto AUDIO_CHUNK_FRAMES = 4800;

std::string error_text(int code) {
  auto buffer = std::array<char, AV_ERROR_MAX_STRING_SIZE> { };
  av_strerror(code, buffer.data(), buffer.size());
  return buffer.data();
}

}

struct CameraRecorder::Impl {
  mutable std::mutex mutex;
  std::string error;
  std::string warning;
  std::filesystem::path output;

  std::unique_ptr<Camera> camera;
  std::unique_ptr<Microphone> microphone;
  std::jthread worker;
  std::atomic<bool> running { false };
  std::atomic<bool> recording { false };
  bool started = false;
  std::chrono::steady_clock::time_point started_at;
  double last_elapsed = 0;
  int preview_width = 0;
  int preview_color_bits = 8;

  AVFormatContext *format = nullptr;
  AVStream *video_stream = nullptr;
  AVCodecContext *video_codec = nullptr;
  AVStream *audio_stream = nullptr;
  AVCodecContext *audio_codec = nullptr;
  SwsContext *sws = nullptr;
  AVPacket *packet = nullptr;
  AVFrame *video_frame = nullptr;
  AVFrame *audio_frame = nullptr;

  int encoded_width = 0;
  int encoded_height = 0;
  double video_origin = -1;
  bool has_audio = false;
  bool header_written = false;
  int64_t audio_pts = 0;
  std::vector<float> audio_pcm;

  void set_error(std::string text) {
    std::lock_guard lock(this->mutex);
    this->error = std::move(text);
  }

  void set_warning(std::string text) {
    std::lock_guard lock(this->mutex);
    this->warning = std::move(text);
  }

  bool setup_video(int width, int height, double frame_rate) {
    auto const *encoder = avcodec_find_encoder_by_name("libx264");
    if (not encoder) {
      encoder = avcodec_find_encoder_by_name("mpeg4");
    }
    if (not encoder) {
      encoder = avcodec_find_encoder_by_name("mjpeg");
    }
    if (not encoder) {
      this->set_error("no FFmpeg video encoder is available");
      return false;
    }

    this->encoded_width = width & ~1;
    this->encoded_height = height & ~1;
    if (this->encoded_width <= 0 or this->encoded_height <= 0) {
      this->set_error("the camera frame is too small");
      return false;
    }

    this->video_codec = avcodec_alloc_context3(encoder);
    if (not this->video_codec) {
      this->set_error("cannot allocate the video encoder");
      return false;
    }

    auto const fps = frame_rate > 0 ? frame_rate : 30.0;
    this->video_codec->width = this->encoded_width;
    this->video_codec->height = this->encoded_height;

    auto const *pixel_formats = static_cast<void const *>(nullptr);
    auto pixel_format_count = 0;
    avcodec_get_supported_config(nullptr, encoder, AV_CODEC_CONFIG_PIX_FORMAT, 0,
                                 &pixel_formats, &pixel_format_count);
    if (pixel_formats and pixel_format_count > 0) {
      auto const *formats =
          static_cast<AVPixelFormat const *>(pixel_formats);
      this->video_codec->pix_fmt = formats[0];
    } else {
      this->video_codec->pix_fmt = encoder->id == AV_CODEC_ID_MJPEG
                                       ? AV_PIX_FMT_YUVJ420P
                                       : AV_PIX_FMT_YUV420P;
    }
    this->video_codec->time_base = AVRational { 1, 1000000 };
    this->video_codec->framerate = av_d2q(fps, 1000000);
    this->video_codec->gop_size = std::max(1, int(fps + 0.5));
    this->video_codec->bit_rate = 3'000'000;
    this->video_codec->rc_max_rate = 3'000'000;
    this->video_codec->rc_buffer_size = 6'000'000;
    if (encoder->id == AV_CODEC_ID_H264) {
      av_opt_set(this->video_codec->priv_data, "preset", "ultrafast", 0);
      av_opt_set(this->video_codec->priv_data, "tune", "zerolatency", 0);
    }
    if (this->format->oformat->flags & AVFMT_GLOBALHEADER) {
      this->video_codec->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }

    auto result = avcodec_open2(this->video_codec, encoder, nullptr);
    if (result < 0) {
      this->set_error("cannot open the video encoder: " + error_text(result));
      return false;
    }

    this->video_stream = avformat_new_stream(this->format, nullptr);
    if (not this->video_stream) {
      this->set_error("cannot add the video stream");
      return false;
    }
    result = avcodec_parameters_from_context(this->video_stream->codecpar,
                                             this->video_codec);
    if (result < 0) {
      this->set_error("cannot publish the video parameters");
      return false;
    }
    this->video_stream->time_base = this->video_codec->time_base;
    this->video_stream->avg_frame_rate = this->video_codec->framerate;

    this->video_frame = av_frame_alloc();
    if (not this->video_frame) {
      this->set_error("cannot allocate the video frame");
      return false;
    }
    return true;
  }

  bool setup_audio() {
    auto const *encoder = avcodec_find_encoder_by_name("pcm_f32le");
    if (not encoder) {
      this->set_error("the PCM audio encoder is not available");
      return false;
    }

    this->audio_codec = avcodec_alloc_context3(encoder);
    if (not this->audio_codec) {
      this->set_error("cannot allocate the audio encoder");
      return false;
    }
    this->audio_codec->sample_rate = AUDIO_SAMPLE_RATE;
    av_channel_layout_default(&this->audio_codec->ch_layout, 2);
    this->audio_codec->sample_fmt = AV_SAMPLE_FMT_FLT;
    this->audio_codec->time_base = AVRational { 1, AUDIO_SAMPLE_RATE };
    this->audio_codec->frame_size = AUDIO_FRAME_SAMPLES;
    if (this->format->oformat->flags & AVFMT_GLOBALHEADER) {
      this->audio_codec->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }

    auto result = avcodec_open2(this->audio_codec, encoder, nullptr);
    if (result < 0) {
      this->set_error("cannot open the audio encoder: " + error_text(result));
      return false;
    }

    this->audio_stream = avformat_new_stream(this->format, nullptr);
    if (not this->audio_stream) {
      this->set_error("cannot add the audio stream");
      return false;
    }
    result = avcodec_parameters_from_context(this->audio_stream->codecpar,
                                             this->audio_codec);
    if (result < 0) {
      this->set_error("cannot publish the audio parameters");
      return false;
    }
    this->audio_stream->time_base = this->audio_codec->time_base;

    this->audio_frame = av_frame_alloc();
    if (not this->audio_frame) {
      this->set_error("cannot allocate the audio frame");
      return false;
    }
    return true;
  }

  bool write_packet(AVCodecContext *codec, AVStream *stream) {
    while (true) {
      auto const result = avcodec_receive_packet(codec, this->packet);
      if (result == AVERROR(EAGAIN) or result == AVERROR_EOF) {
        return true;
      }
      if (result < 0) {
        this->set_error("cannot encode a packet: " + error_text(result));
        return false;
      }
      av_packet_rescale_ts(this->packet, codec->time_base, stream->time_base);
      this->packet->stream_index = stream->index;
      auto const written =
          av_interleaved_write_frame(this->format, this->packet);
      av_packet_unref(this->packet);
      if (written < 0) {
        this->set_error("cannot write a packet: " + error_text(written));
        return false;
      }
    }
  }

  bool encode_video(CameraFrame const &frame) {
    if (not frame.image or not this->video_codec) {
      return true;
    }
    av_frame_unref(this->video_frame);
    this->video_frame->format = this->video_codec->pix_fmt;
    this->video_frame->width = this->encoded_width;
    this->video_frame->height = this->encoded_height;
    if (this->video_origin < 0) {
      this->video_origin = frame.timestamp;
    }
    this->video_frame->pts =
        int64_t((frame.timestamp - this->video_origin) * 1000000.0);
    auto result = av_frame_get_buffer(this->video_frame, 0);
    if (result < 0) {
      this->set_error("cannot allocate a video buffer: " + error_text(result));
      return false;
    }

    auto const width = frame.image->get_width();
    auto const height = frame.image->get_height();
    this->sws = sws_getCachedContext(
        this->sws, width, height, AV_PIX_FMT_RGBA, this->encoded_width,
        this->encoded_height, this->video_codec->pix_fmt, SWS_BILINEAR,
        nullptr, nullptr, nullptr);
    if (not this->sws) {
      this->set_error("cannot convert the camera frame for encoding");
      return false;
    }

    std::uint8_t const *source[4] = {
      frame.image->get_pixels().data(), nullptr, nullptr, nullptr
    };
    int source_linesize[4] = { width * 4, 0, 0, 0 };
    sws_scale(this->sws, source, source_linesize, 0, height,
              this->video_frame->data, this->video_frame->linesize);

    result = avcodec_send_frame(this->video_codec, this->video_frame);
    av_frame_unref(this->video_frame);
    if (result < 0 and result != AVERROR(EAGAIN)) {
      this->set_error("cannot encode a video frame: " + error_text(result));
      return false;
    }
    return this->write_packet(this->video_codec, this->video_stream);
  }

  bool encode_audio(std::size_t samples) {
    if (not this->has_audio or not this->audio_codec or
        samples != AUDIO_FRAME_SAMPLES) {
      return true;
    }
    av_frame_unref(this->audio_frame);
    this->audio_frame->format = AV_SAMPLE_FMT_FLT;
    this->audio_frame->sample_rate = AUDIO_SAMPLE_RATE;
    av_channel_layout_default(&this->audio_frame->ch_layout, 2);
    this->audio_frame->nb_samples = int(samples);
    this->audio_frame->pts = this->audio_pts;
    auto result = av_frame_get_buffer(this->audio_frame, 0);
    if (result < 0) {
      this->set_error("cannot allocate an audio buffer: " + error_text(result));
      return false;
    }
    std::memcpy(this->audio_frame->data[0], this->audio_pcm.data(),
                samples * 2 * sizeof(float));
    this->audio_pts += int64_t(samples);

    result = avcodec_send_frame(this->audio_codec, this->audio_frame);
    av_frame_unref(this->audio_frame);
    if (result < 0 and result != AVERROR(EAGAIN)) {
      this->set_error("cannot encode an audio frame: " + error_text(result));
      return false;
    }
    return this->write_packet(this->audio_codec, this->audio_stream);
  }

  bool drain_audio() {
    if (not this->has_audio or not this->microphone) {
      return true;
    }
    auto chunk = std::array<float, AUDIO_CHUNK_FRAMES * 2> { };
    while (true) {
      auto const read = this->microphone->read(chunk);
      if (read == 0) {
        break;
      }
      this->audio_pcm.insert(this->audio_pcm.end(), chunk.begin(),
                             chunk.begin() + read * 2);
      while (this->audio_pcm.size() >= AUDIO_FRAME_SAMPLES * 2) {
        if (not this->encode_audio(AUDIO_FRAME_SAMPLES)) {
          return false;
        }
        this->audio_pcm.erase(
            this->audio_pcm.begin(),
            this->audio_pcm.begin() + AUDIO_FRAME_SAMPLES * 2);
      }
    }
    return true;
  }

  bool flush_codec(AVCodecContext *codec, AVStream *stream) {
    if (not codec or not stream) {
      return true;
    }
    auto result = avcodec_send_frame(codec, nullptr);
    if (result < 0 and result != AVERROR_EOF) {
      this->set_error("cannot flush the encoder: " + error_text(result));
      return false;
    }
    return this->write_packet(codec, stream);
  }

  bool finish() {
    if (this->has_audio and not this->audio_pcm.empty()) {
      this->audio_pcm.resize(AUDIO_FRAME_SAMPLES * 2, 0.0f);
      if (not this->encode_audio(AUDIO_FRAME_SAMPLES)) {
        return false;
      }
      this->audio_pcm.clear();
    }
    if (not this->flush_codec(this->audio_codec, this->audio_stream)) {
      return false;
    }
    if (not this->flush_codec(this->video_codec, this->video_stream)) {
      return false;
    }
    if (this->header_written) {
      auto const result = av_write_trailer(this->format);
      if (result < 0) {
        this->set_error("cannot finish the file: " + error_text(result));
        return false;
      }
      this->header_written = false;
    }
    return true;
  }

  void run() {
    while (this->running.load(std::memory_order_relaxed)) {
      auto frame = this->camera->read();
      if (not frame) {
        auto const camera_error = this->camera->get_error();
        if (not camera_error.empty()) {
          this->set_error(camera_error);
        }
        break;
      }
      if (not this->encode_video(*frame) or not this->drain_audio()) {
        this->running.store(false, std::memory_order_relaxed);
        break;
      }
    }
  }

  void close_output() {
    if (this->packet) {
      av_packet_free(&this->packet);
    }
    if (this->video_frame) {
      av_frame_free(&this->video_frame);
    }
    if (this->audio_frame) {
      av_frame_free(&this->audio_frame);
    }
    if (this->sws) {
      sws_freeContext(this->sws);
      this->sws = nullptr;
    }
    if (this->audio_codec) {
      avcodec_free_context(&this->audio_codec);
    }
    if (this->video_codec) {
      avcodec_free_context(&this->video_codec);
    }
    if (this->format) {
      if (this->format->pb) {
        avio_closep(&this->format->pb);
      }
      avformat_free_context(this->format);
      this->format = nullptr;
    }
    this->video_stream = nullptr;
    this->audio_stream = nullptr;
    this->video_origin = -1;
    this->header_written = false;
    this->has_audio = false;
    this->audio_pts = 0;
    this->audio_pcm.clear();
  }

  void cleanup(bool remove_file) {
    this->running.store(false, std::memory_order_relaxed);
    if (this->camera) {
      this->camera->stop();
      this->camera->close();
    }
    if (this->microphone) {
      this->microphone->stop();
      this->microphone->close();
    }
    this->close_output();
    this->camera.reset();
    this->microphone.reset();
    this->recording.store(false, std::memory_order_relaxed);
    if (remove_file) {
      auto error = std::error_code { };
      std::filesystem::remove(this->output, error);
    }
  }
};

CameraRecorder::CameraRecorder() :
    impl(std::make_unique<Impl>()) {
}

CameraRecorder::~CameraRecorder() {
  this->stop();
  this->impl->cleanup(false);
}

bool CameraRecorder::start(std::string const &camera_device,
                           std::filesystem::path const &output) {
  if (this->impl->recording.load(std::memory_order_relaxed)) {
    return false;
  }
  this->impl->cleanup(false);

  {
    std::lock_guard lock(this->impl->mutex);
    this->impl->error.clear();
    this->impl->warning.clear();
    this->impl->output = output;
    this->impl->last_elapsed = 0;
  }

  this->impl->camera = std::make_unique<Camera>();
  if (not this->impl->camera->open(camera_device)) {
    this->impl->set_error(this->impl->camera->get_error());
    this->impl->cleanup(true);
    return false;
  }
  this->impl->camera->set_preview_format(this->impl->preview_width,
                                         this->impl->preview_color_bits);
  auto const width = this->impl->camera->get_width();
  auto const height = this->impl->camera->get_height();
  auto const frame_rate = this->impl->camera->get_frame_rate();
  if (width <= 0 or height <= 0) {
    this->impl->set_error("the camera reported no frame size");
    this->impl->cleanup(true);
    return false;
  }

  this->impl->microphone = std::make_unique<Microphone>();
  if (Microphone::is_available() and this->impl->microphone->open()) {
    this->impl->has_audio = true;
  } else {
    this->impl->set_warning("audio is unavailable: " +
                            (this->impl->microphone
                                 ? this->impl->microphone->get_error()
                                 : std::string { "not compiled in" }));
    this->impl->has_audio = false;
  }

  auto result = avformat_alloc_output_context2(
      &this->impl->format, nullptr, nullptr, output.string().c_str());
  if (result < 0 or not this->impl->format) {
    this->impl->set_error("cannot create the video file: " +
                          error_text(result));
    this->impl->cleanup(true);
    return false;
  }
  if (not this->impl->setup_video(width, height, frame_rate)) {
    this->impl->cleanup(true);
    return false;
  }
  if (this->impl->has_audio and not this->impl->setup_audio()) {
    auto audio_error = std::string { };
    {
      std::lock_guard lock(this->impl->mutex);
      audio_error = this->impl->error;
      this->impl->error.clear();
    }
    this->impl->set_warning("audio is unavailable: " + audio_error);
    this->impl->has_audio = false;
  }

  this->impl->packet = av_packet_alloc();
  if (not this->impl->packet) {
    this->impl->set_error("cannot allocate the muxer packet");
    this->impl->cleanup(true);
    return false;
  }

  result = avio_open(&this->impl->format->pb, output.string().c_str(),
                     AVIO_FLAG_WRITE);
  if (result < 0) {
    this->impl->set_error("cannot open the video file: " +
                          error_text(result));
    this->impl->cleanup(true);
    return false;
  }
  result = avformat_write_header(this->impl->format, nullptr);
  if (result < 0) {
    this->impl->set_error("cannot write the video header: " +
                          error_text(result));
    this->impl->cleanup(true);
    return false;
  }
  this->impl->header_written = true;

  if (not this->impl->camera->start()) {
    this->impl->set_error(this->impl->camera->get_error());
    this->impl->cleanup(true);
    return false;
  }
  if (this->impl->has_audio and not this->impl->microphone->start()) {
    this->impl->set_warning("audio is unavailable: " +
                            this->impl->microphone->get_error());
    this->impl->has_audio = false;
  }

  // Start the UI-visible clock after the devices are running; camera startup
  // alone can take most of a second.
  this->impl->started_at = std::chrono::steady_clock::now();
  this->impl->started = true;
  this->impl->running.store(true, std::memory_order_relaxed);
  this->impl->recording.store(true, std::memory_order_relaxed);
  this->impl->worker = std::jthread([this] {
    this->impl->run();
  });
  return true;
}

void CameraRecorder::stop() {
  if (not this->impl->recording.exchange(false)) {
    return;
  }
  this->impl->running.store(false, std::memory_order_relaxed);
  if (this->impl->camera) {
    this->impl->camera->stop();
  }
  if (this->impl->worker.joinable()) {
    this->impl->worker.join();
  }
  if (this->impl->microphone) {
    this->impl->microphone->stop();
  }
  this->impl->drain_audio();
  this->impl->finish();

  {
    std::lock_guard lock(this->impl->mutex);
    if (this->impl->started) {
      this->impl->last_elapsed =
          std::chrono::duration<double>(std::chrono::steady_clock::now() -
                                        this->impl->started_at)
              .count();
    }
    this->impl->started = false;
  }

  this->impl->camera.reset();
  this->impl->microphone.reset();
  this->impl->close_output();
}

void CameraRecorder::set_preview_format(int width, int color_bits) {
  this->impl->preview_width = width;
  this->impl->preview_color_bits = color_bits;
}

double CameraRecorder::get_preview_age() const {
  return this->impl->camera ? this->impl->camera->get_frame_age() : 0;
}

bool CameraRecorder::is_recording() const {
  return this->impl->recording.load(std::memory_order_relaxed);
}

double CameraRecorder::get_elapsed() const {
  std::lock_guard lock(this->impl->mutex);
  if (this->impl->started) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() -
                                         this->impl->started_at)
        .count();
  }
  return this->impl->last_elapsed;
}

std::string CameraRecorder::get_error() const {
  std::lock_guard lock(this->impl->mutex);
  return this->impl->error;
}

std::string CameraRecorder::get_warning() const {
  std::lock_guard lock(this->impl->mutex);
  return this->impl->warning;
}

std::filesystem::path const &CameraRecorder::get_output() const {
  return this->impl->output;
}

std::optional<CameraFrame> CameraRecorder::latest_preview() {
  if (not this->impl->camera) {
    return std::nullopt;
  }
  return this->impl->camera->latest();
}

}

#else

namespace tui::camera {

// The recorder is still declared when the capture build is off: the audio-only
// build compiles every source, and start() has to fail with a reason instead
// of leaving the type undefined.
struct CameraRecorder::Impl {
  std::filesystem::path output;
};

CameraRecorder::CameraRecorder() :
    impl(std::make_unique<Impl>()) {
}

CameraRecorder::~CameraRecorder() = default;

bool CameraRecorder::start(std::string const &, std::filesystem::path const &) {
  return false;
}

void CameraRecorder::stop() {
}

void CameraRecorder::set_preview_format(int, int) {
}

double CameraRecorder::get_preview_age() const {
  return 0;
}

bool CameraRecorder::is_recording() const {
  return false;
}

double CameraRecorder::get_elapsed() const {
  return 0;
}

std::string CameraRecorder::get_error() const {
  return "camera recording support was not compiled in";
}

std::string CameraRecorder::get_warning() const {
  return { };
}

std::filesystem::path const &CameraRecorder::get_output() const {
  return this->impl->output;
}

std::optional<CameraFrame> CameraRecorder::latest_preview() {
  return std::nullopt;
}

}

#endif
