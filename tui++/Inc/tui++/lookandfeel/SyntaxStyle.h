#pragma once

#include <tui++/Attributes.h>
#include <tui++/Color.h>
#include <tui++/syntax/Syntax.h>

#include <optional>

namespace tui {
class Component;
}

namespace tui::laf {

// One token kind's theme style, resolved under `component`'s scope:
//   - Syntax.<kind>.ForegroundColor and .BackgroundColor,
//   - Syntax.<kind>.Font, whose style adds BOLD/ITALIC attributes. A token
//     never changes the font family or size, so the line metrics the layout
//     measured with stay valid.
struct SyntaxStyle {
  std::optional<Color> foreground;
  std::optional<Color> background;
  Attributes attributes;
};

SyntaxStyle get_syntax_style(Component const *component, syntax::TokenKind kind);

}
