#include "GraphApp.h"

#include <tui++/BorderLayout.h>
#include <tui++/ButtonGroup.h>
#include <tui++/Char.h>
#include <tui++/Frame.h>
#include <tui++/graph/GraphView.h>
#include <tui++/KeyStroke.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/RadioButtonMenuItem.h>
#include <tui++/ScrollPane.h>
#include <tui++/Screen.h>
#include <tui++/StatusBar.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/event/ActionEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/WindowEvent.h>
#include <tui++/graph/LayeredLayout.h>

#include <cstdio>
#include <functional>
#include <string>
#include <utility>

using namespace tui;

namespace app {

namespace {


std::shared_ptr<RadioButtonMenuItem> add_radio(std::shared_ptr<Menu> const &menu,
                                               std::shared_ptr<ButtonGroup> const &group,
                                               std::string text, bool selected, std::function<void()> action) {
  auto item = make_component<RadioButtonMenuItem>(std::move(text));
  item->set_selected(selected);
  group->add(item);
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

std::vector<Color> theme_palette() {
  auto palette = std::vector<Color> { };
  for (auto i = 1; i <= 8; ++i) {
    if (auto color = laf::LookAndFeel::get<std::optional<Color>>("GraphView.PaletteColor" + std::to_string(i))) {
      palette.push_back(*color);
    }
  }
  return palette;
}

std::string width_label(int width) {
  return width == 0 ? "Off" : std::to_string(width) + " cells";
}

}

GraphApp::GraphApp() = default;
GraphApp::~GraphApp() = default;

std::shared_ptr<GraphApp> GraphApp::build(graph::Graph graph, graph::LayoutOptions options, std::string backend) {
  auto app = std::shared_ptr<GraphApp>(new GraphApp());
  app->graph = std::move(graph);
  app->options = std::move(options);
  app->backend = std::move(backend);
  app->build_ui();
  return app;
}

void GraphApp::set_backend(std::string next) {
  this->backend = std::move(next);
  this->options.palette = theme_palette();
  relayout();
}

std::optional<std::string> GraphApp::take_backend_request() {
  auto result = std::move(this->requested_backend);
  this->requested_backend.reset();
  return result;
}

void GraphApp::build_ui() {
  if (this->options.palette.empty()) {
    this->options.palette = theme_palette();
  }
  this->frame = make_component<Frame>();
  this->frame->set_title("tui++graph");
  this->frame->set_size(screen.get_size());
  this->frame->add_listener([](WindowEvent &event) {
    if (event.id == WindowEvent::WINDOW_CLOSED) {
      terminal.shutdown();
    }
  });

  auto content = this->frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());

  this->view = make_component<GraphView>();
  auto scroll = make_component<ScrollPane>();
  scroll->set_vertical_scroll_bar_policy(ScrollPane::VERTICAL_SCROLLBAR_AS_NEEDED);
  scroll->set_horizontal_scroll_bar_policy(ScrollPane::HORIZONTAL_SCROLLBAR_AS_NEEDED);
  scroll->set_viewport_view(this->view);
  content->add(scroll, BorderLayout::CENTER);

  this->status = make_component<StatusBar>();
  content->add(this->status, BorderLayout::SOUTH);

  auto bar = make_component<MenuBar>();
  auto file_menu = make_component<Menu>("File");
  file_menu->set_mnemonic('F');
  auto exit_item = make_component<MenuItem>("Exit", Char { 'x' });
  exit_item->set_accelerator(KeyStroke { KeyEvent::VK_Q, InputEvent::CTRL_DOWN });
  exit_item->add_listener([](ActionEvent &) {
    terminal.shutdown();
  });
  file_menu->add(exit_item);
  bar->add(file_menu);

  auto graph_menu = make_component<Menu>("Graph");
  graph_menu->set_mnemonic('G');

  auto make_group = [this] {
    auto group = std::make_shared<ButtonGroup>();
    this->groups.push_back(group);
    return group;
  };

  auto flow_group = make_group();
  auto flow_menu = make_component<Menu>("Flow");
  add_radio(flow_menu, flow_group, "Down", this->options.flow == graph::FlowDirection::DOWN, [this] {
    this->options.flow = graph::FlowDirection::DOWN;
    relayout();
  });
  add_radio(flow_menu, flow_group, "Right", this->options.flow == graph::FlowDirection::RIGHT, [this] {
    this->options.flow = graph::FlowDirection::RIGHT;
    relayout();
  });
  graph_menu->add(flow_menu);

