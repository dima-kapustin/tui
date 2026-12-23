// Exercises the toggleable widgets: ToggleButton, CheckBox and
// RadioButton (with ButtonGroup exclusivity), CheckBoxMenuItem and
// RadioButtonMenuItem (also groupable), and the ComboBox (model, dropdown
// selection and lookup editing).
#include <tui++/Button.h>
#include <tui++/ButtonGroup.h>
#include <tui++/BorderLayout.h>
#include <tui++/BoxLayout.h>
#include <tui++/CheckBox.h>
#include <tui++/CheckBoxMenuItem.h>
#include <tui++/ComboBox.h>
#include <tui++/ComboBoxPopup.h>
#include <tui++/Viewport.h>
#include <tui++/DropDownButton.h>
#include <tui++/List.h>
#include <tui++/DefaultComboBoxModel.h>
#include <tui++/Frame.h>
#include <tui++/KeyboardFocusManager.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/Messages.h>
#include <tui++/Panel.h>
#include <tui++/RadioButton.h>
#include <tui++/RadioButtonMenuItem.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Shadow.h>
#include <tui++/Switch.h>
#include <tui++/SymbolIcon.h>
#include <tui++/Symbols.h>
#include <tui++/TextMetrics.h>
#include <tui++/TextField.h>
#include <tui++/ToggleButton.h>
#include <tui++/Window.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/ComboBoxUI.h>

#include <tui++/ActionMap.h>
#include <tui++/InputMap.h>
#include <tui++/Themable.h>

#include <tui++/event/Event.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

static void drain() {
  while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
  }
}

static std::shared_ptr<Event> dispatch_key(std::shared_ptr<Frame> const &frame, KeyEvent::Type type, KeyEvent::KeyCode code, InputEvent::Modifiers modifiers = InputEvent::NO_MODIFIERS) {
  drain();
  screen.post<KeyEvent>(frame, type, code, modifiers);
  auto event = screen.get_event_queue().pop();
  frame->dispatch_event(*event);
  drain();
  return event;
}

static std::shared_ptr<Event> dispatch_typed(std::shared_ptr<Frame> const &frame, Char c, InputEvent::Modifiers modifiers = InputEvent::NO_MODIFIERS) {
  drain();
  screen.post<KeyEvent>(frame, c, modifiers);
  auto event = screen.get_event_queue().pop();
  frame->dispatch_event(*event);
  drain();
  return event;
}

// Dispatches a mouse wheel event at (x, y), window-local, through the
// window's normal dispatch path (the way the terminal input does).
static std::shared_ptr<Event> dispatch_wheel(std::shared_ptr<Window> const &window, int x, int y, int rotation) {
  drain();
  screen.post<MouseWheelEvent>(window, InputEvent::NO_MODIFIERS, x, y, rotation);
  auto event = screen.get_event_queue().pop();
  window->dispatch_event(*event);
  drain();
  return event;
}

// Presses and releases the left button at (x, y), window-local. The press
// carries its own button-down modifier, as the terminal input reports it, so
// the dispatcher records the pressed component as the release's target.
static void click_window(std::shared_ptr<Window> const &window, int x, int y) {
  drain();
  screen.post<MousePressEvent>(window, MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, x, y, false);
  window->dispatch_event(*screen.get_event_queue().pop());
  screen.post<MousePressEvent>(window, MousePressEvent::MOUSE_RELEASED, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, x, y, false);
  window->dispatch_event(*screen.get_event_queue().pop());
  drain();
}

// The toggle buttons and their grouping.
static void test_toggle_buttons() {
  // A CheckBox is a toggle: a click selects it, the next click clears it;
  // each pick fires exactly one ActionEvent.
  auto check = make_component<CheckBox>("Bold");
  auto check_actions = 0;
  check->add_listener([&check_actions](ActionEvent &) {
    ++check_actions;
  });
  CHECK(not check->is_selected());
  check->do_click(std::chrono::milliseconds::zero());
  CHECK(check->is_selected());
  check->do_click(std::chrono::milliseconds::zero());
  CHECK(not check->is_selected());
  CHECK(check_actions == 2);

  // A plain toggle button keeps its pressed-in state the same way.
  auto toggle = make_component<ToggleButton>("Run");
  toggle->do_click(std::chrono::milliseconds::zero());
  CHECK(toggle->is_selected());
  // The text outline is the two bracket columns beside the label and takes no
  // row of its own: the label's cell is the button's whole height.
  CHECK(toggle->get_preferred_size().height == 1);

  // An icon paints one glyph and reserves exactly that glyph's cell run,
  // measured through the screen's metrics. A fixed one-unit width overlapped
  // the label on the pixel screen, where a cell is 16 pixels wide (see
  // SymbolIcon::get_icon_width).
  auto const metrics = screen.get_text_metrics();
  auto const wide = Char { U'中' };
  auto const icon = SymbolIcon { wide };
  CHECK(icon.get_icon_width() == metrics->get_char_width(wide.get_code()));
  CHECK(icon.get_icon_width() == 2);
  CHECK(icon.get_icon_height() == metrics->get_line_height());

  auto run = make_component<Button>("Run");
  auto const bare_width = run->get_preferred_size().width;
  run->set_icon(std::make_shared<SymbolIcon>(wide));
  CHECK(run->get_preferred_size().width == bare_width + icon.get_icon_width() + int(run->get_icon_text_gap()));

  // Radio buttons are mutually exclusive inside a ButtonGroup: picking a new
  // member clears the previous selection, and re-picking the selected member
  // leaves it selected (a radio cannot be turned off by clicking it).
  auto group = std::make_shared<ButtonGroup>();
  auto a = make_component<RadioButton>("Alpha");
  auto b = make_component<RadioButton>("Beta");
  auto c = make_component<RadioButton>("Gamma");
  group->add(a);
  group->add(b);
  group->add(c);

  a->do_click(std::chrono::milliseconds::zero());
  CHECK(a->is_selected());
  CHECK(not b->is_selected());
  CHECK(not c->is_selected());
  CHECK(group->get_selection() == a->get_model());

  c->do_click(std::chrono::milliseconds::zero());
  CHECK(not a->is_selected());
  CHECK(c->is_selected());
  CHECK(group->get_selection() == c->get_model());

  c->do_click(std::chrono::milliseconds::zero());
  CHECK(c->is_selected());

  // A checkbox inside a group can be cleared by clicking it again (the group
  // only arbitrates NEW selections).
  auto shared = std::make_shared<ButtonGroup>();
  auto box = make_component<CheckBox>("Snap");
  auto radio = make_component<RadioButton>("Grid");
  shared->add(box);
  shared->add(radio);
  box->do_click(std::chrono::milliseconds::zero());
  CHECK(box->is_selected());
  CHECK(group->get_button_count() == 3);
  radio->do_click(std::chrono::milliseconds::zero());
  CHECK(not box->is_selected());
  CHECK(radio->is_selected());
}

// Focus requests on toggle buttons: a request lands on the button itself
// when no group member can answer for it -- a standalone toggle, a group
// with no selection yet, or the group's own selection. (Regression: these
// cases used to return a null "group selection" that the focus request
// dereferenced, crashing on the first focus grant of a window.)
static void test_toggle_button_focus() {
  terminal.set_type("text");

  auto frame = make_component<Frame>();
  frame->set_size({ 80, 24 });
  auto content = frame->get_content_pane();

  auto bold = make_component<ToggleButton>("Bold");
  content->add(bold);

  auto group = std::make_shared<ButtonGroup>();
  auto left = make_component<RadioButton>("Align Left");
  auto center = make_component<RadioButton>("Align Center");
  group->add(left);
  group->add(center);
  content->add(left);
  content->add(center);

  frame->set_visible(true);
  drain();

  auto owner = [] {
    return KeyboardFocusManager::single->get_focus_owner();
  };

  // The standalone toggle keeps the request for itself (both focus paths).
  bold->request_focus(FocusEvent::Cause::ACTIVATION);
  CHECK(owner() == bold);
  bold->request_focus_in_window(FocusEvent::Cause::TRAVERSAL_FORWARD);
  CHECK(owner() == bold);

  // A group member requests focus for itself before the group has any
  // selection.
  left->request_focus(FocusEvent::Cause::ACTIVATION);
  CHECK(owner() == left);

  // Once the group has a selection it answers for an unselected member...
  center->do_click(std::chrono::milliseconds::zero());
  CHECK(center->is_selected());
  // ... and the selected member keeps the request for itself.
  center->request_focus(FocusEvent::Cause::ACTIVATION);
  CHECK(owner() == center);

  frame->set_visible(false);
  drain();
}

