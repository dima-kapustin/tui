# tui++chat - plan

`tui++chat` is an **extension project** of the tui tree: a standalone CMake
project that the root super-build also adds when libopus and the miniaudio
core are available. It depends on `tui++`; the core library never includes a
`tui++/chat/` header or links libopus, sockets, WebRTC or any other chat
dependency.

The first audio application, `tui++audio`, belongs to the core tree: recording
a short clip, playing it back and opening a file need no chat code. This
project starts when voice/video calls need compression, packet transport and
call orchestration.

## Status

Milestone 1 is implemented and tested: Phase 2 (the project skeleton,
`OpusEncoder`/`OpusDecoder`) and the packet/jitter part of Phase 3
(`VoicePacket`, `AudioJitterBuffer`), with the extension's own regression pack.
Milestone 2 adds the core `AudioDuplex`, `UdpSocket`/`VoiceTransport`,
`VoiceSession` and the first call app, `tui++chat/apps/tui++voice`; the project
is now part of the root super-build behind `TUI_ENABLE_CHAT`. Adaptive jitter
depth and device enumeration are in as well, and the call meter and the
recorder's wave above its level bar are the `SignalWave` growing braille
trace. Remaining:
the manual two-process LAN call on real audio hardware; the video work follows
Phases 4 and 5.

## Boundary

| Feature | Core `tui++` | `tui++chat` | Note |
| --- | --- | --- | --- |
| `Sound`, `AudioFormat`, `AudioPlayer`, `Microphone` | yes | | generic media |
| `Sound::from_samples` | yes | | recorded clip |
| miniaudio / FFmpeg `Sound` decode | yes | | build options |
| `AudioDuplex` | yes | | generic full-duplex device |
| Audio device enumeration / selection | yes | | generic |
| `LevelBar`, `StatusBar`, `Slider`, `FileChooser` | yes | | generic UI |
| `Camera` (capture to `Image`) | yes | | generic video I/O |
| `VideoView` file playback, `ImageView` | yes | | generic display |
| `OpusEncoder` / `OpusDecoder` | | yes | libopus |
| `VoicePacket` / serialization | | yes | network format |
| `AudioJitterBuffer` | | yes | playout |
| `UdpSocket` / transport seam | | yes | LAN/datagram |
| `VoiceSession` | | yes | duplex + codec + jitter + transport |
| AEC / NS / AGC | | yes | call processing |
| WebRTC / video transport | | yes or app | not core |
| Call panel / participant UI | | yes or app | core components compose it |

Dependency direction:

```
tui++chat  ->  tui++  ->  miniaudio / FFmpeg (core build options)
                       \-> no Opus, sockets or chat headers in core
```

## Project layout

```
tui++chat/
  CMakeLists.txt
  PLAN.md
  Inc/tui++/chat/
    AudioJitterBuffer.h
    OpusDecoder.h
    OpusEncoder.h
    UdpSocket.h
    VoicePacket.h
    VoiceSession.h
    VoiceTransport.h
  Src/
    AudioJitterBuffer.cpp
    OpusCommon.h        private predicates shared by the Opus wrappers
    OpusDecoder.cpp
    OpusEncoder.cpp
    UdpSocket.cpp
    VoicePacket.cpp
    VoiceSession.cpp
  tests/
    CMakeLists.txt
    Src/
      main.cpp
      test_AudioJitterBuffer.cpp
      test_Opus.cpp
      test_UdpSocket.cpp
      test_VoicePacket.cpp
      test_VoiceSession.cpp
  apps/
    tui++voice/
      CMakeLists.txt
      src/main.cpp
      src/VoiceApp.h
      src/VoiceApp.cpp
    tui++videochat/    optional later
```

- Namespace `tui::chat`; public include path `tui++/chat/...`.
- The extension configures `tui++` from the sibling directory when built
  standalone. It requires `TUI_ENABLE_AUDIO=ON`; it may be built with
  `TUI_ENABLE_VIDEO=OFF` (voice) or `ON` (video chat).
- libopus is required by the extension's CMake; a missing package fails with
  the install command instead of silently building codecs that return 0.
- Sockets use plain OS APIs (`ws2_32` on Windows); no third-party networking
  library is added to the core.

## Phase 1 - core prerequisites

These land in `tui++`, not in this extension:

