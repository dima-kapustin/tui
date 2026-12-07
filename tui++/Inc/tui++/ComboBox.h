#pragma once

#include <tui++/Component.h>
#include <tui++/Graphics.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/Event.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>

#include <chrono>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tui {

class ComboBoxModel;
class DropDownButton;
class TextField;
class TextMetrics;

namespace laf {
class ComboBoxUI;
}

// A button-and-field widget that shows the selected item and pops up a list of
// items below it. The items live in a ComboBoxModel (a DefaultComboBoxModel
// unless set_model replaces it).
//
// The widget behaves as follows:
//   - a click on the arrow (or anywhere on a non-editable combo) toggles the
//     dropdown; a click elsewhere closes it,
//   - Up/Down/Page/Home/End move the popup highlight (wrapping around),
//     Enter picks the highlighted row and fires an ActionEvent, Escape
//     dismisses the popup,
//   - the field is directly editable when set_editable(true) ("lookup
//     editing"): typing edits the text, the popup selection follows the
//     typed prefix (the first match from the top is highlighted, live, after
//     every change) and Enter commits the matching item -- or keeps the typed
//     text as a custom value when no item matches (the field then shows that
//     value, unselected). Enter with nothing to commit is a no-op, so a
//     stray or repeated Enter after a commit cannot discard the selection.
//     Escape reverts an uncommitted edit. A non-editable combo selects the
//     item matching the letters typed.
//
// The dropdown closes when the arrow is clicked again, when Enter commits a
// pick, when the combo loses the focus, or on a mouse press anywhere outside
// the combo and its dropdown.
//
// A programmatic selection change (set_selected_index) fires no ActionEvent;
// user picks and Enter commits do.
//
// The editable field is a TextField child laid out over the field area: it
// owns the text, the caret and the selection, so the editing keys, the
// selection gestures and the clipboard commands in the editor are the text
// component's. The combo keeps the keyboard focus and forwards its keys to
// the editor (see on_key_pressed), drives the editor's caret through
// set_editing_focus, and reads the editor's text for the live lookup and the
// Enter commits.
//
// The structure: the look is a ComboBoxUI delegate, the arrow is a
// DropDownButton child that toggles the dropdown, and the dropdown is a
// Popup shown under the field. The combo keeps the behavior -- model,
// editor, selection, lookup and keyboard -- in the component itself.
class ComboBox: public ComponentExtension<Component, ActionEvent> {
  using base = ComponentExtension<Component, ActionEvent>;

public:
  // The dropdown component (see ComboBoxPopup.h): a popup container with a
  // scrolling List inside.
  class Popup;

private:

  Property<std::shared_ptr<ComboBoxModel>> model { this, "Model" };
  Property<bool> editable { this, "Editable", false };
  Property<int> maximum_row_count { this, "MaximumRowCount", 8 };

  ChangeListener model_change_listener = std::bind(&ComboBox::model_changed, this, std::placeholders::_1);

  // The dropdown, created on first use: a popup container with a scrolling
  // List inside. The list's selection is the highlighted row.
  std::shared_ptr<Popup> popup;
  bool popup_visible = false;
  std::optional<size_t> lookup_index;

  // The drop-down arrow child. It has no button behavior of its own; the press
  // listener installed in init toggles the dropdown.
  std::shared_ptr<DropDownButton> drop_down_button;

  // The text the field is editing (editable combo): a TextField child owning
  // the caret and the selection. While the combo is not editable the editor
  // is hidden and the look delegate paints the selected item itself.
  std::shared_ptr<TextField> editor;

  // The text the combo last put into the editor (the selected item, or a
  // committed custom value). It is what Escape reverts to and what tells an
  // edit in flight apart from a programmatic field update (the "editor
  // modified" check).
  std::string editor_baseline;

  // Guards the editor's change listener while the combo updates the field
  // itself (a programmatic set_text must not run the lookup as a user edit).
  bool setting_editor_text = false;

  // The UTF-8 characters a non-editable combo collected for its prefix lookup;
  // stale once the combo's "type-ahead" delay has passed.
  std::string lookup_buffer;
  EventClock::time_point lookup_buffer_time;

  friend class ComboBoxKeyForwarder;
  friend class ComboBoxDismissObserver;

