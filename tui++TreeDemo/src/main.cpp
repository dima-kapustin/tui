// Tree demo for tui++.
//
// A standalone executable that exercises the Tree component -- its model,
// selection and expansion state, the Scrollable contract that lets a
// ScrollPane scroll it, and a custom cell renderer -- with either rendering
// backend:
//
//     TreeDemo               text screen (cell-based escape sequences)
//     TreeDemo text          same as the default
//     TreeDemo sixel         sixel screen (pixel-based graphics)
//     TreeDemo --log-events  ... with the event/resize/graphics log on
//
// The window shows a 30+ node project hierarchy in a ScrollPane, with a
// one-line status panel under it that follows the selection, the expansion
// state and the backend. Branch nodes get a filled-square marker from the
// demo's renderer; the marker and the text paint through Graphics, so the
// same renderer serves both backends.
//
// Keys: Up/Down move the selection, Right expands a branch or enters its
// first child, Left collapses a branch or returns to the parent, Home/End
// jump to the first/last visible row, PgUp/PgDn move a viewport page, Enter
// toggles the selected branch. F2 or Edit > Rename starts editing the
// selected row; Enter commits the edit, Escape cancels it. Mouse: a click
// selects a row, a click on the handle or a double-click toggles it, and the
// wheel scrolls the pane. Tab leaves the tree for the menu bar. The Look and
// Feel menu switches the backend live; File > Exit quits (Ctrl+C too).

#include <tui++/BorderLayout.h>
#include <tui++/ButtonGroup.h>
#include <tui++/Color.h>
#include <tui++/tree/DefaultTreeModel.h>
#include <tui++/Frame.h>
#include <tui++/Graphics.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Symbols.h>
#include <tui++/TextMetrics.h>
#include <tui++/Tree.h>
#include <tui++/tree/TreeCellRenderer.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/event/TreeExpansionEvent.h>
#include <tui++/event/TreeSelectionEvent.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/log.h>

#include <algorithm>
#include <cstddef>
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

// The status panel under the pane. The text is recomputed after a selection
// or expansion change; the panel repaints only when the string actually
// changed.
class StatusLine: public Panel {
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
    Panel::paint(g);
    auto foreground = get_foreground_color();
    if (foreground) {
      g.set_foreground_color(foreground);
    }
    // The status is one cell tall: cut it at the line's last whole column
    // (columns on the text screen, pixels divided by the glyph width on the
    // sixel screen).
    auto metrics = screen.get_text_metrics();
    auto columns = get_width() / std::max(1, metrics->get_char_width('M'));
    auto text = this->last;
    if (int(text.size()) > columns) {
      text.resize(std::size_t(std::max(0, columns)));
    }
    g.draw_string(text, 0, 0);
  }

private:
  std::string last;
};

// The demo's cell renderer: a filled square marks a branch node in the gap
// cell before the text, so leaves and branches share one text origin (the
// in-place editor aligns with it). The marker is an ordinary glyph painted
// through Graphics, so it exists on both backends.
class MarkerTreeCellRenderer final: public TreeCellRenderer {
public:
  void paint_cell(Graphics &g, TreeCellContext const &context) const override {
    if (not context.node.is_leaf()) {
      auto foreground = g.get_foreground_color();
      if (not context.selected) {
        g.set_foreground_color(laf::LookAndFeel::get<Color>(&context.tree, "Tree.HashColor", Color { 128, 128, 128 }));
      }
      // The marker goes in the gap cell between the handle and the text, so
      // leaves and branches keep one text origin (and the editor aligns).
      g.draw_char(Symbols::SQUARE_SOLID_SMALL, context.text_x - context.tree.get_cell_width(), context.row_bounds.y);
      g.set_foreground_color(foreground);
    }
    g.draw_string(context.text, context.text_x, context.row_bounds.y);
  }
};

