#pragma once

#include <tui++/Object.h>

#include <tui++/event/ChangeEvent.h>
#include <tui++/event/EventSource.h>

#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace tui {

// The items a List shows. A ChangeEvent announces a contents change; the List
// re-measures its content and repaints when it arrives.
class ListModel: public Object, public EventSource<ChangeEvent>, public std::enable_shared_from_this<ListModel> {
public:
  virtual ~ListModel() = default;

  virtual size_t get_size() const = 0;

  virtual std::string get_item_at(size_t index) const = 0;
};

// A mutable, string-backed ListModel. Every structural change fires one
// ChangeEvent.
class DefaultListModel: public ListModel {
  std::vector<std::string> items;

  void fire_contents_changed() {
    fire_event<ChangeEvent>(shared_from_this());
  }

public:
  DefaultListModel() = default;

  explicit DefaultListModel(std::vector<std::string> items) :
      items(std::move(items)) {
  }

  size_t get_size() const override {
    return this->items.size();
  }

  std::string get_item_at(size_t index) const override {
    return this->items.at(index);
  }

  void add_item(std::string const &item) {
    this->items.push_back(item);
    fire_contents_changed();
  }

  void insert_item_at(std::string const &item, size_t index) {
    if (index > get_size()) {
      index = get_size();
    }
    this->items.insert(this->items.begin() + index, item);
    fire_contents_changed();
  }

  void remove_item_at(size_t index) {
    if (index >= get_size()) {
      return;
    }
    this->items.erase(this->items.begin() + index);
    fire_contents_changed();
  }

  void remove_all_items() {
    if (not this->items.empty()) {
      this->items.clear();
      fire_contents_changed();
    }
  }

  void set_items(std::vector<std::string> items) {
    this->items = std::move(items);
    fire_contents_changed();
  }
};

}