  std::shared_ptr<class ComboBoxKeyForwarder> key_forwarder;
  std::shared_ptr<class ComboBoxDismissObserver> dismiss_observer;

public:
  std::shared_ptr<laf::ComboBoxUI> get_ui() const;

  virtual void update_ui() override;

  // ---- model ----

  std::shared_ptr<ComboBoxModel> get_model() const {
    return this->model;
  }

  void set_model(std::shared_ptr<ComboBoxModel> const &model);

  // ---- items (delegate to the model; a DefaultComboBoxModel is created
  // with the combo, so the mutations are always available) ----

  size_t get_item_count() const;
  std::string get_item_at(size_t index) const;

  void add_item(std::string const &item);
  void insert_item_at(std::string const &item, size_t index);
  void remove_item_at(size_t index);
  void remove_all_items();

  // ---- selection ----

  std::optional<size_t> get_selected_index() const;
  void set_selected_index(std::optional<size_t> index);

  // The text of the selected item, empty when nothing is selected.
  std::string get_selected_item() const;

  // Selects the item whose text equals `item`; a no-op when the model has no
  // such item.
  void set_selected_item(std::string const &item);

  // ---- editing / look & feel ----

  bool is_editable() const {
    return this->editable;
  }

  // Whether the field accepts typing. The typed text is looked up against the
  // items while the dropdown is open and committed by Enter.
  void set_editable(bool value);

  // The editor field of an editable combo, null while the combo is not
  // editable.
  std::shared_ptr<TextField> get_editor() const {
    return this->editable ? this->editor : nullptr;
  }

  int get_maximum_row_count() const {
    return this->maximum_row_count;
  }

  // The number of rows the dropdown shows before it starts scrolling.
  void set_maximum_row_count(int count);

  // Whether the dropdown is open. It is only really open while its popup
  // window is on the screen: hiding the window the combo lives in takes the
  // dropdown off the screen with it (see Screen::hide_window), behind the
  // combo's back.
  bool is_popup_visible() const;

  // Shows or dismisses the dropdown.
  void set_popup_visible(bool value);

  // Drops the type-ahead match, so the next dropdown opens on the selected
  // item rather than on a row matched by earlier typing.
  void clear_lookup();

  // The text the field currently shows: the draft while it is being edited,
  // else the selected item's text.
  std::string get_field_text() const;

  virtual ~ComboBox();

protected:
  ComboBox();
  ComboBox(std::vector<std::string> items);
  ComboBox(std::shared_ptr<ComboBoxModel> const &model);

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

  virtual void init() override;
  virtual void add_notify() override;
  virtual void remove_notify() override;

  // Lays the editor field and the drop-down button out over the combo's own
  // bounds, before the tree paints.
  virtual void do_layout() override;

  // The look delegate; the combo's own face is painted by it, the editor and
  // the arrow are child components painted after.
  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;

private:
  std::string selected_item_text() const;
  std::string display_text() const;

  void update_preferred_size();

  // Puts `text` into the editor as the combo's own value: the lookup does not
  // run and the text becomes the baseline the edit-in-flight test and Escape
  // compare against.
  void set_editor_text(std::string const &text);

  // Whether the editor holds text the user typed (anything but the combo's
  // own value): what Enter commits as a custom value.
  bool editor_modified() const;

  void layout_children();

  void editor_changed();
  void model_changed(ChangeEvent &e);

  void show_popup();
  void hide_popup(bool revert_edit);

  // The item index whose text starts with the UTF-8 `prefix` (ASCII
  // case-insensitive), or nullopt.
  std::optional<size_t> lookup(std::string_view prefix) const;
  void set_lookup_prefix(std::string_view prefix);

  // Whether a key event that reached the combo's window belongs to the combo:
  // the combo is the focus owner, or its dropdown is open.
  bool key_events_belong_to_self() const;

  // The window the dropdown currently lives in (the popup's containing
  // window), or null when no dropdown is shown.
  std::shared_ptr<Window> popup_window() const;

  void commit_selection(std::optional<size_t> index);
  void fire_action_event(std::string const &text);

  void move_popup_selection(int direction);
  void page_popup_selection(int direction);
  void jump_popup_selection(bool to_end);

  void on_key_pressed(KeyEvent &e);
  void on_key_typed(KeyEvent &e);
  void on_mouse_pressed(MousePressEvent &e);
  void on_focus_changed(bool gained);
};

}
