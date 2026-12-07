// ScrollPane demo for tui++.
//
// A standalone executable that exercises the JScrollPane / JViewport /
// JScrollBar machinery of tui++ with either rendering backend:
//
//     ScrollPaneDemo             text screen (cell-based escape sequences)
//     ScrollPaneDemo text        same as the default
//     ScrollPaneDemo sixel       sixel screen (pixel-based graphics)
//     ScrollPaneDemo --log-events  ... with the event/resize/graphics log on
//
// The window hosts ONE ScrollPane whose viewport shows a LogView: a large
// synthetic log (2000 rows x 132 columns) implementing Swing's Scrollable
// contract. Both scroll bars are therefore visible on a typical terminal and
// can be driven with the mouse (arrow cells, track clicks, thumb drags, the
// wheel) and the keyboard (cursor + page keys, F6/F7 cycle the bar policies).
// The status line under the pane mirrors the scroll bar models.
//
// A Swing-style menu bar sits on top: File (Quit) and Look and Feel (Text /
// Sixel radio items). Picking a different backend stops the event loop,
// reinstalls the look-and-feel on the running tree and reattaches the frame
// to the new screen. The tree never branches on the backend: it measures one
// cell through the active screen's text metrics, so a cell is one terminal
// cell on the text screen and one glyph cell (pixels) on the sixel screen.
//
// Quit with Ctrl+C or the File menu.

#include <tui++/BorderLayout.h>
#include <tui++/ButtonGroup.h>
#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/Graphics.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Scrollable.h>
#include <tui++/Viewport.h>
#include <tui++/TextMetrics.h>
#include <tui++/KeyboardFocusManager.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/log.h>

#include <cstdio>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace tui;

namespace {

constexpr int LOG_ROWS = 2000; // content rows of the log
constexpr int LOG_COLS = 132;  // content columns of the log

std::string log_line_text(int row) {
  // A synthetic service-log line, padded to LOG_COLS so the pane needs a
  // horizontal scroll bar as well.
  char buffer[LOG_COLS + 1];
  std::snprintf(buffer, sizeof buffer,
                "2026-09-07 13:%02d:%02d.%03d [node-%02d/worker-%02d] 0x%08x %s seq=%d payload=%-*s",
                (row * 7) % 60, (row * 13) % 60, (row * 37) % 1000, row % 12, row % 40,
                unsigned(row * 2654435761u), (row % 5 == 0) ? "ERROR" : (row % 3 == 0) ? "WARN " : "INFO ",
                row, LOG_COLS - 99, "x");
  std::string text(buffer);
  // Padded rows: keep the trailing spaces as real cells so the horizontal
  // extent of every row is the same LOG_COLS.
  text.resize(std::size_t(LOG_COLS), ' ');
  return text;
}

class LogView;

// The framework dispatches key events to the focused window, not to the focus
// owner; this forwarder (registered on the owning window) delivers them to the
// log view while the view is the focus owner.
class KeyToLogView final: public EventListener<KeyEvent> {
  std::weak_ptr<LogView> view;

public:
  explicit KeyToLogView(std::weak_ptr<LogView> const &view) :
      view(view) {
  }

  void key_pressed(KeyEvent &e) override;

  void key_typed(KeyEvent &) override {
  }
};

// The component shown in the pane's viewport: a synthetic log that is bigger
// than any plausible terminal, so the pane must scroll it both ways. Implements
// the Scrollable contract (unit = one row/column, block = a viewport page,
// neither dimension tracks the viewport), paints only the visible rows and
// columns, and drives the viewport like Swing's scrollRectToVisible when the
// cursor moves.
class LogView: public Component, public Scrollable {
  using base = Component;

public:
  LogView() {
    set_background_color(Color { 18, 20, 28 });
    set_foreground_color(Color { 150, 158, 172 });
    set_name("log view");
  }

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

