#pragma once

// SearchField - a one-line search box: a TextField with a trailing clear
// button. The field only edits text; filtering the model stays with the
// program, which listens for the ChangeEvent. Escape and the button clear the
// text (and the button's click returns the focus to the field), while the
// button is shown only while the text is non-empty.
//
// The component has no face of its own: the field and the button carry the
// theme's colors and the box is their layout.

#include <tui++/Component.h>

#include <memory>
#include <string>
#include <string_view>

namespace tui {

class IconButton;
class TextField;

namespace laf {
class SearchFieldUI;
}

class SearchField: public ComponentExtension<Component, ActionEvent, ChangeEvent> {
  using base = ComponentExtension<Component, ActionEvent, ChangeEvent>;

public:
  // The text the field holds.
  std::string const& get_text() const;

  // Replaces the text; the field fires the change as for a user edit.
  void set_text(std::string_view text);

  // Clears the text through set_text. The focus does not move.
  void clear();

  void set_placeholder(std::string_view placeholder);

  // The parts, for a program that styles or focuses them.
  std::shared_ptr<TextField> const& get_field() const {
    return this->field;
  }

  std::shared_ptr<IconButton> const& get_clear_button() const {
    return this->clear_button;
  }

  std::shared_ptr<laf::SearchFieldUI> get_ui() const;

protected:
  // `columns` is the field's preferred width in cells; 0 sizes it to its
  // content.
  explicit SearchField(int columns = 0);

  void init() override;
  void add_notify() override;
  void remove_notify() override;
  std::shared_ptr<laf::ComponentUI> create_ui() override;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

private:
  friend class laf::SearchFieldUI;

  void text_changed();

  int columns = 0;
  std::shared_ptr<TextField> field;
  std::shared_ptr<IconButton> clear_button;
};

}