// The toggle widgets answer the mouse like any button: a left press arms and
// presses the model -- the "down" look -- and takes the focus, and the
// release over the button drops the pressed state, which fires the action. A
// click on the label or on the indicator picks the button; the grouped radio
// buttons stay exclusive.
static void test_toggle_button_mouse_clicks() {
  terminal.set_type("text");

  auto frame = make_component<Frame>();
  frame->set_size({ 80, 24 });
  auto content = frame->get_content_pane();
  auto row = make_component<Panel>(); // a row of controls, like the demo's

  auto bold = make_component<ToggleButton>("Bold");
  auto italic = make_component<CheckBox>("Italic");

  auto group = std::make_shared<ButtonGroup>();
  auto left = make_component<RadioButton>("Left");
  auto right = make_component<RadioButton>("Right");
  group->add(left);
  group->add(right);

  row->add(bold);
  row->add(italic);
  row->add(left);
  row->add(right);
  content->add(row);
  frame->set_visible(true);
  drain();

  auto click = [&](std::shared_ptr<Component> const &c, int dx) {
    auto at = c->get_location_on_screen();
    auto local = convert_point_from_screen(Point { at.x + dx, at.y + c->get_height() / 2 }, frame);
    click_window(frame, local.x, local.y);
  };

  auto bold_actions = 0;
  bold->add_listener([&bold_actions](ActionEvent &) {
    ++bold_actions;
  });

  // A click selects a toggle button, the next one clears it, and each click
  // fires exactly one action.
  click(bold, 1);
  CHECK(bold->is_selected());
  CHECK(bold_actions == 1);
  click(bold, 1);
  CHECK(not bold->is_selected());
  CHECK(bold_actions == 2);

  // The label belongs to the check box: a click on its last cell toggles it.
  click(italic, italic->get_width() - 1);
  CHECK(italic->is_selected());

  // Clicked radio buttons stay exclusive, and the click takes the focus.
  click(left, 1);
  CHECK(left->is_selected());
  CHECK(KeyboardFocusManager::single->get_focus_owner() == left);
  click(right, 1);
  CHECK(right->is_selected());
  CHECK(not left->is_selected());
  CHECK(KeyboardFocusManager::single->get_focus_owner() == right);

  // A button that is held and then released away from it does not fire: the
  // exit disarms it (the press's action would otherwise fire on the release).
  auto actions_before = bold_actions;
  drain();
  auto at = bold->get_location_on_screen();
  auto inside = convert_point_from_screen(Point { at.x + 1, at.y + bold->get_height() / 2 }, frame);
  auto outside = convert_point_from_screen(Point { at.x + 1, at.y + bold->get_height() + 1 }, frame);
  screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, inside.x, inside.y, false);
  frame->dispatch_event(*screen.get_event_queue().pop());
  CHECK(bold->get_model()->is_pressed()); // the press shows the "down" look
  screen.post<MouseMoveEvent>(frame, InputEvent::LEFT_BUTTON_DOWN, outside.x, outside.y);
  frame->dispatch_event(*screen.get_event_queue().pop());
  screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_RELEASED, MousePressEvent::LEFT_BUTTON, InputEvent::NO_MODIFIERS, outside.x, outside.y, false);
  frame->dispatch_event(*screen.get_event_queue().pop());
  drain();
  CHECK(not bold->get_model()->is_pressed());
  CHECK(not bold->is_selected()); // the release away from the button did not pick it
  CHECK(bold_actions == actions_before);

  frame->set_visible(false);
  drain();
}

// The buttons' keyboard behavior, installed by the UI delegates: Space clicks
// the focused button, and Enter clicks the window's default button.
static void test_button_keyboard() {
  terminal.set_type("text");

  // The hide-action-text setter must update its property; without an action
  // it only blanks the text.
  auto toggle = make_component<Button>("Toggle");
  CHECK(not toggle->get_hide_action_text());
  toggle->set_hide_action_text(true);
  CHECK(toggle->get_hide_action_text());
  toggle->set_hide_action_text(false);
  CHECK(not toggle->get_hide_action_text());

  auto frame = make_component<Frame>();
  frame->set_size({ 80, 24 });
  auto content = frame->get_content_pane();

  auto run = make_component<Button>("Run");
  auto run_actions = 0;
  run->add_listener([&run_actions](ActionEvent &) {
    ++run_actions;
  });

  auto bold = make_component<CheckBox>("Bold");
  auto ok = make_component<Button>("OK");
  auto ok_actions = 0;
  ok->add_listener([&ok_actions](ActionEvent &) {
    ++ok_actions;
  });

  content->add(run);
  content->add(bold);
  content->add(ok);
  frame->set_visible(true);
  drain();

  auto focus_owner = [] {
    return KeyboardFocusManager::single->get_focus_owner();
  };

  // Space clicks the focused button, once per stroke.
  run->request_focus(FocusEvent::Cause::ACTIVATION);
  CHECK(focus_owner() == run);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_SPACE);
  CHECK(run_actions == 1);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_SPACE);
  CHECK(run_actions == 2);

  // The stroke belongs to the focus owner: a toggle clicks on it the way a
  // mouse release does, and a button without the focus ignores it.
  bold->request_focus(FocusEvent::Cause::ACTIVATION);
  CHECK(focus_owner() == bold);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_SPACE);
  CHECK(bold->is_selected());
  CHECK(run_actions == 2);

  // Enter clicks the window's default button, from the default button itself
  // or from any other component that does not claim the key.
  frame->get_root_pane()->set_default_dutton(ok);
  ok->request_focus(FocusEvent::Cause::ACTIVATION);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER);
  CHECK(ok_actions == 1);
  run->request_focus(FocusEvent::Cause::ACTIVATION);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER);
  CHECK(ok_actions == 2);
  CHECK(run_actions == 2); // the focused button is not the default one

  // A disabled default button stays put, and without one Enter goes nowhere.
  ok->set_enabled(false);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER);
  CHECK(ok_actions == 2);
  ok->set_enabled(true);
  frame->get_root_pane()->set_default_dutton(nullptr);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER);
  CHECK(ok_actions == 2);

  // Enter reaches the default button of the window the focused component
  // belongs to, not the one of another window.
  auto other_frame = make_component<Frame>();
  other_frame->set_size({ 40, 10 });
  auto other_ok = make_component<Button>("OK");
  auto other_ok_actions = 0;
  other_ok->add_listener([&other_ok_actions](ActionEvent &) {
    ++other_ok_actions;
  });
  other_frame->get_content_pane()->add(other_ok);
  other_frame->get_root_pane()->set_default_dutton(other_ok);
  other_frame->set_visible(true);
  drain();

  run->request_focus(FocusEvent::Cause::ACTIVATION);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER);
  CHECK(other_ok_actions == 0);

  other_frame->set_visible(false);
  frame->set_visible(false);
  drain();

  std::printf("PASS button keyboard (Space clicks, Enter clicks the default button)\n");
}

// The check/radio menu items and their grouping.
static void test_menu_items() {
  auto check_item = make_component<CheckBoxMenuItem>("Show grid");
  auto check_actions = 0;
  check_item->add_listener([&check_actions](ActionEvent &) {
    ++check_actions;
  });
  CHECK(not check_item->is_selected());
  check_item->do_click(std::chrono::milliseconds::zero());
  CHECK(check_item->is_selected());
  check_item->do_click(std::chrono::milliseconds::zero());
  CHECK(not check_item->is_selected());
  CHECK(check_actions == 2);

  // Radio menu items are exclusive through a ButtonGroup, exactly like radio
  // buttons: picking one clears the previous member of the group.
  auto group = std::make_shared<ButtonGroup>();
  auto left = make_component<RadioButtonMenuItem>("Align Left");
  auto center = make_component<RadioButtonMenuItem>("Align Center");
  auto right = make_component<RadioButtonMenuItem>("Align Right");
  group->add(left);
  group->add(center);
  group->add(right);

  center->do_click(std::chrono::milliseconds::zero());
  CHECK(center->is_selected());
  CHECK(not left->is_selected());
  right->do_click(std::chrono::milliseconds::zero());
  CHECK(not center->is_selected());
  CHECK(right->is_selected());

  // A plain menu item (ButtonModel) stays unselected after a click.
  auto plain = make_component<MenuItem>("Dump");
  plain->do_click(std::chrono::milliseconds::zero());
  CHECK(not plain->is_selected());
}

// The ComboBox model: contents, selection and change notifications.
static void test_combo_model() {
  auto model = std::make_shared<DefaultComboBoxModel>(std::vector<std::string> { "Alpha", "Beta", "Gamma" });
  auto changes = 0;
  model->add_listener([&changes](ChangeEvent &) {
    ++changes;
  });
  CHECK(model->get_size() == 3);
  CHECK(model->get_item_at(1) == "Beta");
  CHECK(not model->get_selected_index());

  model->set_selected_index(1);
  CHECK(model->get_selected_index() == 1);
  CHECK(changes == 1);

  model->set_selected_index(1); // no change, no event
  CHECK(changes == 1);

  // Inserting before the selection shifts it; removing the selected item
  // clears the selection; removing an earlier item shifts it down.
  model->insert_item_at("Zed", 0);
  CHECK(model->get_selected_index() == 2);
  model->remove_item_at(0);
  CHECK(model->get_selected_index() == 1);
  model->remove_item_at(1);
  CHECK(not model->get_selected_index());
  model->add_item("Delta");
  model->add_item("Epsilon");
  model->remove_item_at(0);
  CHECK(model->get_size() == 3);
  CHECK(model->get_item_at(0) == "Gamma");
  CHECK(model->get_item_at(1) == "Delta");
  CHECK(model->get_item_at(2) == "Epsilon");

  model->set_items({ "One", "Two", "Three" });
  CHECK(model->get_size() == 3);
  model->remove_all_items();
  CHECK(model->get_size() == 0);
  CHECK(changes > 0);
}

