#include <tui++/ColorChooser.h>

#include <tui++/ComboBox.h>
#include <tui++/Dialog.h>
#include <tui++/FlowLayout.h>
#include <tui++/Frame.h>
#include <tui++/Graphics.h>
#include <tui++/Image.h>
#include <tui++/Palette.h>
#include <tui++/Panel.h>
#include <tui++/Popup.h>
#include <tui++/ScrollPane.h>
#include <tui++/Scrollable.h>
#include <tui++/Screen.h>
#include <tui++/Slider.h>
#include <tui++/Symbols.h>
#include <tui++/TextField.h>
#include <tui++/TextMetrics.h>
#include <tui++/Viewport.h>
#include <tui++/Window.h>

#include <tui++/BorderLayout.h>
#include <tui++/ColumnLayout.h>
#include <tui++/border/EmptyBorder.h>

#include <tui++/Char.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>

#include <tui++/lookandfeel/ColorChooserUI.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string_view>
#include <utility>

namespace tui {

namespace {

// The content column's width in cells: eight 2-cell swatches and the seven
// gaps between them, with the flow layout's two outer gaps on top.
constexpr auto COLUMN_CELLS = 25;

// The swatch grid fits this many 2-cell swatches in one COLUMN_CELLS row.
constexpr auto SWATCHES_PER_ROW = 8;

// A normal palette scales its swatches up to this factor when the pane is
// wider and taller than the packed column; dense palettes keep their table.
constexpr auto MAX_SWATCH_SCALE = 4;

// A dense (256-entry) palette uses sixteen columns that share the viewport
// width, and the palette pane holds this many rows at most, with a scroll
// pane. A dialog adds a caption and a button row around the pane; the
// palette height leaves room for them so the whole pane stays on the screen.
constexpr auto DENSE_SWATCHES_PER_ROW = 16;
constexpr auto VISIBLE_PALETTE_ROWS = 8;
constexpr auto DIALOG_CHROME_ROWS = 5;

// Parses one R/G/B field into `value`, clamped to 0..255. A field that is
// empty or not a whole number is invalid, so get_color falls back to the last
// valid color while the user is still typing.
bool parse_channel(std::string const &text, int &value) {
  auto first = text.data();
  auto last = first + text.size();
  auto parsed = std::from_chars(first, last, value);
  if (parsed.ec != std::errc { } or parsed.ptr != last) {
    return false;
  }
  value = std::clamp(value, 0, 255);
  return true;
}

int hex_digit(char c) {
  if (c >= '0' and c <= '9') {
    return c - '0';
  } else if (c >= 'a' and c <= 'f') {
    return c - 'a' + 10;
  } else if (c >= 'A' and c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

// Parses #RRGGBB or the short #RGB form (the leading # is optional) into
// `color`. The short form repeats each digit, so #F0A means #FF00AA.
bool parse_hex(std::string_view text, Color &color) {
  if (not text.empty() and text.front() == '#') {
    text.remove_prefix(1);
  }
  if (text.size() != 3 and text.size() != 6) {
    return false;
  }

  int digits[6];
  for (auto i = 0U; i != text.size(); ++i) {
    digits[i] = hex_digit(text[i]);
    if (digits[i] < 0) {
      return false;
    }
  }
  if (text.size() == 3) {
    color = Color { digits[0] * 17, digits[1] * 17, digits[2] * 17 };
  } else {
    color = Color { digits[0] * 16 + digits[1], digits[2] * 16 + digits[3], digits[4] * 16 + digits[5] };
  }
  return true;
}

std::string format_hex(Color const &color) {
  char text[8];
  std::snprintf(text, sizeof(text), "#%02X%02X%02X", int(color.red()), int(color.green()), int(color.blue()));
  return text;
}

// Pins a fixed-size child (a letter label, a number field, the hex field) to
// its preferred size: the row keeps the child at that width, and the aligned
// cross axis reads the minimum to keep the full line height instead of half
// the maximum.
void lock_size(std::shared_ptr<Component> const &c) {
  auto size = c->get_preferred_size();
  c->set_minimum_size(size);
  c->set_maximum_size(size);
}

std::vector<ColorPalette> default_palettes() {
  auto ansi = ColorPalette { "ANSI 16", std::vector<Color>(palette::ANSI16.begin(), palette::ANSI16.end()) };
  auto xterm16 = ColorPalette { "xterm 16", std::vector<Color>(palette::ANSI16_XTERM.begin(), palette::ANSI16_XTERM.end()) };
  auto windows16 = ColorPalette { "Windows 16", std::vector<Color>(palette::ANSI16_CAMPBELL.begin(), palette::ANSI16_CAMPBELL.end()) };
  auto linux16 = ColorPalette { "Linux 16", std::vector<Color>(palette::ANSI16_LINUX.begin(), palette::ANSI16_LINUX.end()) };
  auto xterm88 = ColorPalette { "xterm 88", std::vector<Color>(palette::XTERM88.begin(), palette::XTERM88.end()), ColorPalette::Type::DENSE };
  auto xterm = ColorPalette { "xterm 256", std::vector<Color>(palette::XTERM256.begin(), palette::XTERM256.end()), ColorPalette::Type::DENSE };
  auto true_color = ColorPalette { "True Color", { }, ColorPalette::Type::TRUE_COLOR };
  auto pastel = ColorPalette { "Pastel", {
    Color { 255, 179, 186 }, Color { 255, 223, 186 }, Color { 255, 255, 186 }, Color { 186, 255, 201 },
    Color { 186, 225, 255 }, Color { 224, 186, 255 }, Color { 255, 186, 224 }, Color { 230, 230, 230 },
    Color { 255, 138, 128 }, Color { 255, 204, 102 }, Color { 236, 255, 128 }, Color { 128, 255, 153 },
    Color { 128, 212, 255 }, Color { 196, 153, 255 }, Color { 255, 153, 204 }, Color { 200, 200, 200 },
  } };
  auto grayscale = ColorPalette { "Grayscale", { } };
  for (auto i = 0; i != 16; ++i) {
    auto level = i * 17;
    grayscale.colors.emplace_back(level, level, level);
  }
  return { std::move(ansi), std::move(xterm16), std::move(windows16), std::move(linux16),
           std::move(xterm88), std::move(xterm), std::move(true_color), std::move(pastel), std::move(grayscale) };
}

// Closes the chooser's popup when Escape or a press outside of it arrives
// while it is up. The screen-level listener exists only for the popup's pump.
class PopupDismissObserver final: public EventListener<Event> {
  std::weak_ptr<Window> window;
  // The palette combo's dropdown is a popup window of its own, owned by the
  // chooser's window; Escape must dismiss that dropdown, not the chooser under
  // it.
  std::weak_ptr<ComboBox> nested_popup;

public:
  PopupDismissObserver(std::weak_ptr<Window> const &window, std::weak_ptr<ComboBox> const &nested_popup) :
      window(window), nested_popup(nested_popup) {
  }

  void event_dispatched(Event &e) override {
    auto window = this->window.lock();
    if (not window or not window->is_showing()) {
      return;
    }
    if (e.id == KeyEvent::KEY_PRESSED and static_cast<KeyEvent &>(e).get_key_code() == KeyEvent::VK_ESCAPE) {
      if (auto combo = this->nested_popup.lock(); combo and combo->is_popup_visible()) {
        return;
      }
      window->set_visible(false);
      e.consume();
    } else if (e.id == MousePressEvent::MOUSE_PRESSED) {
      if (auto source = std::dynamic_pointer_cast<Component>(e.source)) {
        for (auto current = source->get_containing_window(); current; current = current->get_owner()) {
          if (current == window) {
            return;
          }
        }
      }
      window->set_visible(false);
    }
  }
};

}

// A solid color cell one line tall. The grid sizes its width: a fixed number
// of cells in the normal grid, a share of the viewport in the dense one (the
// preview swatch gets a larger preferred size from the chooser). A press
// reports the swatch's color; a double click reports it as accepted, which
// closes a host dialog or popup.
class ColorSwatch: public Component {
  class UI final: public laf::ComponentUI {
    ColorSwatch *swatch = nullptr;
    MousePressedListener mouse_pressed_listener;
    MouseClickedListener mouse_clicked_listener;

    void mouse_pressed(MousePressEvent &e) {
      if (this->swatch and e.id == MousePressEvent::MOUSE_PRESSED) {
        this->swatch->on_press(this->swatch->color, false);
        e.consume();
      }
    }

    void mouse_clicked(MouseClickEvent &e) {
      if (not this->swatch) {
        return;
      }
      if (e.click_count >= 2) {
        this->swatch->on_press(this->swatch->color, true);
      }
      e.consume();
    }

  public:
    void install_ui(std::shared_ptr<Component> const &c) override {
      this->swatch = static_cast<ColorSwatch *>(c.get());
      auto weak_component = std::weak_ptr<Component> { c };
      this->mouse_pressed_listener = forward_to_ui<UI>(weak_component, &UI::mouse_pressed);
      this->mouse_clicked_listener = forward_to_ui<UI>(weak_component, &UI::mouse_clicked);
      c->add_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
      c->add_listener(MouseClickEvent::MOUSE_CLICKED, this->mouse_clicked_listener);
    }

    void uninstall_ui(std::shared_ptr<Component> const &c) override {
      c->remove_listener(MouseClickEvent::MOUSE_CLICKED, this->mouse_clicked_listener);
      c->remove_listener(MousePressEvent::MOUSE_PRESSED, this->mouse_pressed_listener);
      this->swatch = nullptr;
    }

  protected:
    void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override {
      auto const &swatch = static_cast<ColorSwatch const &>(*c);
      g.set_background_color(swatch.color);
      g.fill_rect(0, 0, swatch.get_width(), swatch.get_height());
    }
  };

  Color color;
  int columns;
  std::function<void(Color, bool)> on_press;

public:
  void set_color(Color const &color) {
    if (this->color != color) {
      this->color = color;
      repaint();
    }
  }

protected:
  ColorSwatch(Color color, int columns, std::function<void(Color, bool)> on_press) :
      color(color), columns(columns), on_press(std::move(on_press)) {
  }

  std::shared_ptr<laf::ComponentUI> create_ui() override {
    return std::make_shared<UI>();
  }

  // set_focusable and enable_events resolve shared_from_this (the focus map,
  // the containing window), which only works after make_component took
  // ownership: init runs then.
  void init() override {
    Component::init();
    auto metrics = screen.get_text_metrics();
    auto cell = metrics->get_char_width(char32_t('M'));
    set_preferred_size(Dimension { columns * cell, metrics->get_line_height() });
    set_focusable(false);
    enable_events(EventType::MOUSE_PRESS | EventType::MOUSE_CLICK);
  }

  template<typename T, typename ... Args>
  requires (is_component_v<T>)
  friend auto make_component(Args&&...);
};

// The true-color palette: red across, green up, blue from the current color.
// A press or drag picks the red and green of the point; a circle in the
// inverse of the point's color marks the current color. The gradient is an
// image drawn with draw_image, so the text backend paints it as block art and
// the pixel backend as pixels.
class ColorPlane: public ComponentExtension<Component, ChangeEvent> {
  using base = ComponentExtension<Component, ChangeEvent>;

  class UI final: public laf::ComponentUI {
    // The drags and the release that follow a press on the plane, delivered
    // through the screen because a Component does not receive MOUSE_DRAG itself
    // (see WindowMouseEventDispatcher).
    class DragObserver final: public EventListener<Event>, public std::enable_shared_from_this<DragObserver> {
      std::weak_ptr<ColorPlane> plane;

    public:
      explicit DragObserver(std::weak_ptr<ColorPlane> const &plane) :
          plane(plane) {
      }

      void event_dispatched(Event &e) override {
        auto plane = this->plane.lock();
        if (not plane) {
          screen.remove_listener(shared_from_this());
          return;
        }
        auto ui = std::static_pointer_cast<UI>(plane->get_component_ui());
        if (not ui) {
          return;
        }
        auto from_plane = std::dynamic_pointer_cast<Component>(e.source) == plane;
        if (e.id == MouseDragEvent::MOUSE_DRAGGED and from_plane) {
          auto &mouse = static_cast<MouseDragEvent&>(e);
          plane->drag_to(mouse.x, mouse.y);
        } else if (e.id == MousePressEvent::MOUSE_RELEASED and from_plane) {
          ui->unregister_drag_observer();
        }
      }
    };

    ColorPlane *plane = nullptr;
    MousePressedListener mouse_pressed_listener;
    mutable std::shared_ptr<Image> image;
    mutable int image_blue = -1;
    std::shared_ptr<DragObserver> drag_observer;

    void ensure_image(int width, int height) const {
      auto color = this->plane->get_color();
      auto image_width = std::clamp(width, 2, 256);
      auto image_height = std::clamp(height, 2, 256);
      if (this->image and this->image->get_width() == image_width and this->image->get_height() == image_height and this->image_blue == color.blue()) {
        return;
      }
      auto pixels = std::vector<std::uint8_t>(std::size_t(image_width) * image_height * 4);
      for (auto y = 0; y < image_height; ++y) {
        auto green = std::uint8_t(255 - y * 255 / (image_height - 1));
        for (auto x = 0; x < image_width; ++x) {
          auto red = std::uint8_t(x * 255 / (image_width - 1));
          auto *pixel = pixels.data() + (std::size_t(y) * image_width + x) * 4;
          pixel[0] = red;
          pixel[1] = green;
          pixel[2] = color.blue();
          pixel[3] = 255;
        }
      }
      this->image = Image::from_rgba(image_width, image_height, std::move(pixels));
      this->image_blue = color.blue();
    }

    void mouse_pressed(MousePressEvent &e) {
      if (not this->plane) {
        return;
      }
      if (e.id == MousePressEvent::MOUSE_PRESSED) {
        this->plane->drag_to(e.x, e.y);
        this->register_drag_observer();
      } else {
        this->unregister_drag_observer();
      }
      e.consume();
    }

    void register_drag_observer() {
      if (this->plane and not this->drag_observer) {
        this->drag_observer = std::make_shared<DragObserver>(std::weak_ptr<ColorPlane> { std::static_pointer_cast<ColorPlane>(this->plane->shared_from_this()) });
        screen.add_listener(EventType::MOUSE_DRAG | EventType::MOUSE_PRESS, this->drag_observer);
      }
    }

    void unregister_drag_observer() {
      if (this->drag_observer) {
        screen.remove_listener(this->drag_observer);
        this->drag_observer.reset();
      }
    }

  public:
    ~UI() override {
      this->unregister_drag_observer();
    }

    void install_ui(std::shared_ptr<Component> const &c) override {
      this->plane = static_cast<ColorPlane *>(c.get());
      this->plane->set_opaque(true);
      this->mouse_pressed_listener = forward_to_ui<UI>(std::weak_ptr<Component> { c }, &UI::mouse_pressed);
      c->add_listener(this->mouse_pressed_listener);
    }

    void uninstall_ui(std::shared_ptr<Component> const &c) override {
      c->remove_listener(this->mouse_pressed_listener);
      this->unregister_drag_observer();
      this->plane = nullptr;
    }

  protected:
    void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override {
      auto const &plane = static_cast<ColorPlane const &>(*c);
      auto width = plane.get_width();
      auto height = plane.get_height();
      if (width <= 0 or height <= 0) {
        return;
      }
      this->ensure_image(width, height);
      if (this->image) {
        g.draw_image(*this->image, 0, 0, width, height);
      } else {
        g.set_background_color(plane.get_color());
        g.fill_rect(0, 0, width, height);
      }

      auto color = plane.get_color();
      auto x = int(color.red()) * (width - 1) / 255;
      auto y = (255 - int(color.green())) * (height - 1) / 255;
      auto point = Color {
          std::uint8_t(x * 255 / std::max(1, width - 1)),
          std::uint8_t(255 - y * 255 / std::max(1, height - 1)),
          color.blue() };
      auto inverse = Color { std::uint8_t(255 - point.red()), std::uint8_t(255 - point.green()), std::uint8_t(255 - point.blue()) };
      // The exact inverse of mid-gray is mid-gray; a contrasting face keeps the
      // marker visible there.
      if (std::abs(relative_luminance(inverse) - relative_luminance(point)) < 0.1) {
        inverse = contrasting_foreground(point);
      }
      g.set_background_color(point);
      g.set_foreground_color(inverse);
      g.draw_char(Symbols::CIRCLE_BLACK, x, y);
    }
  };

  Color color { 255, 255, 255 };

public:
  Color get_color() const {
    return this->color;
  }

  void set_color(Color const &value) {
    if (this->color != value) {
      this->color = value;
      this->repaint();
    }
  }

  // Picks the red/green at the local point, keeping the blue. Called by the
  // press listener and by the screen drag observer while the pointer moves.
  void drag_to(int x, int y) {
    auto width = std::max(1, get_width());
    auto height = std::max(1, get_height());
    auto red = std::clamp(x, 0, width - 1) * 255 / std::max(1, width - 1);
    auto green = 255 - std::clamp(y, 0, height - 1) * 255 / std::max(1, height - 1);
    auto picked = Color { std::uint8_t(red), std::uint8_t(green), this->color.blue() };
    if (picked != this->color) {
      this->color = picked;
      this->repaint();
      this->fire_event<ChangeEvent>(shared_from_this());
    }
  }

protected:
  ColorPlane() = default;

  std::shared_ptr<laf::ComponentUI> create_ui() override {
    return std::make_shared<UI>();
  }

  void init() override {
    base::init();
    set_focusable(false);
    // The window dispatcher retargets MOUSE_DRAG to the press target only
    // when the target enables it; the drags themselves arrive through the
    // screen observer registered on press.
    enable_events(EventType::MOUSE_DRAG);
  }

private:
  template<typename T, typename ... Args>
  requires (is_component_v<T>)
  friend auto make_component(Args&&...);
};

// The swatch grid lays its cells out itself: a normal palette shows 2-cell
// swatches with one-cell gaps and scales them up, by whole factors, to use the
// pane's width and height; a dense palette splits the viewport width into
// sixteen columns, so the palette stretches with the pane instead of leaving
// margins around fixed one-cell swatches. A grid shorter than the viewport is
// centred in it (the palette pane keeps one height for every palette, so a
// short palette would otherwise sit at the top of an empty area); a taller
// grid scrolls.
class SwatchGrid: public Panel, public Scrollable {
  bool dense = false;
  int visible_rows = 0;

public:
  void set_dense(bool dense) {
    if (this->dense != dense) {
      this->dense = dense;
      invalidate();
    }
  }

  // The rows the palette pane can show; the height a normal palette may scale
  // its swatches into.
  void set_visible_rows(int rows) {
    if (this->visible_rows != rows) {
      this->visible_rows = rows;
      invalidate();
    }
  }

  // ---- Scrollable --------------------------------------------------------

  Dimension get_preferred_scrollable_viewport_size() const override {
    return get_preferred_size();
  }

  int get_scrollable_unit_increment(Rectangle const &, Orientation orientation) const override {
    auto metrics = screen.get_text_metrics();
    return orientation == Orientation::VERTICAL ? metrics->get_line_height() : metrics->get_char_width(char32_t('M'));
  }

  int get_scrollable_block_increment(Rectangle const &visible_rect, Orientation orientation) const override {
    auto extent = orientation == Orientation::VERTICAL ? visible_rect.height : visible_rect.width;
    return std::max(1, extent - get_scrollable_unit_increment(visible_rect, orientation));
  }

  bool get_scrollable_tracks_viewport_width() const override {
    // Both layouts fill the pane: dense shares the width between its sixteen
    // columns, and a normal palette scales its swatches into it.
    return true;
  }

  bool get_scrollable_tracks_viewport_height() const override {
    return false;
  }

  bool get_scrollable_tracks_viewport_height(int available_height) const override {
    // A palette that fits the viewport fills it, so the layout can centre it;
    // a taller one keeps its content height and scrolls.
    return get_preferred_size().height <= available_height;
  }

protected:
  void do_layout() override {
    auto metrics = screen.get_text_metrics();
    auto cell = std::max(1, metrics->get_char_width(char32_t('M')));
    auto line = std::max(1, metrics->get_line_height());
    auto per_row = this->dense ? DENSE_SWATCHES_PER_ROW : SWATCHES_PER_ROW;
    auto colors = get_component_count();
    auto rows = int((colors + per_row - 1) / per_row);

    // A grid shorter than the viewport sits centred in it: the palette pane
    // keeps one height for every palette, so a short palette would otherwise
    // hang at the top of an empty area.
    auto y = std::max(0, (get_height() - rows * line) / 2);

    if (this->dense) {
      // Sixteen columns share the viewport's whole-cell width. Integer column
      // boundaries spread an uneven share over the whole row, so no column
      // silently takes the remainder at one edge.
      auto available = std::max(DENSE_SWATCHES_PER_ROW, get_width() / cell);
      for (std::size_t i = 0; i < colors; ++i) {
        auto column = int(i % DENSE_SWATCHES_PER_ROW);
        auto row = int(i / DENSE_SWATCHES_PER_ROW);
        auto left = column * available / DENSE_SWATCHES_PER_ROW;
        auto right = (column + 1) * available / DENSE_SWATCHES_PER_ROW;
        get_component(i)->set_bounds(left * cell, y + row * line, (right - left) * cell, line);
      }
      return;
    }

    // Two-cell swatches with a one-cell gap, eight per row, scaled by a whole
    // factor that fits both the pane width and the palette pane's rows. The
    // scale keeps the swatches square in pixels: two cells wide at scale 1 is
    // one line high.
    auto available = std::max(1, get_width() / cell);
    auto cells_per_row = SWATCHES_PER_ROW * 2 + (SWATCHES_PER_ROW - 1);
    auto width_scale = std::max(1, available / cells_per_row);
    auto height_scale = std::max(1, this->visible_rows / std::max(1, rows));
    auto scale = std::min({ width_scale, height_scale, MAX_SWATCH_SCALE });
    auto swatch_width = 2 * scale * cell;
    auto swatch_height = scale * line;
    auto gap = scale * cell;
    auto row_width = SWATCHES_PER_ROW * swatch_width + (SWATCHES_PER_ROW - 1) * gap;
    auto x0 = std::max(0, (get_width() - row_width) / 2);
    auto y0 = std::max(0, (get_height() - rows * swatch_height) / 2);
    for (std::size_t i = 0; i < colors; ++i) {
      auto column = int(i % SWATCHES_PER_ROW);
      auto row = int(i / SWATCHES_PER_ROW);
      get_component(i)->set_bounds(x0 + column * (swatch_width + gap), y0 + row * swatch_height, swatch_width, swatch_height);
    }
  }

  template<typename T, typename ... Args>
  requires (is_component_v<T>)
  friend auto make_component(Args&&...);
};

// A single line of text (an R/G/B label or the hex spelling), sized to its
// content from the text metrics.
class ColorTextLine: public Component {
  class UI final: public laf::ComponentUI {
  protected:
    void paint(Graphics &g, std::shared_ptr<const Component> const &c) const override {
      g.draw_string(static_cast<ColorTextLine const &>(*c).text, 0, 0);
    }
  };

  std::string text;

public:
  void set_text(std::string const &text) {
    if (this->text != text) {
      this->text = text;
      update_preferred_size();
      repaint();
    }
  }

protected:
  ColorTextLine(std::string const &text = "") :
      text(text) {
    update_preferred_size();
  }

  std::shared_ptr<laf::ComponentUI> create_ui() override {
    return std::make_shared<UI>();
  }

  template<typename T, typename ... Args>
  requires (is_component_v<T>)
  friend auto make_component(Args&&...);

private:
  void update_preferred_size() {
    auto metrics = screen.get_text_metrics();
    set_preferred_size(Dimension { metrics->get_width(this->text), metrics->get_line_height() });
  }
};

ColorChooser::ColorChooser() = default;

std::shared_ptr<laf::ComponentUI> ColorChooser::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

void ColorChooser::update_ui() {
  base::update_ui();
  sync_palette_background();
}

void ColorChooser::init() {
  if (this->palettes.empty()) {
    this->palettes = default_palettes();
  }

  // The pane's own border and face belong to its UI delegate; the content sits
  // inside one padded panel so the theme border wraps the padding.
  auto metrics = screen.get_text_metrics();
  auto cell = metrics->get_char_width(char32_t('M'));
  auto line = metrics->get_line_height();
  auto pad = std::max(1, cell / 2);
  auto gap = std::max(1, line / 4);
  set_layout(std::make_shared<BorderLayout>());
  auto content = make_component<Panel>();
  content->set_layout(std::make_shared<ColumnLayout>(gap));
  content->set_border(std::make_shared<EmptyBorder>(pad, pad, pad, pad));
  add(content);

  // The preview fills the column; a double click accepts it, like a swatch.
  preview = make_component<ColorSwatch>(this->color, 2, [this](Color picked, bool accepted) {
    on_swatch_pressed(picked, accepted);
  });
  preview->set_preferred_size(Dimension { COLUMN_CELLS * cell, 2 * line });
  content->add(preview);

  // The hex spelling sits under the preview and is editable in place: both
  // #RRGGBB and the short #RGB form are accepted. A trailing row puts its
  // right edge over the channel fields' right edge.
  auto hex_row = make_component<Panel>();
  hex_row->set_layout(std::make_shared<FlowLayout>(FlowLayout::RIGHT, 0, 0));
  hex_field = make_component<TextField>(7);
  lock_size(hex_field);
  hex_row->add(hex_field);
  content->add(hex_row);

  // The three channels: a letter, a slider and a three-digit field. A
  // BorderLayout keeps the letter and the field fixed and lets the slider fill
  // the width between them, so the number fields and the hex row above them
  // share the column's right edge. The slider and the field edit the same
  // value; the guard keeps their events from bouncing.
  auto add_channel = [&](std::string const &label, std::shared_ptr<TextField> &field, std::shared_ptr<Slider> &slider) {
    auto row = make_component<Panel>();
    row->set_layout(std::make_shared<BorderLayout>());
    auto letter = make_component<ColorTextLine>(label);
    lock_size(letter);
    field = make_component<TextField>(3);
    lock_size(field);
    slider = make_component<Slider>(0, 255);
    // The packed width; a stretched row gives the slider the extra space.
    slider->set_preferred_size(Dimension { COLUMN_CELLS * cell - letter->get_preferred_size().width - field->get_preferred_size().width, line });
    row->add(letter, BorderLayout::WEST);
    row->add(slider, BorderLayout::CENTER);
    row->add(field, BorderLayout::EAST);
    content->add(row);
  };
  add_channel("R", red_field, red_slider);
  add_channel("G", green_field, green_slider);
  add_channel("B", blue_field, blue_slider);

  // The palette combo, then the selected palette's grid or, for True Color,
  // its red-by-green plane. The grid wraps as many 2-cell swatches per row as
  // the column holds and scales them up in a wider pane.
  palette_combo = make_component<ComboBox>();
  for (auto &&palette : this->palettes) {
    palette_combo->add_item(palette.name);
  }
  palette_combo->set_selected_index(0);
  pin_palette_width();
  content->add(palette_combo);

  // The palette grid scrolls: a 256-entry palette shows at most
  // VISIBLE_PALETTE_ROWS rows.
  swatch_grid = make_component<SwatchGrid>();
  swatch_grid->set_opaque(true);
  palette_scroll = make_component<ScrollPane>();
  palette_scroll->set_viewport_view(swatch_grid);
  palette_scroll->set_vertical_scroll_bar_policy(ScrollPane::VERTICAL_SCROLLBAR_AS_NEEDED);
  palette_scroll->set_horizontal_scroll_bar_policy(ScrollPane::HORIZONTAL_SCROLLBAR_NEVER);
  content->add(palette_scroll);

  this->plane = make_component<ColorPlane>();
  this->plane->set_visible(false);
  content->add(this->plane);

  // The UI installs its listeners on the controls built above.
  base::init();

  update_controls();
  update_preview();
  rebuild_swatches();
  sync_palette_background();
}

Color ColorChooser::get_color() const {
  int red, green, blue;
  if (parse_channel(red_field->get_text(), red) //
      and parse_channel(green_field->get_text(), green) //
      and parse_channel(blue_field->get_text(), blue)) {
    return Color { red, green, blue };
  }
  return this->color;
}

void ColorChooser::set_color(Color const &color) {
  if (this->color != color) {
    this->color = color;
    update_controls();
    update_preview();
    fire_event<ChangeEvent>(shared_from_this());
  }
}

std::shared_ptr<ComponentExtension<Component, ChangeEvent>> ColorChooser::get_plane() const {
  return this->plane;
}

void ColorChooser::on_plane_changed() {
  set_color(this->plane->get_color());
}

void ColorChooser::accept() {
  fire_event<ActionEvent>(shared_from_this(), ACCEPT_COMMAND, ActionEvent::NO_MODIFIERS);
}

void ColorChooser::update_controls() {
  updating = true;
  red_field->set_text(std::to_string(int(color.red())));
  green_field->set_text(std::to_string(int(color.green())));
  blue_field->set_text(std::to_string(int(color.blue())));
  red_slider->set_value(int(color.red()));
  green_slider->set_value(int(color.green()));
  blue_slider->set_value(int(color.blue()));
  updating = false;
}

void ColorChooser::update_preview() {
  preview->set_color(color);
  if (this->plane) {
    this->plane->set_color(color);
  }

  // The field owns the spelling while the user types; the chooser rewrites it
  // only when the color changed from elsewhere -- or on Enter and on leaving
  // the field, which commit an unfinished spelling.
  auto text = format_hex(color);
  if (hex_field->get_text() != text) {
    auto was_updating = updating;
    updating = true;
    hex_field->set_text(text);
    updating = was_updating;
  }
}

void ColorChooser::on_hex_changed() {
  if (updating) {
    return;
  }
  auto picked = color;
  if (not parse_hex(hex_field->get_text(), picked)) {
    return;
  }
  if (picked == color) {
    return;
  }
  color = picked;
  update_controls();
  preview->set_color(color);
  fire_event<ChangeEvent>(shared_from_this());
}

void ColorChooser::on_palette_changed() {
  if (updating) {
    return;
  }
  if (auto index = palette_combo->get_selected_index(); index and *index != palette_index and *index < palettes.size()) {
    palette_index = *index;
    rebuild_swatches();
  }
}

std::vector<ColorPalette> const& ColorChooser::get_palettes() const {
  return this->palettes;
}

void ColorChooser::set_palettes(std::vector<ColorPalette> palettes) {
  this->palettes = std::move(palettes);
  if (this->palettes.empty()) {
    this->palettes = default_palettes();
  }
  this->palette_index = 0;

  updating = true;
  palette_combo->remove_all_items();
  for (auto &&palette : this->palettes) {
    palette_combo->add_item(palette.name);
  }
  palette_combo->set_selected_index(0);
  updating = false;
  pin_palette_width();

  rebuild_swatches();
}

std::size_t ColorChooser::get_palette_index() const {
  return this->palette_index;
}

void ColorChooser::pin_palette_width() {
  auto cell = screen.get_text_metrics()->get_char_width(char32_t('M'));
  palette_combo->set_preferred_size(Dimension { COLUMN_CELLS * cell, palette_combo->get_preferred_size().height });
}

void ColorChooser::sync_palette_background() {
  if (palette_scroll and palette_scroll->get_viewport()) {
    palette_scroll->get_viewport()->set_background_color(get_background_color());
  }
}

void ColorChooser::set_palette_index(std::size_t index) {
  if (index >= palettes.size() or index == palette_index) {
    return;
  }
  palette_index = index;

  updating = true;
  palette_combo->set_selected_index(index);
  updating = false;

  rebuild_swatches();
}

void ColorChooser::rebuild_swatches() {
  this->swatches.clear();
  while (swatch_grid->get_component_count() != 0) {
    swatch_grid->remove(std::size_t { 0 });
  }

  auto metrics = screen.get_text_metrics();
  auto cell = metrics->get_char_width(char32_t('M'));
  auto line = metrics->get_line_height();

  auto type = palettes.empty() ? ColorPalette::Type::TRUE_COLOR : palettes[palette_index].type;
  auto dense = type == ColorPalette::Type::DENSE;
  auto swatch_columns = dense ? 1 : 2;
  auto per_row = dense ? DENSE_SWATCHES_PER_ROW : SWATCHES_PER_ROW;
  auto colors = palettes.empty() ? std::size_t { 0 } : palettes[palette_index].colors.size();
  auto rows = (colors + per_row - 1) / per_row;

  // Every palette keeps the same visible height. A host (a popup or a dialog)
  // packs the pane once, so a pane that grew on a palette switch -- from two
  // rows of ANSI 16 to the sixteen-row xterm table -- would spill its bottom,
  // the scroll bar's down arrow included, out of the window. The height is
  // also capped so the pane plus a dialog's caption and buttons stays on the
  // screen. Measure the fixed height with the dynamic child hidden and at zero
  // height, then give that child the measured band.
  palette_scroll->set_visible(false);
  palette_scroll->set_preferred_size(Dimension { 0, 0 });
  this->plane->set_visible(false);
  this->plane->set_preferred_size(Dimension { 0, 0 });
  palette_scroll->invalidate();
  this->plane->invalidate();
  auto fixed = get_preferred_size().height;
  auto fit_rows = int((screen.get_size().height - fixed - DIALOG_CHROME_ROWS * line) / std::max(1, line));
  auto visible_rows = std::clamp(fit_rows, 1, VISIBLE_PALETTE_ROWS);

  if (type == ColorPalette::Type::TRUE_COLOR) {
    this->plane->set_visible(true);
    this->plane->set_preferred_size(Dimension { COLUMN_CELLS * cell, visible_rows * line });
    this->plane->set_color(color);
    this->plane->invalidate();
    // The measurement above ran with the pane at zero height and filled the
    // preferred cache; recompute it with the final palette height in place.
    (void) get_preferred_size();
    return;
  }

  palette_scroll->set_visible(true);

  // A dense palette's sixteen columns share the viewport width (the grid
  // tracks it); a normal palette scales its fixed 2-cell swatches into the
  // pane. Both use the same grid, so its visible row count is set for both.
  swatch_grid->set_dense(dense);
  swatch_grid->set_visible_rows(visible_rows);
  swatch_grid->set_preferred_size(Dimension { COLUMN_CELLS * cell, int(rows) * line });
  swatch_grid->invalidate();

  palette_scroll->set_preferred_size(Dimension { COLUMN_CELLS * cell, visible_rows * line });
  palette_scroll->invalidate();
  // The measurement above ran with the pane at zero height and filled the
  // preferred cache; validation would mark that cache current without
  // recomputing it, leaving the grid to hang out of the window. Recompute it
  // now, with the final palette height in place.
  (void) get_preferred_size();

  for (auto &&color : palettes[palette_index].colors) {
    auto swatch = make_component<ColorSwatch>(color, swatch_columns, [this](Color picked, bool accepted) {
      on_swatch_pressed(picked, accepted);
    });
    swatch_grid->add(swatch);
    this->swatches.push_back(swatch);
  }
}

void ColorChooser::on_fields_changed() {
  if (updating) {
    return;
  }
  int red, green, blue;
  if (not parse_channel(red_field->get_text(), red) //
      or not parse_channel(green_field->get_text(), green) //
      or not parse_channel(blue_field->get_text(), blue)) {
    return;
  }
  auto picked = Color { red, green, blue };
  if (picked == color) {
    return;
  }
  color = picked;
  updating = true;
  red_slider->set_value(red);
  green_slider->set_value(green);
  blue_slider->set_value(blue);
  updating = false;
  update_preview();
  fire_event<ChangeEvent>(shared_from_this());
}

void ColorChooser::on_sliders_changed() {
  if (updating) {
    return;
  }
  auto picked = Color {
      std::uint8_t(red_slider->get_value()),
      std::uint8_t(green_slider->get_value()),
      std::uint8_t(blue_slider->get_value()) };
  if (picked == color) {
    return;
  }
  color = picked;
  updating = true;
  red_field->set_text(std::to_string(int(color.red())));
  green_field->set_text(std::to_string(int(color.green())));
  blue_field->set_text(std::to_string(int(color.blue())));
  updating = false;
  update_preview();
  fire_event<ChangeEvent>(shared_from_this());
}

void ColorChooser::on_swatch_pressed(Color color, bool accepted) {
  set_color(color);
  if (accepted) {
    accept();
  }
}

std::optional<Color> ColorChooser::show_dialog(std::shared_ptr<Frame> const &owner, std::string const &title, Color initial) {
  auto dialog = make_component<Dialog>(owner, title, Dialog::ModalityType::APPLICATION_MODAL);
  auto chooser = make_component<ColorChooser>();
  chooser->set_color(initial);
  dialog->add(chooser);
  dialog->set_buttons(Dialog::ButtonSet::OK_CANCEL);

  auto result = std::optional<Color> { };
  // Every listener capture is weak: the buttons own their listeners, and a
  // strong capture of the dialog (or of the chooser, which the dialog owns)
  // would make the whole dialog tree own itself and never free.
  auto weak_dialog = std::weak_ptr<Dialog> { dialog };
  auto weak_chooser = std::weak_ptr<ColorChooser> { chooser };
  chooser->add_listener([&result, weak_chooser, weak_dialog](ActionEvent &) {
    if (auto chooser = weak_chooser.lock()) {
      result = chooser->get_color();
    }
    if (auto dialog = weak_dialog.lock()) {
      dialog->set_visible(false);
    }
  });

  dialog->set_visible(true);
  if (dialog->get_result() == Dialog::StandardButton::OK) {
    result = chooser->get_color();
  }
  return result;
}

std::optional<Color> ColorChooser::show_popup(std::shared_ptr<Component> const &owner, Point const &location, Color initial) {
  auto chooser = make_component<ColorChooser>();
  chooser->set_color(initial);
  auto popup = Popup { owner, chooser, location.x, location.y };
  auto window = popup.get_window();
  // A popup is born unfocusable; the fields inside need the keyboard, so the
  // chooser's popup takes the focus like a dialog does.
  window->set_focusable_window_state(true);

  auto result = std::optional<Color> { };
  auto weak_window = std::weak_ptr<Window> { window };
  auto weak_chooser = std::weak_ptr<ColorChooser> { chooser };
  chooser->add_listener([&result, weak_chooser, weak_window](ActionEvent &) {
    if (auto chooser = weak_chooser.lock()) {
      result = chooser->get_color();
    }
    if (auto window = weak_window.lock()) {
      window->set_visible(false);
    }
  });

  auto dismiss = std::make_shared<PopupDismissObserver>(window, chooser->palette_combo);
  screen.add_listener(EventType::KEY | EventType::MOUSE_PRESS, dismiss);
  popup.show();
  if (window->is_showing()) {
    screen.run_modal_event_loop(window);
  }
  screen.remove_listener(dismiss);
  return result;
}

}
