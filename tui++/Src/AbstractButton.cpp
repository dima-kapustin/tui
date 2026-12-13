#include <tui++/AbstractButton.h>

#include <tui++/Icon.h>
#include <tui++/ButtonGroup.h>
#include <tui++/OverlayLayout.h>
#include <tui++/event/FocusEvent.h>

#include <thread>

namespace tui {

void AbstractButton::init() {
  base::init();
  set_alignment_x(LEFT_ALIGNMENT);
  set_alignment_y(CENTER_ALIGNMENT);

  // Remember whether the focus came from a click (see is_focus_from_mouse),
  // and repaint as the underline comes and goes: focus events do not repaint
  // by themselves.
  add_listener([this](FocusEvent &e) {
    if (e.id == FocusEvent::FOCUS_GAINED) {
      this->focus_from_mouse = e.cause == FocusEvent::Cause::MOUSE_EVENT;
    }
    repaint();
  });
}

std::string AbstractButton::to_string() const {
  // The button's own label reads better than its id; an explicit name (see
  // Component::set_name) still wins over the label.
  if (this->name.empty()) {
    if (auto const &text = get_text(); not text.empty()) {
      return describe(text);
    }
  }
  return Component::to_string();
}

void AbstractButton::add_impl(const std::shared_ptr<Component> &c, const Constraints &constraints, int z_order) {
  if (not this->layout) {
    set_layout(std::make_shared<OverlayLayout>(this));
  }
  base::add_impl(c, constraints, z_order);
}

void AbstractButton::set_model(std::shared_ptr<ButtonModel> const &model) {
  if (this->model) {
    this->model->remove_listener(this->change_listener);
    this->model->remove_listener(this->action_listener);
    this->model->remove_listener(this->item_listener);
  }

  if (model) {
    model->add_listener(this->change_listener);
    model->add_listener(this->action_listener);
    model->add_listener(this->item_listener);
  }

  this->model = model;
}

void AbstractButton::state_changed(ChangeEvent &e) {
  if (is_enabled() != this->model->is_enabled()) {
    set_enabled(model->is_enabled());
  }
  update_mnemonic_properties();
  fire_event < ChangeEvent > (shared_from_this());
  repaint();
}

void AbstractButton::item_state_changed(ItemEvent &e) {
  fire_event < ItemEvent > (shared_from_this(), e.type());
  if (should_update_selected_state_from_action()) {
    if (this->action) {
      this->action->set_selected(is_selected());
    }
  }
}

void AbstractButton::action_performed(ActionEvent &e) {
  auto &action_command = e.action_command.empty() ? get_action_command() : e.action_command;
  fire_event < ActionEvent > (shared_from_this(), action_command, e.modifiers, e.when);
}

void AbstractButton::action_property_changed(PropertyChangeEvent &e) {
  if (e.property_name == Action::NAME) {
    if (not get_hide_action_text()) {
      set_text(this->action->get_name());
    }
  } else if (e.property_name == "enabled") {
    set_enabled_from_action();
  } else if (e.property_name == Action::SHORT_DESCRIPTION) {
    set_tool_tip_text(this->action->get_short_description());
  } else if (e.property_name == Action::MNEMONIC) {
    set_mnemonic(this->action->get_mnemonic());
  } else if (e.property_name == Action::ACTION_COMMAND) {
    set_text(this->action->get_action_command());
  } else if (e.property_name == Action::SELECTED and should_update_selected_state_from_action()) {
    set_selected_from_action();
  } else if (e.property_name == Action::DISPLAYED_MNEMONIC_INDEX) {
    set_displayed_mnemonic_index_from_action();
  }
}

void AbstractButton::configure_properties_from_action() {
  set_mnemonic(this->action->get_mnemonic());
  set_text(not get_hide_action_text() ? this->action->get_name() : std::string { });
  set_tool_tip_text(this->action->get_short_description());
  set_action_command(this->action->get_action_command());
  set_enabled_from_action();
  set_displayed_mnemonic_index_from_action();
  if (should_update_selected_state_from_action()) {
    set_selected_from_action();
  }
}

void AbstractButton::set_action(const std::shared_ptr<Action> &action) {
  static_assert(detail::has_bool_operator_v<std::shared_ptr<Action>>);
  if (this->action != action) {
    auto old_action = this->action.value();
    this->action = action;
    if (old_action) {
      remove_listener(old_action);
      old_action->remove_property_change_listener(this->action_property_change_listener);
    }

    configure_properties_from_action();

    if (action) {
      add_listener(this->action.value());
      this->action->add_property_change_listener(this->action_property_change_listener);
    }
  }
}

void AbstractButton::set_mnemonic(Char const &mnemonic) {
  this->model->set_mnemonic(mnemonic);
  update_mnemonic_properties();
}

void AbstractButton::set_displayed_mnemonic_index(int index) {
  auto const &text = get_text();
  if (index < -1 or index >= (int) text.length()) {
    throw std::invalid_argument(std::format("index == {}", index));
  }

  auto old_index = this->displayed_mnemonic_index.value();
  this->displayed_mnemonic_index = index;
  if (old_index != index) {
    revalidate();
    repaint();
  }
}

void AbstractButton::update_mnemonic_properties() {
  auto old_mnemonic = this->mnemonic;
  this->mnemonic = this->model->get_mnemonic();
  if (this->mnemonic != old_mnemonic) {
    update_displayed_mnemonic_index(get_text(), this->mnemonic);

    revalidate();
    repaint();
  }
}

void AbstractButton::update_displayed_mnemonic_index(std::string const &text, Char const &mnemonic) {
  auto index = -1;
  if (auto pos = text.find(mnemonic); pos != text.npos) {
    index = (int) pos;
  }
  set_displayed_mnemonic_index(index);
}

void AbstractButton::set_enabled_from_action() {
  // Through the virtual setter: the button's override syncs the model (and a
  // menu item's drops its armed state), so an action-disabled row cannot be
  // armed or clicked through the still-enabled model.
  set_enabled(this->action->is_enabled());
}

void AbstractButton::set_selected_from_action() {
  if (auto selected = this->action->is_selected(); selected != is_selected()) {
    set_selected(selected);
    if (not selected and is_selected() and this->model) {
      if (auto group = this->model->get_group()) {
        group->clear_selection();
      }
    }
  }
}

void AbstractButton::set_displayed_mnemonic_index_from_action() {
  auto index = this->action->get_displayed_mnemonic_index();
  if (auto const &text = get_text(); (int) text.length() <= index) {
    index = -1;
  }
  set_displayed_mnemonic_index(index);
}

void AbstractButton::do_click(std::chrono::milliseconds const &press_time) {
  auto size = get_size();
  this->model->set_armed(true);
  this->model->set_pressed(true);
  paint_immediately(0, 0, size.width, size.height);

  std::this_thread::sleep_for(press_time);

  this->model->set_pressed(false);
  this->model->set_armed(false);
}

void AbstractButton::set_icon(std::shared_ptr<Icon const> const &icon) {
  if (this->icon != icon) {
    auto old_icon = this->icon.value();
    this->icon = icon;

    if (not this->icon or not old_icon or //
        this->icon->get_icon_width() != old_icon->get_icon_width() or //
        this->icon->get_icon_height() != old_icon->get_icon_height()) {
      revalidate();
    }
    repaint();
  }
}

void AbstractButton::set_disabled_icon(std::shared_ptr<Icon const> const &icon) {
  if (this->disabled_icon != icon) {
    auto old_icon = this->disabled_icon.value();
    this->disabled_icon = icon;

    if (not is_enabled()) {
      if (not this->disabled_icon or not old_icon or //
          this->disabled_icon->get_icon_width() != old_icon->get_icon_width() or //
          this->disabled_icon->get_icon_height() != old_icon->get_icon_height()) {
        revalidate();
      }
      repaint();
    }
  }
}

void AbstractButton::set_icon_text_gap(unsigned gap) {
  if (this->icon_text_gap != gap) {
    this->icon_text_gap = gap;
    revalidate();
    repaint();
  }
}

}