1. **`AudioDuplex`** - one `ma_device` of `ma_device_type_duplex` with capture
   and playback in one callback:
   - canonical format: 48 kHz, stereo, float32;
   - one clock: `get_frame_count()` / `get_position()`;
   - non-blocking `read(span<float>)` and `write(span<float const>)`;
   - input level/gain and output volume;
   - 10-20 ms period; no user code on the audio thread.
   This is the foundation for a call: one clock instead of separate
   `Microphone` and `AudioPlayer` devices, lower latency and no drift between
   what is captured and what is played.
   Status: implemented in `tui++/Inc/tui++/audio/AudioDuplex.h`; device
   enumeration (item 2) is still open.
2. **Device enumeration** - `AudioDevice { name, is_default }`, lists for
   input and output, and a named `open()` form on `Microphone`, `AudioPlayer`
   and `AudioDuplex`. The name is both the label to show and the value `open()`
   accepts, so there is no separate opaque id. Calls rarely use the system
   default.
   Status: implemented in `tui++/Inc/tui++/audio/AudioDevice.h`; the voice app
   fills two ComboBoxes from the lists and opens the selected devices. The
   lists are a startup snapshot: a device plugged in later needs a restart.
3. **`Camera`** (video builds) - FFmpeg `libavdevice` or platform capture,
   producing `Image` frames with a timestamp. `ImageView::set_image` already
   displays local and remote frames; `VideoView` remains the file player.
   Status: implemented in `tui++/camera/Camera.h` under `TUI_ENABLE_CAMERA`,
   with the encoder in `tui++/camera/CameraRecorder.h`; `tui++video` drives
   both.

## Phase 2 - extension skeleton and Opus (implemented)

`OpusEncoder` and `OpusDecoder` wrap libopus; one encoder/decoder per stream,
not thread-safe. libopus is a hard requirement of the extension's CMake, so
neither type has `is_available()`: `is_valid()` reports a rejected argument or
a failed creation.

```cpp
enum class OpusApplication { VOICE, MUSIC, LOW_LATENCY };

class OpusEncoder {
public:
  // channels: 1 or 2; frame_samples at 48 kHz: 120/240/480/960/1920/2880.
  explicit OpusEncoder(int channels = 1, int frame_samples = 960,
                       OpusApplication application = OpusApplication::VOICE);
  ~OpusEncoder();

  bool is_valid() const;
  std::string get_error() const;
  int get_channels() const;
  int get_frame_samples() const;

  std::size_t encode(std::span<float const> pcm, std::span<std::byte> packet);

  void set_bitrate(int bits_per_second);   // clamped to 6000..510000
  int get_bitrate() const;
  void set_complexity(int complexity);     // clamped to 0..10
  void set_inband_fec(bool enabled);
  void set_packet_loss_percent(int percent); // clamped to 0..100
};

class OpusDecoder {
public:
  explicit OpusDecoder(int channels = 1, int frame_samples = 960);
  ~OpusDecoder();

  bool is_valid() const;
  std::string get_error() const;
  int get_channels() const;
  int get_frame_samples() const;

  // Empty packet -> packet loss concealment; decode_fec recovers the previous
  // frame from in-band FEC.
  std::size_t decode(std::span<std::byte const> packet,
                     std::span<float> pcm, bool decode_fec = false);
};
```

- 20 ms default (960 samples); 24 kbps mono voice, 64-128 kbps stereo music.
- `opus_encode_float` / `opus_decode_float`; canonical 48 kHz float in/out.
- Packet buffer at least 4000 bytes; a short non-empty buffer may still fit a
  one- or two-byte DTX packet, which the caller does not transmit.
- Tests: sine round trip (duration/RMS, not sample equality), PLC on an empty
  packet, FEC on a real packet, invalid frame sizes, bitrate/loss clamps.
- Implemented in `tui++chat/Inc/tui++/chat/Opus*.h` and `Src/Opus*.cpp`; the
  frame-size and channel predicates are private to `Src/OpusCommon.h`.

## Phase 3 - packets, jitter and LAN transport

One Opus frame per datagram; no audio fragmentation at a 1200-byte MTU.