// The ComboBox on a text screen: dropdown selection and lookup editing.
static void test_combo_box() {
  terminal.set_type("text");

  // The dropdown and the arrow have their own theme keys, alongside the
  // combo's own colors (see TextTheme).
  CHECK(laf::LookAndFeel::get<std::optional<Color>>("Popup.BackgroundColor").has_value());
  CHECK(laf::LookAndFeel::get<std::optional<Color>>("DropDownButton.BackgroundColor").has_value());

  // A combo that is not on the screen has no location for its dropdown: the
  // open request is a no-op instead of throwing, so a detached sample without
  // a host stays safe to click.
  auto detached = make_component<ComboBox>(std::vector<std::string> { "One", "Two" });
  detached->set_size(20, 1);
  detached->validate();
  CHECK(not detached->is_showing());
  detached->set_popup_visible(true);
  CHECK(not detached->is_popup_visible());

  // A host that paints the sample gives it the screen origin; the dropdown
  // then opens under the painted face, as the theme editor's preview does.
  detached->set_display_origin(Point { 10, 5 });
  CHECK(detached->is_showing());
  CHECK((detached->get_location_on_screen() == Point { 10, 5 }));
  detached->set_popup_visible(true);
  drain();
  CHECK(detached->is_popup_visible());
  auto popup_window = std::shared_ptr<Window> { };
  for (auto y = 0; y < screen.get_height() and not popup_window; ++y) {
    for (auto x = 0; x < screen.get_width() and not popup_window; ++x) {
      if (auto window = screen.get_window_at(x, y); window and window->get_type() == WindowType::POPUP) {
        popup_window = window;
      }
    }
  }
  CHECK(popup_window);
  CHECK(popup_window->get_location().x == 10);
  // Under the sample, clamped only when the screen is too short for the box.
  CHECK(popup_window->get_location().y == std::min(6, std::max(0, screen.get_height() - popup_window->get_height())));
  detached->set_popup_visible(false);
  drain();
  CHECK(not detached->is_popup_visible());
  detached->set_display_origin(std::nullopt);
  CHECK(not detached->is_showing());

  auto frame = make_component<Frame>();
  frame->set_size({ 80, 24 });

  auto content = frame->get_content_pane();
  auto combo = make_component<ComboBox>(std::vector<std::string> { "Alpha", "Beta", "Gamma", "Delta", "Epsilon" });
  combo->set_name("combo");
  content->add(combo);

  auto actions = std::vector<std::string> { };
  combo->add_listener([&actions](ActionEvent &e) {
    actions.push_back(e.action_command);
  });

  frame->set_visible(true);
  drain();
  combo->request_focus(FocusEvent::Cause::ACTIVATION);
  CHECK(combo->is_focus_owner());

  // The component/delegate split: the combo's look is a ComboBoxUI and its
  // arrow is a non-focusable DropDownButton child.
  CHECK(combo->get_ui());
  auto arrow = std::shared_ptr<DropDownButton> { };
  for (auto &&child : combo->get_components()) {
    if (auto button = std::dynamic_pointer_cast<DropDownButton>(child)) {
      arrow = button;
    }
  }
  CHECK(arrow);
  CHECK(not arrow->is_focusable());

  // ---- programmatic selection fires no ActionEvent ----
  combo->set_selected_index(1);
  CHECK(combo->get_selected_item() == "Beta");
  CHECK(actions.empty());

  // ---- lookup editing: type "Be", Enter commits the matching item ----
  combo->set_editable(true);
  // The editor ends where the arrow button begins.
  auto editor = combo->get_editor();
  CHECK(editor);
  CHECK(editor->is_focus_owner());
  CHECK(combo->contains_focus());
  CHECK(editor->get_bounds().x + editor->get_bounds().width == arrow->get_bounds().x);
  CHECK(arrow->get_bounds().x + arrow->get_bounds().width <= combo->get_width());

  // The pressed space reaches the editor through its own key binding while
  // the editor owns the focus.
  editor->set_text("");
  editor->set_caret_position(0);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_SPACE);
  CHECK(combo->get_field_text() == " ");
  editor->set_text("");
  editor->set_caret_position(0);

  dispatch_typed(frame, Char('B'));
  dispatch_typed(frame, Char('e'));
  CHECK(combo->get_field_text() == "Be"); // draft, nothing committed yet
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER);
  CHECK(combo->get_selected_item() == "Beta");
  CHECK(combo->get_field_text() == "Beta");
  CHECK(actions.size() == 1);
  CHECK(actions.back() == "Beta");

  // ---- a stray (or repeated, or auto-repeated) Enter after a commit is a
  // no-op: it must not wipe the selection or the field ----
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER);
  CHECK(combo->get_selected_item() == "Beta");
  CHECK(combo->get_field_text() == "Beta");
  CHECK(actions.size() == 1); // the stray Enters fired nothing

  // ---- custom text: type letters no item starts with, Enter keeps them ----
  dispatch_typed(frame, Char('x'));
  dispatch_typed(frame, Char('y'));
  CHECK(combo->get_field_text() == "xy");
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER);
  CHECK(actions.size() == 2);
  CHECK(actions.back() == "xy");
  CHECK(not combo->get_selected_index()); // the custom value stays unselected
  // Committing a custom value keeps the typed text in the field (the index
  // model cannot hold it, so it stays unselected but visible).
  CHECK(combo->get_field_text() == "xy");

  // ---- Escape reverts an uncommitted edit ----
  dispatch_typed(frame, Char('z'));
  CHECK(combo->get_field_text() == "z");
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ESCAPE);
  CHECK(combo->get_field_text() == "xy"); // reverted to the custom value

  // ---- the dropdown: arrow down opens it, arrows move, Enter picks ----
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN);
  CHECK(combo->is_popup_visible());
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN);
  CHECK(combo->is_popup_visible());
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN);
  CHECK(combo->is_popup_visible());
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER);
  CHECK(not combo->is_popup_visible());
  CHECK(combo->get_selected_item() == "Delta"); // Alpha + three downs

  // ---- typing while the dropdown is open moves the highlight to the typed
  // prefix; Enter commits that item ----
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN);
  CHECK(combo->is_popup_visible());
  dispatch_typed(frame, Char('G'));
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER);
  CHECK(not combo->is_popup_visible());
  CHECK(combo->get_selected_item() == "Gamma");
  CHECK(actions.back() == "Gamma");

  // ---- Escape closes the dropdown without picking ----
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN);
  CHECK(combo->is_popup_visible());
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ESCAPE);
  CHECK(not combo->is_popup_visible());
  CHECK(combo->get_selected_item() == "Gamma");

  // ---- type-ahead on a non-editable combo selects as the letters come in ----
  auto read_only = make_component<ComboBox>(std::vector<std::string> { "Red", "Green", "Blue" });
  read_only->set_name("read-only");
  content->add(read_only);
  frame->validate();
  drain();
  read_only->request_focus(FocusEvent::Cause::ACTIVATION);
  CHECK(read_only->is_focus_owner());
  CHECK(read_only->get_field_text() == "");
  dispatch_typed(frame, Char('B'));
  CHECK(read_only->get_selected_item() == "Blue");
  CHECK(read_only->get_field_text() == "Blue");

  // ---- type-ahead matches a UTF-8 prefix; a prefix that stops matching
  // drops the first whole character from the buffer ----
  auto unicode = make_component<ComboBox>(std::vector<std::string> { "Ångström", "Zebra" });
  unicode->set_name("unicode");
  content->add(unicode);
  frame->validate();
  drain();
  unicode->request_focus(FocusEvent::Cause::ACTIVATION);
  dispatch_typed(frame, Char(U'\u00C5')); // Å
  CHECK(unicode->get_selected_item() == "Ångström");

  // Keep Å in the type-ahead buffer (the popup path does not commit on the
  // first key), commit the match, then let Z make "ÅZ" miss: the whole Å is
  // dropped before Z matches Zebra.
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN);
  CHECK(unicode->is_popup_visible());
  dispatch_typed(frame, Char(U'\u00C5'));
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER);
  CHECK(unicode->get_selected_item() == "Ångström");
  dispatch_typed(frame, Char('Z'));
  CHECK(unicode->get_selected_item() == "Zebra");

  // The editable path reads the field's UTF-8 text for the live lookup.
  auto unicode_edit = make_component<ComboBox>(std::vector<std::string> { "Ångström", "Zebra" });
  unicode_edit->set_editable(true);
  unicode_edit->set_name("unicode edit");
  content->add(unicode_edit);
  frame->validate();
  drain();
  unicode_edit->request_focus(FocusEvent::Cause::ACTIVATION);
  dispatch_typed(frame, Char(U'\u00C5')); // Å
  CHECK(unicode_edit->get_field_text() == "Å");
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER);
  CHECK(unicode_edit->get_selected_item() == "Ångström");

  // ---- the dropdown of a long list scrolls to the maximum row count ----
  auto many = make_component<ComboBox>();
  for (auto i = 0; i != 30; ++i) {
    many->add_item("Item " + std::to_string(i));
  }
  many->set_maximum_row_count(5);
  many->set_name("many");
  content->add(many);
  frame->validate();
  drain();
  many->request_focus(FocusEvent::Cause::ACTIVATION);
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN); // opens the dropdown
  CHECK(many->is_popup_visible());
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_END); // armed at the end
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER);
  CHECK(not many->is_popup_visible());
  CHECK(many->get_selected_item() == "Item 29");

  // ---- row count and mutation while the popup is open ----
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN);
  CHECK(many->is_popup_visible());
  many->set_maximum_row_count(3);
  CHECK(many->is_popup_visible());
  dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ESCAPE);
  CHECK(not many->is_popup_visible());

  // ---- the mouse wheel scrolls the dropdown's window; a click on a row
  // picks whatever row is visible at the pointer ----
  {
    // The dropdown opens at the bottom of the list (the selection, Item 29,
    // is scrolled into view: rows 27-29) and shows three rows.
    dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN);
    CHECK(many->is_popup_visible());

    // The popup drops under the combo; each open creates a fresh popup
    // window, so hit-test it on the screen while it is up.
    auto popup_at = [&]() -> std::shared_ptr<Window> {
      auto origin = many->get_location_on_screen();
      return screen.get_window_at(origin.x + 2, origin.y + many->get_height());
    };
    auto popup_window = popup_at();
    CHECK(popup_window);
    CHECK(popup_window.get() != frame.get());
    auto popup = std::dynamic_pointer_cast<ComboBox::Popup>(popup_window->get_content_pane()->get_component(0));
    CHECK(popup);
    CHECK(popup->get_ui());

    // One notch scrolls the window three rows toward the earlier items, so
    // the first visible row is Item 24 (rows 24-26). The wheel turns over the
    // list itself (the popup's border band belongs to the popup, not the
    // list), and the click lands inside the first row below the border.
    dispatch_wheel(popup_window, 2, 2, -1);
    click_window(popup_window, 2, 1);
    CHECK(not many->is_popup_visible());
    CHECK(many->get_selected_item() == "Item 24");

    // The other direction scrolls back toward the later items. Reopening
    // scrolls the selection (Item 24) into view first (rows 22-24); one
    // notch moves the window to rows 25-27.
    dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN);
    CHECK(many->is_popup_visible());
    auto reopened = popup_at();
    CHECK(reopened);
    CHECK(reopened.get() != popup_window.get()); // every open has its own window
    dispatch_wheel(reopened, 2, 2, +1);
    click_window(reopened, 2, 1);
    CHECK(not many->is_popup_visible());
    CHECK(many->get_selected_item() == "Item 25");
  }

  // ---- a model swap updates the contents and resets the selection ----
  combo->set_model(std::make_shared<DefaultComboBoxModel>(std::vector<std::string> { "Uno", "Dos" }));
  CHECK(combo->get_item_count() == 2);
  CHECK(not combo->get_selected_index());
  CHECK(combo->get_field_text() == "");

  frame->set_visible(false);
  drain();

  std::printf("PASS widgets (toggle buttons, check/radio menu items, combo box)\n");
}