  auto node_shape_group = make_group();
  auto node_shape_menu = make_component<Menu>("Node Shape");
  add_radio(node_shape_menu, node_shape_group, "Square", not this->options.rounded_nodes, [this] {
    set_node_shape(false);
  });
  add_radio(node_shape_menu, node_shape_group, "Rounded", this->options.rounded_nodes, [this] {
    set_node_shape(true);
  });
  graph_menu->add(node_shape_menu);

  auto edge_shape_group = make_group();
  auto edge_shape_menu = make_component<Menu>("Edge Corners");
  add_radio(edge_shape_menu, edge_shape_group, "Square", not this->options.rounded_edges, [this] {
    this->options.rounded_edges = false;
    relayout();
  });
  add_radio(edge_shape_menu, edge_shape_group, "Rounded", this->options.rounded_edges, [this] {
    this->options.rounded_edges = true;
    relayout();
  });
  graph_menu->add(edge_shape_menu);

  static constexpr int widths[] = { 0, 8, 12, 16, 20, 24, 32 };

  auto node_width_group = make_group();
  auto node_width_menu = make_component<Menu>("Node Label Width");
  for (auto width : widths) {
    add_radio(node_width_menu, node_width_group, width_label(width),
              this->options.max_node_label_width == width, [this, width] {
                this->options.max_node_label_width = width;
                relayout();
              });
  }
  graph_menu->add(node_width_menu);

  auto edge_width_group = make_group();
  auto edge_width_menu = make_component<Menu>("Edge Label Width");
  for (auto width : widths) {
    add_radio(edge_width_menu, edge_width_group, width_label(width),
              this->options.max_edge_label_width == width, [this, width] {
                this->options.max_edge_label_width = width;
                relayout();
              });
  }
  graph_menu->add(edge_width_menu);

  auto color_group = make_group();
  auto color_menu = make_component<Menu>("Edge Color");
  add_radio(color_menu, color_group, "None", this->options.edge_color == graph::EdgeColorMode::NONE, [this] {
    this->options.edge_color = graph::EdgeColorMode::NONE;
    relayout();
  });
  add_radio(color_menu, color_group, "Source", this->options.edge_color == graph::EdgeColorMode::SOURCE, [this] {
    this->options.edge_color = graph::EdgeColorMode::SOURCE;
    relayout();
  });
  add_radio(color_menu, color_group, "Target", this->options.edge_color == graph::EdgeColorMode::TARGET, [this] {
    this->options.edge_color = graph::EdgeColorMode::TARGET;
    relayout();
  });
  graph_menu->add(color_menu);

  bar->add(graph_menu);

  auto laf_menu = laf::create_look_and_feel_menu(this->backend, [this](std::string next) {
    this->requested_backend = std::move(next);
    terminal.shutdown();
  });
  this->groups.push_back(laf_menu.group);
  bar->add(laf_menu.menu);

  this->frame->set_menu_bar(bar);

  relayout();
  this->frame->set_visible(true);
}

void GraphApp::set_node_shape(bool rounded) {
  for (auto &node : this->graph.get_nodes()) {
    node.shape = std::nullopt;
  }
  this->options.rounded_nodes = rounded;
  relayout();
}

void GraphApp::relayout() {
  auto scene = graph::LayeredLayout { }.layout(this->graph, this->options);
  auto const node_count = this->graph.get_nodes().size();
  auto const edge_count = this->graph.get_edges().size();
  this->view->set_scene(std::make_shared<GraphScene>(std::move(scene)));
  if (this->status) {
    this->status->set_text(StatusBar::Slot::START,
                           std::to_string(node_count) + " nodes, " + std::to_string(edge_count) + " edges");
    this->status->set_text(StatusBar::Slot::CENTER,
                           std::string("node label ") + width_label(this->options.max_node_label_width) +
                               ", edge label " + width_label(this->options.max_edge_label_width));
    this->status->set_text(StatusBar::Slot::END, "hover a shortened label to expand it");
  }
}

}
