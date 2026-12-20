// Exercises the component context menu -- the menu a component carries and the
// popup trigger that opens it -- and the standard text popup the toolkit gives
// every text component:
//
//   * a right-button press on a component shows the menu it carries (or the
//     nearest ancestor's when it inherits one) at the mouse,
//   * the menu a text component carries for free is the standard editing set
//     (Undo, Redo, Cut, Copy, Paste, Delete, Select All) and the rows enable
//     themselves from the component's state when the menu shows,
//   * the popup is modal for the keyboard while it is up: the arrows walk its
//     rows, Enter activates, Escape closes, letters select mnemonics and the
//     editing keys do not reach the text behind it,
//   * a press outside the popup dismisses it, a press inside it picks a row.
//
// The whole project (and therefore this test) is usually built with NDEBUG
// (Release), which would compile the assert()s out and make the test pass
// vacuously; CHECK below aborts regardless, so the test always verifies.
#include <tui++/Clipboard.h>
#include <tui++/Frame.h>
#include <tui++/graph/GraphScene.h>
#include <tui++/graph/GraphView.h>
#include <tui++/MarkdownPopupMenu.h>
#include <tui++/MarkdownView.h>
#include <tui++/Menu.h>
#include <tui++/MenuItem.h>
#include <tui++/Panel.h>
#include <tui++/PopupMenu.h>
#include <tui++/Screen.h>
#include <tui++/TextArea.h>
#include <tui++/TextBuffer.h>
#include <tui++/TextField.h>

#include <tui++/event/Event.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/terminal/text/TextScreen.h>

#include <cstdio>
#include <cstdlib>
#include <memory>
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

// Presses the right button at (x, y) window-local -- the terminal's popup
// trigger (see Terminal: the right press is the trigger, the release is not).
static void right_press(std::shared_ptr<Window> const &window, int x, int y) {
  drain();
  screen.post<MousePressEvent>(window, MousePressEvent::MOUSE_PRESSED, MousePressEvent::RIGHT_BUTTON, InputEvent::RIGHT_BUTTON_DOWN, x, y, true);
  window->dispatch_event(*screen.get_event_queue().pop());
  drain();
}

// Presses the left button at (x, y) window-local (no popup trigger).
static void left_press(std::shared_ptr<Window> const &window, int x, int y) {
  drain();
  screen.post<MousePressEvent>(window, MousePressEvent::MOUSE_PRESSED, MousePressEvent::LEFT_BUTTON, InputEvent::LEFT_BUTTON_DOWN, x, y, false);
  window->dispatch_event(*screen.get_event_queue().pop());
  drain();
}

static std::shared_ptr<Event> dispatch_key(std::shared_ptr<Window> const &window, KeyEvent::Type type, KeyEvent::KeyCode code, InputEvent::Modifiers modifiers = InputEvent::NO_MODIFIERS) {
  drain();
  screen.post<KeyEvent>(window, type, code, modifiers);
  auto event = screen.get_event_queue().pop();
  window->dispatch_event(*event);
  drain();
  return event;
}

// The row of `popup` whose label is `text`.
static std::shared_ptr<MenuItem> row(std::shared_ptr<PopupMenu> const &popup, std::string const &text) {
  for (auto &&component : popup->get_components()) {
    if (auto item = std::dynamic_pointer_cast<MenuItem>(component); item and item->get_text() == text) {
      return item;
    }
  }
  return {};
}

static bool armed(std::shared_ptr<PopupMenu> const &popup, std::string const &text) {
  auto item = row(popup, text);
  return item and item->is_armed();
}