// Two combo boxes side by side on one screen: the dropdown's window spans
// the combo's width with its right border aligned to the box's, opening one
// combo's dropdown dismisses another combo's open dropdown (and the
// dismissed combo's bookkeeping follows -- it neither keeps holding the
// window's keys nor toggles a ghost on the next arrow click), and the
// editable field keeps working while its dropdown is open: Backspace edits
// the draft and every change re-highlights the first item (from the top)
// that matches it.
static void test_combo_dropdown() {
  terminal.set_type("text");

  auto frame = make_component<Frame>();
  frame->set_size({ 80, 24 });
  auto content = frame->get_content_pane();
  auto row = make_component<Panel>(); // a FlowLayout row, like the demo's

  auto city = make_component<ComboBox>(std::vector<std::string> { "Barcelona", "Paris", "London", "Rome", "Berlin", "Madrid", "Amsterdam", "Prague", "Vienna" });
  city->set_editable(true);
  city->set_selected_index(0);
  city->set_name("city");
  auto size = make_component<ComboBox>();
  for (auto i = 8; i <= 24; i += 2) {
    size->add_item(std::to_string(i) + " pt");
  }
  size->set_maximum_row_count(5);
  size->set_selected_index(0);
  size->set_name("size");
  row->add(city);
  row->add(size);
  content->add(row, BorderLayout::CENTER);

  frame->set_visible(true);
  drain();

  // The popup window under `c` (null when no dropdown is showing).
  auto dropdown_window = [](std::shared_ptr<ComboBox> const &c) -> std::shared_ptr<Window> {
    auto at = c->get_location_on_screen();
    auto window = screen.get_window_at(at.x + 2, at.y + c->get_height() + 1);
    return window and window.get() != c->get_containing_window().get() ? window : nullptr;
  };
  // The index of the highlighted row of `c`'s open dropdown, or -1.
  auto armed_row = [&dropdown_window](std::shared_ptr<ComboBox> const &c) -> int {
    auto window = dropdown_window(c);
    if (not window or window->get_content_pane()->get_component_count() == 0) {
      return -1;
    }
    auto popup = std::dynamic_pointer_cast<ComboBox::Popup>(window->get_content_pane()->get_component(0));
    if (not popup or not popup->get_list()) {
      return -1;
    }
    auto index = popup->get_list()->get_selected_index();
    return index ? int(*index) : -1;
  };
  // Clicks the drop-down button's glyph cell of `c` through the frame.
  auto arrow_click = [&](std::shared_ptr<ComboBox> const &c) {
    auto at = c->get_location_on_screen();
    auto local = convert_point_from_screen(Point { at.x + c->get_width() - 2, at.y + c->get_height() / 2 }, frame);
    click_window(frame, local.x, local.y);
  };

  // ---- the dropdown matches the box's width, reserves the scroll bar's column
  // when the list scrolls, and keeps its right border aligned when there is
  // room to the left ----
  {
    auto metrics = screen.get_text_metrics();
    auto const cell_width = std::max(1, metrics->get_char_width('M'));
    auto const at = city->get_location_on_screen();

    // All nine rows fit a nine-row dropdown: no bar is needed and the
    // dropdown matches the box column for column.
    city->set_maximum_row_count(9);
    city->set_popup_visible(true);
    drain();
    auto window = dropdown_window(city);
    CHECK(window);
    CHECK(window->get_location().x == at.x);
    CHECK(window->get_size().width == city->get_width());
    CHECK(window->get_location().x + window->get_size().width == at.x + city->get_width());
    auto popup = std::dynamic_pointer_cast<ComboBox::Popup>(window->get_content_pane()->get_component(0));
    CHECK(popup and popup->get_list());
    auto list = popup->get_list();
    CHECK(list->get_viewport());
    auto pane = std::dynamic_pointer_cast<ScrollPane>(list->get_viewport()->get_parent());
    CHECK(pane);
    CHECK(not pane->vertical_bar_needed());
    CHECK(not pane->get_vertical_scroll_bar()->is_visible());
    city->set_popup_visible(false);
    drain();
    CHECK(not dropdown_window(city));
    city->set_maximum_row_count(8);

    // The eighth-row limit leaves the ninth item off screen, so the popup
    // grows by the vertical bar's column: the list keeps its natural width
    // beside the bar, which shows its arrows and a non-empty thumb.
    city->set_popup_visible(true);
    drain();
    window = dropdown_window(city);
    CHECK(window);
    auto const expected_width = city->get_width() + cell_width;
    auto const expected_x = std::max(0, at.x + city->get_width() - expected_width);
    CHECK(window->get_size().width == expected_width);
    CHECK(window->get_location().x == expected_x);
    CHECK(window->get_location().x + window->get_size().width <= screen.get_width());
    popup = std::dynamic_pointer_cast<ComboBox::Popup>(window->get_content_pane()->get_component(0));
    CHECK(popup and popup->get_list());
    list = popup->get_list();
    CHECK(list->get_viewport());
    CHECK(list->get_width() == list->get_viewport()->get_width());
    CHECK(list->get_width() == list->get_preferred_size().width);
    pane = std::dynamic_pointer_cast<ScrollPane>(list->get_viewport()->get_parent());
    CHECK(pane);
    CHECK(pane->vertical_bar_needed());
    CHECK(pane->get_vertical_scroll_bar()->is_visible());
    CHECK(not pane->get_vertical_scroll_bar()->get_thumb_rect().empty());

    // The bar is painted in the popup: the up and down arrow glyphs sit in
    // the bar's first and last content rows.
    auto capture = std::ostringstream { };
    auto *old_cout = std::cout.rdbuf(capture.rdbuf());
    auto probe = [&](int x, int y) {
      dynamic_cast<TextScreen &>(screen).clear();
      capture.str({ });
      screen.add_damage(Rectangle { x, y, 1, 1 });
      screen.repaint_damaged();
      auto bytes = capture.str();
      capture.str({ });
      return bytes;
    };
    auto const window_at = window->get_location();
    auto const bar_x = window_at.x + window->get_size().width - 2;
    CHECK(probe(bar_x, window_at.y + 1).find("\xE2\x86\x91") != std::string::npos);
    CHECK(probe(bar_x, window_at.y + window->get_size().height - 2).find("\xE2\x86\x93") != std::string::npos);
    std::cout.rdbuf(old_cout);

    auto size_window = dropdown_window(size);
    CHECK(not size_window); // only one dropdown on the screen
    city->set_popup_visible(false);
    drain();
    CHECK(not dropdown_window(city));
  }

  // ---- opening the second combo's dropdown dismisses the first's ----
  {
    city->set_popup_visible(true);
    drain();
    CHECK(city->is_popup_visible());

    size->set_popup_visible(true);
    drain();
    CHECK(not city->is_popup_visible()); // closed, not just hidden
    CHECK(not dropdown_window(city));
    CHECK(size->is_popup_visible());

    // Arrow clicks keep working with a dropdown on the screen: a click on
    // the other box's arrow moves the dropdown to it, another click closes
    // it again.
    arrow_click(city);
    CHECK(city->is_popup_visible());
    CHECK(not size->is_popup_visible());
    arrow_click(city);
    CHECK(not city->is_popup_visible());
    arrow_click(size);
    CHECK(size->is_popup_visible());
    CHECK(not city->is_popup_visible());
    arrow_click(size);
    CHECK(not size->is_popup_visible());
  }

  // ---- a mouse pick in the dropdown commits and closes it (non-editable
  // combo, opened by clicking the arrow): click the second row ("10 pt") ----
  {
    arrow_click(size);
    CHECK(size->is_popup_visible());
    auto window = dropdown_window(size);
    CHECK(window);
    click_window(window, 2, 2); // the second row, below the popup's border
    CHECK(not size->is_popup_visible());
    CHECK(size->get_selected_item() == "10 pt");
  }

  // ---- the editable field works while the dropdown is open: Backspace and
  // the live lookup ----
  {
    city->request_focus(FocusEvent::Cause::ACTIVATION);
    CHECK(city->get_editor()->is_focus_owner());
    CHECK(city->contains_focus());
    dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN); // opens the dropdown
    CHECK(city->is_popup_visible());

    // The combo's window forwarder claims the popup navigation keys before
    // the editor's input map sees them.
    dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_END);
    CHECK(armed_row(city) == 8); // Vienna
    dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_HOME);
    CHECK(armed_row(city) == 0); // Barcelona

    // "be" highlights Berlin (the first "be" from the top); Backspace
    // reverts the draft to "b" and the highlight jumps back to Barcelona,
    // the first "b" from the top -- the lookup follows every edit live.
    dispatch_typed(frame, Char('b'));
    CHECK(armed_row(city) == 0); // Barcelona
    dispatch_typed(frame, Char('e'));
    CHECK(city->get_field_text() == "be");
    CHECK(armed_row(city) == 4); // Berlin
    dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_BACK_SPACE);
    CHECK(city->get_field_text() == "b");
    CHECK(armed_row(city) == 0); // Barcelona again
    dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER);
    CHECK(not city->is_popup_visible());
    CHECK(city->get_selected_item() == "Barcelona");
    CHECK(city->get_field_text() == "Barcelona");

    // Delete and the caret keys edit the draft with the dropdown open too.
    dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN);
    CHECK(city->is_popup_visible());
    dispatch_typed(frame, Char('a'));
    CHECK(city->get_field_text() == "a");
    dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ESCAPE); // revert
    CHECK(city->get_field_text() == "Barcelona");
    CHECK(not city->is_popup_visible());

    // An unmatched draft drops the stale highlight (Enter must not pick the
    // row that was highlighted before the typing); Enter keeps the typed text
    // as the custom value and the field shows it.
    dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN);
    CHECK(city->is_popup_visible());
    dispatch_typed(frame, Char('q'));
    CHECK(city->get_field_text() == "q");
    CHECK(armed_row(city) == -1); // nothing highlighted
    dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER);
    CHECK(not city->is_popup_visible());
    CHECK(not city->get_selected_index()); // the custom value stays unselected
    CHECK(city->get_field_text() == "q"); // and stays in the field

    // A press in the editor field moves the caret and keeps the dropdown open
    // (only a press outside the combo and its dropdown dismisses it).
    dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN);
    CHECK(city->is_popup_visible());
    {
      auto field = city->get_editor();
      CHECK(field);
      auto at = city->get_location_on_screen();
      auto local = convert_point_from_screen(Point { at.x + 1, at.y }, frame);
      click_window(frame, local.x, local.y);
      CHECK(city->is_popup_visible());
      CHECK(not field->has_selection()); // the click collapsed the selection
      CHECK(field->get_caret_position() == 0); // and placed the caret on the click
    }
  }

  // ---- the editable combo is one Tab stop, its editor; asking the combo for
  // focus hands it to the editor ----
  {
    auto editor = city->get_editor();
    CHECK(editor);
    city->request_focus(FocusEvent::Cause::ACTIVATION);
    CHECK(editor->is_focus_owner());
    dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_TAB);
    CHECK(size->is_focus_owner());
    city->request_focus(FocusEvent::Cause::ACTIVATION);
    CHECK(editor->is_focus_owner());
  }

  // ---- hiding the frame takes an open dropdown down with it ----
  // A popup cannot be displayed over a window that is gone, so the screen
  // takes the popups stacked above a hidden window off with it (see
  // Screen::hide_window). They have to come down for real -- not merely
  // vanish from the screen's list -- or the dropdown keeps believing it is
  // showing and the menu system's next session walks into a "window not
  // visible" error. The dropdown also has to open again on the next click.
  {
    city->request_focus(FocusEvent::Cause::ACTIVATION);
    city->set_popup_visible(true);
    drain();
    CHECK(city->is_popup_visible());
    auto window = dropdown_window(city);
    CHECK(window);
    CHECK(window->is_showing());

    frame->set_visible(false);
    drain();
    CHECK(not window->is_showing());
    CHECK(not city->is_popup_visible());

    frame->set_visible(true);
    drain();
    city->request_focus(FocusEvent::Cause::ACTIVATION);
    city->set_popup_visible(true);
    drain();
    CHECK(city->is_popup_visible());
    auto reopened = dropdown_window(city);
    CHECK(reopened and reopened->is_showing());
    city->set_popup_visible(false);
    drain();
  }

  frame->set_visible(false);
  drain();

  std::printf("PASS combo dropdowns (aligned width, one at a time, live lookup)\n");
}

