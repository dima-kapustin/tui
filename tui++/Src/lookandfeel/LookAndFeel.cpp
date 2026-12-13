#include <tui++/lookandfeel/LookAndFeel.h>

#include <tui++/ActionMap.h>
#include <tui++/InputMap.h>

#include <utility>

namespace tui::laf {

bool LookAndFeel::load_theme(std::string_view path) {
  auto next = create_theme();
  next->init();
  // An empty path installs the built-in defaults: the demo's "Built-in"
  // theme choice and a reset after a file theme. A loaded file finalizes the
  // values it read; the defaults need the same step.
  if (path.empty()) {
    next->finalize();
  } else if (not next->load_file(path)) {
    return false;
  }
  this->theme = next;
  screen.theme_changed();
  return true;
}

std::shared_ptr<Theme> LookAndFeel::make_theme_text(std::string_view text) const {
  auto theme = create_theme();
  theme->init();
  theme->load_text(text);
  return theme;
}

void LookAndFeel::load_theme_text(std::string_view text) {
  this->theme = make_theme_text(text);
  screen.theme_changed();
}

LookAndFeel::ThemeScope::ThemeScope(std::shared_ptr<Theme> theme) :
    look_and_feel(LookAndFeel::get_current()),
    previous(look_and_feel->theme_override) {
  if (theme) {
    look_and_feel->theme_override = std::move(theme);
  }
}

LookAndFeel::ThemeScope::~ThemeScope() {
  look_and_feel->theme_override = std::move(previous);
}

std::string LookAndFeel::find_scoped_key(Component const *c, std::string_view key) {
  auto theme = get_current_theme();
  auto exists = [&theme](std::string const &candidate) {
    return theme->contains(candidate);
  };

  if (auto *scope = c->get_client_property<std::string>(SCOPE_PROPERTY); scope and not scope->empty()) {
    auto qualified = *scope + "." + std::string(key);
    if (exists(qualified)) {
      return qualified;
    }
    if (auto dot = key.find('.'); dot != std::string_view::npos) {
      qualified = *scope + "." + std::string(key.substr(dot + 1));
      if (exists(qualified)) {
        return qualified;
      }
    }
  }

  for (auto parent = c->get_parent(); parent; parent = parent->get_parent()) {
    if (auto *scope = parent->get_client_property<std::string>(SCOPE_PROPERTY); scope and not scope->empty()) {
      auto qualified = *scope + "." + std::string(key);
      if (exists(qualified)) {
        return qualified;
      }
      break;
    }
  }
  return { };
}

std::shared_ptr<ActionMap> LookAndFeel::get_action_map(Component const *c) {
  for (auto map = c->get_action_map(false); map;) {
    auto parent = map->get_parent();
    if (is_theme_resource(parent)) {
      return parent;
    }
    map = parent;
  }
  return {};
}

std::shared_ptr<InputMap> LookAndFeel::get_input_map(Component const *c, Component::InputCondition condition) {
  for (auto map = c->get_input_map(condition, false); map;) {
    auto parent = map->get_parent();
    if (is_theme_resource(parent)) {
      return parent;
    }
    map = parent;
  }
  return {};
}

void LookAndFeel::replace_input_map(Component *c, Component::InputCondition condition, std::shared_ptr<InputMap> const &new_map) {
  for (auto map = c->get_input_map(condition, new_map != nullptr); map;) {
    auto parent = map->get_parent();
    if (not parent or is_theme_resource(parent)) {
      map->set_parent(new_map);
      break;
    }
    map = parent;
  }

  // A window-wide map's strokes enter the KeyboardManager's registry, so the
  // whole window offers them to this component. The window is resolved when a
  // key is fired, not here: an accelerator may be installed while its
  // component is not in a window yet.
  if (condition == Component::WHEN_IN_FOCUSED_WINDOW) {
    c->register_with_keyboard_manager(false);
  }
}

void LookAndFeel::replace_action_map(Component *c, std::shared_ptr<ActionMap> const &new_map) {
  for (auto map = c->get_action_map(new_map != nullptr); map;) {
    auto parent = map->get_parent();
    if (not parent or is_theme_resource(parent)) {
      map->set_parent(new_map);
      return;
    }
    map = parent;
  }
}

}