```cpp
enum class VoicePacketFlags : std::uint16_t {
  NONE = 0,
  FEC = 1u << 0,
  DTX = 1u << 1,
};

struct VoicePacketHeader {
  std::uint32_t stream;     // random per call
  std::uint32_t sequence;   // per packet, wraps
  std::uint32_t timestamp;  // 48 kHz capture sample count, wraps at 24.8 h
  VoicePacketFlags flags;   // FEC / DTX
  std::uint16_t reserved;   // written as 0; ignored on parse
};
```

- Network byte order; 16-byte header, serialized field by field (the struct is
  never sent as memory). `write_voice_packet`/`parse_voice_packet` reject a
  datagram shorter than the header and never write a partial packet. A
  `static_assert` pins the in-memory header to the wire size.
- `AudioJitterBuffer` (implemented): insert by sequence, drop duplicates and
  late packets, drop a packet more than ten seconds ahead, anchor playout on
  the first packet after a 60 ms target (3 x 20 ms), emit a missing sequence
  as a lost frame with the expected sender timestamp so the decoder runs PLC,
  and keep the playout clock injected by the caller (`insert`/`read` take
  `now`). Sequence and timestamp arithmetic is modulo 2^32, so a wrap is
  handled like any other gap. A live `set_target_frames` shifts the running
  playout by the difference; `reset` re-anchors the next insert.
- Adaptive depth (implemented, off for a direct user, on in `VoiceSession`):
  after a one-second warm-up the buffer estimates arrival jitter from the
  smoothed transit-time difference, raises the target to cover twice the
  estimate, and lowers it one frame at a time once the estimate has stayed
  lower for two seconds. The target never falls below the constructor's
  target, and a burst during setup cannot delay the first frame.
- `VoiceTransport` (implemented) is the datagram seam: one peer, non-blocking
  `send`/`receive`. `UdpSocket` (implemented) is the LAN implementation with
  plain OS APIs (Winsock on Windows; the extension links `ws2_32`) and an
  automated loopback test.
- `VoiceSession` (implemented) references an open `AudioDuplex` and a
  `VoiceTransport`, encodes every complete captured frame at 24 kbps mono
  (64 kbps stereo), drains up to 32 datagrams per tick, locks the remote
  stream on the first accepted packet, and decodes every due jitter frame
  (PLC for a loss). `tick(now)` is driven by the app's 10 ms `Timer`, with the
  duplex's playback position as the clock.
- Remaining Phase 3 work: a manual two-process LAN call on real audio
  hardware.
- LAN app: `tui++chat/apps/tui++voice`, two instances with `--peer host:port`
  and `--port N`; no signaling server, no encryption. Plain UDP is for a
  trusted LAN only.

## Phase 4 - video chat

- Core `Camera` -> `Image` for the local preview; `ImageView::set_image` for
  the remote frame; `SplitPane` for local/remote layout. Sixel is the usable
  backend; the text backend is block-art fallback.
- The preview only needs a small frame: `Camera::set_preview_format(width,
  color_bits)` downscales and channel-masks what `latest()` returns while
  `read()` keeps the captured frame; `Camera::get_frame_age()` reports how
  stale the previewed frame is.
- Video codec and transport: use WebRTC/libdatachannel. Do not implement
  RTP/RTCP, fragmentation, keyframe requests or congestion control in
  `tui++`. A LAN-only VP8 demo would use libvpx in the extension/app.
- A/V sync: `AudioDuplex::get_frame_count()` is the master clock; timestamp
  camera/remote frames on the same steady clock; present a frame when its
  timestamp reaches the audio position; drop frames more than about 300 ms
  late (the rule `VideoView` already uses for files).
- Measure sixel repaint cost with `tui++perf`; 15-20 fps preview is
  realistic, 30 fps only with small frames and damage-limited repaints.

## Phase 5 - call processing and UI

- AEC / noise suppression / AGC: WebRTC Audio Processing or SpeexDSP as an
  optional extension dependency; headphones are the interim workaround.
- VAD/DTX: level threshold plus Opus DTX.
- Multiple participants: a mixer; a 1:1 call needs one decoder/stream.
- Chat UI: `MarkdownView` already renders `::: owner` / `::: assistant`
  transcript blocks; `List` for participants, `StatusBar` for call state,
  `Button`/`Menu` for controls. A new call-panel component must carry theme
  defaults, theme-file blocks and `test_Theme` coverage.
