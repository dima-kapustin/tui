#pragma once

// The payload state machine of a bracketed paste: feed the bytes after
// `ESC[200~` one at a time and it reports when the matching `ESC[201~` closes
// the block. The content is data: ESC and '[' bytes are kept, CRLF and CR are
// folded to '\n', and the end marker may be split across feeds.
//
// The buffer is bounded; once it is full the remaining bytes are discarded
// (the scan for the end marker continues), so a hostile paste cannot grow the
// process without limit.

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace tui {

class BracketedPaste {
public:
  // The number of payload bytes kept. The default is 1 MiB.
  static constexpr std::size_t DEFAULT_LIMIT = 1 << 20;

  explicit BracketedPaste(std::size_t limit = DEFAULT_LIMIT) :
      limit(limit) {
  }

  // Feeds one payload byte. Returns true when the end marker was completed;
  // the block is then available through take().
  bool feed(char c);

  bool ended() const {
    return this->finished;
  }

  // The kept payload (after CR folding). The bytes past the limit are gone.
  std::string const &text() const {
    return this->buffer;
  }

  // The kept payload, leaving the accumulator empty.
  std::string take() {
    this->finished = false;
    this->matched = 0;
    this->pending_cr = false;
    return std::exchange(this->buffer, { });
  }

private:
  static constexpr std::string_view END_MARKER = "\x1b[201~";

  void append(char c);

  std::string buffer;
  std::size_t limit;
  std::size_t matched = 0;
  bool pending_cr = false;
  bool finished = false;
};

}
