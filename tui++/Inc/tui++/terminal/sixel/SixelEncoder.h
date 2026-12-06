#pragma once

#include <tui++/Rectangle.h>

#include <cstdint>
#include <string>
#include <vector>

namespace tui {

// Encodes an RGB image into a complete DEC sixel escape sequence.
//
// This class is the only place that knows about the sixel protocol: the DCS
// wrapper, raster attributes, band palettes and the sixel data itself.
// Renderers just hand over pixels and get back a string that can be written
// to the terminal.
class SixelEncoder {
public:
  // Encodes a width x height image. The pixels are tightly packed rows of
  // 24-bit RGB (8 bits per channel), `stride` pixels per row.
  //
  // The image is emitted as a single transparent (P2=1) sixel image. Its
  // palette is defined once before the first band (terminals keep one palette
  // per image, so redefining entries mid-image would recolor earlier bands);
  // each band is painted with one pass per color, most frequent first, each
  // pass drawing only the rows where that color occurs with a `$` carriage
  // return between the passes, so every pixel keeps its exact color, is
  // painted exactly once, and no column shifts.
  //
  // An image with at most 256 distinct colors keeps them all exactly. A
  // busier image is reduced by a median cut over 5-bit color buckets, so
  // flat UI colors (a white face, a gray header) stay separate palette
  // entries instead of collapsing into one coarse bucket.
  static std::string encode(const uint8_t *rgb, int width, int height, int stride);

  // As above, with error-diffusion dithering confined to `dither_regions`
  // (image rectangles in this image's own pixel coordinates). Pixels outside
  // them take the plain nearest palette entry, so text stays crisp while a
  // scaled photograph or gradient is smoothed.
  static std::string encode(const uint8_t *rgb, int width, int height, int stride, std::vector<Rectangle> const &dither_regions);
};

}
