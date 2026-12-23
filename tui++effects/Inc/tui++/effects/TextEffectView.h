#pragma once

#include <tui++/Component.h>
#include <tui++/effects/CellGrid.h>

#include <memory>

namespace tui {

namespace laf {
class ComponentUI;
}

}

namespace tui::effects {

// Displays a CellGrid, one grid cell per terminal cell: the delegate scales
// every cell by the active backend's text metrics, so the text backend lands
// on cells and the sixel backend on pixels. An empty cell paints nothing, so
// whatever is beneath the view shows through, and the view has no face of its
// own (no theme keys).
class TextEffectView: public Component {
  using base = Component;

public:
  TextEffectView();

  CellGrid& get_grid() {
    return this->grid;
  }

  CellGrid const& get_grid() const {
    return this->grid;
  }

  // Replaces the grid and resizes the view to fit it.
  void set_grid(CellGrid grid);

  // Remeasures the preferred size for the active backend, then installs the
  // delegate (a backend switch rebuilds the screen's metrics).
  virtual void update_ui() override;

protected:
  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;

private:
  void update_preferred_size();

  CellGrid grid;
};

}
