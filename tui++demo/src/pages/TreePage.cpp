// The tree page: a 30+ node project hierarchy in a ScrollPane with a custom
// cell renderer. Up/Down select, Right/Left expand and collapse, Enter
// toggles, F2 or Edit > Rename edits in place; the status line follows the
// selection, expansion and backend.

#include "../DemoPage.h"
#include "../MenuUtil.h"
#include "Pages.h"

#include <tui++/BorderLayout.h>
#include <tui++/ButtonGroup.h>
#include <tui++/Color.h>
#include <tui++/tree/DefaultTreeModel.h>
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

namespace tui::demo {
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

class TreePage final: public DemoPage {
public:
  std::string get_title() const override {
    return "Tree";
  }

  std::vector<std::string> description() const override {
    return {
      "A 30+ node project hierarchy in a ScrollPane with a custom cell renderer:",
      "selection, expansion, a status line and F2/Edit > Rename in place.",
    };
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    auto edit = make_component<Menu>("Edit");
    edit->set_mnemonic('E');
    add_item(edit, "Rename", 'R', [this] {
      if (this->state and this->state->tree) {
        this->state->tree->start_editing();
      }
    });
    return { edit };
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());
    this->state = std::make_shared<DemoState>();
    this->state->backend = get_backend();

    auto tree = make_component<Tree>();
    this->state->tree = tree;
    tree->set_name("project tree");
    auto project = make_project_tree();
    tree->set_model(std::make_shared<DefaultTreeModel>(project.root));
    tree->set_expanded(project.src, true);
    tree->set_expanded(project.components, true);
    tree->set_expanded(project.terminal, true);
    tree->set_cell_renderer(std::make_shared<MarkerTreeCellRenderer>());

    auto pane = make_component<ScrollPane>();
    pane->set_name("tree scroll pane");
    pane->set_background_color(Color { 10, 12, 18 });
    pane->set_viewport_view(tree);
    add(pane, BorderLayout::CENTER);

    auto status = make_component<StatusLine>();
    this->state->status = status;
    status->set_background_color(Color { 8, 10, 15 });
    status->set_foreground_color(Color { 130, 140, 160 });
    status->set_name("status line");
    apply_metric_sizes(*this->state);
    add(status, BorderLayout::SOUTH);

    status->text = [state = this->state] {
      return status_text(*state);
    };
    tree->get_selection_model()->add_listener([status](TreeSelectionEvent &) {
      status->refresh();
    });
    tree->add_listener([status](TreeExpansionEvent &) {
      status->refresh();
    });
    tree->get_model()->add_listener([status](ChangeEvent &) {
      status->refresh();
    });
    status->refresh();
  }

  void apply_backend() override {
    if (this->state) {
      this->state->backend = get_backend();
      apply_metric_sizes(*this->state);
      this->state->status->refresh();
    }
  }

private:
  std::shared_ptr<DemoState> state;
};

}

std::shared_ptr<DemoPage> make_tree_page() {
  return make_component<TreePage>();
}

}
