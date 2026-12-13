#pragma once

#include <tui++/ImageView.h>

#include <cstdint>
#include <memory>
#include <string>

namespace tui {

class KeyEvent;

// Plays a video file into an ImageView, decoding on a worker thread through
// the FFmpeg libraries. The view shows the latest frame; the worker paces
// frames by their presentation time and drops a frame more than 300 ms late.
// When the build has audio support (TUI_ENABLE_AUDIO) and the file carries an
// audio track, the sound plays through an AudioPlayer, started, paused and
// flushed with the picture from the same timestamps. A file without audio, or
// a device that cannot open, plays silently on the same clock.
class VideoView: public ImageView {
  using base = ImageView;

public:
  enum class State {
    CLOSED,
    PLAYING,
    PAUSED,
    ENDED,
    ERROR
  };

  VideoView();
  virtual ~VideoView() override;

  // Opens `path` and starts decoding. False means the file or the FFmpeg
  // build is unusable; get_error() says why.
  bool open(std::string const &path);

  // Stops the decoder, releases the file and clears the picture. open() calls
  // it before loading a new file; the destructor releases the decoder only
  // (see release_decoding).
  void close();

  State get_state() const;
  std::string get_error() const;
  double get_duration() const;
  double get_position() const;

  void play();
  void pause();
  void toggle_pause();
  void seek(double seconds);

  void set_looping(bool looping);
  bool is_looping() const;

protected:
  void on_key_pressed(KeyEvent &e) override;

private:
  // Stops and joins the decoder, closes the player and frees the FFmpeg
  // objects. Unlike close(), it does not repaint: the destructor runs it after
  // the last owner is gone, where shared_from_this() would throw.
  void release_decoding();

  void consume_frame(std::uint64_t generation);

  struct Impl;
  std::unique_ptr<Impl> impl;
};

}
