#pragma once

// Clipboard - the toolkit's clipboard, Swing's system clipboard (the object
// java.awt.Toolkit.getSystemClipboard() hands out). Text components cut and
// copy into it and paste from it.
//
// The in-process store is always kept: it is what paste reads, and it is the
// whole clipboard where the build has no OS backend. On Windows every write is
// also published to the OS clipboard (CF_UNICODETEXT) and every read first
// looks there, so copied text reaches other applications and text copied there
// can be pasted into a text component. Other platforms keep the in-process
// store only (a terminal has no portable clipboard contract; OSC 52 is a
// later port).
//
// A program that must not touch the user's clipboard -- a test suite, a batch
// tool -- calls set_system_enabled(false) once; the store then stays entirely
// in-process.

#include <string>

namespace tui {

class Clipboard {
public:
  static void set_text(std::string const &text);

  static std::string const &get_text();

  static bool has_text();

  // Whether reads and writes also use the OS clipboard. On by default where
  // there is a backend (Windows); off elsewhere.
  static void set_system_enabled(bool value);
  static bool is_system_enabled();

private:
  static std::string &holder();
};

}
