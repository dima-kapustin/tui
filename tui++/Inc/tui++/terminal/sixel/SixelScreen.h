#pragma once

#include <array>
#include <memory>
#include <optional>
#include <vector>

#include <tui++/Color.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/terminal/sixel/SixelCell.h>
#include <tui++/terminal/sixel/SixelFont.h>

namespace tui {

class SixelGraphics;
class Image;

// A screen that rasterizes the component tree into a pixel framebuffer and
// outputs it using the DEC sixel graphics protocol. Its size (and therefore
// the component layout) is measured in pixels, one terminal cell being
// CELL_WIDTH x CELL_HEIGHT pixels.
class SixelScreen: public Screen {
  using base = Screen;

public:
  // Default rasterization size of one terminal cell, in pixels. The actual
  // cell size is queried from the terminal at construction (see
  // get_cell_width / get_cell_height) and these are only the fallback.
  constexpr static int CELL_WIDTH = SIXEL_CELL_WIDTH;
  constexpr static int CELL_HEIGHT = SIXEL_CELL_HEIGHT;

private:
  std::vector<uint8_t> pixels; // RGB, 3 bytes per pixel, row-major

  // Mirror of the pixels the terminal currently displays, with one valid bit
  // per pixel: a dirty rect whose pixels still equal the mirror was already
  // sent and can be skipped without re-encoding (no-op repaints -- same state
  // repainted by an event -- currently stream the whole region for nothing).
  std::vector<uint8_t> sent;
  std::vector<uint8_t> sent_valid; // 1 bit per pixel: 1 = the terminal shows it

  // Union of the pixels drawn outside a repaint pass (direct graphics
  // flushes, refresh); encoded by flush().
  Rectangle dirty;
  bool has_dirty = false;

  // Repaint-pass state: while a pass is open (Screen::repaint_damaged),
  // repaint_region() only records its rect and the pass end encodes each
  // rect as its own image in one write+flush. The rects are kept separate
  // on purpose: the union of two distant small rects would span (and
  // re-encode) everything between them, at ~10x the cost of the two images.
  bool in_repaint_pass = false;
  std::vector<Rectangle> pass_rects;

  // Image rectangles painted during the current repaint pass: the encoder
  // dithers these pixels and leaves text elsewhere crisp.
  std::vector<Rectangle> image_regions;

  std::shared_ptr<laf::LookAndFeel> look_and_feel;
  bool default_background_from_terminal = false;

  // The terminal's real cell size in pixels (CSI 16 t); falls back to
  // CELL_WIDTH / CELL_HEIGHT when the terminal does not answer.
  int cell_width = SIXEL_CELL_WIDTH;
  int cell_height = SIXEL_CELL_HEIGHT;

  // How one framebuffer pixel is displayed on screen: the physical height
  // over width it occupies (1.0 when the terminal shows sixel pixels square).
  // Windows Terminal maps its reported cell to the physical font cell, so its
  // units are stretched vertically by the ratio of the two cell aspects; the
  // raster font and circular shapes compensate with this value so glyphs and
  // circles keep their proportions.
  double unit_aspect = 1.0;

  // The color of a pixel no window paints: the terminal's own background, or
  // the theme's "Screen.BackgroundColor" when the terminal did not report it,
  // as an empty text cell shows.
  std::optional<Color> default_background;

  // The largest sixel image the terminal will display, in pixels (xterm's
  // maxGraphicSize, default 1000x1000; empty when the terminal has no such
  // limit, e.g. Windows Terminal). The terminal silently truncates any
  // larger image, so every flush slices its dirty region into tiles no
  // larger than this instead of shrinking the screen: the layout keeps the
  // full terminal area and nothing is ever cut off.
  std::optional<Dimension> max_graphic_size;

  // Timing of the last flush: how long the sixel encoding took, how long the
  // write to the terminal took, and how many bytes were emitted. Used by the
  // interactive editor's benchmark mode to locate the slow phase.
  double last_encode_ms = 0;
  double last_write_ms = 0;
  size_t last_bytes = 0;