// The standard popup of a text component: the editing set in the toolkit's
// order, with the separators between the groups.
static void test_standard_text_popup() {
  terminal.set_type("text");
  drain();

  auto frame = make_component<Frame>();
  frame->set_size({ 80, 24 });
  auto field = make_component<TextField>("hello world", 20);
  frame->add(field);
  frame->set_visible(true);
  drain();

  // The Clipboard is process-global: a previous test may have left text in it,
  // and the popup's Paste row follows it.
  Clipboard::set_text("");

  // The field carries the standard popup from birth (its constructor installs
  // one): nothing has to be wired for a program to get it.
  auto popup = field->get_component_popup_menu();
  CHECK(popup != nullptr);
  CHECK(not popup->is_popup_showing());
  CHECK(not popup->is_context_menu());

  auto rows = std::vector<std::string> { };
  for (auto &&component : popup->get_components()) {
    if (auto item = std::dynamic_pointer_cast<MenuItem>(component)) {
      rows.push_back(item->get_text());
    } else {
      rows.push_back("-");
    }
  }
  CHECK((rows == std::vector<std::string> { "Undo", "Redo", "-", "Cut", "Copy", "Paste", "Delete", "-", "Select All" }));

  // The popup trigger opens it right over the mouse, as a context menu (the
  // menu system may drive this one; a widget's own dropdown it leaves alone).
  auto field_at = field->get_location_on_screen();
  auto frame_at = frame->get_location_on_screen();
  auto local = Point { field_at.x - frame_at.x + 2, field_at.y - frame_at.y };
  right_press(frame, local.x, local.y);
  CHECK(popup->is_popup_showing());
  CHECK(popup->is_context_menu());
  CHECK(popup->get_invoker() == field);

  // The rows enable themselves from the component's state when the menu
  // shows: with nothing selected and nothing to paste, only the two
  // selection-independent rows are live.
  CHECK(row(popup, "Undo") and not row(popup, "Undo")->is_enabled());
  CHECK(row(popup, "Redo") and not row(popup, "Redo")->is_enabled());
  CHECK(row(popup, "Cut") and not row(popup, "Cut")->is_enabled());
  CHECK(row(popup, "Copy") and not row(popup, "Copy")->is_enabled());
  CHECK(row(popup, "Paste") and not row(popup, "Paste")->is_enabled());
  CHECK(row(popup, "Select All") and row(popup, "Select All")->is_enabled());

  // Escape closes the popup and the key is consumed by the menu.
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ESCAPE)->consumed);
  CHECK(not popup->is_popup_showing());
  CHECK(not popup->is_context_menu());

  // A press on the component again re-opens it (and the press that opens a
  // popup is not delivered to the component as a click).
  right_press(frame, local.x, local.y);
  CHECK(popup->is_popup_showing());

  // The arrows walk the enabled rows and Enter activates the armed one. With
  // an empty history and no selection the live rows are Delete (the field is
  // editable, so the row is live) and Select All: the first Down arms Delete,
  // the second Select All, and Enter runs it.
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN)->consumed);
  CHECK(armed(popup, "Delete"));
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN)->consumed);
  CHECK(armed(popup, "Select All"));
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER)->consumed);
  CHECK(not popup->is_popup_showing());
  CHECK(field->has_selection());
  CHECK(field->get_selection_start() == 0 and field->get_selection_end() == field->get_text().size());

  // With a selection the clipboard rows are live the next time the menu
  // shows, and a pick runs the command on the field.
  right_press(frame, local.x, local.y);
  CHECK(row(popup, "Cut")->is_enabled());
  CHECK(row(popup, "Copy")->is_enabled());
  CHECK(not row(popup, "Paste")->is_enabled());
  row(popup, "Copy")->do_click(std::chrono::milliseconds::zero());
  CHECK(Clipboard::get_text() == "hello world");

  // The editing keys do not reach the text behind an open popup (the popup is
  // modal for the keyboard), and a letter no row claims is swallowed.
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DELETE)->consumed);
  CHECK(field->get_text() == "hello world");
  CHECK(popup->is_popup_showing());

  // A press outside the popup dismisses it; a press inside it picks the row
  // under the pointer (a row pick runs through the menu machinery).
  left_press(frame, 0, frame->get_height() - 1);
  CHECK(not popup->is_popup_showing());

  // A read-only field keeps the popup but disables every row that would edit.
  field->set_editable(false);
  Clipboard::set_text("elsewhere");
  right_press(frame, local.x, local.y);
  CHECK(not row(popup, "Cut")->is_enabled());
  CHECK(not row(popup, "Paste")->is_enabled());
  CHECK(not row(popup, "Delete")->is_enabled());
  CHECK(row(popup, "Copy")->is_enabled());
  CHECK(row(popup, "Select All")->is_enabled());
  popup->set_visible(false);
  field->set_editable(true);

  frame->set_visible(false);
  drain();
}