// The SGR the text screen emits for a cell painted on `color`.
static std::string background_code(Color const &color) {
  return "\x1b[48;2;" + std::to_string(int(color.red())) + ';' + std::to_string(int(color.green())) + ';' + std::to_string(int(color.blue())) + 'm';
}

// The SGR the text screen emits for text painted in `color`.
static std::string foreground_code(Color const &color) {
  return "\x1b[38;2;" + std::to_string(int(color.red())) + ';' + std::to_string(int(color.green())) + ';' + std::to_string(int(color.blue())) + 'm';
}

// The color a shadow leaves on a cell painted on `base`: the cell's color
// shifted towards the shadow's, the same arithmetic the text screen applies.
static Color shaded(Color const &base, Shadow const &shadow) {
  auto blend = [&](uint8_t from, uint8_t to) {
    return uint8_t(std::lround(from * (1 - shadow.opacity) + to * shadow.opacity));
  };
  return Color { blend(base.red(), shadow.color.red()), blend(base.green(), shadow.color.green()), blend(base.blue(), shadow.color.blue()) };
}

// Repaints one cell of the screen and hands back what the screen emitted for
// it (see test_Shadow, which probes cells the same way): a full repaint emits
// every cell, while the question here is what one particular cell carries.
static std::string probe_cell(std::ostringstream &capture, int x, int y) {
  dynamic_cast<TextScreen &>(screen).clear();
  capture.str({ });
  screen.add_damage(Rectangle { x, y, 1, 1 });
  screen.repaint_damaged();
  auto bytes = capture.str();
  capture.str({ });
  return bytes;
}

