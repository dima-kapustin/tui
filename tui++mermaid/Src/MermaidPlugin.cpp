#include <tui++/mermaid/MermaidPlugin.h>

#include <tui++/mermaid/DiagramView.h>

#include "MermaidInternal.h"

#include <tui++/Component.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/graph/GraphView.h>

#include <algorithm>
#include <string>

namespace tui::mermaid {

namespace {

// The layout works in backend units: cells on text, pixels on sixel. A scene's
// size is in cells and is scaled by the terminal cell before it reaches the
// document layout, so the reserved rows match what the delegate paints.
Dimension backend_size(Dimension cells) {
  auto metrics = screen.get_text_metrics();
  if (not metrics) {
    return cells;
  }
  auto const cell_width = std::max(1, metrics->get_char_width('M'));
  auto const cell_height = std::max(1, metrics->get_line_height());
  return { cells.width * cell_width, cells.height * cell_height };
}

class GraphContent final: public markdown::BlockContent {
  std::shared_ptr<GraphScene const> scene;

public:
  explicit GraphContent(std::shared_ptr<GraphScene const> scene) :
      scene(std::move(scene)) {
  }

  Dimension get_preferred_size(int) const override {
    return backend_size(this->scene->size);
  }

  std::shared_ptr<Component> create_view() const override {
    auto view = make_component<GraphView>();
    view->set_scene(this->scene, false);
    return view;
  }
};

class SceneContent final: public markdown::BlockContent {
  std::shared_ptr<DiagramScene const> scene;

public:
  explicit SceneContent(std::shared_ptr<DiagramScene const> scene) :
      scene(std::move(scene)) {
  }

  Dimension get_preferred_size(int) const override {
    return backend_size(this->scene->size);
  }

  std::shared_ptr<Component> create_view() const override {
    return make_component<DiagramView>(this->scene);
  }
};

// The mermaid plugin: it claims fenced blocks whose info word is `mermaid`
// (any case) and parses the whole diagram vocabulary in detail::parse_mermaid.
class MermaidPlugin final: public markdown::BlockPlugin {
public:
  bool handles(markdown::Block const &block) const override {
    if (block.kind != markdown::Block::Kind::CODE) {
      return false;
    }
    auto const info = detail::trim(block.info);
    auto const word = info.find_first_of(" \t");
    return detail::lower(word == std::string_view::npos ? info : info.substr(0, word)) == "mermaid";
  }

  std::shared_ptr<markdown::BlockContent const> parse(markdown::Block const &block) const override {
    auto text = std::string { };
    for (auto const &line : block.code_lines) {
      text += line;
      text += '\n';
    }
    auto outcome = detail::parse_mermaid(text);
    if (outcome.graph) {
      return std::make_shared<GraphContent>(std::move(outcome.graph));
    }
    if (outcome.scene) {
      return std::make_shared<SceneContent>(std::move(outcome.scene));
    }
    return { };
  }
};

}

std::shared_ptr<markdown::BlockPlugin> create_mermaid_plugin() {
  return std::make_shared<MermaidPlugin>();
}

}
