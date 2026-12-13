#pragma once

#include <cstddef>
#include <memory>
#include <span>
#include <string>

namespace tui {

class Sound;

// The default output device, in the canonical format (see AudioFormat.h).
//
// A player plays one shared Sound clip, or a stream of PCM frames pushed with
// begin_stream/enqueue (the path VideoView uses for a file's audio track). The
// device is opened once and starts on play()/begin_stream(); the two sources
// are exclusive -- starting one stops the other.
//
//   - The public methods may be called from any thread. The audio callback
//     only reads atomics and the stream ring: it never takes the player's lock.
//   - enqueue() is non-blocking: it writes what fits in the ring and returns
//     the frames written, so a paused device cannot deadlock a producer that
//     waits on it. A producer that overruns the ring drops audio, not video.
//   - A clip is not copied: the callback reads the shared Sound's samples by
//     cursor, so play() holds the clip alive until it is replaced.
class AudioPlayer {
public:
  AudioPlayer();
  ~AudioPlayer();

  AudioPlayer(AudioPlayer const &) = delete;
  AudioPlayer &operator=(AudioPlayer const &) = delete;

  // True when the build carries the miniaudio-backed device
  // (TUI_ENABLE_AUDIO).
  static bool is_available();

  // Opens the default output device, or the device with this name from
  // get_output_devices(). An empty name opens the backend default. False means
  // the device is unusable or the name was not found; get_error() says why.
  bool open(std::string const &device = {});
  void close();
  bool is_open() const;
  std::string get_error() const;

  // Plays `sound` from the start; the player owns a reference while it plays.
  // False means the player is not open or the device would not start.
  bool play(std::shared_ptr<Sound const> sound, bool looping = false);
  void stop();

  // True while audio is progressing: not paused, and a clip has not ended.
  // A stream stays playing until stop() or close(), whether or not the ring
  // currently holds frames.
  bool is_playing() const;

  // The media position in seconds: the clip cursor, or the stream's origin
  // plus the frames the device has consumed.
  double get_position() const;
  double get_duration() const;

  void seek(double seconds);
  void set_looping(bool looping);
  bool is_looping() const;

  void pause();
  void resume();
  void toggle_pause();
  bool is_paused() const;

  void set_volume(double volume);
  double get_volume() const;

  // Streams PCM into the player. begin_stream() selects the stream and starts
  // the device at `origin_seconds`; enqueue() appends interleaved frames;
  // flush_stream() drops what is buffered and pauses the stream until the
  // next begin_stream(). The canonical format applies to all three.
  bool begin_stream(double origin_seconds);
  std::size_t enqueue(std::span<float const> interleaved);
  void flush_stream();

  struct Impl;

private:
  std::unique_ptr<Impl> impl;
};

}