  // How many images have been flushed since the screen was created.
  size_t flush_count = 0;

  // Per-flush diagnostics: how many of the dirty tiles were skipped as
  // unchanged (sent-buffer match) and how many were encoded and written.
  size_t skipped_tiles = 0;
  size_t emitted_tiles = 0;

  // One nested push_opacity() group: the pixels of `rect` as they were
  // before the group started (RGB, 3 bytes per pixel), mixed with the
  // framebuffer when the group ends.
  struct OpacityGroup {
    Rectangle rect;
    double opacity = 1.0;
    std::vector<uint8_t> snapshot;
  };

  std::vector<OpacityGroup> opacity_groups;

  // Whether the alternate buffer was reset for this screen (see
  // run_event_loop): a screen built to replace a running loop inherits a
  // possibly scrolled buffer; one built before the first takeover starts
  // fresh.
  bool buffer_reset = false;

private:
  void resize_buffer();
  void mark_dirty(Rectangle const &rect);

  Color screen_background() const {
    return this->default_background.value_or(Color { 0, 0, 0 });
  }

  // One turn of the event loop: reads the terminal's input, dispatches the
  // pending events, handles a resize and paints what the turn damaged.
  // run_event_loop and the nested modal pump share it, so both behave the
  // same way.
  void event_loop_iteration();

  // True when the terminal already displays exactly the pixels of `rect`
  // (every pixel marked sent, and the buffer equal to the mirror).
  bool sent_matches(Rectangle const &rect) const;

  // Records `rect` as displayed: copies the pixels into the sent mirror and
  // marks them valid.
  void store_sent(Rectangle const &rect);

  // Records one damaged rect of the open repaint pass, merging it into the
  // existing rects when the union stays cheap (see Screen::add_damage) and
  // bounding everything together once the list grows too long.
  void add_pass_rect(Rectangle const &rect);

  // Grows `rect` to whole terminal cells, clamped to the framebuffer. A cell is
  // the unit a sixel image is placed and encoded in: painting a smaller rect
  // leaves the cell's margins holding the previous content, which the encoded
  // tile then sends as if it were current.
  Rectangle cell_aligned(Rectangle const &rect) const;

  // Encodes each rect as one (possibly tiled) sixel image, placed by cursor
  // moves, and writes them all with a single flush. Clears the flush state.
  void write_images(std::vector<Rectangle> const &rects);

  void move_cursor_to(int line, int column);

  // Only the terminal starts the main loop (it takes the display over first;
  // see Screen::run_event_loop). The modal pump below stays public.
  void run_event_loop() override;

public:
  SixelScreen(bool display_taken_over = false);

  // Builds an off-screen screen of `size` pixels with the given `cell_size`,
  // unit aspect and theme, without querying the terminal (for probes and
  // tests driving Graphics directly).
  SixelScreen(Dimension cell_size, Dimension size, double unit_aspect = 1.0);

  virtual void run_modal_event_loop(const std::shared_ptr<Window> &modal_window) override;

  virtual std::unique_ptr<Graphics> get_graphics() override;
  virtual std::unique_ptr<Graphics> get_graphics(Rectangle const &clip) override;

  virtual std::shared_ptr<laf::LookAndFeel> get_look_and_feel() const override {
    return this->look_and_feel;
  }

  // Updates the terminal default background after a theme install; the
  // installed theme carries its own raster font and metrics.
  virtual void theme_changed() override;

  virtual std::shared_ptr<TextMetrics> get_text_metrics() const override;
  virtual std::shared_ptr<TextMetrics> get_text_metrics(Font const &font) const override;

  SixelFont &get_glyph_font();

  virtual void refresh() override;

  // Drops the sent mirror, so the refresh that follows the takeover encodes
  // every pixel instead of skipping tiles that equal the stale mirror.
  virtual void forget_terminal_content() override;

  // Drops the removed windows' pixels from the framebuffer: their content was
  // painted over the windows beneath them, so the repaint of those windows
  // only overwrites the pixels they draw. Resetting the area to the cleared
  // state and invalidating its sent bits lets the following flush re-encode
  // it (see Screen::on_window_removed).
  virtual void on_window_removed(Rectangle const &area) override;

