#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>

namespace tui {

// One full-duplex device: capture and playback in a single miniaudio device
// and callback, in the canonical format (48 kHz, stereo, float32).
//
//   - The callback moves captured samples into the input ring and playback
//     samples out of the output ring; it never runs user code or takes the
//     public mutex.
//   - read() and write() are non-blocking: read() copies the frames captured
//     since the last call; write() appends what fits and returns the frames
//     written, so a producer that overruns the ring drops audio, not the UI.
//   - get_frame_count()/get_position() count the playback frames the device
//     consumed since start(): one clock for A/V sync and for pacing a call,
//     in place of separate Microphone and AudioPlayer devices.
//   - get_input_level() is a 0..1 meter (root-mean-square input mapped from
//     -60..0 dBFS, with a fast attack and a 250 ms decay); set_input_gain()
//     scales the captured samples and the level, set_volume() scales playback.
class AudioDuplex {
public:
  AudioDuplex();
  ~AudioDuplex();

  AudioDuplex(AudioDuplex const &) = delete;
  AudioDuplex &operator=(AudioDuplex const &) = delete;

  // True when the build carries the miniaudio-backed device
  // (TUI_ENABLE_AUDIO).
  static bool is_available();

  // Opens the default capture and playback devices as one duplex device, or
  // the two named devices from get_input_devices()/get_output_devices(). An
  // empty name opens that side's backend default. False means a device is
  // unusable or a name was not found; get_error() says why.
  bool open(std::string const &input = {}, std::string const &output = {});
  void close();
  bool is_open() const;
  std::string get_error() const;

  bool start();
  void stop();
  bool is_active() const;

  // Copies up to `interleaved.size() / AUDIO_CHANNELS` captured frames, and
  // appends up to that many playback frames, both interleaved.
  std::size_t read(std::span<float> interleaved);
  std::size_t write(std::span<float const> interleaved);

  std::uint64_t get_frame_count() const;
  double get_position() const;

  double get_input_level() const;
  void set_input_gain(double gain);
  double get_input_gain() const;
  void set_volume(double volume);
  double get_volume() const;

  struct Impl;

private:
  std::unique_ptr<Impl> impl;
};

}
