#pragma once

#include <cstddef>
#include <memory>
#include <span>
#include <string>

namespace tui {

// The default capture device, in the canonical format (see AudioFormat.h).
//
// The capture callback only writes the stream ring and an atomic level; the
// program pulls frames with read() and reads the meter with get_level(), so no
// user code runs on the audio thread.
//
//   - read() is non-blocking: it copies the frames buffered since the last
//     call and returns how many frames it copied (0 when nothing arrived).
//   - get_level() is a 0..1 meter: the root-mean-square input mapped from
//     -60..0 dBFS, with a fast attack and a 250 ms decay.
//   - set_gain() applies software gain to the captured samples (clipped to
//     [-1, 1]) and therefore to the level and to read() alike. The default is
//     1.0.
//   - arm() starts the capture stream once and keeps it running between takes
//     so start() does not pay the device wake-up delay. Idle samples are
//     discarded, except the last pre_roll_seconds of canonical audio, which
//     start() seeds into the take. While armed the stream is live; disarm()
//     and close() stop it. stop() ends a take and leaves an armed stream
//     running, while an unarmed stop() stops the device as before.
//   - An armed or active stream whose capture callbacks stop for more than a
//     second (for example across a machine wake) is closed and reopened with
//     the same device, armed/capturing state and pre-roll length before the
//     next start() or read(). Failed reopens retry with backoff.
class Microphone {
public:
  Microphone();
  ~Microphone();

  Microphone(Microphone const &) = delete;
  Microphone &operator=(Microphone const &) = delete;

  // True when the build carries the miniaudio-backed device
  // (TUI_ENABLE_AUDIO).
  static bool is_available();

  // Opens the default capture device, or the device with this name from
  // get_input_devices(). An empty name opens the backend default. False means
  // the device is unusable or the name was not found; get_error() says why.
  bool open(std::string const &device = {});
  void close();
  bool is_open() const;
  std::string get_error() const;

  // The opened device's name, empty while the device is closed.
  std::string get_device() const;

  bool start();
  void stop();
  bool is_active() const;

  // Opens the device if needed and starts the stream once. pre_roll_seconds
  // is clamped to the two-second capture ring; 0 keeps no pre-roll. False
  // leaves get_error() set and the microphone unarmed.
  bool arm(std::string const &device = {}, double pre_roll_seconds = 0.0);
  void disarm();
  bool is_armed() const;

  // Updates the armed pre-roll length while the stream is armed, clamped to
  // the two-second capture ring; 0 disables it. The newest frames that fit the
  // new length are kept in order.
  void set_pre_roll(double seconds);

  // Copies up to `interleaved.size() / AUDIO_CHANNELS` frames, interleaved.
  std::size_t read(std::span<float> interleaved);

  double get_level() const;

  // The raw root-mean-square level of the last capture callback in dBFS
  // (AUDIO_SILENCE_DB at the floor), without the meter's decay or 0..1
  // normalization.
  double get_level_db() const;

  void set_gain(double gain);
  double get_gain() const;

  struct Impl;

private:
  std::unique_ptr<Impl> impl;
};

}
