#pragma once

// TextField - a single-line text component with a caret, a selection and the
// classic navigation, editing and clipboard commands.
//
// The content, the caret and the selection live in the component, and the
// caret has an independent mark (the two ends of the selection, dot and mark),
// so every navigation command has a selection-extending Shift variant and
// every edit replaces the selection. The commands:
//   * navigation: Left/Right, Ctrl+Left/Right (words), Home/End; Shift extends
//   * editing: typing, Backspace/Delete, Ctrl+Backspace/Delete (words)
//   * selection: Shift+arrows / Shift+Home/End / Shift+Ctrl+arrows, Ctrl+A,
//     mouse drag, double-click (word) and triple-click (the whole line)
//   * clipboard: Ctrl+X / Ctrl+C / Ctrl+V, plus the classic Windows chords
//     Shift+Delete, Ctrl+Insert and Shift+Insert (the console claims Ctrl+C,
//     so the alternatives matter)
//   * undo/redo: Ctrl+Z, Ctrl+Y
//   * Enter fires an ActionEvent
//
// The field listens on its owning window for keys and takes them while it is
// the focus owner (the framework dispatches keys to windows, not to the focus
// owner). A host widget that keeps the focus while the field edits on its
// behalf -- an editable combo box -- drives set_editing_focus() and forwards
// its keys to the key handlers instead.
//
// The content is stored as UTF-8, the application's interchange form; the
// caret and the selection are byte offsets. The commands step by whole
// characters, so a multi-byte character is never split.
//
// A placeholder hint is painted while the content is empty, in the theme's
// TextField.PlaceholderColor. It is not content: get_text stays empty, the
// caret, selection, clipboard and undo ignore it, and it does not change the
// preferred size.

#include <tui++/Component.h>
#include <tui++/Graphics.h>
#include <tui++/TextComponent.h>
#include <tui++/Timer.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/MouseEvent.h>

#include <chrono>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tui {

namespace laf {
class ComboBoxUI;
class TextFieldUI;
}

// The field receives keys through this forwarder (see TextField.cpp): it is
// registered on the field's owning window and forwards to the field while the
// field is the keyboard focus owner.
class TextFieldKeyForwarder;

// Receives the drags that follow a press on the field (see TextField.cpp): a
// Component does not process MOUSE_DRAG events itself, the window dispatcher
// retargets them to the press target for screen listeners only.
class TextFieldDragObserver;

class TextField: public ComponentExtension<Component, ActionEvent, ChangeEvent>, public TextComponent {
  using base = ComponentExtension<Component, ActionEvent, ChangeEvent>;

public:
  // Where the text sits while it is narrower than the field.
  enum HorizontalAlignment {
    LEADING = 0,
    CENTER = 1,
    TRAILING = 2
  };

  // One undoable step: the whole state of a single-line field is a snapshot
  // (the text and the two caret ends), so undo restores the caret and the
  // selection with the text, exactly as they were before the edit.
  struct Snapshot {
    std::string text;
    std::size_t dot = 0;
    std::size_t mark = 0;
  };

private:
  std::string text;

  // A hint painted while `text` is empty; presentation only (see the class
  // comment).
  std::string placeholder;

  // The caret (dot) and the selection's other end (mark). The selection is the
  // range between them; they are equal when there is none. Both are byte
  // offsets on character boundaries.
  std::size_t dot = 0;
  std::size_t mark = 0;

  // The preferred width in cells (0 sizes to the content).
  int columns = 0;

  bool editable = true;
  HorizontalAlignment horizontal_alignment = LEADING;

  bool caret_visible = true;
  bool caret_on = true;
  std::chrono::milliseconds caret_blink_rate { 530 };
  Timer blink_timer { std::chrono::milliseconds(530), [this] {
                        blink_tick();
                      } };

  // The host widget (an editable combo box) holds the keyboard focus while
  // this field edits on its behalf; see set_editing_focus.
  bool editing_focus = false;

