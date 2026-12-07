#pragma once

#include <tui++/Layout.h>

namespace tui {

class FlowLayout: public AbstractLayout {
public:
  enum Alignment {
    /**
     * This value indicates that each row of components should be left-justified.
     */
    LEFT = 0,

    /**
     * This value indicates that each row of components should be centered.
     */
    CENTER = 1,

    /**
     * This value indicates that each row of components should be right-justified.
     */
    RIGHT = 2,

    /**
     * This value indicates that each row of components should be justified to the leading edge of the container's orientation, for example,
     * to the left in left-to-right orientations.
     */
    LEADING = 3,

    /**
     * This value indicates that each row of components should be justified to the trailing edge of the container's orientation, for
     * example, to the right in left-to-right orientations.
     */
    TRAILING = 4,
  };

private:
  Alignment align;

  /**
   * The horizontal gap: the space between components and between the
   * components and the container's borders.
   */
  int hgap;

  /**
   * The vertical gap: the space between rows and between the rows and the
   * container's borders.
   */
  int vgap;

private:
  int move_components(Component &target, int x, int y, int width, int height, size_t row_start, size_t row_end, bool ltr);

public:
  /**
   * Constructs a flow layout with centered alignment, a 1-unit horizontal gap
   * and no vertical gap.
   */
  FlowLayout() :
      FlowLayout(CENTER, 1, 0) {
  }

  /**
   * Constructs a flow layout with the given alignment and horizontal and
   * vertical gaps.
   */
  FlowLayout(Alignment align, int hgap, int vgap) :
      align(align), hgap(hgap), vgap(vgap) {
  }

public:
  std::optional<Dimension> get_minimum_layout_size(const std::shared_ptr<const Component> &target) override;

  std::optional<Dimension> get_preferred_layout_size(const std::shared_ptr<const Component> &target) override;

  // A flow container is free to grow: a FlowLayout panel nested in a BoxLayout
  // column must stretch to the column width, and without this override the
  // base Layout's empty maximum is cached and the box layout collapses the
  // panel to zero width.
  std::optional<Dimension> get_maximum_layout_size(const std::shared_ptr<const Component> &target) override;

  void layout(const std::shared_ptr<Component> &target) override;
};

}