  // Called by make_component once the view is owned by a shared pointer:
  // listeners are registered here (add_listener needs shared ownership).
  void init() override {
    base::init();
    add_listener([this](MousePressEvent &e) {
      if (e.id != MousePressEvent::MOUSE_PRESSED) {
        return;
      }
      // The coordinates are in this view's (file) space: the viewport places
      // the view at -view_position.
      if (e.y >= 0) {
        this->cursor_line = std::min(e.y / cell_height(), LOG_ROWS - 1);
        scroll_cursor_to_visible();
        repaint();
      }
      request_focus(false, FocusEvent::Cause::ACTIVATION);
      e.consume();
    });

    // The wheel is handled by the enclosing scroll pane (ScrollPane::process_wheel
    // scrolls by this view's Scrollable unit increment), so no listener is
    // needed here.
  }

  // Key handling (delivered by KeyToLogView below while focus is on this view).
  void handle_key(KeyEvent &e) {
    auto ctrl = bool(e.modifiers & InputEvent::CTRL_DOWN);
    auto viewport = get_viewport();
    switch (e.get_key_code()) {
    case KeyEvent::VK_UP:
      move_cursor(-1, 0);
      break;
    case KeyEvent::VK_DOWN:
      move_cursor(1, 0);
      break;
    case KeyEvent::VK_LEFT:
      if (ctrl) {
        scroll_by(0, -LOG_COLS);
      } else {
        scroll_by(0, -8);
      }
      break;
    case KeyEvent::VK_RIGHT:
      if (ctrl) {
        scroll_by(0, LOG_COLS);
      } else {
        scroll_by(0, 8);
      }
      break;
    case KeyEvent::VK_PAGE_UP:
      move_cursor(-page_step(), 0);
      break;
    case KeyEvent::VK_PAGE_DOWN:
      move_cursor(page_step(), 0);
      break;
    case KeyEvent::VK_HOME:
      if (ctrl) {
        move_cursor(-LOG_ROWS, -LOG_COLS);
      } else if (viewport) {
        auto position = viewport->get_view_position();
        viewport->set_view_position(0, position.y);
      }
      break;
    case KeyEvent::VK_END:
      if (ctrl) {
        move_cursor(LOG_ROWS, LOG_COLS);
      } else if (viewport) {
        auto position = viewport->get_view_position();
        viewport->set_view_position(position.x, LOG_ROWS * cell_height());
      }
      break;
    case KeyEvent::VK_F6:
      cycle_vertical_policy();
      break;
    case KeyEvent::VK_F7:
      cycle_horizontal_policy();
      break;
    default:
      return;
    }
    e.consume();
  }

  int get_cursor_line() const {
    return this->cursor_line;
  }

  std::shared_ptr<Viewport> get_viewport() const {
    for (auto parent = get_parent(); parent; parent = parent->get_parent()) {
      if (auto viewport = std::dynamic_pointer_cast<Viewport>(parent)) {
        return viewport;
      }
    }
    return {};
  }

  // Scrollable --------------------------------------------------------------

  Dimension get_preferred_scrollable_viewport_size() const override {
    return { 100 * cell_width(), 30 * cell_height() };
  }

  int get_scrollable_unit_increment(Rectangle const &, Orientation orientation) const override {
    return orientation == Orientation::VERTICAL ? cell_height() : cell_width();
  }

  int get_scrollable_block_increment(Rectangle const &visible_rect, Orientation orientation) const override {
    return orientation == Orientation::VERTICAL
        ? std::max(1, visible_rect.height - cell_height())
        : std::max(1, visible_rect.width - cell_width());
  }

  bool get_scrollable_tracks_viewport_width() const override {
    return false;
  }

  bool get_scrollable_tracks_viewport_height() const override {
    return false;
  }

protected:
  void add_notify() override {
    if (auto window = get_containing_window()) {
      window->add_listener(std::make_shared<KeyToLogView>(std::static_pointer_cast<LogView>(shared_from_this())));
    }
    base::add_notify();
  }

