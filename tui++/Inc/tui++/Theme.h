#pragma once

#include <any>
#include <memory>
#include <functional>
#include <string_view>
#include <unordered_map>

#include <tui++/Color.h>
#include <tui++/Font.h>
#include <tui++/Insets.h>
#include <tui++/Point.h>
#include <tui++/Shadow.h>

#include <tui++/util/type_traits.h>

namespace tui {

class Icon;
class Border;

class Theme;
class Themable;

namespace laf {
class LookAndFeel;
}

template<typename T>
constexpr bool is_theme_v = std::is_base_of_v<Theme, T>;

class Theme {
  // The keys are owned: a key may be built at runtime (the button family
  // installs its colors under "<Kind>.BackgroundColor"), and a string_view
  // key would dangle as soon as the temporary it points into is gone.
  // Lookups still take a string_view through the transparent hash, so
  // resolving a property neither allocates nor copies.
  struct KeyHash {
    using is_transparent = void;

    size_t operator()(std::string_view const &key) const {
      return std::hash<std::string_view> { }(key);
    }
  };

  mutable std::unordered_map<std::string, std::any, KeyHash, std::equal_to<>> properties;
public:
  virtual ~Theme() = default;

public:
  using BorderFactory = std::function<std::shared_ptr<Border>()>;
  using IconFactory = std::function<std::shared_ptr<Icon>()>;

public:
  template<typename T>
  std::enable_if_t<not util::is_optional_v<T>, T> get(std::string_view const &key, T const &default_value = { }) const {
    auto value = default_value;
    if (auto pos = this->properties.find(key); pos != this->properties.end()) {
      if (auto *found = std::any_cast<T>(&pos->second)) {
        value = *found;
      }
    }
    // A structured value is one property per key: the fields under `key`
    // override the value the key itself holds (a built-in default or none).
    if constexpr (std::is_same_v<T, Font>) {
      value.set_family(get<std::string>(field(key, "Family"), value.get_family()));
      value.set_size(get<int>(field(key, "Size"), value.get_size()));
      value.set_style(parse_font_style(get<std::string>(field(key, "Style"), ""), value.get_style()));
    } else if constexpr (std::is_same_v<T, Insets>) {
      value.top = get<int>(field(key, "Top"), value.top);
      value.left = get<int>(field(key, "Left"), value.left);
      value.bottom = get<int>(field(key, "Bottom"), value.bottom);
      value.right = get<int>(field(key, "Right"), value.right);
    } else if constexpr (std::is_same_v<T, Shadow>) {
      if (auto color = get<std::optional<Color>>(field(key, "Color"))) {
        value.color = *color;
      }
      value.opacity = get<double>(field(key, "Opacity"), value.opacity);
      value.offset = get<Point>(field(key, "Offset"), value.offset);
      value.offset.x = get<int>(field(field(key, "Offset"), "X"), value.offset.x);
      value.offset.y = get<int>(field(field(key, "Offset"), "Y"), value.offset.y);
      value.spread = get<int>(field(key, "Spread"), value.spread);
    }
    return value;
  }

  template<typename T>
  std::enable_if_t<util::is_optional_v<T>, T> get(std::string_view const &key, T const &default_value = std::nullopt) const {
    auto value = default_value;
    if (auto pos = this->properties.find(key); pos != this->properties.end()) {
      // A theme property may hold the optional itself: the component defaults
      // are built from get_color() results, which are optionals. Reading the
      // key back then has to yield the optional, not the missing value it
      // would be mistaken for when only the plain value type is looked for.
      if (auto *found = std::any_cast<T>(&pos->second)) {
        value = *found;
      } else if (auto *found = std::any_cast<typename T::value_type>(&pos->second)) {
        value = *found;
      }
    }
    using U = typename T::value_type;
    if constexpr (std::is_same_v<U, Font> or std::is_same_v<U, Insets> or std::is_same_v<U, Shadow>) {
      if (value or has_fields(key)) {
        value = get<U>(key, value.value_or(U { }));
      }
    }
    return value;
  }

  template<typename T>
  void put(std::string_view const &key, T &&value) {
    if constexpr (std::is_invocable_v<T>) {
      this->properties.insert_or_assign(std::string(key), std::function { std::forward<T>(value) });
    } else {
      this->properties.insert_or_assign(std::string(key), std::forward<T>(value));
    }
  }

