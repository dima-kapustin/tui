#include <tui++/lookandfeel/SyntaxStyle.h>

#include <tui++/Component.h>
#include <tui++/Font.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <string>

namespace tui::laf {

namespace {

Attributes font_attributes(Font::Style style) {
  auto attributes = Attributes { };
  if (style & Font::BOLD) {
    attributes |= Attribute::BOLD;
  }
  if (style & Font::ITALIC) {
    attributes |= Attribute::ITALIC;
  }
  return attributes;
}

}

SyntaxStyle get_syntax_style(Component const *component, syntax::TokenKind kind) {
  auto prefix = std::string { "Syntax." } + std::string(syntax::token_name(kind)) + '.';
  auto style = SyntaxStyle { };
  style.foreground = LookAndFeel::get<std::optional<Color>>(component, prefix + "ForegroundColor");
  style.background = LookAndFeel::get<std::optional<Color>>(component, prefix + "BackgroundColor");
  if (auto font = LookAndFeel::get<std::optional<Font>>(component, prefix + "Font")) {
    style.attributes = font_attributes(font->get_style());
  }
  return style;
}

}
