#include <tui++/terminal/Terminal.h>

#include <tui++/util/utf-8.h>

namespace tui {

constexpr char STRING_TERMINATOR = '\\';

namespace {

// The KeyCode a code point carried by a CSI u or modifyOtherKeys sequence
// names: the control keys keep their KeyCode, a letter becomes the upper-case
// KeyCode the Ctrl+letter components match (the way parse_utf8 derives it from
// a control byte), and every other code point is its own code.
KeyEvent::KeyCode decode_unicode_key(unsigned code) {
  switch (code) {
  case '\r':
  case '\n':
    return KeyEvent::VK_ENTER;
  case '\t':
    return KeyEvent::VK_TAB;
  case '\b':
  case 0x7f:
    return KeyEvent::VK_BACK_SPACE;
  case 0x1b:
    return KeyEvent::VK_ESCAPE;
  case ' ':
    return KeyEvent::VK_SPACE;
  default:
    return code >= 'a' and code <= 'z' ? KeyEvent::KeyCode(code - 'a' + 'A') : KeyEvent::KeyCode(code);
  }
}

// The KeyCode a Windows virtual-key code names for the keys that carry no
// text: the arrow keys 37..40, Home 36 / End 35, PageUp 33 / PageDown 34,
// Insert 45 / Delete 46 and F1..F12 112..123.
std::optional<KeyEvent::KeyCode> decode_win32_virtual_key(unsigned vk) {
  switch (vk) {
  case 37:
    return KeyEvent::VK_LEFT;
  case 38:
    return KeyEvent::VK_UP;
  case 39:
    return KeyEvent::VK_RIGHT;
  case 40:
    return KeyEvent::VK_DOWN;
  case 36:
    return KeyEvent::VK_HOME;
  case 35:
    return KeyEvent::VK_END;
  case 33:
    return KeyEvent::VK_PAGE_UP;
  case 34:
    return KeyEvent::VK_PAGE_DOWN;
  case 45:
    return KeyEvent::VK_INSERT;
  case 46:
    return KeyEvent::VK_DELETE;
  case 112:
    return KeyEvent::VK_F1;
  case 113:
    return KeyEvent::VK_F2;
  case 114:
    return KeyEvent::VK_F3;
  case 115:
    return KeyEvent::VK_F4;
  case 116:
    return KeyEvent::VK_F5;
  case 117:
    return KeyEvent::VK_F6;
  case 118:
    return KeyEvent::VK_F7;
  case 119:
    return KeyEvent::VK_F8;
  case 120:
    return KeyEvent::VK_F9;
  case 121:
    return KeyEvent::VK_F10;
  case 122:
    return KeyEvent::VK_F11;
  case 123:
    return KeyEvent::VK_F12;
  default:
    return std::nullopt;
  }
}

}

void Terminal::InputParser::parse_event() {
  if (this->pasting) {
    parse_paste();
    return;
  }

  switch (char c = consume(this->terminal.read_input_timeout)) {
  case '\x1b':
    parse_esc();
    break;

  case '\b':
    new_key_event(KeyEvent::VK_BACK_SPACE);
    break;

  case '\r':
  case '\n':
    new_key_event(KeyEvent::VK_ENTER);
    break;

  case '\t':
    new_key_event(KeyEvent::VK_TAB);
    break;

  case '\x7f':
    new_key_event(KeyEvent::VK_BACK_SPACE);
    break;

  case ' ':
    new_key_event(KeyEvent::VK_SPACE);
    break;

  case 0:
    break;

  default:
    parse_utf8(c);
    break;
  }
}

void Terminal::InputParser::parse_utf8(char first_byte) {
  // utf8 initial bytes
  constexpr uint8_t mask_1 = 0b11000000;
  constexpr uint8_t mask_2 = 0b11100000;
  constexpr uint8_t mask_3 = 0b11110000;

  auto matches = [](char value, char mask) -> bool {
    return (value & mask) == mask;
  };

  size_t bytes_left_to_read = matches(first_byte, mask_1);
  bytes_left_to_read += matches(first_byte, mask_2);
  bytes_left_to_read += matches(first_byte, mask_3);

  std::array<char, 4> utf8 = { first_byte };
  for (size_t i = 1; i <= bytes_left_to_read; ++i) {
    utf8[i] = consume();
  }

  auto c = char32_t { };
  if (auto c_len = util::mb_to_c32(utf8.data(), std::size(utf8), &c); c_len > 0) {
    if (c < ' ') {
      new_key_event(KeyEvent::KeyCode(char(c + 0x40)), InputEvent::CTRL_DOWN);
    } else {
      new_key_event(c);
    }
  } else if (c_len == -1) {
    // TODO report eror: "Illegal byte sequence"
  } else if (c_len == -2) {
    // TODO report eror: "Incomplete byte sequence"
  }
}

void Terminal::InputParser::parse_esc() {
  // The byte after ESC is waited for with the read timeout: the terminal
  // writes each control sequence as one unit, so a byte that is not there
  // yet is simply lagging behind the ESC -- reading it with a zero timeout
  // would tear the sequence apart and leak the fragments as key events. A
  // lone ESC key still resolves to an ESCAPE after the timeout.
  switch (char c = consume(this->terminal.read_input_timeout)) {
  case 'O':
    parse_ss3();
    break;
  case 'P':
    parse_dcs();
    break;
  case '[':
    parse_csi();
    break;
  case ']':
    parse_osc();
    break;

  case '\r':
  case '\n':
    // Alt+Enter: xterm with altSendsEscape and mintty send ESC CR.
    new_key_event(KeyEvent::VK_ENTER, InputEvent::ALT_DOWN);
    break;

  case '\x1b':
    new_key_event(KeyEvent::VK_ESCAPE);
    parse_esc();
    break;

  case 0:
    new_key_event(KeyEvent::VK_ESCAPE);
    break;

  default:
    if (c >= 0x40 and c <= 0x7E) {
      new_key_event(KeyEvent::KeyCode(c), InputEvent::ALT_DOWN);
    }
    break;
  }
}

void Terminal::InputParser::parse_ss3() {
  switch (consume(this->terminal.read_input_timeout)) {
  case '\x1b': // new esc sequence ?
    parse_esc();
    break;
  case STRING_TERMINATOR:
    break;
  case 'A':
    new_key_event(KeyEvent::VK_UP);
    break;
  case 'B':
    new_key_event(KeyEvent::VK_DOWN);
    break;
  case 'C':
    new_key_event(KeyEvent::VK_RIGHT);
    break;
  case 'D':
    new_key_event(KeyEvent::VK_LEFT);
    break;
  case 'H':
    new_key_event(KeyEvent::VK_HOME);
    break;
  case 'F':
    new_key_event(KeyEvent::VK_END);
    break;
  case 'P':
    new_key_event(KeyEvent::VK_F1);
    break;
  case 'Q':
    new_key_event(KeyEvent::VK_F2);
    break;
  case 'R':
    new_key_event(KeyEvent::VK_F3);
    break;
  case 'S':
    new_key_event(KeyEvent::VK_F4);
    break;
  }
}

void Terminal::InputParser::parse_dcs() {
  // BEL is data inside DCS; only ST ends it.
  parse_control_string(false);
}

void Terminal::InputParser::parse_control_string(bool bel_terminates) {
  // Terminal reply strings are control data, not keys: consume through BEL
  // (OSC only) or ST and drop the bytes. CAN and SUB abort the string; an ESC
  // not followed by '\' cancels it and returns both bytes to the reader so a
  // following escape sequence parses normally. A timeout ends the string
  // without posting a key.
  for (;;) {
    auto c = consume(this->terminal.read_input_timeout);
    if (c == 0 or c == '\x18' or c == '\x1a' or (bel_terminates and c == '\x07')) {
      return;
    }
    if (c == '\x1b') {
      auto next = consume(this->terminal.read_input_timeout);
      if (next == 0) {
        return;
      }
      if (next == STRING_TERMINATOR) {
        return;
      }
      this->reader.unput(next);
      this->reader.unput(c);
      return;
    }
  }
}

void Terminal::InputParser::parse_csi() {
  // Wait for the byte after "ESC [" with the read timeout (see parse_esc:
  // sequence bytes lag behind their ESC under load and must not be read with
  // a zero timeout). A CSI that never completes is dropped.
  switch (char c = get(this->terminal.read_input_timeout)) {
  case 0:
    return;

  case 'A':
    consume();
    new_key_event(KeyEvent::VK_UP);
    return;
  case 'B':
    consume();
    new_key_event(KeyEvent::VK_DOWN);
    return;
  case 'C':
    consume();
    new_key_event(KeyEvent::VK_RIGHT);
    return;
  case 'D':
    consume();
    new_key_event(KeyEvent::VK_LEFT);
    return;
  case 'H':
    consume();
    new_key_event(KeyEvent::VK_HOME);
    return;
  case 'F':
    consume();
    new_key_event(KeyEvent::VK_END);
    return;
  case 'Z':
    consume();
    new_key_event(KeyEvent::VK_BACK_TAB);
    return;

  case '<':
    consume();
    this->csi_altered = true;
    parse_csi_params();
    break;

  default:
    this->csi_altered = false;
    parse_csi_params();
    break;
  }
}

void Terminal::InputParser::parse_csi_params() {
  this->csi_params.resize(1);
  this->csi_params[0] = 0;

  // Parameter bytes are waited for with the read timeout and a sequence that
  // never completes is dropped (a terminal writes each report in one unit, so
  // missing bytes mean the stream broke -- never emit fragments as keys).
  constexpr size_t MAX_PARAMS = 16;
  for (;;) {
    auto c = get(this->terminal.read_input_timeout);
    if (c == 0) {
      return;
    }

    if (c == ';') {
      consume();
      if (this->csi_params.size() < MAX_PARAMS) {
        this->csi_params.emplace_back(0);
      }
      continue;
    }

    if (c >= '0' and c <= '9') {
      auto value = 0u;
      do {
        value = value * 10 + unsigned(c - '0');
        consume(); // take the digit just peeked above
        c = get(this->terminal.read_input_timeout);
      } while (c >= '0' and c <= '9');
      this->csi_params.back() = value;
      if (c == 0) {
        return; // truncated after the digits
      }
      if (c == ';') {
        consume();
        if (this->csi_params.size() < MAX_PARAMS) {
          this->csi_params.emplace_back(0);
        }
        continue;
      }
    }

    // A final byte (the selector, e.g. 'M' for a mouse report): it was only
    // peeked, so parse_csi_selector() consumes it and dispatches.
    parse_csi_selector();
    return;
  }
}

std::optional<KeyEvent::KeyCode> Terminal::decode_csi_key(std::vector<unsigned> const &params, char selector) {
  switch (selector) {
  case 'A':
    return KeyEvent::VK_UP;
  case 'B':
    return KeyEvent::VK_DOWN;
  case 'C':
    return KeyEvent::VK_RIGHT;
  case 'D':
    return KeyEvent::VK_LEFT;
  case 'H':
    return KeyEvent::VK_HOME;
  case 'F':
    return KeyEvent::VK_END;
  case 'Z':
    // The parameterized back-tab, `CSI 1 ; 2 Z`; the bare `CSI Z` form is a
    // fast path in parse_csi().
    return KeyEvent::VK_BACK_TAB;
  case 'u':
    // The kitty keyboard protocol (see init()): `ESC [ code ; modifier u`. The
    // code is a code point; the modifier is params[1] like the other forms.
    // Event types and alternate keys are not requested and would add further
    // parameters, so they are ignored.
    if (params.empty() or params[0] == 0) {
      return std::nullopt;
    }
    return decode_unicode_key(params[0]);
  case '~':
    if (params.size() >= 3 and params[0] == 27) {
      // xterm modifyOtherKeys (see init()): `ESC [ 27 ; modifier ; code ~`.
      // The modifier stays params[1]; the key code moves to params[2].
      return decode_unicode_key(params[2]);
    }
    // The numbered keys, ESC [ <code> ~: Insert, Delete, PageUp/Down and
    // F5..F12 (the unnumbered legacy keys of the table -- Find, Select,
    // Help, ... -- are not translated).
    switch (params.empty() ? 0 : params[0]) {
    case 2:
      return KeyEvent::VK_INSERT;
    case 3:
      return KeyEvent::VK_DELETE;
    case 5:
      return KeyEvent::VK_PAGE_UP;
    case 6:
      return KeyEvent::VK_PAGE_DOWN;
    case 15:
      return KeyEvent::VK_F5;
    case 17:
      return KeyEvent::VK_F6;
    case 18:
      return KeyEvent::VK_F7;
    case 19:
      return KeyEvent::VK_F8;
    case 20:
      return KeyEvent::VK_F9;
    case 21:
      return KeyEvent::VK_F10;
    case 23:
      return KeyEvent::VK_F11;
    case 24:
      return KeyEvent::VK_F12;
    default:
      return std::nullopt;
    }
  default:
    // The mouse reports ('M'/'m'), the 'R' cursor position report and any
    // other final byte are not keys.
    return std::nullopt;
  }
}

InputEvent::Modifiers Terminal::decode_csi_key_modifiers(std::vector<unsigned> const &params) {
  if (params.size() < 2) {
    return InputEvent::Modifiers::NONE;
  }

  // The kitty protocol packs the lock keys into the same parameter on top of
  // the modifier bits (CapsLock 64, NumLock 128); only the low four bits of
  // the mask choose the modifiers.
  auto value = params[1] > 1 ? 1 + ((params[1] - 1) & 0x0F) : params[1];
  switch (value) {
  case 2:
    return InputEvent::SHIFT_DOWN;
  case 3:
    return InputEvent::ALT_DOWN;
  case 4:
    return InputEvent::SHIFT_DOWN | InputEvent::ALT_DOWN;
  case 5:
    return InputEvent::CTRL_DOWN;
  case 6:
    return InputEvent::SHIFT_DOWN | InputEvent::CTRL_DOWN;
  case 7:
    return InputEvent::CTRL_DOWN | InputEvent::ALT_DOWN;
  case 8:
    return InputEvent::SHIFT_DOWN | InputEvent::CTRL_DOWN | InputEvent::ALT_DOWN;
  case 9:
    return InputEvent::META_DOWN;
  case 10:
    return InputEvent::SHIFT_DOWN | InputEvent::META_DOWN;
  case 11:
    return InputEvent::ALT_DOWN | InputEvent::META_DOWN;
  case 12:
    return InputEvent::SHIFT_DOWN | InputEvent::ALT_DOWN | InputEvent::META_DOWN;
  case 13:
    return InputEvent::CTRL_DOWN | InputEvent::META_DOWN;
  case 14:
    return InputEvent::SHIFT_DOWN | InputEvent::CTRL_DOWN | InputEvent::META_DOWN;
  case 15:
    return InputEvent::CTRL_DOWN | InputEvent::ALT_DOWN | InputEvent::META_DOWN;
  case 16:
    return InputEvent::SHIFT_DOWN | InputEvent::CTRL_DOWN | InputEvent::ALT_DOWN | InputEvent::META_DOWN;
  }

  return InputEvent::NO_MODIFIERS;
}

std::optional<bool> Terminal::decode_terminal_focus_sequence(char selector) {
  switch (selector) {
  case 'I':
    return true;
  case 'O':
    return false;
  default:
    return std::nullopt;
  }
}

std::optional<Terminal::CsiKey> Terminal::decode_csi_key_sequence(std::vector<unsigned> const &params, char selector) {
  auto key_code = decode_csi_key(params, selector);
  if (not key_code) {
    return std::nullopt;
  }

  auto key = CsiKey { key_code.value(), decode_csi_key_modifiers(params) };
  // The keyboard protocols must not turn Shift+Tab -- whose legacy `CSI Z`
  // form components already match as VK_BACK_TAB -- into Tab+SHIFT;
  // normalize it back so focus traversal keystrokes match every encoding.
  if (key.key_code == KeyEvent::VK_TAB and (key.modifiers & InputEvent::SHIFT_DOWN)) {
    key.key_code = KeyEvent::VK_BACK_TAB;
  }
  if (key.key_code == KeyEvent::VK_BACK_TAB) {
    key.modifiers &= ~InputEvent::SHIFT_DOWN;
  }
  return key;
}

std::optional<Terminal::Win32InputKey> Terminal::decode_win32_input_key(std::vector<unsigned> const &params) {
  // CSI Vk ; Sc ; Uc ; Kd ; Cs ; Rc _ -- see DECModeOption::WIN32_INPUT_MODE.
  if (params.size() < 6) {
    return std::nullopt;
  }

  auto const vk = params[0] ? params[0] : params[2];
  auto const uc = params[2];
  auto const control_state = params[4];

  // dwControlKeyState: 0x10 Shift, 0x0C the two Ctrl keys, 0x03 the two Alt
  // keys; the lock and enhanced-key bits are not modifiers.
  auto key = Win32InputKey { };
  key.released = params[3] == 0;
  key.repeat = params[5] ? params[5] : 1;
  if (control_state & 0x10) {
    key.modifiers |= InputEvent::SHIFT_DOWN;
  }
  if (control_state & 0x0C) {
    key.modifiers |= InputEvent::CTRL_DOWN;
  }
  if (control_state & 0x03) {
    key.modifiers |= InputEvent::ALT_DOWN;
  }

  auto const ctrl = bool(key.modifiers & InputEvent::CTRL_DOWN);
  auto const alt = bool(key.modifiers & InputEvent::ALT_DOWN);
  auto const printable = uc >= 0x20 and uc != 0x7f;

  // The keys that carry a character of their own in Uc still map to the
  // KeyCode the legacy encodings produce for them. A pasted character has no
  // virtual-key code (Vk = 0), so `vk` fell back to Uc above and a pasted
  // newline still becomes Enter.
  switch (vk) {
  case 13:
    key.key_code = KeyEvent::VK_ENTER;
    return key;
  case 9:
    // Shift+Tab is the reverse-tab key the legacy encoding makes of CSI Z;
    // the focus traversal keystrokes match VK_BACK_TAB without modifiers.
    key.key_code = key.modifiers & InputEvent::SHIFT_DOWN ? KeyEvent::VK_BACK_TAB : KeyEvent::VK_TAB;
    key.modifiers &= ~InputEvent::SHIFT_DOWN;
    return key;
  case 8:
    key.key_code = KeyEvent::VK_BACK_SPACE;
    return key;
  case 27:
    key.key_code = KeyEvent::VK_ESCAPE;
    return key;
  case 32:
    key.key_code = KeyEvent::VK_SPACE;
    return key;
  }

  if (ctrl and alt and printable) {
    // AltGr: Windows reports it as Ctrl+Alt with the composed character in Uc
    // -- text, not a chord.
    key.typed = true;
    key.char_code = Char(char32_t(uc));
    return key;
  }

  if (ctrl) {
    // Ctrl+letter arrives with a control byte in Uc (Ctrl+V = 0x16); the
    // virtual-key code still names the letter, as the upper case parse_utf8
    // derives from a control byte.
    if (vk >= 'A' and vk <= 'Z') {
      key.key_code = KeyEvent::KeyCode(vk);
    } else if (auto special = decode_win32_virtual_key(vk)) {
      key.key_code = special.value();
    } else if (printable) {
      key.key_code = KeyEvent::KeyCode(uc);
    } else {
      return std::nullopt;
    }
    return key;
  }

  if (alt) {
    // Alt+key has the ESC prefix in the legacy encoding; parse_esc reports the
    // character it prefixes, so the character field names the key.
    if (printable) {
      key.key_code = KeyEvent::KeyCode(uc);
    } else if (auto special = decode_win32_virtual_key(vk)) {
      key.key_code = special.value();
    } else {
      return std::nullopt;
    }
    return key;
  }

  if (printable) {
    key.typed = true;
    key.char_code = Char(char32_t(uc));
    return key;
  }

  if (auto special = decode_win32_virtual_key(vk)) {
    key.key_code = special.value();
    return key;
  }

  return std::nullopt;
}

std::string Terminal::decode_win32_paste(std::string_view text) {
  auto result = std::string { };
  result.reserve(text.size());
  auto params = std::vector<unsigned> { };
  params.reserve(6);
  auto pending_high_surrogate = char32_t { 0 };

  auto append = [&](Win32InputKey const &key) {
    if (key.released) {
      return;
    }
    auto repeat = key.repeat ? key.repeat : 1;
    if (key.typed) {
      auto code = key.char_code.get_code();
      if (code >= 0xD800 and code <= 0xDBFF) {
        pending_high_surrogate = code;
        return;
      }
      if (code >= 0xDC00 and code <= 0xDFFF) {
        if (not pending_high_surrogate) {
          return;
        }
        code = 0x10000 + ((pending_high_surrogate - 0xD800) << 10) + (code - 0xDC00);
      }
      pending_high_surrogate = 0;
      auto bytes = util::to_utf8(code);
      for (auto i = 0u; i < repeat; ++i) {
        result += bytes;
      }
      return;
    }
    switch (key.key_code) {
    case KeyEvent::VK_ENTER:
      result.append(repeat, '\n');
      break;
    case KeyEvent::VK_TAB:
      result.append(repeat, '\t');
      break;
    case KeyEvent::VK_SPACE:
      result.append(repeat, ' ');
      break;
    default:
      break;
    }
  };

  for (auto i = std::size_t { 0 }; i < text.size();) {
    // Only an exact six-field `CSI ... _` report is decoded; any other byte,
    // ANSI styling included, is copied as it is.
    if (text[i] != '\x1b' or i + 1 >= text.size() or text[i + 1] != '[') {
      result.push_back(text[i++]);
      continue;
    }

    auto next = i + 2;
    params.clear();
    auto report = true;
    for (auto field = 0; field < 6; ++field) {
      if (field > 0) {
        if (next >= text.size() or text[next] != ';') {
          report = false;
          break;
        }
        ++next;
      }
      auto value = 0u;
      auto digits = next;
      while (next < text.size() and text[next] >= '0' and text[next] <= '9') {
        value = value * 10 + unsigned(text[next] - '0');
        ++next;
      }
      if (next == digits) {
        report = false;
        break;
      }
      params.push_back(value);
    }
    if (not report or next >= text.size() or text[next] != '_') {
      result.push_back(text[i++]);
      continue;
    }

    if (auto key = decode_win32_input_key(params)) {
      append(*key);
    }
    i = next + 1;
  }
  return result;
}

void Terminal::InputParser::parse_csi_selector() {
  auto selector = consume();
  if (selector == '~' and this->csi_params.size() == 1 and this->csi_params[0] == 200) {
    this->paste = BracketedPaste { };
    this->pasting = true;
    parse_paste();
    return;
  }

  if (this->csi_params.empty()) {
    if (auto focused = Terminal::decode_terminal_focus_sequence(selector)) {
      this->terminal.new_terminal_focus_event(*focused);
      return;
    }
  }

  switch (selector) {
  case 'M':
    new_mouse_event(true);
    break;
  case 'm':
    new_mouse_event(false);
    break;
  case '_':
    // win32-input-mode: every key, with its modifier state and repeat count.
    parse_win32_input_key();
    break;
  default:
    // The key selectors: the cursor keys 'A'..'D', Home/End 'H'/'F', the
    // numbered '~' keys and the keyboard-protocol forms -- 'u' (kitty) and
    // '~' with a 27 prefix (modifyOtherKeys) -- with the xterm modifier
    // parameter (CSI 1;<mod> A) where the terminal sent one -- Ctrl+Up and
    // Ctrl+Home/End arrive this way. Anything else (the 'R' cursor position
    // report, a '<' mouse report's selector, ...) is not a key and is dropped.
    // The sequence decoder also restores Shift+Tab's reverse-tab identity, so
    // a component's focus traversal keystrokes match every encoding.
    if (auto key = Terminal::decode_csi_key_sequence(this->csi_params, selector)) {
      new_key_event(key->key_code, key->modifiers);
    }
    break;
  }
}

void Terminal::InputParser::parse_paste() {
  // The payload's bytes are data, not keys. A byte that is not there yet ends
  // this read; parse_event resumes the same accumulator on the next one, so a
  // marker split across reads is still recognized.
  for (;;) {
    auto c = consume(this->terminal.read_input_timeout);
    if (c == 0) {
      return;
    }
    if (this->paste.feed(c)) {
      this->pasting = false;
      // ConPTY in win32-input-mode encodes the payload's control characters
      // (a pasted line break among them) as key reports; decode them back to
      // text before the text components see the payload.
      this->terminal.new_paste_event(Terminal::decode_win32_paste(this->paste.take()));
      return;
    }
  }
}

void Terminal::InputParser::parse_win32_input_key() {
  auto key = Terminal::decode_win32_input_key(this->csi_params);
  if (not key) {
    return;
  }

  if (key->released) {
    if (key->typed) {
      new_key_event(KeyEvent::KEY_RELEASED, key->char_code, key->modifiers);
    } else {
      new_key_event(KeyEvent::KEY_RELEASED, key->key_code, key->modifiers);
    }
    return;
  }

  if (not key->typed) {
    for (auto i = 0u; i < key->repeat; ++i) {
      new_key_event(key->key_code, key->modifiers);
    }
    return;
  }

  // A character outside the BMP arrives as two sequences, one per surrogate
  // half; hold the high half until the low one completes the pair.
  auto code = key->char_code.get_code();
  if (code >= 0xD800 and code <= 0xDBFF) {
    this->pending_high_surrogate = code;
    return;
  }
  if (code >= 0xDC00 and code <= 0xDFFF) {
    if (not this->pending_high_surrogate) {
      return;
    }
    code = 0x10000 + ((this->pending_high_surrogate - 0xD800) << 10) + (code - 0xDC00);
  }
  this->pending_high_surrogate = 0;

  for (auto i = 0u; i < key->repeat; ++i) {
    new_key_event(Char(code), key->modifiers);
  }
}

void Terminal::InputParser::parse_osc() {
  // OSC replies (for example the OSC 10/11 color answers) also end at BEL.
  parse_control_string(true);
}

void Terminal::process_input(std::string_view bytes) {
  this->input_parser.feed(bytes);
  while (this->input_parser.has_buffered_input()) {
    this->input_parser.parse_event();
  }
}

}