// The nodes the demo opens before the first paint.
struct ProjectTree {
  std::shared_ptr<DefaultMutableTreeNode> root;
  std::shared_ptr<DefaultMutableTreeNode> src;
  std::shared_ptr<DefaultMutableTreeNode> components;
  std::shared_ptr<DefaultMutableTreeNode> terminal;
};

ProjectTree make_project_tree() {
  auto root = make_tree_node("tui++");

  auto src = make_tree_node("src");
  auto components = make_tree_node("components");
  components->add(make_tree_node("button.cpp"));
  components->add(make_tree_node("menu.cpp"));
  components->add(make_tree_node("scroll_pane.cpp"));
  components->add(make_tree_node("tree.cpp"));
  src->add(components);

  auto terminal = make_tree_node("terminal");
  auto text = make_tree_node("text");
  text->add(make_tree_node("screen.cpp"));
  text->add(make_tree_node("terminal.cpp"));
  terminal->add(text);
  auto sixel = make_tree_node("sixel");
  sixel->add(make_tree_node("encoder.cpp"));
  sixel->add(make_tree_node("screen.cpp"));
  terminal->add(sixel);
  src->add(terminal);

  auto util = make_tree_node("util");
  util->add(make_tree_node("log.cpp"));
  util->add(make_tree_node("unicode.cpp"));
  src->add(util);
  root->add(src);

  auto demos = make_tree_node("demos");
  demos->add(make_tree_node("menu_bar"));
  demos->add(make_tree_node("scroll_pane"));
  demos->add(make_tree_node("tree"));
  demos->add(make_tree_node("widgets"));
  root->add(demos);

  auto docs = make_tree_node("docs");
  auto guide = make_tree_node("guide");
  guide->add(make_tree_node("layout.md"));
  guide->add(make_tree_node("look_and_feel.md"));
  guide->add(make_tree_node("tree.md"));
  docs->add(guide);
  docs->add(make_tree_node("README.md"));
  root->add(docs);

  auto tests = make_tree_node("tests");
  tests->add(make_tree_node("test_tree.cpp"));
  tests->add(make_tree_node("test_tree_model.cpp"));
  tests->add(make_tree_node("test_tree_ui.cpp"));
  root->add(tests);

  root->add(make_tree_node("tools"));
  root->add(make_tree_node("data"));

  return { root, src, components, terminal };
}

struct DemoState {
  std::shared_ptr<Tree> tree;
  std::shared_ptr<StatusLine> status;
  std::shared_ptr<ButtonGroup> laf_group; // the Look and Feel menu's radio group
  std::string backend;
};

std::string status_text(DemoState const &state) {
  auto tree = state.tree;
  auto parts = std::vector<std::string> { };
  for (auto node = tree->get_selection_model()->get_selected_node(); node; node = node->get_parent()) {
    parts.push_back(std::string(tree->get_text(node, tree->get_value(node))));
  }
  auto path = std::string { };
  for (auto it = parts.rbegin(); it != parts.rend(); ++it) {
    if (not path.empty()) {
      path += '/';
    }
    path += *it;
  }
  if (path.empty()) {
    path = "(none)";
  }

  auto expanded = 0;
  for (auto row = std::size_t { 0 }; row < tree->get_row_count(); ++row) {
    auto node = tree->get_node_for_row(row);
    if (node and not node->is_leaf() and tree->is_expanded(node)) {
      ++expanded;
    }
  }

  char buffer[512];
  std::snprintf(buffer, sizeof buffer, "selected: %s  rows: %d  expanded: %d  backend: %s", //
                path.c_str(), int(tree->get_row_count()), expanded, state.backend.c_str());
  return buffer;
}

// The status line is one cell high. The tree measures itself from the active
// metrics, so only the panel's height has to be reapplied after a switch.
void apply_metric_sizes(DemoState const &state) {
  auto metrics = screen.get_text_metrics();
  state.status->set_preferred_size(Dimension { 0, metrics->get_line_height() });
}