// The switch: a horizontal track with rounded ends and a round thumb that
// slides between them. It is a toggle button (a click flips it, a group can
// make a set of switches exclusive) whose track is the leading visual: the
// label trails it, the track's width is part of the preferred size, and the
// end the thumb sits at shows the state.
static void test_switch() {
  terminal.set_type("text");
  drain();

  // The box: a one-cell margin, the five track cells (two rounded ends and the
  // three between them) and the gap to the label the switch would carry.
  auto bare = make_component<Switch>();
  CHECK(not bare->is_selected());
  CHECK((bare->get_preferred_size() == Dimension { 3 + 5, 1 }));
  CHECK((make_component<Switch>("Wrap")->get_preferred_size() == Dimension { 8 + 4, 1 }));

  // A click flips it like any toggle button.
  auto sw = make_component<Switch>("Wrap");
  sw->do_click(std::chrono::milliseconds::zero());
  CHECK(sw->is_selected());
  sw->do_click(std::chrono::milliseconds::zero());
  CHECK(not sw->is_selected());

  // Inside a group the switches behave as radios: picking one clears the other.
  auto group = std::make_shared<ButtonGroup>();
  auto a = make_component<Switch>("A");
  auto b = make_component<Switch>("B");
  group->add(a);
  group->add(b);
  a->do_click(std::chrono::milliseconds::zero());
  CHECK(a->is_selected() and not b->is_selected());
  b->do_click(std::chrono::milliseconds::zero());
  CHECK(not a->is_selected() and b->is_selected());

  // The rendering: the track cells take the track's color (its own in the on
  // state) and the thumb ever sits in the first or the last cell between the
  // ends.
  auto frame = make_component<Frame>();
  frame->set_size({ 40, 6 });
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());
  content->add(sw, BorderLayout::NORTH);
  frame->set_visible(true);
  drain();

  auto track_color = laf::LookAndFeel::get<std::optional<Color>>("Switch.TrackColor");
  auto selected_track_color = laf::LookAndFeel::get<std::optional<Color>>("Switch.TrackSelectedColor");
  CHECK(track_color.has_value());
  CHECK(selected_track_color.has_value());
  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());

  // After the one-cell margin: cell 0 is the left end and cells 1..3 are the
  // track's own, so the off thumb sits in cell 1 and the on one in cell 3.
  auto at = sw->get_location_on_screen();
  auto off_thumb = probe_cell(capture, at.x + 2, at.y);
  CHECK(off_thumb.find("\u25cf") != std::string::npos);
  CHECK(off_thumb.find(background_code(*track_color)) != std::string::npos);
  auto off_far = probe_cell(capture, at.x + 4, at.y);
  CHECK(off_far.find("\u25cf") == std::string::npos);
  CHECK(off_far.find(background_code(*track_color)) != std::string::npos);

  sw->set_selected(true);
  drain();
  auto on_thumb = probe_cell(capture, at.x + 4, at.y);
  CHECK(on_thumb.find("\u25cf") != std::string::npos);
  CHECK(on_thumb.find(background_code(*selected_track_color)) != std::string::npos);
  auto on_near = probe_cell(capture, at.x + 2, at.y);
  CHECK(on_near.find("\u25cf") == std::string::npos);
  CHECK(on_near.find(background_code(*selected_track_color)) != std::string::npos);

  // The label keeps the switch's own colors: the track's palette (its
  // background in either state, the thumb's color) stays on the track, and the
  // label is painted in the button's foreground on the button's background.
  auto thumb_color = laf::LookAndFeel::get<std::optional<Color>>("Switch.ThumbColor");
  CHECK(thumb_color.has_value());
  auto label = probe_cell(capture, at.x + 7, at.y); // after the margin, the track and the gap
  CHECK(label.find(background_code(sw->get_background_color().value_or(BLACK_COLOR))) != std::string::npos);
  CHECK(label.find(background_code(*selected_track_color)) == std::string::npos);
  CHECK(label.find(foreground_code(sw->get_foreground_color().value_or(BLACK_COLOR))) != std::string::npos);
  CHECK(label.find(foreground_code(*thumb_color)) == std::string::npos);
  CHECK(label.find("\u25cf") == std::string::npos);

  std::cout.rdbuf(old_cout);
  frame->set_visible(false);
  drain();

  std::printf("PASS the switch (track, thumb, state colors and layout)\n");
}

// The optional drop shadow of a button: the border reserves the room it takes,
// so an enabled shadow makes the button's box (and every layout around it)
// larger, and the bands outside the face are shaded towards the shadow's
// color. The theme may define "<Prefix>.Shadow" for a kind; nothing is
// installed by default.
static void test_button_shadow() {
  terminal.set_type("text");
  drain();

  auto plain = make_component<Button>("OK");
  CHECK(not plain->get_shadow().has_value());

  auto shadow = Shadow { BLACK_COLOR, 0.5, Point { 2, 1 } };
  auto shadowed = make_component<Button>("OK");
  shadowed->set_shadow(shadow);
  CHECK(shadowed->get_shadow() == shadow);

  // The room is part of the button's insets: the bezel's own one cell on the
  // sides, plus the two columns and the row the shadow falls outside the face.
  CHECK((plain->get_insets() == Insets { 0, 1, 0, 1 }));
  CHECK((shadowed->get_insets() == Insets { 0, 1, 1, 3 }));
  CHECK(shadowed->get_preferred_size().width == plain->get_preferred_size().width + 2);
  CHECK(shadowed->get_preferred_size().height == plain->get_preferred_size().height + 1);

  // The one global shadow switch turns it off, room included.
  Shadow::set_enabled(false);
  CHECK(not shadowed->get_shadow().has_value());
  CHECK((shadowed->get_insets() == Insets { 0, 1, 0, 1 }));
  CHECK(shadowed->get_preferred_size().width == plain->get_preferred_size().width);
  Shadow::set_enabled(true);
  CHECK(shadowed->get_shadow().has_value());

  // The painting: the shadow falls on the surface behind the button, so the
  // band is that background shaded towards the shadow's color, and the room
  // the shadow reserves keeps the background -- the button never fills it
  // with its own face color.
  auto surface = Color { 200, 210, 220 };
  auto frame = make_component<Frame>();
  frame->set_size({ 40, 6 });
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());
  content->set_background_color(surface);
  content->add(shadowed, BorderLayout::NORTH);
  frame->set_visible(true);
  drain();

  // The shadow's area is the face displaced by (2, 1), so with a one-row
  // button it falls on the box's second row, shifted right by the offset.
  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());
  auto at = shadowed->get_location_on_screen();
  auto shadowed_color = shaded(surface, shadow);
  auto band = probe_cell(capture, at.x + shadow.offset.x + 1, at.y + shadowed->get_height() - 1);
  CHECK(band.find(background_code(shadowed_color)) != std::string::npos);
  auto outside = probe_cell(capture, at.x, at.y + shadowed->get_height() - 1);
  CHECK(outside.find(background_code(surface)) != std::string::npos);
  CHECK(outside.find(background_code(shadowed_color)) == std::string::npos);

  // The room's top-right corner stays the background too (the box reserves
  // the columns the shadow shifts right by).
  auto corner = probe_cell(capture, at.x + shadowed->get_width() - 1, at.y);
  CHECK(corner.find(background_code(surface)) != std::string::npos);
  CHECK(corner.find(background_code(shadowed->get_background_color().value_or(BLACK_COLOR))) == std::string::npos);

  // A shadow symbol paints the band's cells with the glyph in the shadow color
  // over the surface, instead of blending the cells' colors.
  auto glyph_shadow = Shadow { BLACK_COLOR, 0.5, Point { 2, 1 }, 0, Symbols::BLOCK_MIDDLE };
  shadowed->set_shadow(glyph_shadow);
  shadowed->repaint();
  drain();
  auto glyph_band = probe_cell(capture, at.x + shadow.offset.x + 1, at.y + shadowed->get_height() - 1);
  CHECK(glyph_band.find("\u2592") != std::string::npos);
  CHECK(glyph_band.find(foreground_code(glyph_shadow.color)) != std::string::npos);
  CHECK(glyph_band.find(background_code(surface)) != std::string::npos);
  CHECK(glyph_band.find(background_code(shadowed_color)) == std::string::npos);

  // A press with a shadow moves the face into the shadow's room: the shifted
  // face carries the pressed color, its bracket cells included, the vacated
  // cells keep the surface, and the release puts the face back.
  shadowed->set_shadow(shadow);
  auto &&model = shadowed->get_model();
  model->set_armed(true);
  model->set_pressed(true);
  shadowed->repaint();
  drain();
  auto face_color = shadowed->get_background_color().value_or(BLACK_COLOR);
  auto pressed_color = Color { face_color.red() * 5 / 6, face_color.green() * 5 / 6, face_color.blue() * 5 / 6 };
  auto pressed_face = probe_cell(capture, at.x + shadow.offset.x, at.y + shadowed->get_height() - 1);
  CHECK(pressed_face.find(background_code(pressed_color)) != std::string::npos);
  auto vacated = probe_cell(capture, at.x + 1, at.y);
  CHECK(vacated.find(background_code(surface)) != std::string::npos);
  CHECK(vacated.find(background_code(pressed_color)) == std::string::npos);
  model->set_pressed(false);
  model->set_armed(false);
  shadowed->repaint();
  drain();
  auto restored = probe_cell(capture, at.x + shadow.offset.x + 1, at.y + shadowed->get_height() - 1);
  CHECK(restored.find(background_code(shadowed_color)) != std::string::npos);

  // A shadow added to a shown button re-lays the tree out: the box grows by
  // the reserved room, so the caching layout around it (BoxLayout keeps its
  // children's requirements) must have been dropped by the invalidation.
  auto row = make_component<Panel>();
  row->set_layout(std::make_shared<BoxLayout>(row.get(), BoxLayout::X));
  auto late = make_component<Button>("OK");
  row->add(late);
  content->add(row, BorderLayout::SOUTH);
  frame->validate();
  auto late_width = late->get_width();
  auto late_height = late->get_height();
  late->set_shadow(shadow);
  late->invalidate();
  frame->validate();
  CHECK(late->get_width() == late_width + shadow.offset.x);
  CHECK(late->get_height() == late_height + shadow.offset.y);

  std::cout.rdbuf(old_cout);
  frame->set_visible(false);
  drain();

  std::printf("PASS button shadows (layout room, bands and the global switch)\n");
}

