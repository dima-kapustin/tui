#pragma once

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace tui {

// An OSC 8 terminal hyperlink: the target the terminal makes clickable for
// the cells drawn while it is set. The URI is sanitized at construction so it
// cannot end the escape sequence early or carry a control byte to the
// terminal; an empty URI makes a link the text screen treats as none.
class Hyperlink {
  std::string uri;

public:
  explicit Hyperlink(std::string uri) :
      uri(std::move(uri)) {
    this->uri.erase(std::remove_if(this->uri.begin(), this->uri.end(), [](char c) {
      auto byte = static_cast<unsigned char>(c);
      return byte < 0x20 or byte == 0x7F;
    }), this->uri.end());
  }

  std::string const& get_uri() const {
    return this->uri;
  }

  bool is_empty() const {
    return this->uri.empty();
  }

  bool operator==(Hyperlink const &other) const {
    return this->uri == other.uri;
  }
};

// True when `uri` is a same-document fragment target ('#...'): a view can
// navigate it in place rather than hand it to the terminal.
constexpr bool is_fragment_uri(std::string_view uri) {
  return not uri.empty() and uri.front() == '#';
}

// The OSC 8 target a painted span hands to Graphics::set_hyperlink: none
// unless `enabled`, and never for a fragment target the view handles itself.
inline std::shared_ptr<Hyperlink const> terminal_hyperlink(std::shared_ptr<Hyperlink const> const &link, bool enabled) {
  if (not enabled or not link or is_fragment_uri(link->get_uri())) {
    return { };
  }
  return link;
}

}
