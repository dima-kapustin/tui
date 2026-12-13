#include <tui++/Char.h>

#include <ostream>

namespace tui {

std::ostream& operator<<(std::ostream &os, const Char &c) {
  return os << std::string_view(c);
}

}
