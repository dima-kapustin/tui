#include <tui++/ListSelectionModel.h>

#include <algorithm>

namespace tui {

size_t ListSelectionModel::get_min_selection_index() const {
  return this->selected.empty() ? NO_SELECTION : *this->selected.begin();
}

size_t ListSelectionModel::get_max_selection_index() const {
  return this->selected.empty() ? NO_SELECTION : *this->selected.rbegin();
}

size_t ListSelectionModel::get_anchor_selection_index() const {
  return this->anchor;
}

size_t ListSelectionModel::get_lead_selection_index() const {
  return this->lead;
}

bool ListSelectionModel::is_selected_index(size_t index) const {
  return this->selected.contains(index);
}

std::vector<size_t> ListSelectionModel::get_selected_indices() const {
  return { this->selected.begin(), this->selected.end() };
}

void ListSelectionModel::set_selection_mode(SelectionMode mode) {
  if (this->mode == mode) {
    return;
  }
  this->mode = mode;
  auto const selected = this->selected;
  auto const anchor = this->anchor;
  auto const lead = this->lead;
  normalize();
  if (this->selected != selected or this->anchor != anchor or this->lead != lead) {
    notify();
  }
}

void ListSelectionModel::set_selected_index(size_t index) {
  if (index == NO_SELECTION) {
    clear_selection();
    return;
  }
  if (this->selected.size() == 1 and this->selected.contains(index) and this->anchor == index and this->lead == index) {
    return;
  }
  this->selected.clear();
  this->selected.insert(index);
  this->anchor = this->lead = index;
  notify();
}

void ListSelectionModel::add_selection_index(size_t index) {
  if (index == NO_SELECTION) {
    return;
  }
  if (this->mode == SINGLE_SELECTION) {
    set_selected_index(index);
    return;
  }
  if (this->mode == SINGLE_INTERVAL_SELECTION and not this->selected.empty()) {
    auto from = std::min(index, get_min_selection_index());
    auto to = std::max(index, get_max_selection_index());
    if (from != get_min_selection_index() or to != get_max_selection_index()) {
      set_selection_interval(from, to);
    }
    return;
  }
  if (this->selected.insert(index).second) {
    this->anchor = this->lead = index;
    notify();
  } else {
    this->lead = index;
  }
}

void ListSelectionModel::remove_selection_index(size_t index) {
  if (this->selected.erase(index) == 0) {
    return;
  }
  clamp_anchor_and_lead();
  normalize();
  notify();
}

void ListSelectionModel::set_selection_interval(size_t from, size_t to) {
  if (from == NO_SELECTION or to == NO_SELECTION) {
    return;
  }
  if (from > to) {
    std::swap(from, to);
  }
  if (this->mode == SINGLE_SELECTION) {
    set_selected_index(to);
    return;
  }
  auto unchanged = this->selected.size() == to - from + 1 //
      and *this->selected.begin() == from //
      and *this->selected.rbegin() == to;
  if (unchanged) {
    this->anchor = from;
    this->lead = to;
    return;
  }
  this->selected.clear();
  for (auto i = from; i <= to; ++i) {
    this->selected.insert(i);
  }
  this->anchor = from;
  this->lead = to;
  notify();
}

void ListSelectionModel::clear_selection() {
  if (this->selected.empty()) {
    return;
  }
  this->selected.clear();
  this->anchor = this->lead = NO_SELECTION;
  notify();
}

bool ListSelectionModel::retain_selection_below(size_t count) {
  if (this->selected.empty()) {
    return false;
  }
  auto const selected = this->selected.size();
  auto const anchor = this->anchor;
  auto const lead = this->lead;
  if (count == 0) {
    this->selected.clear();
  } else {
    this->selected.erase(this->selected.lower_bound(count), this->selected.end());
  }
  clamp_anchor_and_lead();
  normalize();
  auto const changed = this->selected.size() != selected or this->anchor != anchor or this->lead != lead;
  if (changed) {
    notify();
  }
  return changed;
}

void ListSelectionModel::normalize() {
  if (this->selected.empty()) {
    this->anchor = this->lead = NO_SELECTION;
    return;
  }
  if (this->mode == SINGLE_SELECTION) {
    auto keep = this->lead != NO_SELECTION and this->selected.contains(this->lead) ? this->lead : *this->selected.begin();
    this->selected.clear();
    this->selected.insert(keep);
    this->anchor = this->lead = keep;
    return;
  }
  if (this->mode == SINGLE_INTERVAL_SELECTION) {
    // Keep the contiguous run that holds the lead; a removal that split the
    // selection drops the run on the other side of the gap.
    auto lead = this->lead != NO_SELECTION and this->selected.contains(this->lead) ? this->lead : *this->selected.begin();
    auto first = lead;
    while (first > 0 and this->selected.contains(first - 1)) {
      --first;
    }
    auto last = lead;
    while (last != std::numeric_limits<size_t>::max() and this->selected.contains(last + 1)) {
      ++last;
    }
    this->selected.erase(this->selected.begin(), this->selected.lower_bound(first));
    this->selected.erase(this->selected.upper_bound(last), this->selected.end());
    if (not this->selected.contains(this->anchor)) {
      this->anchor = first;
    }
    this->lead = lead;
  }
}

void ListSelectionModel::clamp_anchor_and_lead() {
  if (this->selected.empty()) {
    this->anchor = this->lead = NO_SELECTION;
    return;
  }
  if (this->anchor == NO_SELECTION or not this->selected.contains(this->anchor)) {
    this->anchor = *this->selected.begin();
  }
  if (this->lead == NO_SELECTION or not this->selected.contains(this->lead)) {
    this->lead = *this->selected.rbegin();
  }
}

void ListSelectionModel::notify() {
  fire_event<ChangeEvent>(shared_from_this());
}

}