// The text area carries the same standard popup, and a read-only one keeps its
// selection rows live: viewers (a log pane, a diff view) get Copy and Select
// All without wiring anything.
static void test_standard_text_area_popup() {
  terminal.set_type("text");
  drain();

  auto frame = make_component<Frame>();
  frame->set_size({ 80, 24 });
  auto area = make_component<TextArea>();
  auto buffer = TextBuffer::create_empty();
  buffer->replace(0, 0, "alpha\nbeta\ngamma\n");
  buffer->scan_to_end();
  area->set_buffer(buffer);
  area->set_readonly(true);
  frame->add(area);
  frame->set_visible(true);
  drain();

  auto popup = area->get_component_popup_menu();
  CHECK(popup != nullptr);
  CHECK(popup != nullptr and popup->is_context_menu() == false);

  Clipboard::set_text("");
  auto at = area->get_location_on_screen();
  auto frame_at = frame->get_location_on_screen();
  right_press(frame, at.x - frame_at.x + 1, at.y - frame_at.y + 1);
  CHECK(popup->is_popup_showing());
  CHECK(popup->get_invoker() == area);

  // Read-only: every editing row is out, the selection rows are in.
  CHECK(not row(popup, "Undo")->is_enabled());
  CHECK(not row(popup, "Redo")->is_enabled());
  CHECK(not row(popup, "Cut")->is_enabled());
  CHECK(not row(popup, "Paste")->is_enabled());
  CHECK(not row(popup, "Delete")->is_enabled());
  CHECK(not row(popup, "Copy")->is_enabled()); // nothing selected yet
  CHECK(row(popup, "Select All")->is_enabled());

  // Select All through the menu, then copy through it.
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN)->consumed);
  CHECK(armed(popup, "Select All"));
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER)->consumed);
  CHECK(area->has_selection());

  right_press(frame, at.x - frame_at.x + 1, at.y - frame_at.y + 1);
  CHECK(row(popup, "Copy")->is_enabled());
  row(popup, "Copy")->do_click(std::chrono::milliseconds::zero());
  CHECK(Clipboard::get_text() == "alpha\nbeta\ngamma\n");
  popup->set_visible(false);

  // Ctrl+C copies the selection directly: the terminal hands it to the app
  // once set_ctrl_c_as_key is on, and the text area's own binding copies it.
  Clipboard::set_text("");
  area->request_input_focus();
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_C, InputEvent::CTRL_DOWN)->consumed);
  CHECK(Clipboard::get_text() == "alpha\nbeta\ngamma\n");

  frame->set_visible(false);
  drain();
}

