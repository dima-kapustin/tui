#include <tui++/terminal/BracketedPaste.h>

namespace tui {

void BracketedPaste::append(char c) {
  if (this->buffer.size() < this->limit) {
    this->buffer.push_back(c);
  }
}

bool BracketedPaste::feed(char c) {
  if (this->finished) {
    return true;
  }

  if (this->pending_cr) {
    this->pending_cr = false;
    if (c == '\n') {
      return false; // the LF of a CRLF fold
    }
  }

  if (this->matched > 0) {
    if (c == END_MARKER[this->matched]) {
      ++this->matched;
      if (this->matched == END_MARKER.size()) {
        this->finished = true;
        return true;
      }
      return false;
    }

    // The prefix was content after all; keep it and treat this byte normally.
    // An ESC here may start a new marker.
    for (auto i = std::size_t { 0 }; i < this->matched; ++i) {
      this->append(END_MARKER[i]);
    }
    this->matched = 0;
  }

  if (c == '\x1b') {
    this->matched = 1;
    return false;
  }

  if (c == '\r') {
    this->append('\n');
    this->pending_cr = true;
    return false;
  }

  this->append(c);
  return false;
}

}