// A shadowed button keeps its focus face while the click holds it down: the
// face moves into the shadow's room, so the focus face follows it and shows at
// both the up and the down position.
static void test_button_focus_with_shadow() {
  terminal.set_type("text");
  drain();

  auto surface = Color { 200, 210, 220 };
  auto frame = make_component<Frame>();
  frame->set_size({ 40, 6 });
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());
  content->set_background_color(surface);

  auto shadow = Shadow { BLACK_COLOR, 0.5, Point { 2, 1 } };
  auto button = make_component<Button>("OK");
  button->set_shadow(shadow);
  content->add(button, BorderLayout::NORTH);
  frame->set_visible(true);
  drain();

  auto focus_bg = laf::LookAndFeel::get<std::optional<Color>>("Button.FocusBackgroundColor");
  CHECK(focus_bg.has_value());

  button->request_focus(FocusEvent::Cause::TRAVERSAL_FORWARD);
  drain();
  CHECK(button->is_focus_owner());

  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());
  auto at = button->get_location_on_screen();

  // Up: the face (the left bracket column included) carries the focus face.
  CHECK(probe_cell(capture, at.x + 1, at.y).find(background_code(*focus_bg)) != std::string::npos);

  // Down: the face moves into the shadow's room and keeps the focus face.
  auto &&model = button->get_model();
  model->set_armed(true);
  model->set_pressed(true);
  button->repaint();
  drain();
  auto down = probe_cell(capture, at.x + 1 + shadow.offset.x, at.y + shadow.offset.y);
  CHECK(down.find(background_code(*focus_bg)) != std::string::npos);

  // Release: the focus face is back at the up position.
  model->set_pressed(false);
  model->set_armed(false);
  button->repaint();
  drain();
  CHECK(probe_cell(capture, at.x + 1, at.y).find(background_code(*focus_bg)) != std::string::npos);

  std::cout.rdbuf(old_cout);
  frame->set_visible(false);
  drain();

  std::printf("PASS button focus with a shadow (up and down positions)\n");
}

// The text outline: brackets around a regular button, braces around the
// default one, and the theme's focus colors across the focused button's face.
static void test_button_brackets() {
  terminal.set_type("text");
  drain();

  auto frame = make_component<Frame>();
  frame->set_size({ 40, 6 });
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());
  auto yes = make_component<Button>("Yes");
  auto no = make_component<Button>("No");
  content->add(yes, BorderLayout::NORTH);
  content->add(no, BorderLayout::SOUTH);
  frame->get_root_pane()->set_default_dutton(yes);
  frame->set_visible(true);
  drain();

  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());

  auto at_yes = yes->get_location_on_screen();
  auto at_no = no->get_location_on_screen();
  CHECK(probe_cell(capture, at_yes.x, at_yes.y).find("{") != std::string::npos);
  CHECK(probe_cell(capture, at_yes.x + yes->get_width() - 1, at_yes.y).find("}") != std::string::npos);
  CHECK(probe_cell(capture, at_no.x, at_no.y).find("[") != std::string::npos);
  CHECK(probe_cell(capture, at_no.x + no->get_width() - 1, at_no.y).find("]") != std::string::npos);

  auto focus_bg = laf::LookAndFeel::get<std::optional<Color>>("Button.FocusBackgroundColor");
  CHECK(focus_bg.has_value());

  no->request_focus(FocusEvent::Cause::TRAVERSAL_FORWARD);
  drain();
  CHECK(no->is_focus_owner());
  CHECK(probe_cell(capture, at_no.x + 1, at_no.y).find(background_code(*focus_bg)) != std::string::npos);
  CHECK(probe_cell(capture, at_yes.x + 1, at_yes.y).find(background_code(*focus_bg)) == std::string::npos);

  // A program's own colors keep the focus face from hiding them: the pair is
  // painted swapped while the button holds the focus.
  auto custom_foreground = Color { 255, 0, 0 };
  auto custom_background = Color { 0, 0, 255 };
  no->set_foreground_color(custom_foreground);
  no->set_background_color(custom_background);
  no->repaint();
  drain();
  auto custom_face = probe_cell(capture, at_no.x + 1, at_no.y);
  CHECK(custom_face.find(background_code(custom_foreground)) != std::string::npos);
  CHECK(custom_face.find(foreground_code(custom_background)) != std::string::npos);
  CHECK(custom_face.find(background_code(*focus_bg)) == std::string::npos);

  std::cout.rdbuf(old_cout);
  frame->set_visible(false);
  drain();

  std::printf("PASS button brackets (braces, brackets and the focus face)\n");
}

// A disabled button paints its label in the theme's
// "Button.DisabledForegroundColor" instead of the enabled foreground.
static void test_button_disabled_color() {
  terminal.set_type("text");
  drain();

  auto frame = make_component<Frame>();
  frame->set_size({ 40, 6 });
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());
  auto off = make_component<Button>("Off");
  content->add(off, BorderLayout::NORTH);
  frame->set_visible(true);
  drain();

  auto disabled = laf::LookAndFeel::get<std::optional<Color>>("Button.DisabledForegroundColor");
  CHECK(disabled.has_value());

  off->set_enabled(false);
  drain();

  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());
  auto at = off->get_location_on_screen();
  auto label = probe_cell(capture, at.x + 2, at.y); // the first label cell, after the bracket and margin
  CHECK(label.find(foreground_code(*disabled)) != std::string::npos);
  std::cout.rdbuf(old_cout);

  frame->set_visible(false);
  drain();

  std::printf("PASS disabled button foreground (Button.DisabledForegroundColor)\n");
}

// Translations: a widget's text is the key of the lookup (see Messages), so a
// program installs a bundle per locale and switches the locale at run time.
static void test_messages() {
  terminal.set_type("text");
  drain();

  // With nothing installed a key shows as itself.
  CHECK(Messages::get_locale().empty());
  CHECK(Messages::get_default_locale().empty());
  CHECK(Messages::get("Open") == "Open");
  CHECK(not Messages::has("Open"));

  // A bundle carries the translation; locales are normalized ("de-AT",
  // "DE_at" and "de_AT" name the same locale) and the language part backs up
  // the region one.
  Messages::put("de_AT", "Open", "Öffnen");
  Messages::set_locale("de-AT");
  CHECK(Messages::get_locale() == "de_AT");
  CHECK(Messages::size("de_at") == 1);
  CHECK(Messages::get("Open") == "Öffnen");
  CHECK(Messages::has("Open"));
  CHECK(Messages::get("Door") == "Door"); // the key itself when no bundle carries it

  Messages::put("de", "Door", "Tür");
  CHECK(Messages::get("Door") == "Tür");

  // The default locale backs up the current one; the base bundle backs up all.
  Messages::put("", "Exit", "Quit");
  Messages::put("fr", "Exit", "Quitter");
  Messages::set_default_locale("fr");
  CHECK(Messages::get("Exit") == "Quitter");
  CHECK(Messages::get("Open") == "Öffnen"); // the current locale still wins
  Messages::set_default_locale("");
  Messages::set_locale("es");
  CHECK(Messages::get("Exit") == "Quit");
  CHECK(Messages::get("Open") == "Open");

  // The default locale backs up an empty current locale, not the base bundle.
  Messages::put("", "Backup", "base");
  Messages::put("fr", "Backup", "default");
  Messages::set_default_locale("fr");
  Messages::set_locale("");
  CHECK(Messages::get("Backup") == "default");
  Messages::clear("fr");
  Messages::clear("");
  Messages::set_default_locale("");
  Messages::set_locale("es");

  // A translator's file: comments, blank lines, '=' and ':' separators, CRLF,
  // escapes, and a key without a separator (an empty translation).
  auto path = std::string { "test_messages_load_me.tmp" };
  {
    std::ofstream out(path, std::ios::binary);
    out << "# comment\r\n"
        << "Open = Abrir\r\n"
        << "! other comment\r\n"
        << "\r\n"
        << "Exit: Salir\n"
        << "Yes=Si\n"
        << "No\n"
        << "Tab\\tKey = A \\= B\n";
  }
  CHECK(Messages::load("es", path));
  CHECK(Messages::get("Open") == "Abrir");
  CHECK(Messages::get("Exit") == "Salir");
  CHECK(Messages::get("Yes") == "Si");
  CHECK(Messages::has("No"));
  CHECK(Messages::get("No").empty());
  CHECK(Messages::get("Tab\tKey") == "A = B");
  CHECK(not Messages::load("es", "no_such_messages_file.tmp"));
  std::remove(path.c_str());

  // Clearing a bundle leaves its keys showing as themselves again.
  Messages::clear("es");
  Messages::clear("de_AT");
  Messages::clear("de");
  Messages::clear("fr");
  Messages::clear("");
  Messages::set_default_locale("");
  Messages::set_locale("");
  CHECK(Messages::get("Open") == "Open");
  CHECK(Messages::size("de") == 0);

  std::printf("PASS translation bundles (lookup chain, locales, loading a file)\n");
}

