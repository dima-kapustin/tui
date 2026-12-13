#pragma once

namespace tui {

// How an image is scaled into a destination rectangle.
enum class ImageScale {
  // Fills the rectangle exactly; the image's aspect ratio is not preserved.
  STRETCH,
  // The largest rectangle with the image's aspect ratio that fits inside.
  FIT,
  // FIT, but never larger than one image pixel per unit: a small image stays
  // at its own size, centered, instead of being enlarged.
  SCALE_DOWN,
  // The smallest rectangle with the image's aspect ratio that covers the
  // rectangle; the overflow is clipped by the Graphics clip rectangle.
  FILL
};

}