  // Repaints only `rect` (screen coordinates): paints the component tree with
  // a graphics clipped to the region. The pixels it touches are flushed at
  // the end of the repaint pass (one combined write), or immediately when no
  // pass is open.
  virtual void repaint_region(Rectangle const &rect) override;

  virtual void repaint_pass_begin() override;
  virtual void repaint_pass_end() override;

  // The mouse is reported by the terminal in text cells; this screen lays
  // components out in pixels. The point is the centre of the reported cell
  // (the click can be anywhere inside it, and the top-left corner would bias
  // every hit toward the cell above and to the left); window lookup and the
  // window dispatcher expand it back to the whole cell for hit-testing, so a
  // window or widget that straddles two cells is reachable from either of them.
  virtual Point convert_mouse_point(int x, int y) const override {
    return { x * this->cell_width + this->cell_width / 2, y * this->cell_height + this->cell_height / 2 };
  }

  // One reported mouse cell in pixels: the pixel layout's boxes are not
  // cell-aligned (margins, borders and shadows are pixel-sized), so a hit
  // test must accept the whole cell the pointer was reported in.
  virtual Dimension get_mouse_cell_size() const override {
    return { this->cell_width, this->cell_height };
  }

  virtual double get_unit_aspect_ratio() const override {
    return this->unit_aspect;
  }

  int get_pixel_width() const {
    return this->size.width;
  }

  int get_pixel_height() const {
    return this->size.height;
  }

  // The terminal's real cell size in pixels (falls back to the defaults).
  int get_cell_width() const {
    return this->cell_width;
  }

  int get_cell_height() const {
    return this->cell_height;
  }

  std::optional<Dimension> get_max_graphic_size() const {
    return this->max_graphic_size;
  }

  double get_last_encode_ms() const {
    return this->last_encode_ms;
  }

  double get_last_write_ms() const {
    return this->last_write_ms;
  }

  size_t get_last_bytes() const {
    return this->last_bytes;
  }

  size_t get_flush_count() const {
    return this->flush_count;
  }

  // TEMPORARY probe accessor: raw RGB framebuffer for pixel-level debugging.
  const uint8_t* debug_pixels() const {
    return this->pixels.data();
  }

  void fill_pixels(Rectangle const &rect, Color const &color);

  // Shifts the colors of every pixel of `rect` towards `color` by `opacity`:
  // the pixels keep their content and only darken (or lighten, with a light
  // color). The primitive drop shadows are painted with (see
  // SixelGraphics::blend_rect); unlike fill_pixels, which replaces the
  // content, what is already in the framebuffer stays visible.
  void blend_pixels(Rectangle const &rect, Color const &color, double opacity);

  // Starts a compositing group over `rect`: saves the pixels the group will
  // paint over. An empty rect or an opacity of 1 still pushes a snapshot-less
  // entry so push and pop always pair (see SixelGraphics::push_opacity).
  void push_opacity(Rectangle const &rect, double opacity);

  // Ends the innermost group, mixing its saved pixels with the framebuffer.
  void pop_opacity();

  // Composites a glyph mask at pixel (x, y): every covered pixel inside `clip`
  // is blended towards `foreground` by its coverage, over what the framebuffer
  // already holds. The caller fills the cell's background first when it wants
  // one. A glyph box that straddles the clip's edge must not write the part
  // outside it: a repaint region would leak its text into the rows above a
  // damage band.
  void blit_glyph(int x, int y, GlyphMask const &glyph, Color const &foreground, Rectangle const &clip);

  // Scales `image` over the whole of `dest` with bilinear sampling and
  // composites every sample over the framebuffer by its alpha.
  //
  //   - Only the part of `dest` inside `clip` and the framebuffer is written
  //     and marked dirty; clipping never changes the scale, because the image
  //     maps over the full destination.
  void blit_image(Image const &image, Rectangle const &dest, Rectangle const &clip);

  void clear();
  void flush();
};

}
