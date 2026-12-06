#pragma once

#include <algorithm>
#include <string>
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

}
