# Camera performance tuning

`Camera` decodes on its own worker thread. Each frame publishes the preview
first and only then converts the full-resolution image that `read()` serves,
so a live view never waits for the recorder's 1080p conversion.

Call sites tune latency with two knobs and one reading:

- `set_preview_format(width, color_bits)` - `latest()` returns the frame
  scaled down to at most `width` pixels wide, with each RGB channel quantized
  to `color_bits` (1..8); `read()` keeps the captured size and precision, so
  a recording is unaffected. Width 0 with 8 bits keeps the captured frame.
  On a sixel terminal the preview is also the pixel payload: 640x360 at
  6 bits emits roughly 380 KB per frame (~40 ms to write on ConPTY),
  480x270 about 220 KB (~30 ms). At 2 bits the image holds at most 64
  colors, so the encoder keeps an exact palette and skips dithering.
- `get_frame_age()` - seconds since the previewed frame left the device.
  It is measured from the packet, so it includes decode and display lag.
  A growing value means the UI path, not the capture, is behind.
- Pull with `latest()`: it never blocks and returns the freshest preview.
  Compare the image pointer between ticks so a tick without a new frame
  costs no repaint. `read()` waits for the next full frame and is the
  recorder's path; a preview caller that uses it competes with the recorder
  and takes full-resolution frames.

`CameraRecorder` forwards the same knobs (`set_preview_format()` before
`start()`, `get_preview_age()` while recording) and always writes the
captured resolution.

Expected shape at 480x270/6 bits on the reference machine: the camera's
~15 fps is the cap; one preview costs about 4-5 ms of paint, 7 ms of sixel
encode and 30 ms of terminal write. Shrinking the preview or the color
depth cuts the write, not the camera rate.

Measure with `tui++video --preview W[:B] --log-events`: the `age:` lines
carry the frame age per tick; the `repaint:` lines carry region paint times
and emitted tile bytes.
