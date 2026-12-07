#pragma once

#include <tui++/Object.h>

#include <tui++/ListModel.h>

#include <memory>
#include <optional>
#include <string>

namespace tui {

// The items and the selection behind a ComboBox. The model is the single
// source of truth for both; a ChangeEvent announces any contents or selection
// change, and the ComboBox listens to its model so a replacement model
// (set_model) drives the component the same way the default one does. The
// items are a ListModel, so the same model can back a List.
//
// The selection is index based; the index is equivalent to identifying an item
// by its text, which the TUI has to render anyway. No selection -- an editable
// combo whose field holds text that matches no item -- is `std::nullopt`.
class ComboBoxModel: public ListModel {
public:
  virtual ~ComboBoxModel() = default;

  virtual size_t get_size() const = 0;

  virtual std::string get_item_at(size_t index) const = 0;

  virtual std::optional<size_t> get_selected_index() const = 0;

  virtual void set_selected_index(std::optional<size_t> index) = 0;

  // ---- mutations. The default implementations do nothing: a custom model
  // implements only what its items support (a DefaultComboBoxModel
  // implements all of them). The ComboBox mutation helpers degrade
  // gracefully on a read-only model.

  virtual void add_item(std::string const &item) {
  }

  virtual void insert_item_at(std::string const &item, size_t index) {
  }

  virtual void remove_item_at(size_t index) {
  }

  virtual void remove_all_items() {
  }
};

}