// Shift+F10 is the keyboard's popup trigger: it opens the focus owner's menu
// wherever the caret is. A program can also replace the menu a text component
// carries with one of its own; the standard menu serves until it does.
static void test_popup_trigger_key_and_custom_menu() {
  terminal.set_type("text");
  drain();

  auto frame = make_component<Frame>();
  frame->set_size({ 80, 24 });
  auto field = make_component<TextField>("abc", 10);
  frame->add(field);
  frame->set_visible(true);
  drain();

  field->request_input_focus();
  drain();

  // Shift+F10 opens the standard text menu at the caret, over the field.
  auto popup = field->get_component_popup_menu();
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_F10, InputEvent::SHIFT_DOWN)->consumed);
  CHECK(popup->is_popup_showing());

  // A program menu replaces the standard one.
  auto custom = make_component<PopupMenu>();
  auto custom_item = custom->add("Zap");
  auto zaps = 0;
  custom_item->add_listener([&zaps](ActionEvent &) {
    ++zaps;
  });
  field->set_component_popup_menu(custom);
  CHECK(field->get_component_popup_menu() == custom);
  // The standard menu that is already on the screen stays until it is
  // dismissed -- replacing the menu does not touch one that is showing -- and
  // the next trigger opens the program's menu instead.
  CHECK(popup->is_popup_showing());
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ESCAPE)->consumed);
  CHECK(not popup->is_popup_showing());

  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_F10, InputEvent::SHIFT_DOWN)->consumed);
  CHECK(custom->is_popup_showing());
  CHECK(not popup->is_popup_showing());

  // The custom menu's rows are ordinary rows: Enter on the armed one runs it.
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN)->consumed);
  CHECK(armed(custom, "Zap"));
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER)->consumed);
  CHECK(zaps == 1);

  frame->set_visible(false);
  drain();
}

// A component without a menu of its own offers its ancestors' when it is told
// to inherit them; by default it does not.
static void test_inherited_popup_menu() {
  terminal.set_type("text");
  drain();

  auto frame = make_component<Frame>();
  frame->set_size({ 80, 24 });
  auto panel = make_component<Panel>();
  frame->add(panel);

  auto menu = make_component<PopupMenu>();
  menu->add(make_component<MenuItem>("Panel command"));
  panel->set_component_popup_menu(menu);

  auto child = make_component<Panel>();
  // A component without mouse events never becomes the trigger's target: a
  // tui++ component asks for the events it wants, and turning inheritance on
  // asks for the mouse itself. The listener keeps the child on the mouse's
  // path for the not-inheriting case below, and the preferred size gives the
  // layout a box to place it in.
  child->add_listener([](MousePressEvent &) {
  });
  child->set_preferred_size(Dimension { 12, 3 });
  panel->add(child);
  frame->set_visible(true);
  drain();

  // The press's point, one cell inside `c` (window-local, the way the
  // terminal reports it).
  auto press_inside = [&frame](std::shared_ptr<Component> const &c) {
    auto at = c->get_location_on_screen();
    auto local = convert_point_from_screen(Point { at.x + 1, at.y + 1 }, frame);
    right_press(frame, local.x, local.y);
  };

  // The panel itself: the trigger opens its menu (the panel fills the frame,
  // so any point outside the child is on it).
  right_press(frame, 1, frame->get_height() - 2);
  CHECK(menu->is_popup_showing());
  CHECK(menu->get_invoker() == panel);

  // The child: not inheriting by default, so the trigger opens nothing; told
  // to inherit, the same trigger opens the panel's menu on the child.
  CHECK(not child->get_inherits_popup_menu());
  press_inside(child);
  CHECK(not menu->is_popup_showing());

  child->set_inherits_popup_menu(true);
  CHECK(child->get_inherits_popup_menu());
  press_inside(child);
  CHECK(menu->is_popup_showing());
  CHECK(menu->get_invoker() == child);

  frame->set_visible(false);
  drain();
}