  // Whether a press began a drag selection (the drags themselves arrive
  // through the screen listener registered for their duration).
  bool mouse_dragging = false;

  std::vector<Snapshot> undo_stack;
  std::vector<Snapshot> redo_stack;

  std::shared_ptr<TextFieldKeyForwarder> key_forwarder;
  std::shared_ptr<TextFieldDragObserver> drag_observer;

  friend class TextFieldKeyForwarder;
  friend class TextFieldDragObserver;
  friend class laf::TextFieldUI;

  // The combo box's UI forwards its keys here while it owns the focus.
  friend class laf::ComboBoxUI;

public:
  std::shared_ptr<laf::TextFieldUI> get_ui() const;

  // ---- content ----

  // The content as UTF-8. The reference aliases the field's content and is
  // updated by later edits; callers that need a snapshot must copy.
  std::string const& get_text() const;

  // Replaces the content; the caret lands after the new text, with no
  // selection (a host that wants the type-to-replace gesture selects it
  // explicitly). The undo history is cleared: set_text is not an undoable edit.
  void set_text(std::string_view text);

  // The hint painted while the content is empty. Not part of the content: it
  // is never returned by get_text, selected, copied or undone.
  std::string const &get_placeholder() const;

  // Replaces the hint; line breaks become spaces and invalid UTF-8 is
  // dropped. The hint does not change the preferred size.
  void set_placeholder(std::string_view placeholder);

  // ---- sizing and look ----

  int get_columns() const {
    return this->columns;
  }

  // The preferred width in cells; 0 asks the field to size to its content.
  void set_columns(int columns);

  bool is_editable() const override {
    return this->editable;
  }

  // Whether the field accepts typing and edits. A read-only field still shows
  // its content, its caret and its selection.
  void set_editable(bool value);

  HorizontalAlignment get_horizontal_alignment() const {
    return this->horizontal_alignment;
  }

  void set_horizontal_alignment(HorizontalAlignment alignment);

  // ---- caret and selection ----

  std::size_t get_caret_position() const {
    return this->dot;
  }

  // Moves the caret and clears the selection.
  void set_caret_position(std::size_t position);

  // Moves the caret, leaving the selection's other end where it was (the
  // Shift+arrow commands).
  void move_caret_position(std::size_t position);

  std::size_t get_selection_start() const;
  std::size_t get_selection_end() const;

  void select(std::size_t start, std::size_t end);

  // Replaces the selection (or inserts at the caret when there is none) with
  // `text`. The inserted text is one undoable step.
  void replace_selection(std::string const &text);

  // ---- caret visibility and blink rate ----

  bool is_caret_visible() const {
    return this->caret_visible;
  }

  void set_caret_visible(bool value);

  std::chrono::milliseconds get_caret_blink_rate() const {
    return this->caret_blink_rate;
  }

  // Zero stops the blinking and keeps the caret solid while focused.
  void set_caret_blink_rate(std::chrono::milliseconds rate);

  // ---- editing commands ----

  void copy() override;
  void cut() override;
  void paste() override;

  // Deletes the selection, or the character after the caret when there is
  // none. The word-wise variant belongs to the editing keys only.
  void delete_forward() override;

  bool has_selection() const override {
    return this->dot != this->mark;
  }

  void undo() override;
  void redo() override;

  bool can_undo() const override {
    return not this->undo_stack.empty();
  }

  bool can_redo() const override {
    return not this->redo_stack.empty();
  }

  void select_all() override;

  // The keyboard's popup trigger opens the standard menu at the caret cell.
  virtual Point get_popup_menu_location() const override;

  // Fires the field's ActionEvent: the Enter key, and the programmatic
  // equivalent.
  void post_action_event();

  void request_input_focus();

  // ---- host integration ----

