# tui++chat - plan

`tui++chat` is a **standalone extension project**, not a subdirectory of the
root super-build. It depends on `tui++`; the core library never includes a
`tui++/chat/` header or links libopus, sockets, WebRTC or any other chat
dependency.

The first audio application, `tui++audio`, belongs to the core tree: recording
a short clip, playing it back and opening a file need no chat code. This
project starts when voice/video calls need compression, packet transport and
call orchestration.

## Status

The device-free half of the project is implemented: Phase 2 (the project
skeleton, `OpusEncoder`/`OpusDecoder`) and the packet/jitter part of Phase 3
(`VoicePacket`, `AudioJitterBuffer`), with the extension's own regression pack
in `tui++chat/tests`. The remaining Phase 1 items (`AudioDuplex`, device
enumeration) and the network half of Phase 3 (`UdpSocket`, `VoiceSession`) are
next. The project is still not part of the root super-build.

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
    OpusEncoder.h
    OpusDecoder.h
    VoicePacket.h
    AudioJitterBuffer.h
    UdpSocket.h          planned
    VoiceSession.h       planned
  Src/
    OpusCommon.h         private predicates shared by the Opus wrappers
    OpusEncoder.cpp
    OpusDecoder.cpp
    VoicePacket.cpp
    AudioJitterBuffer.cpp
    UdpSocket.cpp        planned
    VoiceSession.cpp     planned
  tests/
    CMakeLists.txt
    Src/
      main.cpp
      test_Opus.cpp
      test_VoicePacket.cpp
      test_AudioJitterBuffer.cpp
  apps/
    tui++voice/          planned
    tui++videochat/      optional later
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
   Status: not implemented; it lands with the remaining Phase 3 transport work.
2. **Device enumeration** - `AudioDevice { id, name, is_default }`, lists for
   input and output, and an `open(id)` form on the device types. Calls rarely
   use the system default.
   Status: not implemented; it follows `AudioDuplex`.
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
- Remaining Phase 3 work: adaptive target depth from the late/duplicate/lost
  counters; `UdpSocket` (non-blocking; bind, `send_to(host, port)`,
  `receive_from(host, port)`; `getaddrinfo`; Winsock initialized once on
  Windows; an automated loopback test); and `VoiceSession` (composes
  `AudioDuplex`, encoder, decoder, jitter buffer and a transport seam; a
  `tick()` pumps capture -> encode -> send and receive -> decode -> write; a
  10-20 ms timer drives it).
- LAN demo: two instances with `--peer host:port`; no signaling server, no
  encryption. Plain UDP is for a trusted LAN only.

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
- Covered now: packet round trip, network byte order, truncation and an empty
  DTX payload; Opus sine round trip (duration/RMS), PLC, FEC, clamps and
  rejected arguments; jitter ordering, duplicates, late and far-ahead drops,
  gaps, DTX, sequence wrap and a live target-depth change.
- Still to cover: `UdpSocket` loopback only, no external network;
  `VoiceSession` against a fake transport; core tests for `AudioDuplex`
  device-less behavior.
- Manual: two-process LAN voice call with headphones; microphone/speaker
  selection; camera preview; A/V drift over a several-minute call.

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
- The extension is not in the root super-build yet, so a core header change
  can break the chat build without breaking `./build.sh`.
- On Windows the test executable links the libopus import library unless the
  static archive is named explicitly, so `libopus-0.dll` must be on `PATH`.
- Video in a terminal is constrained by sixel bandwidth and repaint cost;
  measure before promising frame rates.
- AEC without a reference signal is not real AEC; use a library and test on
  real hardware.

## Open questions

- Should the first LAN demo live in `tui++chat/apps/` or stay out of the
  repository as a scratch program?
- Does video chat use libdatachannel directly, or a thin adapter owned by the
  extension?
- Is a standalone `tui++voice` app the right home for the first call, with
  `tui++audio` remaining the local recorder/player?