  void put(std::initializer_list<std::pair<std::string_view, std::any>> &&values) {
    for (auto&& [key, value] : values) {
      put(key, std::move(value));
    }
  }

  // Whether the theme holds a value under `key`: the key itself or one of the
  // fields a structured value (a font, insets, a shadow) is spelled with.
  bool contains(std::string_view const &key) const {
    return this->properties.contains(key) or has_fields(key);
  }

  // Applies the overrides of a theme file: `Component { Key: Value }` blocks,
  // nested for a component inside another (`ComboBox { Popup { ... } }`), one
  // property per line. A structured value is a block of its own fields:
  // `Font { Family Size Style }`, `Margin { Top Left Bottom Right }`,
  // `Shadow { Color Opacity Offset { X Y } Spread }` and
  // `Border { Stroke Color }`. Scalar values are colors (`#RRGGBB`),
  // booleans, integers and decimals; a line starting with `#` or `//` is a
  // comment, and an unparsed value is skipped.
  //
  // Returns false when the file cannot be read.
  bool load_file(std::string_view path);

  // The parser behind load_file, for a theme held in memory.
  void load_text(std::string_view text);

  template<typename T, typename ... Args>
  std::enable_if_t<std::is_base_of_v<Themable, T>, std::shared_ptr<T>> make_shared_resource(Args &&... args) {
    auto resource = std::make_shared<T>(std::forward<Args>(args)...);
    resource->theme = this;
    return resource;
  }

  template<typename T, typename ... Args>
  std::enable_if_t<std::is_base_of_v<Themable, T>, T> make_resource(Args &&... args) {
    auto resource = T { std::forward<Args>(args)... };
    resource.theme = this;
    return resource;
  }

  template<typename T>
  constexpr std::enable_if_t<std::is_base_of_v<Themable, T>, T&&> make_resource(T &&obj) {
    obj.theme = this;
    return std::move(obj);
  }

  template<typename T>
  constexpr std::enable_if_t<std::is_base_of_v<Themable, T>, T> make_resource(T const &obj) {
    auto copy = obj;
    copy.theme = this;
    return copy;
  }

  std::shared_ptr<Icon> get_icon(std::string_view const &key) const {
    return get_lazy<Icon>(key);
  }

  std::shared_ptr<Border> get_border(std::string_view const &key);

  std::optional<Color> get_color(std::string_view const &key) const {
    return get<std::optional<Color>>(key);
  }

protected:
  Theme() = default;

  // Parses one file value into the typed theme value it represents.
  void set_from_text(std::string key, std::string_view value);

private:
  // The key of one field of a structured value: `key` + "." + `name`.
  static std::string field(std::string_view key, std::string_view name) {
    auto result = std::string(key);
    result += '.';
    result += name;
    return result;
  }

  // Whether any field of the structured value under `key` is set.
  bool has_fields(std::string_view key) const {
    auto prefix = field(key, "");
    for (auto &&entry : this->properties) {
      if (entry.first.starts_with(prefix)) {
        return true;
      }
    }
    return false;
  }

  static Font::Style parse_font_style(std::string_view text, Font::Style fallback) {
    if (text == "PLAIN") {
      return Font::PLAIN;
    }
    if (text == "BOLD") {
      return Font::BOLD;
    }
    if (text == "ITALIC") {
      return Font::ITALIC;
    }
    if (text == "BOLD_ITALIC") {
      return Font::BOLD | Font::ITALIC;
    }
    return fallback;
  }

  template<typename T>
  std::shared_ptr<T> get_lazy(std::string_view const &key) const {
    if (auto pos = this->properties.find(key); pos != this->properties.end()) {
      if (auto *value = std::any_cast<std::shared_ptr<T>>(&pos->second)) {
        return *value;
      } else if (auto *factory = std::any_cast<std::function<std::shared_ptr<T>()>>(&pos->second)) {
        auto new_value = (*factory)();
        this->properties.insert_or_assign(std::string(key), new_value);
        return new_value;
      }
    }
    return {};
  }

protected:
  virtual void init() = 0;
  virtual void deinit() {
  }

  friend class laf::LookAndFeel;
};

}
