#include <tui++/ComboBox.h>

#include <tui++/ComboBoxModel.h>
#include <tui++/ComboBoxPopup.h>
#include <tui++/DefaultComboBoxModel.h>
#include <tui++/Char.h>
#include <tui++/CharIterator.h>
#include <tui++/DropDownButton.h>
#include <tui++/Insets.h>
#include <tui++/List.h>
#include <tui++/ListSelectionModel.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/TextField.h>
#include <tui++/Viewport.h>

#include <tui++/lookandfeel/ComboBoxUI.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <cstddef>
#include <limits>

#include <algorithm>

namespace tui {

namespace {

// The arrow strip at the right edge of the combo box: one glyph column of
// breathing room plus the arrow glyph's column.
constexpr int ARROW_GAP_COLUMNS = 1;
constexpr int ARROW_GLYPH_COLUMNS = 1;

// ASCII case folding, as the rest of the toolkit folds mnemonic letters. The
// bytes of a multi-byte UTF-8 sequence are left unchanged.
char fold_case(char code) {
  return code >= 'A' and code <= 'Z' ? char(code - 'A' + 'a') : code;
}

}

// ---------------------------------------------------------------------------

ComboBox::ComboBox() :
    ComboBox(std::shared_ptr<ComboBoxModel> { }) {
}

ComboBox::ComboBox(std::vector<std::string> items) :
    ComboBox(std::make_shared<DefaultComboBoxModel>(std::move(items))) {
}

ComboBox::ComboBox(std::shared_ptr<ComboBoxModel> const &model) {
  this->model = model ? model : std::make_shared<DefaultComboBoxModel>();
}

ComboBox::~ComboBox() = default;

void ComboBox::init() {
  // A theme nests the combo's children (the arrow, the editor and the
  // dropdown) under ComboBox { ... }.
  set_client_property(laf::LookAndFeel::SCOPE_PROPERTY, std::string("ComboBox"));

  this->popup = make_component<ComboBox::Popup>();

  // The editor field of an editable combo: a TextField child laid out over the
  // field area. It stays hidden and non-focusable until set_editable(true),
  // which makes it the focusable child that owns the keyboard focus for
  // editing; a press on it then focuses it directly.
  this->editor = make_component<TextField>();
  this->editor->set_name("combo editor");
  this->editor->set_focusable(false);
  this->editor->set_editable(false);
  this->editor->set_visible(false);
  add(this->editor);

  // The drop-down arrow child: no button behavior of its own, just a press
  // that focuses the combo and toggles the list. The DropDownButtonUI paints
  // it.
  this->drop_down_button = make_component<DropDownButton>();
  this->drop_down_button->set_name("combo drop-down");
  add(this->drop_down_button);

  // Creating the children before base::init() lets the look-and-feel install
  // the combo's and the children's listeners from its install_ui hook.
  base::init();

  this->model->add_listener(this->model_change_listener);
  set_editor_text(selected_item_text());
  update_preferred_size();
  layout_children();
}

void ComboBox::update_ui() {
  base::update_ui();
  if (this->popup) {
    this->popup->update_ui();
  }
  update_preferred_size();
}

void ComboBox::add_notify() {
  if (auto ui = get_ui()) {
    ui->attach_to_window();
  }
  base::add_notify();
}

void ComboBox::remove_notify() {
  hide_popup(false);
  if (auto ui = get_ui()) {
    ui->detach_from_window();
  }
  base::remove_notify();
}

// ---- model and items ------------------------------------------------------

void ComboBox::set_model(std::shared_ptr<ComboBoxModel> const &model) {
  if (this->model == model) {
    return;
  }
  if (this->model) {
    this->model->remove_listener(this->model_change_listener);
  }
  this->model = model ? model : std::make_shared<DefaultComboBoxModel>();
  this->model->add_listener(this->model_change_listener);

  // A new model resets the edit state and dismisses the dropdown.
  this->lookup_index = std::nullopt;
  set_popup_visible(false);

  set_editor_text(selected_item_text());
  update_preferred_size();
  repaint();
}

size_t ComboBox::get_item_count() const {
  return this->model->get_size();
}

std::string ComboBox::get_item_at(size_t index) const {
  return this->model->get_item_at(index);
}

void ComboBox::add_item(std::string const &item) {
  this->model->add_item(item);
}

void ComboBox::insert_item_at(std::string const &item, size_t index) {
  this->model->insert_item_at(item, index);
}

void ComboBox::remove_item_at(size_t index) {
  this->model->remove_item_at(index);
}

void ComboBox::remove_all_items() {
  this->model->remove_all_items();
}

// ---- selection ------------------------------------------------------------

std::optional<size_t> ComboBox::get_selected_index() const {
  return this->model->get_selected_index();
}

void ComboBox::set_selected_index(std::optional<size_t> index) {
  this->model->set_selected_index(index);
}

std::string ComboBox::get_selected_item() const {
  return selected_item_text();
}

void ComboBox::set_selected_item(std::string const &item) {
  for (auto i = size_t { 0 }, n = this->model->get_size(); i != n; ++i) {
    if (this->model->get_item_at(i) == item) {
      set_selected_index(i);
      return;
    }
  }
}

// ---- look and feel ---------------------------------------------------------

void ComboBox::set_editable(bool value) {
  if (this->editable != value) {
    this->editable = value;
    // Dropping the editable mode discards the edit in flight and the custom
    // value; enabling it starts from the current selection's text and lays the
    // editor over the field area.
    this->lookup_index = std::nullopt;
    if (this->editor) {
      if (not value and this->editor->is_focus_owner()) {
        // Hand the focus back before the editor stops being focusable:
        // set_focusable(false) would otherwise transfer it to the next
        // traversal candidate instead of the combo.
        request_focus(FocusEvent::Cause::ACTIVATION);
      }
      this->editor->set_editable(value);
      this->editor->set_visible(value);
      this->editor->set_focusable(value);
      if (value and is_focus_owner()) {
        this->editor->request_focus(FocusEvent::Cause::ACTIVATION);
      }
    }
    if (value) {
      set_editor_text(selected_item_text());
    }
    update_preferred_size();
    layout_children();
    repaint();
  }
}

void ComboBox::set_maximum_row_count(int count) {
  if (count < 1) {
    count = 1;
  }
  if (this->maximum_row_count != count) {
    this->maximum_row_count = count;
  }
}

void ComboBox::set_popup_visible(bool value) {
  if (value and not is_popup_visible()) {
    show_popup();
  } else if (not value and is_popup_visible()) {
    // Closing with the mouse or by picking keeps the field as it is; Escape
    // reverts explicitly (hide_popup(true)).
    hide_popup(false);
  }
}

void ComboBox::clear_lookup() {
  this->lookup_index = std::nullopt;
}

std::string ComboBox::get_field_text() const {
  return display_text();
}

// ---- internal state helpers -------------------------------------------------

std::string ComboBox::selected_item_text() const {
  if (auto index = this->model->get_selected_index()) {
    return this->model->get_item_at(*index);
  }
  return {};
}

std::string ComboBox::display_text() const {
  // The editor owns the field's text while the combo is editable: the selected
  // item, a committed custom value and an edit in flight all live there.
  if (this->editable and this->editor) {
    return this->editor->get_text();
  }
  return selected_item_text();
}

void ComboBox::set_editor_text(std::string const &text) {
  if (not this->editor) {
    return;
  }
  // Programmatic updates must not read as user edits (they would run the
  // lookup and the commit tests against the combo's own text).
  this->setting_editor_text = true;
  this->editor->set_text(text);
  this->setting_editor_text = false;
  this->editor_baseline = text;
  // The combo's value arrives selected, so the first typed letter replaces it
  // (the type-to-look-up gesture); a click or an arrow key inside the field
  // collapses the selection and the next letter inserts at the caret, as the
  // old draft's "caret moved" rule did.
  this->editor->select_all();
}

bool ComboBox::editor_modified() const {
  return this->editor and this->editor->get_text() != this->editor_baseline;
}

void ComboBox::editor_changed() {
  if (this->setting_editor_text or not this->editor) {
    return;
  }
  // The user edited the field: the first item matching its text is
  // highlighted live (when the dropdown is open, and by the arrows when a
  // non-editable combo looks items up).
  set_lookup_prefix(this->editor->get_text());
  update_preferred_size();
}

void ComboBox::model_changed(ChangeEvent &e) {
  // Contents and selection changes come through the model. An external change
  // (set_selected_index from the application, model edits) supersedes an edit
  // in flight and rewrites the editor's text.
  this->lookup_index = std::nullopt;

  set_editor_text(selected_item_text());
  update_preferred_size();
  repaint();
}

// ---- dropdown ---------------------------------------------------------------

bool ComboBox::is_popup_visible() const {
  // The dropdown is only open while its popup window is on the screen: hiding
  // the window the combo lives in takes the dropdown off the screen with it
  // (see Screen::hide_window), behind the combo's back.
  return this->popup_visible and this->popup and this->popup->is_popup_showing();
}

void ComboBox::show_popup() {
  // A combo that is not on the screen has no location for its popup (a preview
  // sample, an editor added to a table that is still hidden): the dropdown
  // opens on the next gesture once the combo is shown.
  if (not is_showing() or this->model->get_size() == 0 or is_popup_visible() or (this->popup and this->popup->is_popup_showing())) {
    return;
  }

  // Open the popup on the row the user is likely to pick: the current lookup
  // match, else the selection, else the first row.
  auto list = this->popup->get_list();
  std::shared_ptr<ComboBoxModel> model = this->model;
  list->set_model(model);
  auto armed = this->lookup_index ? this->lookup_index : this->model->get_selected_index();
  list->set_selected_index(armed.value_or(0));

  this->popup_visible = true;

  // The dropdown spans at least the combo box's own width: its rows' natural
  // width (the widest item) is narrower than the box (the arrow strip and
  // the margins), which used to leave the dropdown's right border inset from
  // the box's. A list that must be wider than the box keeps its right edge
  // under the box's arrow and extends to the left -- a native drop-down
  // never sticks out past the box's right border. A combo hugging the
  // screen's left edge falls back to left alignment instead of clipping.
  // The height shows at most maximum_row_count rows; the list itself holds
  // every item, and the scroll pane clips it. When the list scrolls, the
  // popup reserves the vertical scroll bar's column so the rows keep their
  // natural width beside the bar.
  auto metrics = screen.get_text_metrics();
  auto rows = std::min<size_t>(this->model->get_size(), size_t(this->maximum_row_count));
  auto line_height = std::max(1, metrics->get_line_height());
  auto cell_width = std::max(1, metrics->get_char_width('M'));
  rows = std::min(rows, size_t(std::numeric_limits<int>::max() / line_height));
  auto insets = this->popup->get_insets();
  auto popup_height = int(rows) * line_height + insets.top + insets.bottom;
  auto const scrolls = this->model->get_size() > size_t(this->maximum_row_count);

  this->popup->set_preferred_size(std::nullopt); // drop the previous show's forced size
  auto popup_size = this->popup->get_preferred_size();
  auto const popup_width = std::max(get_width(), popup_size.width + (scrolls ? cell_width : 0));
  auto popup_x = get_width() - popup_width;
  this->popup->set_preferred_size(Dimension { popup_width, popup_height });
  auto origin = get_location_on_screen();
  if (origin.x + popup_x < 0) {
    popup_x = -origin.x;
  }

  // The dropdown drops under the combo's field (the popup's x/y are relative
  // to the invoker).
  this->popup->show(std::static_pointer_cast<Component>(shared_from_this()), popup_x, get_height());
  // The window is packed and the viewport sized now; start from the top and
  // bring the armed row into view. A rebuild from the top (rather than the
  // list's previous scroll position) keeps the reopened dropdown's visible
  // rows deterministic -- the row lands as the last one when it is far down.
  if (auto viewport = list->get_viewport()) {
    viewport->set_view_position(0, 0);
  }
  list->scroll_to_selected();

  if (auto ui = get_ui()) {
    ui->install_dismiss_observer();
  }

  repaint();
}

void ComboBox::hide_popup(bool revert_edit) {
  if (not this->popup_visible) {
    return;
  }
  this->popup_visible = false;
  if (this->popup) {
    this->popup->get_list()->get_selection_model()->clear_selection();
  }

  if (this->popup and this->popup->is_popup_showing()) {
    this->popup->set_visible(false);
  }
  if (auto ui = get_ui()) {
    ui->uninstall_dismiss_observer();
  }
  if (revert_edit) {
    // Escape: cancel the edit in flight and restore the combo's own value
    // (the selected item, or the committed custom text).
    this->lookup_index = std::nullopt;
    set_editor_text(this->editor_baseline);
  }
  repaint();
}

// ---- lookup ---------------------------------------------------------------

std::optional<size_t> ComboBox::lookup(std::string_view prefix) const {
  if (prefix.empty()) {
    return std::nullopt;
  }
  for (auto i = size_t { 0 }, n = this->model->get_size(); i != n; ++i) {
    auto item = this->model->get_item_at(i);
    if (item.size() < prefix.size()) {
      continue;
    }
    auto matches = true;
    for (auto k = size_t { 0 }; k != prefix.size(); ++k) {
      if (fold_case(item[k]) != fold_case(prefix[k])) {
        matches = false;
        break;
      }
    }
    if (matches) {
      return i;
    }
  }
  return std::nullopt;
}

void ComboBox::set_lookup_prefix(std::string_view prefix) {
  this->lookup_index = lookup(prefix);
  if (this->popup_visible) {
    auto list = this->popup->get_list();
    if (this->lookup_index) {
      list->set_selected_index(this->lookup_index);
    } else if (is_editable() and list->get_selected_index()) {
      // Nothing matches the draft: drop the stale highlight, so Enter cannot
      // pick an unrelated row -- the draft commits as a custom value instead.
      list->get_selection_model()->clear_selection();
    }
  } else if (not is_editable() and this->lookup_index) {
    // A non-editable combo picks the item its type-ahead letters matched.
    commit_selection(this->lookup_index);
  }
}

// ---- user actions ----------------------------------------------------------

void ComboBox::commit_selection(std::optional<size_t> index) {
  if (index and *index >= this->model->get_size()) {
    return;
  }

  // The action announces what the field shows after the commit: the picked
  // item's text, or the custom typed text when no item was picked.
  auto text = index ? this->model->get_item_at(*index) : display_text();

  this->lookup_index = std::nullopt;

  // Selecting through the model fires the model's ChangeEvent (which also
  // repaints); the combo's own ActionEvent announces the user's pick.
  this->model->set_selected_index(index);
  hide_popup(false);

  // A pick puts the item's text into the editor; a custom-value commit keeps
  // the typed text (the index model cannot hold it, so it stays unselected
  // but visible). Either way the combo's value is now the editor's text: the
  // re-assert also covers the model's ChangeEvent, which wrote the empty
  // selection into the editor on a custom commit.
  set_editor_text(index ? this->model->get_item_at(*index) : text);
  update_preferred_size();
  repaint();
  fire_action_event(text);
}

void ComboBox::fire_action_event(std::string const &text) {
  auto modifiers = InputEvent::Modifiers { };
  auto when = screen.get_event_queue().get_most_recent_event_time();
  if (auto current = screen.get_event_queue().get_current_event()) {
    if (auto input_event = std::dynamic_pointer_cast<InputEvent>(current)) {
      modifiers = input_event->modifiers;
    } else if (auto action_event = std::dynamic_pointer_cast<ActionEvent>(current)) {
      modifiers = action_event->modifiers;
    }
  }
  fire_event<ActionEvent>(shared_from_this(), text, modifiers, when);
}

// ---- layout, preferred size and painting --------------------------------------

void ComboBox::do_layout() {
  base::do_layout();
  layout_children();
}

void ComboBox::layout_children() {
  auto metrics = screen.get_text_metrics();
  auto margin = laf::LookAndFeel::get<Insets>(this, "ComboBox.Margin", Insets { 0, 1, 0, 1 });
  auto insets = get_insets();
  auto cell = metrics->get_char_width(char32_t('M'));
  auto arrow_area = (ARROW_GAP_COLUMNS + ARROW_GLYPH_COLUMNS) * cell;
  auto x1 = get_width() - insets.right - margin.right;
  auto y0 = insets.top + margin.top;
  auto y1 = get_height() - insets.bottom - margin.bottom;

  // The editor covers the field area up to the arrow strip. Its own
  // "TextField.Margin" insets give the text the same one-cell inset the combo's
  // margin does; a press anywhere in it belongs to the editor (caret placement
  // and selection).
  if (this->editor) {
    auto bounds = Rectangle { insets.left, insets.top, x1 - arrow_area - insets.left, get_height() - insets.top - insets.bottom };
    if (bounds.width > 0 and bounds.height > 0 and this->editor->get_bounds() != bounds) {
      this->editor->set_bounds(bounds.x, bounds.y, bounds.width, bounds.height);
    }
  }

  // The drop-down button occupies the arrow strip inside the combo's margin;
  // its UI draws the glyph in the rightmost cell.
  if (this->drop_down_button) {
    auto bounds = Rectangle { x1 - arrow_area, y0, arrow_area, y1 - y0 };
    if (bounds.width > 0 and bounds.height > 0 and this->drop_down_button->get_bounds() != bounds) {
      this->drop_down_button->set_bounds(bounds.x, bounds.y, bounds.width, bounds.height);
    }
  }
}

void ComboBox::update_preferred_size() {
  // The preferred width shows the widest item plus the arrow; the height is
  // one line.
  auto metrics = screen.get_text_metrics();
  auto margin = laf::LookAndFeel::get<Insets>(this, "ComboBox.Margin", Insets { 0, 1, 0, 1 });
  auto insets = get_insets();
  auto cell = metrics->get_char_width(char32_t('M'));

  auto widest = 0;
  for (auto i = size_t { 0 }, n = this->model->get_size(); i != n; ++i) {
    widest = std::max(widest, metrics->get_width(this->model->get_item_at(i)));
  }
  if (this->editor) {
    // The field may hold more than any item: an edit in flight, or a
    // committed custom value.
    widest = std::max(widest, metrics->get_width(this->editor->get_text()));
  }

  auto arrow = (ARROW_GAP_COLUMNS + ARROW_GLYPH_COLUMNS) * cell;
  auto width = insets.left + margin.left + widest + arrow + margin.right + insets.right;
  auto height = insets.top + margin.top + metrics->get_line_height() + margin.bottom + insets.bottom;
  set_preferred_size(Dimension { width, height });
}

std::shared_ptr<laf::ComboBoxUI> ComboBox::get_ui() const {
  return std::static_pointer_cast<laf::ComboBoxUI>(this->ui.value());
}

std::shared_ptr<laf::ComponentUI> ComboBox::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

}