  void paint(Graphics &g) override {
    auto width = get_width();
    auto height = get_height();
    if (width <= 0 or height <= 0) {
      return;
    }
    auto bg = get_background_color();
    auto fg = get_foreground_color();
    if (bg) {
      g.set_background_color(bg);
      g.fill_rect(0, 0, width, height);
    }
    g.set_foreground_color(fg);

    auto cell_w = cell_width();
    auto cell_h = cell_height();

    auto viewport = get_viewport();
    auto top = 0;
    auto left = 0;
    auto rows = height / cell_h;
    auto columns = width / cell_w;
    if (viewport) {
      auto position = viewport->get_view_position();
      top = std::max(0, position.y) / cell_h;
      left = std::max(0, position.x) / cell_w;
      rows = std::min(rows, viewport->get_height() / cell_h);
      columns = std::min(columns, viewport->get_width() / cell_w);
    }

    for (auto row = 0; row < rows; ++row) {
      auto line = top + row;
      if (line >= LOG_ROWS) {
        break;
      }
      auto text = log_line_text(line);
      auto visible = columns > 0 and left < int(text.size())
          ? text.substr(std::size_t(left), std::size_t(std::min(columns, int(text.size()) - left)))
          : std::string { };
      if (line == this->cursor_line) {
        g.set_background_color(Color { 52, 70, 108 });
        g.set_foreground_color(Color { 230, 235, 245 });
      } else if ((line % 10) == 0) {
        g.set_background_color(Color { 24, 27, 38 });
        // The cursor row changed the foreground; restore it or every row
        // below the cursor row is drawn in the cursor's color (and the view
        // cells alternate foregrounds for no visual reason).
        g.set_foreground_color(fg);
      } else {
        g.set_background_color(bg);
        g.set_foreground_color(fg);
      }
      if (visible.empty()) {
        continue;
      }
      // Log line `line` starts at view y = line * cell_h; the substring above
      // starts at content column `left`, drawn at x = left * cell_w.
      g.draw_string(visible, left * cell_w, line * cell_h);
      // The cursor row is highlighted across the whole visible width.
      if (line == this->cursor_line) {
        auto rest = std::size_t(std::max(0, columns - int(visible.size())));
        while (rest-- > 0) {
          g.draw_char(Char(' '), (left + columns - int(rest) - 1) * cell_w, line * cell_h);
        }
      }
    }
  }

private:
  friend class KeyToLogView;

  int cell_width() const {
    return screen.get_text_metrics()->get_char_width('M');
  }

  int cell_height() const {
    return screen.get_text_metrics()->get_line_height();
  }

  int page_step() const {
    auto viewport = get_viewport();
    return std::max(1, (viewport ? viewport->get_height() : get_height()) / cell_height() - 1);
  }

  void move_cursor(int row_delta, int column_delta) {
    auto viewport = get_viewport();
    if (not viewport) {
      return;
    }
    auto position = viewport->get_view_position();
    auto new_line = std::clamp(this->cursor_line + row_delta, 0, LOG_ROWS - 1);
    auto changed_row = new_line != this->cursor_line;
    this->cursor_line = new_line;
    if (column_delta != 0) {
      viewport->set_view_position(position.x + column_delta * cell_width(), position.y);
      position = viewport->get_view_position();
    }
    if (changed_row) {
      scroll_cursor_to_visible();
    } else {
      repaint();
    }
  }

  void scroll_by(int row_delta, int column_delta) {
    if (auto viewport = get_viewport()) {
      auto position = viewport->get_view_position();
      viewport->set_view_position(position.x + column_delta * cell_width(), position.y + row_delta * cell_height());
    }
  }

  void scroll_cursor_to_visible() {
    if (auto viewport = get_viewport()) {
      viewport->scroll_rect_to_visible({ 0, this->cursor_line * cell_height(), cell_width(), cell_height() });
    }
  }

  void cycle_vertical_policy() {
    for (auto parent = get_parent(); parent; parent = parent->get_parent()) {
      if (auto pane = std::dynamic_pointer_cast<ScrollPane>(parent)) {
        auto next = [](int policy) {
          return policy == ScrollPane::VERTICAL_SCROLLBAR_NEVER ? ScrollPane::VERTICAL_SCROLLBAR_AS_NEEDED : policy + 1;
        };
        pane->set_vertical_scroll_bar_policy(next(pane->get_vertical_scroll_bar_policy()));
        return;
      }
    }
  }