// The frame and the pieces the switch loop refreshes.
struct TreeDemo {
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

// A click on a top-level menu opens its popup (closing every other menu's).
// A press on the menu whose popup is already open closes it immediately; the
// release must remember the press state because the menu's own release
// handling closes an open popup through the selection manager, which would
// otherwise make this wiring reopen it.
void wire_menu_popup_toggle(const std::shared_ptr<Menu> &menu, const std::initializer_list<std::shared_ptr<Menu>> &others) {
  auto weak_self = std::weak_ptr<Menu> { menu };
  auto weak_others = std::vector<std::weak_ptr<Menu>> { };
  weak_others.reserve(others.size());
  for (auto &&other : others) {
    weak_others.emplace_back(other);
  }
  auto open_at_press = std::make_shared<bool>(false);
  menu->add_listener([weak_self, weak_others, open_at_press](MousePressEvent &e) {
    auto self = weak_self.lock();
    if (not self) {
      return;
    }
    if (e.id == MousePressEvent::MOUSE_PRESSED) {
      *open_at_press = self->is_popup_menu_visible();
      if (*open_at_press) {
        self->set_popup_menu_visible(false);
        self->set_armed(true);
        self->repaint();
        e.consume();
      }
      return;
    }
    if (e.id != MousePressEvent::MOUSE_RELEASED) {
      return;
    }
    if (*open_at_press) {
      *open_at_press = false;
      e.consume();
      return;
    }
    if (not self->is_popup_menu_visible()) {
      for (auto &&weak_other : weak_others) {
        if (auto other = weak_other.lock()) {
          other->set_popup_menu_visible(false);
        }
      }
      self->set_popup_menu_visible(true);
    }
    self->set_armed(true);
    self->repaint();
    e.consume();
  });
}

TreeDemo build_tree_demo(std::string_view backend, std::shared_ptr<std::string> requested_backend) {
  auto state = std::make_shared<DemoState>();
  state->backend = backend;

  auto tree = make_component<Tree>();
  state->tree = tree;
  tree->set_name("project tree");
  auto project = make_project_tree();
  tree->set_model(std::make_shared<DefaultTreeModel>(project.root));
  tree->set_expanded(project.src, true);
  tree->set_expanded(project.components, true);
  tree->set_expanded(project.terminal, true);
  tree->set_cell_renderer(std::make_shared<MarkerTreeCellRenderer>());

  auto frame = make_component<Frame>();
  frame->set_background_color(Color { 14, 16, 24 });
  frame->set_size(screen.get_size());
  frame->set_name("tree demo frame");

  auto pane = make_component<ScrollPane>();
  pane->set_name("tree scroll pane");
  pane->set_background_color(Color { 10, 12, 18 });
  pane->set_viewport_view(tree);
  frame->add(pane, BorderLayout::CENTER);

  auto status = make_component<StatusLine>();
  state->status = status;
  status->set_background_color(Color { 8, 10, 15 });
  status->set_foreground_color(Color { 130, 140, 160 });
  status->set_name("status line");
  apply_metric_sizes(*state);
  frame->add(status, BorderLayout::SOUTH);

  // The status owns the lambda and the state owns the status; a strong state
  // capture would close that loop and keep the whole demo alive.
  status->text = [weak_state = std::weak_ptr<DemoState> { state }] {
    auto state = weak_state.lock();
    return state ? status_text(*state) : std::string { };
  };
  tree->get_selection_model()->add_listener([status](TreeSelectionEvent &) {
    status->refresh();
  });
  tree->add_listener([status](TreeExpansionEvent &) {
    status->refresh();
  });
  // A rename rewrites a node's value; the path and the row count in the status
  // line follow the model change.
  tree->get_model()->add_listener([status](ChangeEvent &) {
    status->refresh();
  });
  status->refresh();

  // The menu bar: File (exit), Edit (rename in place) and the Look and Feel
  // menu (Text/Sixel radio items). Picking a backend different from the
  // current one records it in `requested_backend` and stops the event loop;
  // the main loop applies it.
  auto file_menu = make_component<Menu>("File");
  file_menu->set_mnemonic('F');
  add_item(file_menu, "Exit", 'X', [] {
    terminal.shutdown();
  });

  auto edit_menu = make_component<Menu>("Edit");
  edit_menu->set_mnemonic('E');
  add_item(edit_menu, "Rename", 'R', [tree] {
    tree->start_editing();
  });

  auto laf_menu = laf::create_look_and_feel_menu(backend, [requested_backend](std::string next) {
    *requested_backend = std::move(next);
    terminal.shutdown();
  });
  state->laf_group = laf_menu.group;

  auto menu_bar = make_component<MenuBar>();
  menu_bar->add(file_menu);
  menu_bar->add(edit_menu);
  menu_bar->add(laf_menu.menu);
  frame->set_menu_bar(menu_bar);
  menu_bar->set_name("menu bar");
  wire_menu_popup_toggle(file_menu, { edit_menu, laf_menu.menu });
  wire_menu_popup_toggle(edit_menu, { file_menu, laf_menu.menu });
  wire_menu_popup_toggle(laf_menu.menu, { file_menu, edit_menu });

  // A click on the tree dismisses an open menu; the tree still gets the click
  // for its selection and toggles.
  tree->add_listener([file_menu, edit_menu, laf_menu_menu = laf_menu.menu](MousePressEvent &e) {
    if (e.id != MousePressEvent::MOUSE_PRESSED) {
      return;
    }
    for (auto &&menu : { file_menu, edit_menu, laf_menu_menu }) {
      if (menu->is_popup_menu_visible()) {
        menu->set_popup_menu_visible(false);
      }
    }
  });

  frame->set_visible(true);
  tree->request_focus(FocusEvent::Cause::ACTIVATION);
  status->refresh();
  return { frame, state };
}

int usage(const char *program) {
  std::fprintf(stderr,
               "usage: %s [--log-events] [text | sixel]\n"
               "\n"
               "Tree demo for tui++. A 30+ node project hierarchy in a ScrollPane\n"
               "with a status line that follows the selection and expansion state:\n"
               "  text          cell-based escape-sequence terminal (the default)\n"
               "  sixel         pixel-based sixel terminal\n"
               "  --log-events  write the event/resize/graphics history to stderr\n"
               "\n"
               "Keys: Up/Down select, Right expands or enters a branch, Left\n"
               "collapses or returns to the parent, Home/End, PgUp/PgDn, Enter\n"
               "toggles, Tab leaves the tree for the menu bar. F2 or Edit > Rename\n"
               "starts editing; Enter commits; Escape cancels. Mouse: click selects,\n"
               "click the handle or double-click toggles, the wheel scrolls.\n"
               "File > Exit quits; Look and Feel switches the backend.\n",
               program);
  return 1;
}

} // namespace

int main(int argc, char *argv[]) {
  auto trace = false;
  auto type = std::string { "text" };
  for (auto i = 1; i < argc; ++i) {
    auto arg = std::string_view { argv[i] };
    if (arg == "sixel" or arg == "text") {
      type = arg;
    } else if (arg == "--log-events" or arg == "-v") {
      trace = true;
    } else {
      return usage(argv[0]);
    }
  }

  if (trace) {
    util::event_log = &std::cerr;
    log_event_ln("[demo] event logging enabled (backend: " << type << ')');
  }

  terminal.set_type(type);
  auto requested_backend = std::make_shared<std::string>();
  auto demo = build_tree_demo(type, requested_backend);

  for (;;) {
    terminal.set_title("tui++ Tree demo - " + type);
    terminal.run_event_loop();
    if (requested_backend->empty()) {
      break;
    }
    type = *requested_backend;
    requested_backend->clear();
    terminal.set_type(type);
    demo.state->backend = type;
    laf::update_ui_tree(*demo.frame);
    apply_metric_sizes(*demo.state);
    laf::reattach_frame(demo.frame);
    demo.state->tree->request_focus(FocusEvent::Cause::ACTIVATION);
    demo.state->status->refresh();
  }
}