  // An editable combo box keeps the keyboard focus and forwards its keys to
  // this field; the field then shows and blinks its caret while the host is
  // focused, exactly as if it owned the focus.
  void set_editing_focus(bool value);

  bool is_editing_focus() const {
    return this->editing_focus;
  }

  virtual ~TextField();

protected:
  TextField();
  TextField(std::string_view text);
  TextField(int columns);
  TextField(std::string_view text, int columns);

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

  virtual void init() override;
  virtual void add_notify() override;
  virtual void remove_notify() override;

  // The preferred size derives from the screen's cell metrics (its columns and
  // line height), so a look-and-feel switch must recompute it.
  virtual void update_ui() override;

  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;

private:
  // ---- content geometry (cells; the field scrolls horizontally) ----

  // The text origin and available width, after the border insets and the
  // "TextField.Margin" theme insets (the content area).
  int content_left() const;
  int content_width() const;

  // The cell width of the characters before byte offset `index` (the caret's
  // cell).
  int cells_before(std::size_t index) const;

  // The first content cell shown: the caret is kept visible by scrolling the
  // content under the field, as long as the text does not fit.
  int view_offset() const;

  // The extra x of content `width` wide that is narrower than the field (the
  // text and the placeholder each use their own width).
  int alignment_offset(int width) const;

  // The extra x of the text narrower than the field (horizontal alignment).
  int alignment_offset() const;

  // The byte offset of the character nearest to cell `x` (local
  // coordinates): the mouse commands' hit test.
  std::size_t index_at(int x) const;

  // ---- word boundaries (the word-wise commands and double-click) ----

  // Decodes the character at `index` and returns its byte length. A zero code
  // point (NUL or a decoder failure) renders as a placeholder.
  static char32_t code_at(std::string_view text, std::size_t index, std::size_t &length);
  static char32_t code_at(std::string_view text, std::size_t index);

  static bool is_word_char(char32_t code);
  std::size_t previous_word_boundary(std::size_t from) const;
  std::size_t next_word_boundary(std::size_t from) const;

  // Selects the word (or the run of separators) the clicked spot belongs to:
  // the double-click gesture.
  void select_word_at(std::size_t index);

  // ---- edits ----

  // Replaces the byte range [start, end) with `inserted`, one undoable step;
  // the caret lands after the insertion and the selection is cleared.
  void replace_range(std::size_t start, std::size_t end, std::string_view inserted);

  void insert_typed(char32_t code);
  void delete_backward(bool word); // Backspace: the selection, or the previous char/word
  void delete_forward(bool word);  // Delete: the selection, or the next char/word

  void push_undo();
  void restore(Snapshot const &snapshot);

  // ---- caret ----

  // Moves the caret to `position` (clamped); `extend` keeps the selection's
  // other end (the Shift variants).
  void move_dot(std::size_t position, bool extend);

  // The plain and Shift arrow commands: an unshifted arrow collapses an
  // existing selection to its near edge first (the classic behavior), then
  // steps one character -- or one word with Ctrl.
  void move_dot_arrow(int direction, bool extend, bool word);
  void move_dot_home(bool extend);
  void move_dot_end(bool extend);

  // ---- state ----

  void notify_change();
  void update_preferred_size();

  bool is_caret_showing() const;
  void restart_caret_blink();
  void blink_tick();
  void focus_changed(bool gained);

  bool is_focused_owner() const;

protected:

  // ---- input ----

  // The key entry points the window's forwarder calls. A subclass that owns
  // the keys of its own gesture (a completion popup, a submit key) overrides
  // one and calls the base for the rest.
  virtual void on_key_pressed(KeyEvent &e);
  virtual void on_key_typed(KeyEvent &e);

private:

  void on_mouse_pressed(MousePressEvent &e);
  void on_mouse_click(MouseClickEvent &e);
  void on_mouse_drag(int x);
  void on_mouse_release();
  void register_drag_observer();
  void unregister_drag_observer();
};

}