// The Markdown view's own context menu: Copy, Copy Block and Select Block (a
// role block is one chat turn), Collapse/Expand and Select All, enabled from
// the view's state.
static void test_markdown_popup_menu() {
  terminal.set_type("text");
  drain();

  auto frame = make_component<Frame>();
  frame->set_size({ 80, 24 });
  auto view = make_component<MarkdownView>();
  view->set_markdown("::: owner\nhello\n:::");
  frame->add(view);
  frame->set_visible(true);
  drain();

  auto popup = view->get_component_popup_menu();
  CHECK(popup != nullptr);
  auto rows = std::vector<std::string> { };
  for (auto &&component : popup->get_components()) {
    if (auto item = std::dynamic_pointer_cast<MenuItem>(component)) {
      rows.push_back(item->get_text());
    } else {
      rows.push_back("-");
    }
  }
  CHECK((rows == std::vector<std::string> { "Copy", "Copy Block", "-", "Select Block", "Collapse", "Select All" }));
  auto copy_shortcut = KeyStroke { KeyEvent::VK_C, InputEvent::CTRL_DOWN };
  auto select_all_shortcut = KeyStroke { KeyEvent::VK_A, InputEvent::CTRL_DOWN };
  CHECK(row(popup, "Copy") and row(popup, "Copy")->get_accelerator() == copy_shortcut);
  CHECK(row(popup, "Select All") and row(popup, "Select All")->get_accelerator() == select_all_shortcut);
  CHECK(row(popup, "Copy Block") and not row(popup, "Copy Block")->get_accelerator());

  // The popup trigger on the role block opens the menu; with nothing selected
  // Copy and Collapse are out, Copy Block, Select Block and Select All are
  // live. The built-in theme has no class blocks, so the paragraph is the
  // block's first row.
  auto at = view->get_location_on_screen();
  auto frame_at = frame->get_location_on_screen();
  auto local = Point { at.x - frame_at.x + 2, at.y - frame_at.y };
  right_press(frame, local.x, local.y);
  CHECK(popup->is_popup_showing());
  CHECK(row(popup, "Copy") and not row(popup, "Copy")->is_enabled());
  CHECK(row(popup, "Copy Block") and row(popup, "Copy Block")->is_enabled());
  CHECK(row(popup, "Select Block") and row(popup, "Select Block")->is_enabled());
  CHECK(row(popup, "Collapse") and not row(popup, "Collapse")->is_enabled());
  CHECK(row(popup, "Select All") and row(popup, "Select All")->is_enabled());

  // A disabled row cannot be armed (the pointer cannot focus it either), and
  // it is still disabled when the menu is opened again.
  row(popup, "Copy")->set_armed(true);
  CHECK(not row(popup, "Copy")->is_armed());
  CHECK(not row(popup, "Copy")->is_enabled());
  popup->set_visible(false);
  right_press(frame, local.x, local.y);
  CHECK(not row(popup, "Copy")->is_enabled());

  // The disabled Copy is out of the keyboard path: the first Down arms
  // Copy Block (the separator is skipped too), and Enter copies the whole
  // turn without changing the selection.
  Clipboard::set_text("");
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_DOWN)->consumed);
  CHECK(armed(popup, "Copy Block"));
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_ENTER)->consumed);
  CHECK(Clipboard::get_text().find("hello") != std::string::npos);
  CHECK(not view->has_selection());
  popup->set_visible(false);
  right_press(frame, local.x, local.y);
  row(popup, "Select Block")->do_click(std::chrono::milliseconds::zero());
  CHECK(view->has_selection());
  popup->set_visible(false);
  Clipboard::set_text("");
  right_press(frame, local.x, local.y);
  CHECK(row(popup, "Copy")->is_enabled());
  row(popup, "Copy")->do_click(std::chrono::milliseconds::zero());
  CHECK(Clipboard::get_text().find("hello") != std::string::npos);
  popup->set_visible(false);

  // Select All from the menu covers the document.
  right_press(frame, local.x, local.y);
  row(popup, "Select All")->do_click(std::chrono::milliseconds::zero());
  CHECK(view->has_selection());
  popup->set_visible(false);

  // A details block enables the row and swaps its label with the block's
  // state; the action toggles the block through the view.
  view->set_markdown("<details><summary>Head</summary>\n\nbody\n</details>");
  frame->validate();
  drain();
  at = view->get_location_on_screen();
  frame_at = frame->get_location_on_screen();
  local = Point { at.x - frame_at.x, at.y - frame_at.y };
  auto details = view->get_block_at(0);
  CHECK(details and view->is_collapsed(**details));
  auto open_events = 0;
  auto open_listener = [&](DetailsOpenEvent &e) {
    if (e.block == *details) {
      ++open_events;
    }
  };
  view->add_listener(open_listener);
  right_press(frame, local.x, local.y);
  CHECK(row(popup, "Expand") and row(popup, "Expand")->is_enabled());
  CHECK(not row(popup, "Collapse"));
  row(popup, "Expand")->do_click(std::chrono::milliseconds::zero());
  CHECK(not view->is_collapsed(**details));
  CHECK(open_events == 1);
  view->remove_listener(open_listener);
  popup->set_visible(false);
  right_press(frame, local.x, local.y);
  CHECK(row(popup, "Collapse") and row(popup, "Collapse")->is_enabled());
  row(popup, "Collapse")->do_click(std::chrono::milliseconds::zero());
  CHECK(view->is_collapsed(**details));
  popup->set_visible(false);

  // Shift+F10 opens the same menu at the last press once the view owns the
  // focus (a left press both focuses it and records the point).
  left_press(frame, local.x, local.y);
  frame->validate();
  drain();
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_F10, InputEvent::SHIFT_DOWN)->consumed);
  CHECK(popup->is_popup_showing());
  CHECK(row(popup, "Select Block") and row(popup, "Select Block")->is_enabled());
  popup->set_visible(false);

  frame->set_visible(false);
  drain();
}