- Voice activity: core `SignalWave` keeps the level history and draws it as a
  growing sine trace: each sample extends the wave at
  `SignalWave.ScrollSpeed` dots per second (four by default, two text cells a
  second), and once it fills the strip the oldest dots scroll off. The
  `LIVE`/`MUTED`/`IDLE` colors are theme keys. It replaces the `LevelBar` in
  `tui++voice`; the recorder keeps the precise bar under the wave. The text
  delegate draws one row of braille dots, two samples per cell, with vertical
  runs joining them; the four dot rows cannot resolve a continuous amplitude,
  so each sample's level picks one of four spans (a flat line, then one more
  row per step) from the square root of the dB meter. `SignalWave.Style:
  CELLS` fills a cell band instead, for terminal fonts without braille. The
  sixel delegate draws a pixel line, three rows by default.
- Voice notes: core `Sound::save_wav` (miniaudio's WAV encoder) is a small
  follow-up to the recorder app.

## Tests and verification

- Extension tests run as their own regression pack (`tui++chat/tests`), not in
  the core `tui++tests` executable. The pack is built and run by the project:

  ```sh
  cmake -S tui++chat -B build-chat -G Ninja
  cmake --build build-chat --parallel 16
  ```

  The suite runs as a POST_BUILD step when the executable relinks; the manual
  handle is `cmake --build build-chat --target tui++chat-tests_regression`.
  The root `./build.sh` builds and runs the same pack, because the extension is
  part of the super-build behind `TUI_ENABLE_CHAT`.
- Covered now: packet round trip, network byte order, truncation and an empty
  DTX payload; Opus sine round trip (duration/RMS), PLC, FEC, clamps and
  rejected arguments; jitter ordering, duplicates, late and far-ahead drops,
  gaps, DTX, sequence wrap, a live target-depth change and the adaptive
  warm-up/raise/hold/lower behavior; the UDP loopback exchange;
  `VoiceSession`'s receive, stream lock, malformed-packet and PLC counters
  against a fake transport; `AudioDuplex`'s device-less defaults and clamps;
  device enumeration and a missing device name on all three audio types;
  `SignalWave`'s clamps, states and level history, the trace growth and scroll,
  the level-driven dot-row spans and the state colors, plus the `CELLS`
  fallback; the new theme keys and the text/sixel palette match.
- Still to cover: the manual call.
- Manual: two-process LAN voice call with headphones; microphone/speaker
  selection; camera preview; A/V drift over a several-minute call. The wave
  follows the voice and silence in both the call and the recorder, and turns
  amber while muted.

## Risks

- Opus state is lossy and stateful; a missing packet must still advance the
  decoder with PLC, and FEC only helps the packet after the loss.
- Plain UDP has no authentication or encryption; production needs WebRTC's
  DTLS-SRTP (or a VPN) and ICE/STUN/TURN. Do not ship the LAN path as an
  internet transport.
- WebRTC is a large dependency; keep it out of core and out of the first
  voice path.
- Device clocks and jitter buffers are the hard part of voice quality; one
  duplex clock fixes local capture/playback drift, not network jitter.
- The u32 packet timestamp wraps after 24.8 hours; the jitter buffer handles
  it with unsigned difference arithmetic, and the wire format must keep doing
  so if the field widens.
- The text signal wave needs a terminal font with the braille patterns
  (U+2800..U+28FF); the embedded DejaVu font has none, so
  `SignalWave.Style: CELLS` fills a five-row cell band as the fallback
  (`SignalWave.Height` sets its rows). A one-row braille grid has four dot
  rows, so the level reads as four steps; the level bar keeps the precise
  value. The trace is a level history, not a PCM waveform: at four dots a
  second a full strip holds about 40 seconds of speech. The sixel delegate is
  a pixel line. The sixel wave repaints its strip every 50 ms in the apps;
  measure a large strip before promising a higher rate.
- A stray datagram can claim the remote stream: the session locks on the first
  accepted packet's stream id, not on the sender address. A trusted LAN is the
  stated scope; filter by peer address before exposing the port.
- Video in a terminal is constrained by sixel bandwidth and repaint cost;
  measure before promising frame rates.
- AEC without a reference signal is not real AEC; use a library and test on
  real hardware.

## Open questions

- Does video chat use libdatachannel directly, or a thin adapter owned by the
  extension?
