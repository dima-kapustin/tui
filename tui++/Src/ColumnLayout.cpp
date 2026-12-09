#include <tui++/ColumnLayout.h>
#include <tui++/Component.h>

#include <algorithm>
#include <limits>

namespace tui {

namespace {

// The column's size on one axis: the widest child, and the sum of the
// children's heights plus the gaps between them.
Dimension column_size(std::shared_ptr<const Component> const &target, int gap, Dimension size_of(Component const &)) {
  auto width = 0;
  auto height = 0;
  auto rows = 0;
  for (auto &&c : *target) {
    if (c->is_visible()) {
      auto size = size_of(*c);
      width = std::max(width, size.width);
      height = std::min(height + size.height, std::numeric_limits<int>::max());
      rows += 1;
    }
  }
  if (rows > 1) {
    height = std::min(height + (rows - 1) * gap, std::numeric_limits<int>::max());
  }

  auto insets = target->get_insets();
  return { width + insets.left + insets.right, height + insets.top + insets.bottom };
}

}

std::optional<Dimension> ColumnLayout::get_minimum_layout_size(std::shared_ptr<const Component> const &target) {
  auto lock = target->get_tree_lock();
  return column_size(target, this->gap, [](Component const &c) {
    return c.get_minimum_size();
  });
}

std::optional<Dimension> ColumnLayout::get_preferred_layout_size(std::shared_ptr<const Component> const &target) {
  auto lock = target->get_tree_lock();
  return column_size(target, this->gap, [](Component const &c) {
    return c.get_preferred_size();
  });
}

std::optional<Dimension> ColumnLayout::get_maximum_layout_size(std::shared_ptr<const Component> const &target) {
  auto lock = target->get_tree_lock();
  return column_size(target, this->gap, [](Component const &c) {
    return c.get_maximum_size();
  });
}

void ColumnLayout::layout(std::shared_ptr<Component> const &target) {
  auto lock = target->get_tree_lock();

  auto size = target->get_size();
  auto insets = target->get_insets();
  auto width = std::max(0, size.width - insets.left - insets.right);

  auto y = insets.top;
  auto first = true;
  for (auto &&c : *target) {
    if (not c->is_visible()) {
      continue;
    }
    if (not first) {
      y += this->gap;
    }
    first = false;

    auto preferred = c->get_preferred_size();
    auto cell = std::min(width, std::max(0, c->get_maximum_size().width));
    auto x = insets.left + (width - cell) / 2;
    c->set_bounds(x, y, cell, preferred.height);
    y += preferred.height;
  }
}

}