// An application appends its own rows to the MarkdownView context menu and
// installs that menu on the view; the custom rows share the built-in refresh
// lifecycle and activation while the built-in rows keep working.
static void test_markdown_popup_menu_actions() {
  terminal.set_type("text");
  drain();

  auto frame = make_component<Frame>();
  frame->set_size({ 80, 24 });
  auto view = make_component<MarkdownView>();
  view->set_markdown("::: owner\nhello\n:::");
  frame->add(view);
  frame->set_visible(true);
  drain();

  auto menu = create_markdown_popup_menu(view);
  auto available = false;
  auto fired = std::string { };
  auto added = menu->add_action("Show Source",
      [&](MarkdownView const &v) { return available and not v.context_text().empty(); },
      [&](MarkdownView &v) { fired = v.context_text(); },
      [&](MarkdownView const &) { return available ? std::string("Show Source") : std::string("Show Hint"); });
  CHECK(added != nullptr);
  view->set_component_popup_menu(menu);
  CHECK(view->get_component_popup_menu() == menu);

  auto rows = std::vector<std::string> { };
  for (auto &&component : menu->get_components()) {
    if (auto item = std::dynamic_pointer_cast<MenuItem>(component)) {
      rows.push_back(item->get_text());
    } else {
      rows.push_back("-");
    }
  }
  CHECK((rows == std::vector<std::string> { "Copy", "Copy Block", "-", "Select Block", "Collapse", "Select All", "Show Source" }));
  CHECK((row(menu, "Copy") and row(menu, "Copy")->get_accelerator() == KeyStroke { KeyEvent::VK_C, InputEvent::CTRL_DOWN }));
  CHECK((row(menu, "Select All") and row(menu, "Select All")->get_accelerator() == KeyStroke { KeyEvent::VK_A, InputEvent::CTRL_DOWN }));

  auto at = view->get_location_on_screen();
  auto frame_at = frame->get_location_on_screen();
  auto local = Point { at.x - frame_at.x + 2, at.y - frame_at.y };

  // BECOMES_VISIBLE refreshes the custom row's label and enablement with the
  // built-in rows.
  right_press(frame, local.x, local.y);
  CHECK(menu->is_popup_showing());
  CHECK(not row(menu, "Show Source"));
  CHECK(row(menu, "Show Hint") and not row(menu, "Show Hint")->is_enabled());
  CHECK(row(menu, "Select All") and row(menu, "Select All")->is_enabled());
  menu->set_visible(false);

  available = true;
  right_press(frame, local.x, local.y);
  CHECK(not row(menu, "Show Hint"));
  CHECK(row(menu, "Show Source") and row(menu, "Show Source")->is_enabled());
  fired.clear();
  row(menu, "Show Source")->do_click(std::chrono::milliseconds::zero());
  CHECK(fired == "hello");
  menu->set_visible(false);

  // The built-in rows still run on the application's menu.
  right_press(frame, local.x, local.y);
  CHECK(row(menu, "Select All") and row(menu, "Select All")->is_enabled());
  row(menu, "Select All")->do_click(std::chrono::milliseconds::zero());
  CHECK(view->has_selection());
  menu->set_visible(false);
  right_press(frame, local.x, local.y);
  CHECK(row(menu, "Copy") and row(menu, "Copy")->is_enabled());
  Clipboard::set_text("");
  row(menu, "Copy")->do_click(std::chrono::milliseconds::zero());
  CHECK(Clipboard::get_text().find("hello") != std::string::npos);
  menu->set_visible(false);

  frame->set_visible(false);
  drain();
}