// Translating the toolkit's own texts: the look-and-feel looks a widget's text
// up in the bundles when it measures and paints it (see Messages), so the
// translation is orthogonal to the components -- the widget's own text is
// never changed and the layout follows the translation -- and a locale switch
// reaches the widgets on screen. A widget whose text is data opts out through
// the ordinary client property mechanism.
static void test_widget_translation() {
  terminal.set_type("text");
  drain();

  auto metrics = screen.get_text_metrics();
  auto english = make_component<Button>("Open");
  auto english_width = english->get_preferred_size().width;

  Messages::put("de", "Open", "Öffnen");
  Messages::put("de", "File", "Datei");
  Messages::put("de", "Later", "Später");

  // With no locale set the keys show: a bundle alone changes nothing, and the
  // button measures the program's own text.
  auto open = make_component<Button>("Open");
  auto english_menu = make_component<Menu>("File");
  CHECK(open->get_text() == "Open");
  CHECK(open->get_preferred_size().width == english_width);
  auto english_menu_width = english_menu->get_preferred_size().width;

  // A Menu's title is looked up the same way (a Menu is a MenuItem).
  Messages::set_locale("de");
  auto menu = make_component<Menu>("File");
  CHECK(menu->get_preferred_size().width == english_menu_width - metrics->get_width("File") + metrics->get_width("Datei"));

  // The locale switch reaches the widgets of a shown window: the text the
  // look-and-feel draws and the size it lays out follow, while the program's
  // own text stays what it set.
  open->set_horizontal_alignment(HorizontalAlignment::LEFT);
  auto frame = make_component<Frame>();
  frame->set_size({ 40, 8 });
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());
  content->add(open, BorderLayout::WEST);
  frame->set_visible(true);
  drain();

  Messages::set_locale("");
  CHECK(open->get_width() == english_width);
  auto capture = std::ostringstream { };
  auto *old_cout = std::cout.rdbuf(capture.rdbuf());
  auto at = open->get_location_on_screen();
  auto label = probe_cell(capture, at.x + 2, at.y); // past the bezel and the margin
  std::cout.rdbuf(old_cout);
  CHECK(label.find("O") != std::string::npos);
  CHECK(label.find("Ö") == std::string::npos);

  Messages::set_locale("de");
  CHECK(open->get_text() == "Open");
  CHECK(open->get_width() == english_width - metrics->get_width("Open") + metrics->get_width("Öffnen"));

  auto capture_translated = std::ostringstream { };
  old_cout = std::cout.rdbuf(capture_translated.rdbuf());
  auto translated_label = probe_cell(capture_translated, at.x + 2, at.y);
  std::cout.rdbuf(old_cout);
  CHECK(translated_label.find("Ö") != std::string::npos);

  // A widget whose text is data opts out through the client property (see
  // Messages::TRANSLATABLE_PROPERTY): no component API is involved, and the
  // look-and-feel measures and paints the program's own text again.
  auto translated_later = make_component<Button>("Later");
  auto plain_later = make_component<Button>("Later");
  plain_later->set_client_property(Messages::TRANSLATABLE_PROPERTY, false);
  CHECK(translated_later->get_preferred_size().width != plain_later->get_preferred_size().width);
  CHECK(plain_later->get_preferred_size().width == metrics->get_width("Later") + (translated_later->get_preferred_size().width - metrics->get_width("Später")));

  // Dropping the bundle leaves the shown widgets with their own texts again.
  Messages::clear("de");
  CHECK(open->get_width() == english_width);

  // A wide (CJK) translation measures two cells per ideograph, so the layout
  // leaves the room a terminal draws the label in.
  Messages::put("zh", "Open", "打开");
  Messages::set_locale("zh");
  auto chinese = make_component<Button>("Open");
  CHECK(chinese->get_preferred_size().width == english_width - metrics->get_width("Open") + 4);

  frame->set_visible(false);
  drain();
  Messages::clear("zh");
  Messages::set_locale("");

  std::printf("PASS widget translations (labels, menus, layout, CJK width and the client-property opt-out)\n");
}

// An open popup menu hangs off its row and is sized to its items: a locale
// switch while it is open moves it with the row (the translated labels around
// it change the row's place) and packs it to the translated items.
static void test_popup_translation() {
  terminal.set_type("text");
  drain();

  auto frame = make_component<Frame>();
  frame->set_size({ 50, 12 });
  auto menu_bar = make_component<MenuBar>();
  auto file = make_component<Menu>("File");
  file->add(make_component<MenuItem>("Open"));
  auto view = make_component<Menu>("View");
  view->add(make_component<MenuItem>("Zoom"));
  menu_bar->add(file);
  menu_bar->add(view);
  frame->set_menu_bar(menu_bar);
  frame->set_visible(true);
  drain();

  view->set_popup_menu_visible(true);
  drain();
  CHECK(view->is_popup_menu_visible());

  // The popup window under `row`, wherever the theme places it.
  auto popup_window = [&]() -> std::shared_ptr<Window> {
    auto row = view->get_location_on_screen();
    for (auto y = row.y; y < row.y + view->get_height() + 5; ++y) {
      for (auto x = row.x - 4; x < row.x + 8; ++x) {
        if (auto window = screen.get_window_at(x, y); window and window.get() != frame.get() and window->get_owner() == frame) {
          return window;
        }
      }
    }
    return nullptr;
  };

  auto window = popup_window();
  CHECK(window);
  auto row_before = view->get_location_on_screen();
  auto location_before = window->get_location();
  auto size_before = window->get_size();

  // Translating the labels moves the View row (the File row grew) and widens
  // the popup's own item.
  Messages::put("de", "File", "Datei");
  Messages::put("de", "Zoom", "Vergrößern");
  Messages::set_locale("de");
  drain();

  CHECK(view->is_popup_menu_visible());
  auto row_after = view->get_location_on_screen();
  CHECK(row_after.x > row_before.x);
  CHECK(window->get_width() > size_before.width);

  // The popup followed the row: its placement relative to the row is the one
  // it was opened with.
  CHECK(window->get_location().x - row_after.x == location_before.x - row_before.x);
  CHECK(window->get_location().y - row_after.y == location_before.y - row_before.y);

  view->set_popup_menu_visible(false);
  frame->set_visible(false);
  drain();
  Messages::clear("de");
  Messages::set_locale("");

  std::printf("PASS popup translations (an open popup follows its row and its items)\n");
}

static void test_theme_action_maps() {
  // The look-and-feel's shared keyboard maps must carry the theme-resource
  // mark: replace_action_map/replace_input_map stop their parent walk at one.
  // An unmarked map is made its own parent by the second component
  // re-installed after a backend switch (a new theme), and every later walk
  // then never ends -- the switch hung once the tree had three buttons.
  auto action_map = laf::LookAndFeel::get<std::shared_ptr<ActionMap>>("Button.ActionMap");
  auto input_map = laf::LookAndFeel::get<std::shared_ptr<InputMap>>("Button.FocusInputMap");
  CHECK(action_map);
  CHECK(input_map);
  CHECK(is_theme_resource(action_map));
  CHECK(is_theme_resource(input_map));

  // The re-install a switch performs must leave the walk terminating.
  auto first = make_component<Button>("one");
  auto second = make_component<Button>("two");
  auto third = make_component<Button>("three");
  first->update_ui();
  second->update_ui();
  third->update_ui();
  CHECK(action_map->get_parent() != action_map);

  // The text field's shared key maps carry the same mark.
  auto field = make_component<TextField>();
  CHECK(field);
  auto field_action_map = laf::LookAndFeel::get<std::shared_ptr<ActionMap>>("TextField.ActionMap");
  auto field_input_map = laf::LookAndFeel::get<std::shared_ptr<InputMap>>("TextField.FocusInputMap");
  CHECK(field_action_map and field_input_map);
  CHECK(is_theme_resource(field_action_map));
  CHECK(is_theme_resource(field_input_map));
}

void test_Widgets() {
  test_toggle_buttons();
  test_theme_action_maps();
  test_toggle_button_focus();
  test_toggle_button_mouse_clicks();
  test_button_keyboard();
  test_switch();
  test_button_shadow();
  test_button_focus_with_shadow();
  test_button_brackets();
  test_button_disabled_color();
  test_menu_items();
  test_combo_model();
  test_combo_box();
  test_combo_dropdown();
  test_messages();
  test_widget_translation();
  test_popup_translation();
}
