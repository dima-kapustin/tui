#pragma once

#include <tui++/Object.h>

#include <tui++/event/ChangeEvent.h>
#include <tui++/event/EventSource.h>

#include <cstddef>
#include <limits>
#include <memory>
#include <set>
#include <vector>

namespace tui {

// The selected rows of a List, in row-index space. The mode bounds what a
// change may leave behind:
//   - SINGLE_SELECTION: at most one row,
//   - SINGLE_INTERVAL_SELECTION: one contiguous run of rows,
//   - MULTIPLE_INTERVAL_SELECTION: any set of rows (the default).
//
// A change fires one ChangeEvent; the List repaints and scrolls the lead row
// into view. Bounds are the List's business: the model stores indices only.
//
// The anchor is the fixed end of a Shift gesture (the row the last plain
// press selected); the lead is the moving end (the row a keyboard move or a
// Shift+click last added).
class ListSelectionModel: public Object, public EventSource<ChangeEvent>, public std::enable_shared_from_this<ListSelectionModel> {
public:
  enum SelectionMode {
    SINGLE_SELECTION,
    SINGLE_INTERVAL_SELECTION,
    MULTIPLE_INTERVAL_SELECTION
  };

  constexpr static auto NO_SELECTION = std::numeric_limits<size_t>::max();

  size_t get_min_selection_index() const;    // NO_SELECTION when empty
  size_t get_max_selection_index() const;    // NO_SELECTION when empty
  size_t get_anchor_selection_index() const; // NO_SELECTION when empty
  size_t get_lead_selection_index() const;   // NO_SELECTION when empty

  bool is_selected_index(size_t index) const;
  bool is_selection_empty() const {
    return this->selected.empty();
  }

  std::vector<size_t> get_selected_indices() const;

  SelectionMode get_selection_mode() const {
    return this->mode;
  }

  // Collapses the selection to what the new mode allows (the lead row when one
  // remains, the first row otherwise) and fires when that changes it.
  void set_selection_mode(SelectionMode mode);

  // Replaces the selection with `index`; NO_SELECTION clears it.
  void set_selected_index(size_t index);

  void add_selection_index(size_t index);
  void remove_selection_index(size_t index);

  // Selects the inclusive range between `from` and `to`, in either order.
  void set_selection_interval(size_t from, size_t to);

  void clear_selection();

  // Drops the rows at or past `count` after a contents change; true when the
  // selection changed (the ChangeEvent is fired here too).
  bool retain_selection_below(size_t count);

private:
  // Restores the mode's invariant after a change.
  void normalize();

  void clamp_anchor_and_lead();

  void notify();

  std::set<size_t> selected;
  size_t anchor = NO_SELECTION;
  size_t lead = NO_SELECTION;
  SelectionMode mode = MULTIPLE_INTERVAL_SELECTION;
};

}
