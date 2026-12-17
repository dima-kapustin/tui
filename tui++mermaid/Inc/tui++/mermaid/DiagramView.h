#pragma once

#include <tui++/Component.h>
#include <tui++/mermaid/DiagramScene.h>

#include <memory>

namespace tui::mermaid {

// Displays one DiagramScene. The delegate paints the scene's cell coordinates
// through Graphics, scaled by the cell metrics, so the text and sixel backends
// share one paint path: boxes, connectors, labels and fills land on cells on
// text and on pixels on sixel. The theme lookup resolves DiagramView.* keys
// through the view's scope, so a theme nested under MarkdownView styles the
// diagrams of that document only.
class DiagramView: public Component {
public:
  explicit DiagramView(std::shared_ptr<DiagramScene const> scene);

  std::shared_ptr<DiagramScene const> const &get_scene() const {
    return this->scene;
  }

protected:
  std::shared_ptr<laf::ComponentUI> create_ui() override;

private:
  std::shared_ptr<DiagramScene const> scene;
};

}
