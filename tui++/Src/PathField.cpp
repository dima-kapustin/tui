#include <tui++/PathField.h>

#include <tui++/List.h>
#include <tui++/ListModel.h>
#include <tui++/Popup.h>
#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/FocusEvent.h>

#include <algorithm>
#include <cctype>
#include <system_error>

namespace tui {

namespace {

constexpr auto MAX_CANDIDATES = std::size_t { 12 };

std::string lower_extension(std::filesystem::path const &path) {
  auto extension = path.extension().string();
  std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) {
    return char(std::tolower(c));
  });
  return extension;
}

bool starts_with(std::string const &value, std::string const &prefix) {
  return value.size() >= prefix.size() and value.compare(0, prefix.size(), prefix) == 0;
}

}

PathField::PathField(int columns) :
    base(columns) {
  set_name("path field");
}

PathField::~PathField() = default;

void PathField::init() {
  base::init();

  this->candidate_model = std::make_shared<DefaultListModel>();
  this->candidate_list = make_component<List>(this->candidate_model);
  this->candidate_list->set_focusable(false);
  this->candidate_list->add_listener([this](ActionEvent &) {
    if (auto index = this->candidate_list->get_selected_index()) {
      choose(*index);
    }
  });

  add_listener([this](ChangeEvent &) {
    if (not this->applying and is_focus_owner()) {
      refresh_completion();
    }
  });
  add_listener([this](FocusEvent &e) {
    if (e.id == FocusEvent::FOCUS_LOST) {
      hide_completion();
    }
  });
}

void PathField::set_kind(Kind kind) {
  this->kind = kind;
}

void PathField::set_filter(std::function<bool(std::filesystem::path const&)> filter) {
  this->filter = std::move(filter);
}

void PathField::set_extensions(std::vector<std::string> extensions) {
  this->extensions.clear();
  for (auto &extension : extensions) {
    if (not extension.empty() and extension.front() != '.') {
      extension.insert(extension.begin(), '.');
    }
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) {
      return char(std::tolower(c));
    });
    this->extensions.push_back(std::move(extension));
  }
}

void PathField::set_submit_handler(std::function<void(std::filesystem::path const&)> handler) {
  this->submit_handler = std::move(handler);
}

std::filesystem::path PathField::get_path() const {
  return std::filesystem::path(get_text());
}

void PathField::set_path(std::filesystem::path const& path) {
  set_text(path.string());
  set_caret_position(get_text().size());
}

void PathField::on_key_pressed(KeyEvent &e) {
  if (e.id == KeyEvent::KEY_PRESSED and not e.consumed) {
    if (this->completion_open) {
      switch (e.get_key_code()) {
      case KeyEvent::VK_ESCAPE:
        hide_completion();
        e.consume();
        return;
      case KeyEvent::VK_UP:
        move_completion(-1);
        e.consume();
        return;
      case KeyEvent::VK_DOWN:
        move_completion(1);
        e.consume();
        return;
      case KeyEvent::VK_ENTER:
        if (auto index = this->candidate_list->get_selected_index()) {
          choose(*index);
          e.consume();
          return;
        }
        break;
      default:
        break;
      }
    }
    if (e.get_key_code() == KeyEvent::VK_ENTER and this->submit_handler) {
      this->submit_handler(get_path());
      e.consume();
      return;
    }
  }
  base::on_key_pressed(e);
}

bool PathField::accepts(std::filesystem::path const &path, bool directory) const {
  if (directory) {
    return true;
  }
  if (this->kind == Kind::DIRECTORIES) {
    return false;
  }
  if (not this->extensions.empty()) {
    auto extension = lower_extension(path);
    if (std::ranges::find(this->extensions, extension) == this->extensions.end()) {
      return false;
    }
  }
  if (this->filter and not this->filter(path)) {
    return false;
  }
  return true;
}

void PathField::refresh_completion() {
  auto text = get_text();
  auto path = std::filesystem::path(text);
  auto parent = path.parent_path();
  auto prefix = path.filename().string();
  if (text.empty()) {
    parent = std::filesystem::current_path();
    prefix.clear();
  }
  if (parent.empty()) {
    parent = ".";
  }

  auto collected = std::vector<std::filesystem::path> { };
  auto error = std::error_code { };
  for (auto entry = std::filesystem::directory_iterator(parent, error); not error and entry != std::filesystem::directory_iterator(); entry.increment(error)) {
    auto name = entry->path().filename().string();
    if (not starts_with(name, prefix)) {
      continue;
    }
    auto directory = entry->is_directory(error);
    if (error) {
      error.clear();
      continue;
    }
    if (not accepts(entry->path(), directory)) {
      continue;
    }
    collected.push_back(parent == std::filesystem::path(".") ? std::filesystem::path(name) : entry->path());
    if (collected.size() == MAX_CANDIDATES) {
      break;
    }
  }
  if (error) {
    collected.clear();
  }
  std::ranges::sort(collected, [](auto const &left, auto const &right) {
    return left.string() < right.string();
  });

  this->candidates = collected;
  if (this->candidates.size() == 1) {
    // The single match fills the field; a directory gains the separator that
    // lets the next keystroke list inside it.
    auto value = this->candidates.front();
    auto display = value.string();
    if (std::filesystem::is_directory(value) and (display.empty() or display.back() != char(std::filesystem::path::preferred_separator))) {
      display.push_back(char(std::filesystem::path::preferred_separator));
    }
    hide_completion();
    this->applying = true;
    set_text(display);
    set_caret_position(get_text().size());
    this->applying = false;
    return;
  }

  if (this->candidates.size() > 1) {
    auto items = std::vector<std::string> { };
    items.reserve(this->candidates.size());
    for (auto const &candidate : this->candidates) {
      items.push_back(candidate.string());
    }
    this->candidate_model->set_items(std::move(items));
    this->candidate_list->set_selected_index(0);
    if (not this->popup) {
      auto at = get_location_on_screen();
      this->popup = std::make_unique<Popup>(shared_from_this(), this->candidate_list, at.x, at.y + get_height());
    }
    this->popup->show();
    this->completion_open = true;
    return;
  }

  hide_completion();
}

void PathField::choose(std::size_t index) {
  if (index >= this->candidates.size()) {
    return;
  }
  auto value = this->candidates[index];
  auto display = value.string();
  if (std::filesystem::is_directory(value) and (display.empty() or display.back() != char(std::filesystem::path::preferred_separator))) {
    display.push_back(char(std::filesystem::path::preferred_separator));
  }
  hide_completion();
  this->applying = true;
  set_text(display);
  set_caret_position(get_text().size());
  this->applying = false;
  request_focus(FocusEvent::Cause::ACTIVATION);
}

void PathField::move_completion(int delta) {
  auto selected = this->candidate_list->get_selected_index().value_or(0);
  auto count = this->candidate_list->get_item_count();
  if (count == 0) {
    return;
  }
  auto next = int(selected) + delta;
  next = std::clamp(next, 0, int(count) - 1);
  this->candidate_list->set_selected_index(std::size_t(next));
}

void PathField::hide_completion() {
  if (this->popup) {
    this->popup->hide();
  }
  this->completion_open = false;
}

}
