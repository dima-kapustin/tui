#include <tui++/Dialog.h>

#include <tui++/BorderLayout.h>
#include <tui++/Button.h>
#include <tui++/FlowLayout.h>
#include <tui++/Panel.h>
#include <tui++/RootPane.h>
#include <tui++/Screen.h>
#include <tui++/Spacing.h>
#include <tui++/TextMetrics.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/KeyEvent.h>

#include <tui++/lookandfeel/DialogUI.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <string>

namespace tui {

// The caption line inside a dialog: the title a decoration would show, drawn
// as a row of the content instead. The padding below the text keeps the
// content clear of it on both screens.
class DialogCaption: public Component {
  std::string text;

public:
  void set_text(std::string text) {
    if (this->text == text) {
      return;
    }
    this->text = std::move(text);
    update_size();
    revalidate();
    repaint();
  }

  void paint(Graphics &g) override {
    g.draw_string(this->text, 0, 0);
  }

  void update_ui() override {
    Component::update_ui();
    laf::LookAndFeel::install_colors(this, "Dialog.BackgroundColor", "Dialog.ForegroundColor");
  }

protected:
  explicit DialogCaption(std::string text = "") :
      text(std::move(text)) {
    update_size();
  }

  template<typename T, typename ... Args>
  requires (is_component_v<T>)
  friend auto make_component(Args&&...);

private:
  void update_size() {
    auto metrics = screen.get_text_metrics();
    auto padding = std::max(1, metrics->get_char_width('M') / 2);
    set_preferred_size(Dimension { metrics->get_width(this->text), metrics->get_line_height() + padding });
  }
};

Dialog::Dialog(std::shared_ptr<Dialog> const &owner) :
    Dialog(std::static_pointer_cast<Window>(owner)) {
}

Dialog::Dialog(std::shared_ptr<Frame> const &owner) :
    Dialog(std::static_pointer_cast<Window>(owner)) {
}

Dialog::Dialog(std::shared_ptr<Window> const &owner) :
    base(owner) {
}

Dialog::Dialog(std::shared_ptr<Window> const &owner, std::string const &title, ModalityType modality_type) :
    base(owner) {
  set_title(title);
  set_modality_type(modality_type);
}

void Dialog::init() {
  base::init();

  // A dialog takes keys (its default button, its Escape) and window events
  // (the activation a modal dialog changes); mouse events are enabled by the
  // components that listen for them, as everywhere else.
  enable_events(KEY_EVENT_MASK | WINDOW_EVENT_MASK);

  // The dialog's decoration: the root pane knows it belongs to a dialog (the
  // "plain dialog" style), which installs the dialog border and the window
  // chrome (title, close/maximize controls and the corner grip) where the
  // content panes begin. The dialog's own face and shadow come from the theme.
  this->root_pane->set_window_decoration_style(RootPane::PLAIN_DIALOG);

  // A dialog is focusable even before it has a focusable component: the
  // keyboard belongs to the dialog the moment it opens (its default button,
  // its Escape), while a plain window with nothing to focus is not.
  set_focusable_window_state(true);

  // Escape dismisses a standard button set with its cancel-like choice (Cancel
  // when it has one, else No). A dialog without the set leaves Escape alone:
  // its program decides what closing means.
  add_listener([this](KeyEvent &e) {
    if (e.id != KeyEvent::KEY_PRESSED or e.get_key_code() != KeyEvent::VK_ESCAPE) {
      return;
    }
    auto cancel = get_cancel_button();
    if (cancel != StandardButton::NONE) {
      finish(cancel);
      e.consume();
    }
  });
}

std::shared_ptr<laf::ComponentUI> Dialog::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

std::shared_ptr<laf::DialogUI> Dialog::get_ui() const {
  return std::static_pointer_cast<laf::DialogUI>(this->ui.value());
}

bool Dialog::blocks(const std::shared_ptr<Window> &window) const {
  if (not is_modal() or not is_showing()) {
    return false;
  }

  if (not window) {
    // No window is under the pointer: the press is on the screen background,
    // which a modal dialog stands over as well.
    return true;
  }

  if (window.get() == this) {
    // A modal dialog does not block itself.
    return false;
  }

  // The dialog's own windows -- the popups over it, the dialogs it owns --
  // are never blocked: a context menu or a combo box dropdown of a modal
  // dialog works while it is up.
  for (auto owner = window->get_owner(); owner; owner = owner->get_owner()) {
    if (owner.get() == this) {
      return false;
    }
  }

  if (get_modality_type() == ModalityType::DOCUMENT_MODAL and get_owner()) {
    // The document is the window hierarchy the dialog belongs to: the frame
    // the dialog was created for (its owner chain's root) and everything that
    // belongs to it. Windows of another frame are not blocked -- that is what
    // separates document modality from application modality. A document-modal
    // dialog without an owner has no document to limit itself to, so it blocks
    // the whole application.
    auto document_root = [](Window const *window) {
      while (auto owner = window->get_owner()) {
        window = owner.get();
      }
      return window;
    };
    return document_root(window.get()) == document_root(this);
  }

  // APPLICATION_MODAL and TOOLKIT_MODAL: every other window of the
  // application (one screen, one toolkit) except the dialog's own children,
  // which the check above already let through.
  return true;
}

void Dialog::dispose() {
  // dispose takes the window down for good. There are no native resources to
  // release, so hiding the dialog is the whole of it. The dialog keeps the
  // size it was given (or packed to); a program that wants the next show to
  // size it to its content again clears the size. A reopened dialog centers
  // over its owner again unless the program places it after the dispose.
  set_visible(false);
  this->positioned = false;
}

void Dialog::set_location(int x, int y) {
  this->positioned = true;
  base::set_location(x, y);
}

void Dialog::set_location_relative_to(std::shared_ptr<Component> const &c) {
  auto relative = c;
  if (not relative) {
    relative = get_owner();
  }
  if (not relative) {
    return;
  }

  auto origin = relative->get_location_on_screen();
  auto size = relative->get_size();
  set_location(origin.x + (size.width - get_width()) / 2, origin.y + (size.height - get_height()) / 2);
}

void Dialog::show() {
  this->result = StandardButton::NONE;
  if (get_width() <= 0 or get_height() <= 0) {
    // A dialog that has no size of its own packs: the dialog takes the size
    // its content asks for. A dialog the program sized (or packed) keeps the
    // size it has.
    pack();
  }
  // A dialog the program never placed opens in the middle of its owner.
  if (not this->positioned) {
    set_location_relative_to(nullptr);
  }

  base::show();

  if (is_modal() and is_showing()) {
    // The dialog is up and holds the input of the windows it stands over;
    // show() does not return until it is hidden: a nested event pump on the
    // dispatch thread blocks the caller. Events that arrived between the show
    // and the pump -- the activation of the dialog, a button's paint -- are
    // dispatched by the pump, in order, as the running event loop would.
    screen.run_modal_event_loop(std::dynamic_pointer_cast<Window>(shared_from_this()));
  }
}

void Dialog::set_buttons(ButtonSet set) {
  auto content = get_content_pane();
  if (this->button_row) {
    content->remove(this->button_row);
    this->button_row.reset();
    this->buttons.clear();
    get_root_pane()->set_default_dutton({ });
  }
  this->button_set = set;
  if (set == ButtonSet::NONE) {
    revalidate();
    return;
  }

  // The row's gap is a unit-less theme value, so the same theme text spaces
  // the buttons by the same number of cells on either backend.
  auto cell = screen.get_text_metrics()->get_char_width('M');
  auto gap = spacing_units(laf::LookAndFeel::get<std::string>(this, "Dialog.ButtonGap", "MEDIUM"), cell);
  auto row = make_component<Panel>();
  row->set_layout(std::make_shared<FlowLayout>(FlowLayout::RIGHT, gap, 0));

  auto add = [&](StandardButton standard, std::string const &text, bool is_default) {
    auto button = make_component<Button>(text);
    button->add_listener([this, standard](ActionEvent &) {
      finish(standard);
    });
    row->add(button);
    this->buttons.emplace_back(standard, button);
    if (is_default) {
      get_root_pane()->set_default_dutton(button);
    }
  };

  switch (set) {
  case ButtonSet::OK:
    add(StandardButton::OK, "OK", true);
    break;
  case ButtonSet::OK_CANCEL:
    add(StandardButton::OK, "OK", true);
    add(StandardButton::CANCEL, "Cancel", false);
    break;
  case ButtonSet::YES_NO:
    add(StandardButton::YES, "Yes", true);
    add(StandardButton::NO, "No", false);
    break;
  case ButtonSet::YES_NO_CANCEL:
    add(StandardButton::YES, "Yes", true);
    add(StandardButton::NO, "No", false);
    add(StandardButton::CANCEL, "Cancel", false);
    break;
  case ButtonSet::NONE:
    break;
  }

  this->button_row = row;
  content->add(row, BorderLayout::SOUTH);
  revalidate();
}

std::shared_ptr<Button> Dialog::get_button(StandardButton button) const {
  for (auto const &[standard, candidate] : this->buttons) {
    if (standard == button) {
      return candidate;
    }
  }
  return { };
}

void Dialog::set_caption(std::string const &caption) {
  if (this->caption == caption) {
    return;
  }
  this->caption = caption;
  if (not this->caption_row) {
    if (caption.empty()) {
      return;
    }
    auto row = make_component<DialogCaption>(caption);
    this->caption_row = row;
    get_content_pane()->add(row, BorderLayout::NORTH);
  } else {
    std::static_pointer_cast<DialogCaption>(this->caption_row)->set_text(caption);
    this->caption_row->set_visible(not caption.empty());
  }
  revalidate();
}

void Dialog::finish(StandardButton button) {
  this->result = button;
  set_visible(false);
}

Dialog::StandardButton Dialog::get_cancel_button() const {
  if (this->button_set == ButtonSet::NONE) {
    return StandardButton::NONE;
  }
  if (get_button(StandardButton::CANCEL)) {
    return StandardButton::CANCEL;
  }
  if (get_button(StandardButton::NO)) {
    return StandardButton::NO;
  }
  return StandardButton::NONE;
}

void Dialog::do_default_close() {
  if (auto cancel = get_cancel_button(); cancel != StandardButton::NONE) {
    finish(cancel);
  } else {
    Window::do_default_close();
  }
}

}