  void cycle_horizontal_policy() {
    for (auto parent = get_parent(); parent; parent = parent->get_parent()) {
      if (auto pane = std::dynamic_pointer_cast<ScrollPane>(parent)) {
        auto next = [](int policy) {
          return policy == ScrollPane::HORIZONTAL_SCROLLBAR_NEVER ? ScrollPane::HORIZONTAL_SCROLLBAR_AS_NEEDED : policy + 1;
        };
        pane->set_horizontal_scroll_bar_policy(next(pane->get_horizontal_scroll_bar_policy()));
        return;
      }
    }
  }

  int cursor_line = LOG_ROWS / 4;
};

// KeyToLogView implementation (defined after LogView is complete).
void KeyToLogView::key_pressed(KeyEvent &e) {
  if (not e.consumed) {
    if (auto view = this->view.lock(); view and KeyboardFocusManager::single->get_focus_owner() == view) {
      view->handle_key(e);
    }
  }
}

// The status line under the pane: mirrors the pane's scroll state. It
// repaints only when the reported text actually changed.
class StatusLine: public Component {
public:
  std::function<std::string()> text;

  void refresh() {
    auto current = this->text ? this->text() : std::string { };
    if (current != this->last) {
      this->last = std::move(current);
      repaint();
    }
  }

protected:
  void paint(Graphics &g) override {
    auto bg = get_background_color();
    auto fg = get_foreground_color();
    if (bg) {
      g.set_background_color(bg);
      g.fill_rect(0, 0, get_width(), get_height());
    }
    g.set_foreground_color(fg);
    // The status is one cell tall: cut it at the line's last whole column
    // (columns on the text screen, pixels divided by the glyph width on the
    // sixel screen).
    auto columns = get_width() / screen.get_text_metrics()->get_char_width('M');
    auto text = this->last;
    if (int(text.size()) > columns) {
      text.resize(std::size_t(std::max(0, columns)));
    }
    g.draw_string(text, 0, 0);
  }

private:
  std::string last;
};

std::string policy_name(int policy) {
  switch (policy) {
  case ScrollPane::VERTICAL_SCROLLBAR_AS_NEEDED:
    return "as-needed";
  case ScrollPane::VERTICAL_SCROLLBAR_ALWAYS:
    return "always";
  default:
    return "never";
  }
}

struct DemoState {
  std::shared_ptr<ScrollPane> pane;
  std::shared_ptr<LogView> view;
  std::shared_ptr<StatusLine> status;
  std::shared_ptr<ButtonGroup> laf_group; // the Look and Feel menu's radio group
};

std::string status_text(DemoState const &state) {
  auto pane = state.pane;
  auto viewport = pane->get_viewport();
  auto position = viewport->get_view_position();
  auto v_model = pane->get_vertical_scroll_bar()->get_model();
  auto h_model = pane->get_horizontal_scroll_bar()->get_model();
  char buffer[320];
  std::snprintf(buffer, sizeof buffer,
                "pos(%d,%d)  vbar value=%d extent=%d max=%d %s  hbar value=%d extent=%d max=%d %s  cursor=%d  F6/F7: bar policies",
                position.x, position.y,
                v_model->get_value(), v_model->get_extent(), v_model->get_maximum(), policy_name(pane->get_vertical_scroll_bar_policy()).c_str(),
                h_model->get_value(), h_model->get_extent(), h_model->get_maximum(), policy_name(pane->get_horizontal_scroll_bar_policy()).c_str(),
                state.view->get_cursor_line());
  return buffer;
}

// The sizes the active backend's cell metrics determine: the log view's
// content is LOG_ROWS x LOG_COLS cells and the status line is one cell high.
// Reapplied after a live backend switch, before the frame is reattached.
void apply_metric_sizes(DemoState const &state) {
  auto metrics = screen.get_text_metrics();
  auto cell_w = metrics->get_char_width('M');
  auto cell_h = metrics->get_line_height();
  state.view->set_preferred_size(Dimension { LOG_COLS * cell_w, LOG_ROWS * cell_h });
  state.status->set_preferred_size(Dimension { 0, cell_h });
}

// The frame and the pieces the switch loop resizes.
struct ScrollPaneDemo {
  std::shared_ptr<Frame> frame;
  std::shared_ptr<DemoState> state;
};

// An item whose pick closes its popup and then runs `action`.
std::shared_ptr<MenuItem> add_item(const std::shared_ptr<Menu> &menu, std::string text, char mnemonic, std::function<void()> action) {
  auto item = mnemonic ? make_component<MenuItem>(std::move(text), Char { mnemonic }) : make_component<MenuItem>(std::move(text));
  auto weak_menu = std::weak_ptr<Menu> { menu };
  item->add_listener([weak_menu, action = std::move(action)](ActionEvent &) {
    if (auto menu = weak_menu.lock()) {
      menu->set_popup_menu_visible(false);
    }
    action();
  });
  menu->add(item);
  return item;
}

// A click on a top-level menu toggles its popup (closing every other menu's);
// a re-click of a menu whose popup this wiring opened closes it again.
void wire_menu_popup_toggle(const std::shared_ptr<Menu> &menu, const std::initializer_list<std::shared_ptr<Menu>> &others) {
  auto weak_self = std::weak_ptr<Menu> { menu };
  auto weak_others = std::vector<std::weak_ptr<Menu>> { };
  weak_others.reserve(others.size());
  for (auto &&other : others) {
    weak_others.emplace_back(other);
  }
  auto clicked_open = std::make_shared<bool>(false);
  if (auto popup_menu = menu->get_popup_menu()) {
    popup_menu->add_listener([clicked_open](PopupMenuEvent &e) {
      if (e.id == PopupMenuEvent::BECOMES_INVISIBLE) {
        *clicked_open = false;
      }
    });
  }
  menu->add_listener([weak_self, weak_others, clicked_open](MousePressEvent &e) {
    if (e.id != MousePressEvent::MOUSE_RELEASED) {
      return;
    }
    auto self = weak_self.lock();
    if (not self) {
      return;
    }
    if (self->is_popup_menu_visible() and *clicked_open) {
      self->set_popup_menu_visible(false);
    } else if (not self->is_popup_menu_visible()) {
      for (auto &&weak_other : weak_others) {
        if (auto other = weak_other.lock()) {
          other->set_popup_menu_visible(false);
        }
      }
      self->set_popup_menu_visible(true);
      *clicked_open = true;
    }
    self->set_armed(true);
    self->repaint();
    e.consume();
  });
}

ScrollPaneDemo build_scroll_pane_demo(std::string_view backend, std::shared_ptr<std::string> requested_backend) {
  auto state = std::make_shared<DemoState>();

  auto frame = make_component<Frame>();
  frame->set_background_color(Color { 14, 16, 24 });
  frame->set_size(screen.get_size());
  frame->set_name("scroll pane demo frame");

  auto pane = make_component<ScrollPane>();
  state->pane = pane;
  pane->set_name("log scroll pane");
  pane->set_background_color(Color { 10, 12, 18 });
  frame->add(pane);

  auto view = make_component<LogView>();
  state->view = view;

  // The status line below the pane; refreshed whenever a scroll bar model or
  // the keyboard changes something.
  auto status = make_component<StatusLine>();
  state->status = status;
  status->set_background_color(Color { 8, 10, 15 });
  status->set_foreground_color(Color { 130, 140, 160 });
  status->set_name("status line");

  // The log's content size and the status height are measured in the screen's
  // units (cells or pixels), so set them from the active text metrics before
  // the pane resolves the view's content from the preferred size.
  apply_metric_sizes(*state);

  pane->set_viewport_view(view);
  frame->add(status, BorderLayout::SOUTH);
  status->text = [state] {
    return status_text(*state);
  };

  auto refresh_status = [status] {
    status->refresh();
  };
  ChangeListener refresh_status_listener = [refresh_status](ChangeEvent &) {
    refresh_status();
  };
  pane->get_vertical_scroll_bar()->get_model()->add_listener(refresh_status_listener);
  pane->get_horizontal_scroll_bar()->get_model()->add_listener(refresh_status_listener);
  refresh_status();

  // The menu bar: File (quit) and the Look and Feel menu (Text/Sixel radio
  // items). Picking a backend different from the current one records it in
  // `requested_backend` and stops the event loop; the main loop applies it.
  auto file_menu = make_component<Menu>("File");
  file_menu->set_mnemonic('F');
  add_item(file_menu, "Quit", 'Q', [] {
    terminal.shutdown();
  });

  auto laf_menu = laf::create_look_and_feel_menu(backend, [requested_backend](std::string next) {
    *requested_backend = std::move(next);
    terminal.shutdown();
  });
  state->laf_group = laf_menu.group;

  auto menu_bar = make_component<MenuBar>();
  menu_bar->add(file_menu);
  menu_bar->add(laf_menu.menu);
  frame->set_menu_bar(menu_bar);
  menu_bar->set_name("menu bar");
  wire_menu_popup_toggle(file_menu, { laf_menu.menu });
  wire_menu_popup_toggle(laf_menu.menu, { file_menu });

  // A click on the log content dismisses an open menu.
  view->add_listener([file_menu, laf_menu_menu = laf_menu.menu](MousePressEvent &e) {
    if (e.id != MousePressEvent::MOUSE_PRESSED) {
      return;
    }
    for (auto &&menu : { file_menu, laf_menu_menu }) {
      if (menu->is_popup_menu_visible()) {
        menu->set_popup_menu_visible(false);
      }
    }
  });

  // Keys that move the cursor without scrolling (arrows within the viewport)
  // do not touch the bar models; refresh the status after every key. Added
  // after set_visible so it runs after the log view's own key forwarder.
  class KeyRefresher final: public EventListener<KeyEvent> {
    std::function<void()> refresh;
  public:
    explicit KeyRefresher(std::function<void()> refresh) :
        refresh(std::move(refresh)) {
    }
    void key_pressed(KeyEvent &) override {
      this->refresh();
    }
    void key_typed(KeyEvent &) override {
      this->refresh();
    }
  };
  frame->set_visible(true);
  frame->add_listener(std::make_shared<KeyRefresher>(refresh_status));
  return { frame, state };
}

int usage(const char *program) {
  std::fprintf(stderr,
               "usage: %s [--log-events] [text | sixel]\n"
               "\n"
               "ScrollPane demo for tui++. A JScrollPane-style pane scrolls a\n"
               "2000x132 synthetic log view on the selected terminal backend:\n"
               "  text          cell-based escape-sequence terminal (the default)\n"
               "  sixel         pixel-based sixel terminal\n"
               "  --log-events  write the event/resize/graphics history to stderr\n"
               "\n"
               "Keys: cursor, PgUp/PgDn, Ctrl+Home/End, F6/F7 cycle the bar\n"
               "policies. File > Quit exits; Look and Feel switches the backend.\n",
               program);
  return 1;
}

} // namespace

int main(int argc, char *argv[]) {
  auto trace = false;
  auto backend = std::string { "text" };
  for (auto i = 1; i < argc; ++i) {
    auto arg = std::string_view { argv[i] };
    if (arg == "--log-events" or arg == "-v") {
      trace = true;
    } else if (arg == "text" or arg == "sixel") {
      backend = arg;
    } else {
      return usage(argv[0]);
    }
  }

  if (trace) {
    util::event_log = &std::cerr;
    log_event_ln("[demo] event logging enabled (backend: " << backend << ')');
  }

  terminal.set_type(backend);
  auto requested_backend = std::make_shared<std::string>();
  auto demo = build_scroll_pane_demo(backend, requested_backend);

  for (;;) {
    terminal.set_title("tui++ ScrollPane demo - " + backend);
    terminal.run_event_loop();
    if (requested_backend->empty()) {
      break;
    }
    backend = *requested_backend;
    requested_backend->clear();
    terminal.set_type(backend);
    apply_metric_sizes(*demo.state);
    laf::update_ui_tree(*demo.frame);
    laf::reattach_frame(demo.frame);
  }
}
