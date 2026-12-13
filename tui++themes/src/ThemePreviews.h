#pragma once

#include <tui++/HorizontalAlignment.h>
#include <tui++/Rectangle.h>
#include <tui++/VerticalAlignment.h>
#include <tui++/table/TableCellRenderer.h>

#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

namespace tui {
class Component;
class Theme;
}

namespace editor {

// Creates and owns the live sample components painted in the third column.
// A sample is a normal component, detached from the frame, sized by the
// renderer at paint time. Samples are rebuilt by refresh() from the edited
// preview theme, so their UI delegates read the edits while the editor keeps
// the theme it applied.
class PreviewRegistry {
public:
  std::shared_ptr<tui::Component> get(std::string const &target);

  // The sample's preferred height in screen units.
  int height(std::string const &target);

  // Whether the sample takes the whole merged cell: a container whose look is
  // the area itself (a frame, a dialog, a pane, a scroll pane). Every other
  // sample keeps its preferred size and is placed in the cell.
  static bool fills(std::string const &target);

  // Where the sample is painted inside a merged cell: its preferred size, or
  // the whole cell for a filling sample, placed by the span's alignment.
  tui::Rectangle place(std::string const &target, tui::Rectangle const &cell, tui::HorizontalAlignment horizontal, tui::VerticalAlignment vertical);

  // Rebuilds every sample from `theme`, the picture of the edited document.
  void refresh(std::shared_ptr<tui::Theme> theme);

  std::shared_ptr<tui::Theme> get_theme() const {
    return this->theme;
  }

private:
  std::unordered_map<std::string, std::shared_ptr<tui::Component>> samples;
  std::shared_ptr<tui::Theme> theme;

  std::shared_ptr<tui::Component> create(std::string const &target);
};

class ThemePreviewRenderer: public tui::TableCellRenderer {
  std::shared_ptr<PreviewRegistry> registry;

public:
  explicit ThemePreviewRenderer(std::shared_ptr<PreviewRegistry> registry) :
      registry(std::move(registry)) {
  }

  int get_preferred_height(tui::TableCellMeasure const &measure) const override;

  void paint_cell(tui::Graphics &g, tui::TableCellContext const &context) const override;
};

}
