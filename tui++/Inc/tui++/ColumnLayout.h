#pragma once

#include <tui++/Layout.h>

namespace tui {

// Stacks its children vertically, each at its preferred height, and centres
// each one horizontally in the column:
//
//   - a child whose maximum width reaches the column's width stretches to
//     fill it (a preview, a slider row, a grid);
//   - a child with a smaller maximum width keeps that width and is centred
//     (a text field);
//   - `gap` is the pixel space between two rows.
//
// Unlike BoxLayout's aligned cross axis, the horizontal placement depends
// only on the child's own maximum width, so a short row is centred without
// widening the column past its widest child.
class ColumnLayout: public AbstractLayout {
  int gap;

public:
  explicit ColumnLayout(int gap = 0) :
      gap(gap) {
  }

  std::optional<Dimension> get_minimum_layout_size(std::shared_ptr<const Component> const &target) override;
  std::optional<Dimension> get_preferred_layout_size(std::shared_ptr<const Component> const &target) override;
  std::optional<Dimension> get_maximum_layout_size(std::shared_ptr<const Component> const &target) override;

  void layout(std::shared_ptr<Component> const &target) override;
};

}