static void test_graph_popup_menu() {
  terminal.set_type("text");
  drain();

  auto frame = make_component<Frame>();
  frame->set_size({ 80, 24 });
  auto view = make_component<GraphView>();
  auto scene = std::make_shared<GraphScene>();
  scene->size = { 40, 10 };
  auto node = GraphSceneNode { };
  node.bounds = { 2, 2, 10, 3 };
  node.label = "alpha";
  scene->nodes.push_back(node);
  auto edge = GraphSceneEdge { };
  edge.points = { { 3, 7 }, { 4, 7 } };
  edge.label = "edge label";
  edge.label_position = { 12, 7 };
  scene->edges.push_back(edge);
  view->set_scene(scene);
  frame->add(view);
  frame->set_visible(true);
  drain();

  auto popup = view->get_component_popup_menu();
  CHECK(popup != nullptr);
  auto rows = std::vector<std::string> { };
  for (auto &&component : popup->get_components()) {
    if (auto item = std::dynamic_pointer_cast<MenuItem>(component)) {
      rows.push_back(item->get_text());
    } else {
      rows.push_back("-");
    }
  }
  CHECK((rows == std::vector<std::string> { "Copy", "Copy Label", "-", "Select Label", "Select All" }));
  CHECK((row(popup, "Copy") and row(popup, "Copy")->get_accelerator() == KeyStroke { KeyEvent::VK_C, InputEvent::CTRL_DOWN }));
  CHECK((row(popup, "Select All") and row(popup, "Select All")->get_accelerator() == KeyStroke { KeyEvent::VK_A, InputEvent::CTRL_DOWN }));

  auto at = view->get_location_on_screen();
  auto frame_at = frame->get_location_on_screen();
  auto local = [&](int x, int y) {
    return Point { at.x - frame_at.x + x, at.y - frame_at.y + y };
  };

  // Right-clicking a node label targets that label: Copy is out until a
  // selection exists, Copy Label and Select Label are live, and Select All
  // always is.
  auto point = local(4, 3);
  right_press(frame, point.x, point.y);
  CHECK(popup->is_popup_showing());
  CHECK(popup->is_context_menu());
  CHECK(popup->get_invoker() == view);
  CHECK(not row(popup, "Copy")->is_enabled());
  CHECK(row(popup, "Copy Label")->is_enabled());
  CHECK(row(popup, "Select Label")->is_enabled());
  CHECK(row(popup, "Select All")->is_enabled());
  Clipboard::set_text("");
  row(popup, "Copy Label")->do_click(std::chrono::milliseconds::zero());
  CHECK(Clipboard::get_text() == "alpha");
  CHECK(not view->has_selection());
  popup->set_visible(false);

  right_press(frame, point.x, point.y);
  row(popup, "Select Label")->do_click(std::chrono::milliseconds::zero());
  CHECK(view->has_selection());
  CHECK((view->get_selected_labels() == std::vector<GraphView::LabelTarget> { { GraphView::LabelKind::NODE, 0 } }));
  popup->set_visible(false);

  right_press(frame, point.x, point.y);
  CHECK(row(popup, "Copy")->is_enabled());
  row(popup, "Copy")->do_click(std::chrono::milliseconds::zero());
  CHECK(Clipboard::get_text() == "alpha");
  popup->set_visible(false);

  // Right-clicking an edge label targets the edge.
  point = local(12, 7);
  right_press(frame, point.x, point.y);
  Clipboard::set_text("");
  row(popup, "Copy Label")->do_click(std::chrono::milliseconds::zero());
  CHECK(Clipboard::get_text() == "edge label");
  popup->set_visible(false);

  // Right-clicking the background leaves the label rows out; Select All still
  // selects both labels.
  right_press(frame, local(0, 0).x, local(0, 0).y);
  CHECK(not row(popup, "Copy Label")->is_enabled());
  CHECK(not row(popup, "Select Label")->is_enabled());
  CHECK(row(popup, "Select All")->is_enabled());
  row(popup, "Select All")->do_click(std::chrono::milliseconds::zero());
  CHECK((view->get_selected_labels() == std::vector<GraphView::LabelTarget> { { GraphView::LabelKind::NODE, 0 },
                                                                              { GraphView::LabelKind::EDGE, 0 } }));
  popup->set_visible(false);
  Clipboard::set_text("");
  view->copy();
  CHECK(Clipboard::get_text() == "alpha\nedge label");
  view->clear_selection();

  // A left press focuses the view; Ctrl+A selects all labels and Ctrl+C copies
  // them, and Shift+F10 opens the context menu at the last press.
  point = local(4, 3);
  left_press(frame, point.x, point.y);
  drain();
  screen.post<MousePressEvent>(frame, MousePressEvent::MOUSE_RELEASED, MouseEvent::LEFT_BUTTON,
                               InputEvent::NO_MODIFIERS, point.x, point.y, false);
  frame->dispatch_event(*screen.get_event_queue().pop());
  drain();
  view->clear_selection();
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_A, InputEvent::CTRL_DOWN)->consumed);
  CHECK(view->has_selection());
  Clipboard::set_text("");
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_C, InputEvent::CTRL_DOWN)->consumed);
  CHECK(Clipboard::get_text() == "alpha\nedge label");
  CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_F10, InputEvent::SHIFT_DOWN)->consumed);
  CHECK(popup->is_popup_showing());
  CHECK(row(popup, "Select Label")->is_enabled());
  popup->set_visible(false);

  frame->set_visible(false);
  drain();
}

