// Tests of the WCAG-style color utilities: relative luminance of black,
// white, gray and saturated colors, the dark/light boundary, the foreground
// choice, and the chrome pair derived from a reference surface.

#include <tui++/Color.h>
#include <tui++/Palette.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

namespace {

// The WCAG contrast ratio of two colors, 1 (identical) to 21 (black on white).
double contrast_ratio(Color const &a, Color const &b) {
  auto la = relative_luminance(a);
  auto lb = relative_luminance(b);
  auto lighter = std::max(la, lb);
  auto darker = std::min(la, lb);
  return (lighter + 0.05) / (darker + 0.05);
}

void test_luminance() {
  CHECK(relative_luminance(BLACK_COLOR) == 0.0);
  CHECK(std::abs(relative_luminance(WHITE_COLOR) - 1.0) < 1e-9);

  // Mid gray's relative luminance is about 0.216, not 0.5: the transfer
  // curve is applied before the channels are mixed.
  auto gray = relative_luminance(Color { 128, 128, 128 });
  CHECK(std::abs(gray - 0.2159) < 0.001);

  // A saturated blue is dark because its luminance weight is the smallest.
  auto blue = relative_luminance(LIGHT_BLUE_COLOR);
  CHECK(std::abs(blue - 0.0722) < 0.001);
}

void test_dark_boundary() {
  CHECK(is_dark(BLACK_COLOR));
  CHECK(not is_dark(WHITE_COLOR));
  CHECK(is_dark(Color { 128, 128, 128 }));
  CHECK(is_dark(LIGHT_BLUE_COLOR));

  // The boundary sits between these two grays: 187 has a relative luminance
  // just below 0.5, 188 just above it.
  CHECK(relative_luminance(Color { 187, 187, 187 }) < 0.5);
  CHECK(relative_luminance(Color { 188, 188, 188 }) >= 0.5);
  CHECK(is_dark(Color { 187, 187, 187 }));
  CHECK(not is_dark(Color { 188, 188, 188 }));
}

void test_contrasting_foreground() {
  CHECK(contrasting_foreground(BLACK_COLOR) == WHITE_COLOR);
  CHECK(contrasting_foreground(WHITE_COLOR) == BLACK_COLOR);
  CHECK(contrasting_foreground(Color { 128, 128, 128 }) == BLACK_COLOR);
  CHECK(contrasting_foreground(LIGHT_BLUE_COLOR) == WHITE_COLOR);

  // The chosen foreground is always the better of black and white.
  for (auto gray = 0; gray <= 255; gray += 15) {
    auto background = Color { gray, gray, gray };
    auto chosen = contrasting_foreground(background);
    auto other = chosen == BLACK_COLOR ? WHITE_COLOR : BLACK_COLOR;
    CHECK(contrast_ratio(chosen, background) >= contrast_ratio(other, background));
  }
}

void test_chrome_palette() {
  CHECK(palette::chrome_palette(BLACK_COLOR) == palette::DARK_CHROME);
  CHECK(palette::chrome_palette(Color { 30, 30, 30 }) == palette::DARK_CHROME);
  CHECK(palette::chrome_palette(WHITE_COLOR) == palette::LIGHT_CHROME);
  CHECK(palette::chrome_palette(Color { 240, 240, 240 }) == palette::LIGHT_CHROME);

  // Both pairs keep the foreground legible on their own background (WCAG AA
  // for normal text), whichever reference selected them.
  CHECK(contrast_ratio(palette::DARK_CHROME.foreground, palette::DARK_CHROME.background) >= 4.5);
  CHECK(contrast_ratio(palette::LIGHT_CHROME.foreground, palette::LIGHT_CHROME.background) >= 4.5);

  // The selected pair matches the reference's brightness.
  CHECK(is_dark(palette::chrome_palette(BLACK_COLOR).background));
  CHECK(not is_dark(palette::chrome_palette(WHITE_COLOR).background));
}

}

void test_Palette() {
  std::fprintf(stderr, "test_Palette: WCAG luminance, dark boundary and chrome pairs\n");
  test_luminance();
  test_dark_boundary();
  test_contrasting_foreground();
  test_chrome_palette();
  std::fprintf(stderr, "test_Palette: ok\n");
}
