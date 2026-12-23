#include <tui++/terminal/sixel/SixelScreen.h>
#include <tui++/terminal/sixel/SixelGraphics.h>
#include <tui++/terminal/sixel/SixelTheme.h>
#include <tui++/terminal/Terminal.h>

#include <tui++/Image.h>
#include <tui++/Window.h>

#include <tui++/terminal/sixel/SixelEncoder.h>

#include <tui++/lookandfeel/sixel/SixelLookAndFeel.h>
#include <tui++/TextMetrics.h>

#include <tui++/Font.h>

#include <tui++/util/log.h>

#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <memory>
#include <algorithm>
#include <utility>

using namespace std::string_view_literals;

namespace tui {

constexpr std::chrono::milliseconds WAIT_EVENT_TIMEOUT { 30 };

// The most events dispatched per event-loop iteration (see TextScreen's loop
// for why the batch is capped): a burst is dispatched together and the loop
// then repaints once, covering the whole batch.
constexpr int MAX_EVENTS_PER_TICK = 64;

SixelScreen::SixelScreen(bool display_taken_over) {
  // A screen built before the first takeover starts on a fresh alternate
  // buffer; one built to replace a running loop inherits its scroll state and
  // must reset the buffer once before its first image (see run_event_loop).
  this->buffer_reset = not display_taken_over;

  // The terminal reports its cell size in pixels (CSI 16 t). The pixel theme
  // sizes its font and menu insets from it, so query it before the theme.
  if (auto cell_size = terminal.query_cell_size()) {
    this->cell_width = std::max(4, cell_size->width);
    this->cell_height = std::max(4, cell_size->height);
  }

  // The displayed aspect of one cell over the reported one: a terminal that
  // scales its sixel cell to a different physical cell (Windows Terminal)
  // shows every framebuffer pixel stretched by this ratio of the aspects,
  // not by the aspect itself (the reported cell already shapes the grid).
  if (auto physical = terminal.query_physical_cell_size()) {
    auto const aspect = (double(physical->height) / double(this->cell_height)) / (double(physical->width) / double(this->cell_width));
    // A monospace cell is near 1:2; a measurement taken across panes or
    // without the expected terminal chrome lands far from that and is
    // ignored, leaving square units.
    if (aspect > 0.8 and aspect < 1.25) {
      this->unit_aspect = aspect;
    }
  }

  this->look_and_feel = std::make_shared<laf::SixelLookAndFeel>(Dimension { this->cell_width, this->cell_height }, this->unit_aspect);

  // The largest image the terminal will display (xterm's maxGraphicSize,
  // default 1000x1000): xterm silently truncates anything bigger, so every
  // flush tiles its dirty region to at most this size. Terminals without
  // the limit report nothing; xterm answers, or is identified via Device
  // Attributes and gets the default.
  this->max_graphic_size = terminal.query_graphics_geometry();

  this->default_background = terminal.query_default_colors().background;
  this->default_background_from_terminal = this->default_background.has_value();
  if (not this->default_background) {
    // No OSC 11 answer: the theme's empty-cell color, the system window color.
    this->default_background = laf::LookAndFeel::get<std::optional<Color>>("Screen.BackgroundColor");
  }

  auto size = terminal.get_size();
  // The last text row of the terminal is unusable for sixel: an image whose
  // bottom band lands on it advances the text cursor one row past the screen
  // and Windows Terminal scrolls the buffer (every resize then jumps and
  // every following image is drawn one row off). Keep the screen one row
  // short of the bottom; the frame laid out over it gets its border on all
  // four sides and nothing ever triggers the scroll.
  this->size = { size.width * this->cell_width, std::max(1, size.height - 1) * this->cell_height };
  resize_buffer();
}

SixelScreen::SixelScreen(Dimension cell_size, Dimension size, double unit_aspect) {
  this->buffer_reset = true;
  this->cell_width = std::max(4, cell_size.width);
  this->cell_height = std::max(4, cell_size.height);
  this->unit_aspect = std::clamp(unit_aspect, 0.25, 4.0);
  this->look_and_feel = std::make_shared<laf::SixelLookAndFeel>(Dimension { this->cell_width, this->cell_height }, this->unit_aspect);
  this->default_background = this->look_and_feel->get_theme()->get<std::optional<Color>>("Screen.BackgroundColor");
  this->size = { std::max(1, size.width), std::max(1, size.height) };
  resize_buffer();
}

void SixelScreen::theme_changed() {
  if (not this->default_background_from_terminal) {
    this->default_background = laf::LookAndFeel::get<std::optional<Color>>("Screen.BackgroundColor");
  }
}

std::shared_ptr<TextMetrics> SixelScreen::get_text_metrics() const {
  auto theme = std::static_pointer_cast<SixelTheme>(laf::LookAndFeel::get_current_theme());
  return theme->get_text_metrics();
}

std::shared_ptr<TextMetrics> SixelScreen::get_text_metrics(Font const &font) const {
  auto theme = std::static_pointer_cast<SixelTheme>(laf::LookAndFeel::get_current_theme());
  return std::make_shared<SixelTextMetrics>(font, theme->get_glyph_font());
}

SixelFont &SixelScreen::get_glyph_font() {
  auto theme = std::static_pointer_cast<SixelTheme>(laf::LookAndFeel::get_current_theme());
  return *theme->get_glyph_font();
}

void SixelScreen::resize_buffer() {
  auto const pixels = std::size_t(get_pixel_width()) * get_pixel_height();
  auto const background = this->screen_background();
  this->pixels.resize(pixels * 3);
  for (auto i = std::size_t { 0 }; i < pixels; ++i) {
    this->pixels[i * 3] = background.red();
    this->pixels[i * 3 + 1] = background.green();
    this->pixels[i * 3 + 2] = background.blue();
  }
  this->sent.assign(pixels * 3, 0);
  this->sent_valid.assign((pixels + 7) / 8, 0);
  // The caller repaints (and therefore re-dirties) whatever needs to be
  // emitted, so the cleared buffer must not itself mark the screen dirty:
  // an initial full-screen dirty rect would make the first flush encode the
  // unpainted tail below the content.
  this->dirty = { };
  this->has_dirty = false;
}

void SixelScreen::mark_dirty(Rectangle const &rect) {
  if (rect.empty()) {
    return;
  }
  // Pixels drawn while a repaint pass is open are covered by the pass's
  // region rects (the graphics are clipped to them), so this union is only
  // encoded by flush() -- the direct, non-pass path.
  this->dirty = this->has_dirty ? this->dirty | rect : rect;
  this->has_dirty = true;
}

void SixelScreen::move_cursor_to(int line, int column) {
  terminal << "\x1b["sv << line << ';' << column << 'H';
}

// Returns the byte mask of the sent_valid bits covering pixels [first, last)
// of one pixel row, or 0 when the span is empty. Bits beyond the row are not
// included, so a full span can be checked with a single masked load.
static uint8_t row_bit_mask(int first, int last) {
  if (first >= last) {
    return 0;
  }
  auto b0 = size_t(first) >> 3;
  auto b1 = (size_t(last) - 1) >> 3;
  if (b0 == b1) {
    auto lo = uint8_t(0xFFu << (size_t(first) & 7));
    auto hi = uint8_t(0xFFu >> (7 - ((size_t(last) - 1) & 7)));
    return uint8_t(lo & hi);
  }
  return 0xFF;
}

bool SixelScreen::sent_matches(Rectangle const &rect) const {
  if (rect.empty()) {
    return false;
  }
  auto pw = get_pixel_width();
  auto const *px = this->pixels.data() + (std::size_t(rect.y) * pw + rect.x) * 3;
  auto const *sn = this->sent.data() + (std::size_t(rect.y) * pw + rect.x) * 3;
  auto const *vl = this->sent_valid.data();
  for (auto y = rect.y; y < rect.bottom(); ++y, px += pw * 3, sn += pw * 3) {
    // The row's span may cut through its first and last validity bytes.
    auto bit0 = std::size_t(y) * pw + rect.x;
    auto bit1 = std::size_t(y) * pw + rect.right();
    auto b0 = bit0 >> 3;
    auto b1 = (bit1 - 1) >> 3;
    auto mask = row_bit_mask(rect.x, rect.right());
    if (b0 == b1) {
      if ((vl[b0] & mask) != mask) {
        return false;
      }
    } else {
      if ((vl[b0] & uint8_t(0xFFu << (rect.x & 7))) != uint8_t(0xFFu << (rect.x & 7)) or (vl[b1] & uint8_t(0xFFu >> (7 - ((rect.right() - 1) & 7)))) != uint8_t(0xFFu >> (7 - ((rect.right() - 1) & 7)))) {
        return false;
      }
      for (auto b = b0 + 1; b < b1; ++b) {
        if (vl[b] != 0xFF) {
          return false;
        }
      }
    }
    if (std::memcmp(px, sn, std::size_t(rect.width) * 3) != 0) {
      return false;
    }
  }
  return true;
}

void SixelScreen::store_sent(Rectangle const &rect) {
  auto pw = get_pixel_width();
  auto *px = this->pixels.data() + (std::size_t(rect.y) * pw + rect.x) * 3;
  auto *sn = this->sent.data() + (std::size_t(rect.y) * pw + rect.x) * 3;
  auto *vl = this->sent_valid.data();
  for (auto y = rect.y; y < rect.bottom(); ++y, px += pw * 3, sn += pw * 3) {
    std::memcpy(sn, px, std::size_t(rect.width) * 3);
    auto bit0 = std::size_t(y) * pw + rect.x;
    auto bit1 = std::size_t(y) * pw + rect.right();
    auto b0 = bit0 >> 3;
    auto b1 = (bit1 - 1) >> 3;
    if (b0 == b1) {
      vl[b0] |= row_bit_mask(rect.x, rect.right());
    } else {
      vl[b0] |= uint8_t(0xFFu << (rect.x & 7));
      for (auto b = b0 + 1; b < b1; ++b) {
        vl[b] = 0xFF;
      }
      vl[b1] |= uint8_t(0xFFu >> (7 - ((rect.right() - 1) & 7)));
    }
  }
}

void SixelScreen::fill_pixels(Rectangle const &rect, Color const &color) {
  auto left = std::max(rect.x, 0);
  auto top = std::max(rect.y, 0);
  auto right = std::min(rect.right(), get_pixel_width());
  auto bottom = std::min(rect.bottom(), get_pixel_height());
  if (left >= right or top >= bottom) {
    return;
  }

  for (auto y = top; y < bottom; ++y) {
    auto *row = this->pixels.data() + (y * get_pixel_width() + left) * 3;
    for (auto x = left; x < right; ++x) {
      *row++ = color.red();
      *row++ = color.green();
      *row++ = color.blue();
    }
  }

  mark_dirty({ left, top, right - left, bottom - top });
}

void SixelScreen::blend_pixels(Rectangle const &rect, Color const &color, double opacity) {
  auto left = std::max(rect.x, 0);
  auto top = std::max(rect.y, 0);
  auto right = std::min(rect.right(), get_pixel_width());
  auto bottom = std::min(rect.bottom(), get_pixel_height());
  if (left >= right or top >= bottom or opacity <= 0) {
    return;
  }
  opacity = std::min(opacity, 1.0);

  auto mix = [opacity](uint8_t from, uint8_t to) {
    return uint8_t(std::lround(from * (1 - opacity) + to * opacity));
  };
  for (auto y = top; y < bottom; ++y) {
    auto *row = this->pixels.data() + (y * get_pixel_width() + left) * 3;
    for (auto x = left; x < right; ++x) {
      *row++ = mix(*row, color.red());
      *row++ = mix(*row, color.green());
      *row++ = mix(*row, color.blue());
    }
  }

  mark_dirty({ left, top, right - left, bottom - top });
}

void SixelScreen::push_opacity(Rectangle const &rect, double opacity) {
  auto region = rect & Rectangle { 0, 0, get_pixel_width(), get_pixel_height() };
  OpacityGroup group { region, std::clamp(opacity, 0.0, 1.0), { } };
  if (region.empty() or group.opacity >= 1.0) {
    this->opacity_groups.push_back(std::move(group));
    return;
  }
  auto const pw = get_pixel_width();
  auto const row_bytes = std::size_t(region.width) * 3;
  group.snapshot.resize(row_bytes * std::size_t(region.height));
  for (auto y = 0; y < region.height; ++y) {
    auto const *row = this->pixels.data() + (std::size_t(region.y + y) * pw + region.x) * 3;
    std::copy_n(row, row_bytes, group.snapshot.data() + std::size_t(y) * row_bytes);
  }
  this->opacity_groups.push_back(std::move(group));
}

void SixelScreen::pop_opacity() {
  if (this->opacity_groups.empty()) {
    return;
  }
  auto group = std::move(this->opacity_groups.back());
  this->opacity_groups.pop_back();
  if (group.snapshot.empty() or group.opacity >= 1.0) {
    return;
  }

  auto const &rect = group.rect;
  auto const pw = get_pixel_width();
  auto const row_bytes = std::size_t(rect.width) * 3;
  auto const opacity = group.opacity;
  auto mix = [opacity](uint8_t from, uint8_t to) {
    return uint8_t(std::lround(from * (1 - opacity) + to * opacity));
  };
  for (auto y = 0; y < rect.height; ++y) {
    auto *row = this->pixels.data() + (std::size_t(rect.y + y) * pw + rect.x) * 3;
    auto const *saved = group.snapshot.data() + std::size_t(y) * row_bytes;
    if (opacity <= 0.0) {
      std::copy_n(saved, row_bytes, row);
      continue;
    }
    for (auto i = std::size_t { 0 }; i < row_bytes; ++i) {
      row[i] = mix(saved[i], row[i]);
    }
  }
  mark_dirty(rect);
}

void SixelScreen::blit_glyph(int x, int y, GlyphMask const &glyph, Color const &foreground, Rectangle const &clip) {
  auto left = std::max({ x + glyph.left, clip.x, 0 });
  auto top = std::max({ y + glyph.top, clip.y, 0 });
  auto right = std::min({ x + glyph.left + glyph.width, clip.right(), get_pixel_width() });
  auto bottom = std::min({ y + glyph.top + glyph.height, clip.bottom(), get_pixel_height() });
  if (left >= right or top >= bottom) {
    return;
  }

  auto blend = [](uint8_t from, uint8_t to, int coverage) {
    return uint8_t((int(from) * (255 - coverage) + int(to) * coverage + 127) / 255);
  };
  auto first = left - (x + glyph.left);
  for (auto py = top; py < bottom; ++py) {
    auto const *src = glyph.coverage.data() + std::size_t(py - (y + glyph.top)) * glyph.width + first;
    auto *p = this->pixels.data() + (std::size_t(py) * get_pixel_width() + left) * 3;
    for (auto px = left; px < right; ++px, ++src, p += 3) {
      auto coverage = *src;
      if (coverage == 0) {
        continue;
      }
      p[0] = blend(p[0], foreground.red(), coverage);
      p[1] = blend(p[1], foreground.green(), coverage);
      p[2] = blend(p[2], foreground.blue(), coverage);
    }
  }

  mark_dirty({ left, top, right - left, bottom - top });
}

void SixelScreen::blit_image(Image const &image, Rectangle const &dest, Rectangle const &clip) {
  if (dest.empty()) {
    return;
  }
  auto left = std::max({ dest.x, clip.x, 0 });
  auto top = std::max({ dest.y, clip.y, 0 });
  auto right = std::min({ dest.right(), clip.right(), get_pixel_width() });
  auto bottom = std::min({ dest.bottom(), clip.bottom(), get_pixel_height() });
  if (left >= right or top >= bottom) {
    return;
  }

  auto const src_width = image.get_width();
  auto const src_height = image.get_height();
  auto const *src = image.get_pixels().data();
  auto painted = false;

  auto blend = [](uint8_t from, uint8_t to, int alpha) {
    return uint8_t((int(from) * (255 - alpha) + int(to) * alpha + 127) / 255);
  };

  for (auto py = top; py < bottom; ++py) {
    // Pixel-centre sampling: a destination pixel's centre maps back into the
    // source, so an integer scale samples each source pixel's centre.
    auto sy = (py - dest.y + 0.5) * src_height / dest.height - 0.5;
    auto y0 = int(std::floor(sy));
    auto ty = sy - y0;
    auto ya = std::clamp(y0, 0, src_height - 1);
    auto yb = std::clamp(y0 + 1, 0, src_height - 1);
    auto *row = this->pixels.data() + (std::size_t(py) * get_pixel_width() + left) * 3;
    for (auto px = left; px < right; ++px, row += 3) {
      auto sx = (px - dest.x + 0.5) * src_width / dest.width - 0.5;
      auto x0 = int(std::floor(sx));
      auto tx = sx - x0;
      auto xa = std::clamp(x0, 0, src_width - 1);
      auto xb = std::clamp(x0 + 1, 0, src_width - 1);
      auto const *p00 = src + (std::size_t(ya) * src_width + xa) * 4;
      auto const *p10 = src + (std::size_t(ya) * src_width + xb) * 4;
      auto const *p01 = src + (std::size_t(yb) * src_width + xa) * 4;
      auto const *p11 = src + (std::size_t(yb) * src_width + xb) * 4;
      auto sample = [&](int channel) {
        auto a = (1 - tx) * p00[channel] + tx * p10[channel];
        auto b = (1 - tx) * p01[channel] + tx * p11[channel];
        return (1 - ty) * a + ty * b;
      };
      auto alpha = int(std::lround(sample(3)));
      if (alpha <= 0) {
        continue;
      }
      painted = true;
      for (auto channel = 0; channel < 3; ++channel) {
        auto value = uint8_t(std::lround(sample(channel)));
        row[channel] = alpha >= 255 ? value : blend(row[channel], value, alpha);
      }
    }
  }

  if (painted) {
    // The encoder dithers this rectangle and leaves the text outside it
    // crisp; the region is in screen pixels and is intersected per tile.
    this->image_regions.push_back(Rectangle { left, top, right - left, bottom - top });
    mark_dirty({ left, top, right - left, bottom - top });
  }
}

void SixelScreen::clear() {
  this->fill_pixels(Rectangle { 0, 0, get_pixel_width(), get_pixel_height() }, this->screen_background());
}

void SixelScreen::forget_terminal_content() {
  std::fill(this->sent_valid.begin(), this->sent_valid.end(), 0);
}

void SixelScreen::refresh() {
  // A full repaint covers every pending damaged region, so drop them; any
  // queued repaint invocation then becomes a no-op instead of repainting the
  // whole screen a second time.
  this->damaged_regions.clear();
  this->image_regions.clear();
  this->opacity_groups.clear();

  // A repaint starts from the cleared buffer: pixels the tree no longer
  // paints must go back to the default instead of keeping the old image (a
  // widget that moved, a layout that changed, a closed window). clear() also
  // marks the screen dirty, so the flush re-encodes whatever does not match
  // the mirror -- tiles that were already sent and are painted back
  // identically are still skipped.
  clear();

  auto g = SixelGraphics { *this };
  paint(g);
  flush();
}

void SixelScreen::on_window_removed(Rectangle const &area) {
  // The removed window's pixels were painted over the windows beneath it, so
  // after it is gone the repaint of those windows only overwrites the pixels
  // they draw. Reset the area to the empty (background) buffer state and drop
  // its sent bits before that repaint runs -- the flush then re-encodes
  // whatever the repaint leaves empty, erasing the window from the terminal
  // instead of leaving its stale pixels on screen.
  auto rect = area & Rectangle { 0, 0, get_pixel_width(), get_pixel_height() };
  if (rect.empty()) {
    return;
  }
  auto pw = get_pixel_width();
  auto const background = this->screen_background();
  for (auto y = rect.y; y < rect.bottom(); ++y) {
    auto *row = this->pixels.data() + (std::size_t(y) * pw + rect.x) * 3;
    for (auto x = 0; x < rect.width; ++x, row += 3) {
      row[0] = background.red();
      row[1] = background.green();
      row[2] = background.blue();
    }

    // The sent mirror still shows the removed window, so clear the valid
    // bits of the area: a flush must re-encode it even when the repaint
    // below paints nothing over it.
    auto bit0 = std::size_t(y) * pw + rect.x;
    auto bit1 = std::size_t(y) * pw + rect.right();
    auto b0 = bit0 >> 3;
    auto b1 = (bit1 - 1) >> 3;
    if (b0 == b1) {
      this->sent_valid[b0] &= uint8_t(~row_bit_mask(rect.x, rect.right()));
    } else {
      this->sent_valid[b0] &= uint8_t(~(0xFFu << (rect.x & 7)));
      for (auto b = b0 + 1; b < b1; ++b) {
        this->sent_valid[b] = 0;
      }
      this->sent_valid[b1] &= uint8_t(~(0xFFu >> (7 - ((rect.right() - 1) & 7))));
    }
  }
  mark_dirty(rect);
}

void SixelScreen::repaint_region(Rectangle const &rect) {
  // Paint whole cells: the damaged rect may be a line box or a glyph run, and
  // its cell margins are part of the pixels the terminal will be sent. Clearing
  // only the unaligned rect would leave a stale edge there (the grey line a
  // changed highlight leaves above the next row).
  auto region = cell_aligned(rect) & Rectangle { 0, 0, get_pixel_width(), get_pixel_height() };
  if (region.empty()) {
    return;
  }
  this->opacity_groups.clear();

  if (not this->in_repaint_pass) {
    this->image_regions.clear();
  }

  // The damaged region is repainted from scratch: reset its pixels to the
  // terminal background, as an empty text cell, so a component that moved or
  // shrank does not leave its old content in the pixels it no longer paints.
  // fill_pixels also marks the region dirty, so the flush re-encodes it even
  // where nothing was painted over the reset.
  fill_pixels(region, this->screen_background());

  // Paint the tree with a graphics clipped to the region: every draw is
  // clipped to it, so the pixels it changes lie inside the region rect.
  auto g = SixelGraphics { *this, region, 0, 0 };
  paint(g);

  if (this->in_repaint_pass) {
    // The repaint pass encodes every damaged rect together at its end, one
    // image per rect, with a single write and flush.
    add_pass_rect(region);
  } else {
    // No pass open (e.g. the screen's own immediate repaints): flush now.
    flush();
  }
}

void SixelScreen::repaint_pass_begin() {
  this->in_repaint_pass = true;
  this->pass_rects.clear();
  this->image_regions.clear();
}

void SixelScreen::repaint_pass_end() {
  this->in_repaint_pass = false;
  auto rects = std::exchange(this->pass_rects, { });
  // The pixels painted during the pass lie inside the recorded region rects
  // (each paint was clipped to its region), so the union accumulated by
  // mark_dirty is fully covered by them.
  this->dirty = { };
  this->has_dirty = false;
  write_images(rects);
}

void SixelScreen::add_pass_rect(Rectangle const &rect) {
  if (rect.empty()) {
    return;
  }

  auto area = [](Rectangle const &r) {
    return 1LL * r.width * r.height;
  };

  // Merge into the region whose union with the new rect grows least, but
  // only when the union stays cheap (same heuristic as Screen::add_damage);
  // otherwise keep the rects separate so two distant small repaints do not
  // become one tall image that re-encodes everything between them.
  constexpr size_t MAX_RECTS = 8;
  constexpr long long MERGE_ALLOWANCE = 2;

  auto best = this->pass_rects.size();
  auto best_area = std::numeric_limits<long long>::max();
  auto rect_area = area(rect);
  for (auto i = size_t { 0 }; i < this->pass_rects.size(); ++i) {
    auto merged = area(this->pass_rects[i] | rect);
    if (merged < best_area) {
      best_area = merged;
      best = i;
    }
  }

  auto can_merge = false;
  if (best < this->pass_rects.size()) {
    can_merge = best_area <= (rect_area + area(this->pass_rects[best])) * MERGE_ALLOWANCE;
  }

  if (can_merge) {
    this->pass_rects[best] |= rect;
  } else if (this->pass_rects.size() < MAX_RECTS) {
    this->pass_rects.emplace_back(rect);
  } else {
    // A pathological burst: bound the list by merging into the cheapest.
    this->pass_rects[best] |= rect;
  }
}

void SixelScreen::run_event_loop() {
  set_event_dispatching_thread();

  // A screen constructed after an earlier loop already took the display over
  // (a text-to-sixel switch) inherits a scrolled alternate buffer: cursor row
  // 1 is no longer the visible top row, so the first image -- and every
  // region repaint placed by cursor row -- would sit above the visible area
  // while the mouse reports viewport rows. Re-enter the alternate buffer once,
  // before the first image, to reset the scroll state.
  if (not this->buffer_reset) {
    this->buffer_reset = true;
    terminal << "\x1b[?1049l\x1b[?1049h"sv;
    terminal.flush();

    // The caller may have painted the frame while the loop was stopped (a
    // backend switch reattaches it before starting the loop). That image went
    // into the buffer just left, so the mirror no longer describes the display
    // and the fresh buffer must receive a full repaint; without this the
    // switch paints, clears the buffer, and leaves the screen black until the
    // next damage.
    forget_terminal_content();
    refresh();
  }

  // A shutdown stops this loop; a caller that stopped it to reload a theme
  // runs it again, so the new invocation starts with a clean stop flag.
  this->quit = false;

  // Coalesce repaint requests onto a frame clock (see TextScreen::run_event_loop).
  this->repaint_interval = std::chrono::milliseconds { 16 };

  while (not this->quit) {
    event_loop_iteration();
  }
}

void SixelScreen::run_modal_event_loop(const std::shared_ptr<Window> &modal_window) {
  // A modal dialog's nested pump (see Screen::run_modal_event_loop): the
  // running loop's setup is in place, so only the iteration runs, until the
  // dialog is gone.
  while (not this->quit and modal_window and modal_window->is_showing()) {
    event_loop_iteration();
  }
}

void SixelScreen::event_loop_iteration() {
  terminal.read_events();

  // The terminal screen owns the physical display and clears it when the
  // terminal is resized; detect the resize here and repaint the windows.
  // The last terminal row is excluded (see the constructor comment).
  auto ts = terminal.get_size();
  auto pixel_size = Dimension { ts.width * this->cell_width, std::max(1, ts.height - 1) * this->cell_height };
  if (pixel_size != this->size) {
    auto old_size = this->size;
    log_resize_ln("sixel screen " << this->size.width << 'x' << this->size.height << " px -> " << pixel_size.width << 'x' << pixel_size.height << " px");
    this->size = pixel_size;
    resize_buffer();

    // A maximized window and one that filled the old screen follow the
    // terminal; other windows keep the size the program gave them (see
    // TextScreen::resized). Popups keep their own size and position.
    {
      std::unique_lock lock(this->windows_mutex);
      log_resize_ln("screen resize: " << this->windows.size() << " top-level window(s) to " << pixel_size.width << 'x' << pixel_size.height);
      for (auto &&window : this->windows) {
        if (window->get_type() != WindowType::POPUP and (window->is_maximized() or window->get_size() == old_size)) {
          window->set_size(pixel_size);
        }
      }
    }

    // The terminal still displays the previous sixel image; erase it so a
    // smaller new image does not leave stale pixels around it.
    terminal << "\x1b[2J\x1b[1;1H"sv;
    terminal.flush();

    refresh();
  }

  // Dispatch a bounded batch of events. Repainting is not a side effect of
  // the loop: repaint() requests accumulate damaged regions and schedule a
  // single repaint (on the queue, or on the frame clock -- see
  // Screen::add_damage). The batch cap keeps a burst (or a self-reposting
  // timer) from starving the loop. The wait is shortened to the pending
  // repaint's due time and the next timer's, so an idle screen still paints
  // at its frame boundary and a due timer fires without waiting out the
  // timeout.
  auto wait = WAIT_EVENT_TIMEOUT;
  auto now = std::chrono::steady_clock::now();
  if (this->repaint_event_pending and this->repaint_due <= now + wait) {
    wait = std::chrono::duration_cast<std::chrono::milliseconds>(this->repaint_due - now);
    wait = std::max(wait, std::chrono::milliseconds::zero());
  }
  if (auto due = this->next_timer_due(); due and *due <= now + wait) {
    auto until = std::chrono::duration_cast<std::chrono::milliseconds>(*due - now);
    wait = std::max(until, std::chrono::milliseconds::zero());
  }
  auto event = this->event_queue.pop(wait);
  for (auto n = 0; event and n < MAX_EVENTS_PER_TICK; ++n) {
    dispatch_event(*event);
    event = this->event_queue.pop(std::chrono::milliseconds::zero());
  }

  // Fire the due timers (the caret blink, ...) and paint the frame once its
  // boundary is due: the same tail as the text screen's loop.
  run_timers_and_repaint();
}

std::unique_ptr<Graphics> SixelScreen::get_graphics() {
  return std::make_unique<SixelGraphics>(*this);
}

std::unique_ptr<Graphics> SixelScreen::get_graphics(Rectangle const &clip) {
  return std::make_unique<SixelGraphics>(*this, Rectangle { 0, 0, clip.width, clip.height }, clip.x, clip.y);
}

void SixelScreen::flush() {
  if (not this->has_dirty) {
    return;
  }
  auto rects = std::vector<Rectangle> { this->dirty };
  this->dirty = { };
  this->has_dirty = false;
  write_images(rects);
}

Rectangle SixelScreen::cell_aligned(Rectangle const &rect) const {
  auto left = rect.x / this->cell_width * this->cell_width;
  auto top = rect.y / this->cell_height * this->cell_height;
  auto right = std::min((rect.right() + this->cell_width - 1) / this->cell_width * this->cell_width, get_pixel_width());
  auto bottom = std::min((rect.bottom() + this->cell_height - 1) / this->cell_height * this->cell_height, get_pixel_height());
  return { left, top, std::max(0, right - left), std::max(0, bottom - top) };
}

void SixelScreen::write_images(std::vector<Rectangle> const &rects) {
  auto encode_t0 = std::chrono::steady_clock::now();
  std::string out;
  auto total_bytes = size_t { 0 };
  auto tile_regions = std::vector<Rectangle> { };

  for (auto const &dirty : rects) {
    // The sixel image is addressed in whole terminal cells, so align the
    // damaged rect to cell boundaries before encoding it.
    auto rect = cell_aligned(dirty);

    // After an image the terminal moves its text cursor to the lower-left
    // corner of the graphic: one row below the image's bottom band, at the
    // image's left column. There is no horizontal advance, so the right edge
    // needs no protection. The screen itself already excludes the terminal's
    // last row (see the constructor), so the bottom band of any image sits
    // above it and the vertical advance never leaves the screen: no buffer
    // scroll, and the frame border renders on all four sides.

    if (rect.empty()) {
      continue;
    }

    // The terminal silently truncates any image wider or taller than its
    // limit (xterm's maxGraphicSize, default 1000x1000); the first full draw
    // lost everything right of the limit to exactly this. Slice the damaged
    // rect into tiles no larger than the limit, each on the cell lattice so
    // every cursor position stays exact; adjacent tiles abut, so the seams
    // never show. Terminals without a limit (Windows Terminal) keep a single
    // image.
    auto tile_w = rect.width;
    auto tile_h = rect.height;
    if (this->max_graphic_size) {
      tile_w = std::max(this->cell_width, this->max_graphic_size->width / this->cell_width * this->cell_width);
      tile_h = std::max(this->cell_height, this->max_graphic_size->height / this->cell_height * this->cell_height);
    }

    for (auto ty = rect.y; ty < rect.bottom(); ty += tile_h) {
      auto th = std::min(tile_h, rect.bottom() - ty);
      for (auto tx = rect.x; tx < rect.right(); tx += tile_w) {
        auto tw = std::min(tile_w, rect.right() - tx);
        auto tile = Rectangle { tx, ty, tw, th };

        // No-op repaint: the terminal already displays these exact pixels, so
        // encoding and writing them again is pure cost (a no-op tick used to
        // stream the region every time). The mirror is only trusted where
        // pixels were actually sent.
        if (sent_matches(tile)) {
          ++this->skipped_tiles;
          continue;
        }
        ++this->emitted_tiles;

        tile_regions.clear();
        for (auto const &region : this->image_regions) {
          auto visible = region & tile;
          if (not visible.empty()) {
            tile_regions.push_back(Rectangle { visible.x - tile.x, visible.y - tile.y, visible.width, visible.height });
          }
        }
        auto data = SixelEncoder::encode(this->pixels.data() + (ty * get_pixel_width() + tx) * 3, tw, th, get_pixel_width(), tile_regions);
        total_bytes += data.size();

        // Move to the tile origin and emit its image. One combined write and
        // a single flush per frame keeps the ConPTY round-trips to a minimum;
        // the cursor is parked back at the top-left after the last tile so
        // the next flush is placed from a known position.
        out += "\x1b[";
        out += std::to_string(ty / this->cell_height + 1);
        out += ';';
        out += std::to_string(tx / this->cell_width + 1);
        out += 'H';
        out += data;
        store_sent(tile);
      }
    }
  }
  auto encode_t1 = std::chrono::steady_clock::now();
  this->last_encode_ms = std::chrono::duration<double, std::milli>(encode_t1 - encode_t0).count();

  log_repaint_ln(this->emitted_tiles << " tile(s) emitted, " << this->skipped_tiles << " skipped (" << total_bytes << " B)");
  this->skipped_tiles = 0;
  this->emitted_tiles = 0;

  if (out.empty()) {
    this->image_regions.clear();
    return;
  }

  out += "\x1b[1;1H";
  auto write_t0 = std::chrono::steady_clock::now();
  terminal << out;
  terminal.flush();
  auto write_t1 = std::chrono::steady_clock::now();
  this->last_write_ms = std::chrono::duration<double, std::milli>(write_t1 - write_t0).count();
  this->last_bytes = total_bytes;
  ++this->flush_count;
  this->image_regions.clear();
}

}