static void test_popup_fits_screen() {
  terminal.set_type("text");
  drain();

  auto frame = make_component<Frame>();
  frame->set_size({ 80, 24 });
  auto panel = make_component<Panel>();
  auto menu = make_component<PopupMenu>();
  for (auto row = 0; row != 8; ++row) {
    menu->add("Row " + std::to_string(row));
  }
  panel->set_component_popup_menu(menu);
  frame->add(panel);
  frame->set_visible(true);
  drain();

  // A context menu opened in the last rows of the screen has no room below:
  // the popup moves up so its bottom stays on the screen instead of losing
  // its last rows off the edge.
  right_press(frame, 1, frame->get_height() - 2);
  CHECK(menu->is_popup_showing());
  auto popup_window = menu->get_containing_window();
  CHECK(popup_window != nullptr);
  CHECK(popup_window->get_y() >= 0);
  CHECK(popup_window->get_y() + popup_window->get_height() <= screen.get_height());

  menu->set_visible(false);
  frame->set_visible(false);
  drain();
}

void test_ContextMenu() {
  std::fprintf(stderr, "test_ContextMenu: component context menus and the standard text popup\n");
  test_standard_text_popup();
  test_standard_text_area_popup();
  test_popup_trigger_key_and_custom_menu();
  test_inherited_popup_menu();
  test_markdown_popup_menu();
  test_markdown_popup_menu_actions();
  test_graph_popup_menu();
  test_popup_fits_screen();
  std::fprintf(stderr, "test_ContextMenu: ok\n");
}
