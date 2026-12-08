#pragma once

#include <tui++/table/TableCellRenderer.h>

#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace tui {
class Component;
}

namespace editor {

// Creates and owns the live sample components painted in the third column.
// A sample is a normal component, detached from the frame, sized by the
// renderer at paint time. Samples are rebuilt by refresh() after a theme
// apply, so their UI delegates read the new theme.
class PreviewRegistry {
public:
  std::shared_ptr<tui::Component> get(std::string const &target);

  // The sample's full height, or a compact one for a property row, in screen
  // units. The table uses it as the row's preferred height.
  int height(std::string const &target, bool compact) const;

  void refresh();

private:
  std::unordered_map<std::string, std::shared_ptr<tui::Component>> samples;

  std::shared_ptr<tui::Component> create(std::string const &target);
  static int rows_for(std::string_view name);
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
