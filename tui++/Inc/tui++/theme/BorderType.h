#pragma once

#include <array>
#include <span>
#include <string_view>

namespace tui::theme {

// The border classes a theme block header may name:
//   Border: BevelBorder { ... }
//   MyBorder: LineBorder { ... }
// A name that is not one of these is a declaration's name, not a type.
enum class BorderKind {
  LINE,
  BEVEL,
  ETCHED
};

struct BorderField {
  std::string_view name;
  // The value a new field gets when a program or the editor writes it.
  std::string_view default_value;
};

// One border class the syntax names: the kind get_border builds and the
// fields that kind reads under the block's key.
struct BorderType {
  BorderKind kind;
  std::string_view name;
  std::span<const BorderField> fields;
};

inline constexpr BorderField line_border_fields[] = {
    { "Stroke", "LIGHT" },
    { "Color", "" },
    { "BackgroundColor", "" },
    { "Rounded", "false" },
};

inline constexpr BorderField bevel_border_fields[] = {
    { "BevelType", "RAISED" },
    { "HighlightColor", "" },
    { "ShadowColor", "" },
};

inline constexpr BorderField etched_border_fields[] = {
    { "EtchType", "LOWERED" },
    { "HighlightColor", "" },
    { "ShadowColor", "" },
};

inline constexpr BorderType border_type_table[] = {
    { BorderKind::LINE, "LineBorder", line_border_fields },
    { BorderKind::BEVEL, "BevelBorder", bevel_border_fields },
    { BorderKind::ETCHED, "EtchedBorder", etched_border_fields },
};

// The border classes in declaration order: LineBorder, BevelBorder,
// EtchedBorder.
inline constexpr std::span<const BorderType> border_types() {
  return border_type_table;
}

// The type `name` names, or null when it is a declaration name, not a type.
inline BorderType const *border_type(std::string_view name) {
  for (auto const &type : border_type_table) {
    if (type.name == name) {
      return &type;
    }
  }
  return nullptr;
}

inline bool is_border_type(std::string_view name) {
  return border_type(name) != nullptr;
}

// The field's default value, or an empty view when the type has no such
// field.
inline std::string_view border_field_default(BorderType const &type, std::string_view name) {
  for (auto const &field : type.fields) {
    if (field.name == name) {
      return field.default_value;
    }
  }
  return { };
}

}
