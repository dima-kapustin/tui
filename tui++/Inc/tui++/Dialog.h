#pragma once

#include <tui++/Frame.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace tui {

class Button;
class Panel;

namespace laf {
class DialogUI;
}

// Dialog - a window owned by a frame (or by another dialog) that floats over
// it, packs itself to its content and, when modal, holds the input of the
// windows it stands over until it is dismissed.
//
// The modality types:
//
//   * MODELESS          the dialog blocks nothing (the default; set_modal(true)
//                       makes it APPLICATION_MODAL),
//   * DOCUMENT_MODAL    blocks the other windows of the dialog's document --
//                       the frame it belongs to and everything owned by it,
//   * APPLICATION_MODAL blocks every other window of the application (in a
//                       single-application toolkit the same set as
//                       TOOLKIT_MODAL),
//   * TOOLKIT_MODAL     same as APPLICATION_MODAL here (the port has one
//                       toolkit and one screen).
//
// A press on a window a modal dialog blocks -- a click outside its bounds --
// flashes the dialog (see Window::flash), so the refused click still answers.
//
// A modal dialog's own windows -- the popups it opens, the dialogs it owns --
// are never blocked by it, so a context menu or a combo box dropdown of the
// dialog keeps working while it is up; the dialog's children are the one
// exception.
//
// show() (set_visible(true)) of a modal dialog does not return until the
// dialog is hidden: the screen pumps events in a nested loop while the dialog
// is up. A program that shows a modal dialog from a listener (the usual thing,
// e.g. a menu item) has the call return after the dialog is dismissed.

class Dialog: public Window {
  using base = Window;

public:
  // What the dialog blocks while it is up.
  enum class ModalityType {
    MODELESS,
    DOCUMENT_MODAL,
    APPLICATION_MODAL,
    TOOLKIT_MODAL
  };

  // The standard buttons a dialog can open with. The row sits in the content
  // pane's south slot; Enter clicks the first of them (OK or Yes), Escape the
  // cancel-like one (Cancel, else No).
  enum class ButtonSet {
    NONE,
    OK,
    OK_CANCEL,
    YES_NO,
    YES_NO_CANCEL
  };

  // The button a standard set was dismissed with.
  enum class StandardButton {
    NONE,
    OK,
    CANCEL,
    YES,
    NO
  };

private:
  Property<ModalityType> modality_type { this, "ModalityType", ModalityType::MODELESS };

public:
  // The boolean form of the modality: set_modal(true) selects
  // APPLICATION_MODAL, and is_modal() reports any type but MODELESS.
  void set_modal(bool value) {
    set_modality_type(value ? ModalityType::APPLICATION_MODAL : ModalityType::MODELESS);
  }

  bool is_modal() const {
    return get_modality_type() != ModalityType::MODELESS;
  }

  ModalityType get_modality_type() const {
    return this->modality_type;
  }

  void set_modality_type(ModalityType value) {
    this->modality_type = value;
  }

  // Replaces the dialog's standard button row (none removes it). The buttons
  // close the dialog and record the choice in get_result(); get_button
  // exposes one for a program that wires its own action.
  void set_buttons(ButtonSet set);

  ButtonSet get_buttons() const {
    return this->button_set;
  }

  StandardButton get_result() const {
    return this->result;
  }

  std::shared_ptr<Button> get_button(StandardButton button) const;

  // The caption line above the content, empty for none. Unlike the window
  // title it is drawn inside the dialog and takes its face colors from the
  // Dialog theme block.
  void set_caption(std::string const &caption);

  std::string const &get_caption() const {
    return this->caption;
  }

  // Whether this dialog blocks input to `window` while it is showing: the
  // rule behind Window::is_modal_blocked and the screen's modal filtering.
  virtual bool blocks(const std::shared_ptr<Window> &window) const override;

  // Takes the dialog down and lets it be collected. A dialog shown again
  // afterwards is shown from scratch (it packs itself again, exactly as a
  // dialog that was never sized).
  void dispose();

  // Centers the dialog over `c`, or over its owner when `c` is null; a null
  // owner and an unsized dialog leave the location alone.
  void set_location_relative_to(std::shared_ptr<Component> const &c);

  // Places the dialog and stops the default centering: a dialog the program
  // positions, directly or through set_location_relative_to, keeps that
  // place on later shows.
  void set_location(int x, int y) override;

  std::shared_ptr<laf::DialogUI> get_ui() const;

protected:
  // A close without a veto dismisses a dialog through its cancel-like standard
  // button (Cancel, else No) so the result is recorded; a dialog without one
  // hides, leaving the result as it was.
  virtual void do_default_close() override;

  Dialog(std::shared_ptr<Dialog> const &owner);
  Dialog(std::shared_ptr<Frame> const &owner);
  Dialog(std::shared_ptr<Window> const &owner);
  Dialog(std::shared_ptr<Window> const &owner, std::string const &title, ModalityType modality_type = ModalityType::MODELESS);

  // A dialog floats over the frame that owns it and shades it (the theme
  // defines "Dialog.Shadow" for it).
  virtual std::string_view get_shadow_key() const override {
    return "Dialog.Shadow";
  }

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

  virtual void init() override;
  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;

  // Shows the dialog: a dialog without a size of its own packs itself first,
  // an unplaced one opens centered over its owner, and a modal dialog keeps
  // the caller in a nested event pump until it is hidden (see the class
  // comment). A show starts with no result.
  virtual void show() override;

private:
  friend class laf::DialogUI;

  class Caption;

  void finish(StandardButton button);

  StandardButton get_cancel_button() const;

  ButtonSet button_set = ButtonSet::NONE;
  StandardButton result = StandardButton::NONE;
  bool positioned = false;
  std::shared_ptr<Panel> button_row;
  std::vector<std::pair<StandardButton, std::shared_ptr<Button>>> buttons;
  std::string caption;
  std::shared_ptr<Caption> caption_row;
};

}
