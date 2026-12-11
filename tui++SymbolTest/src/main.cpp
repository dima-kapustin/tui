// SymbolTest for tui++.
//
// A standalone executable that shows every glyph the toolkit paints, one line
// per glyph: its code point, the glyph itself, its UTF-8 bytes and the symbol
// name. The sheet is a read-only TextArea, so any line can be selected and
// copied -- with Ctrl+C (the selection, or the whole sheet when nothing is
// selected) or the terminal's own selection -- and pasted into a report.
//
//     SymbolTest            text screen  (cell-based escape sequences)
//     SymbolTest text       same as the default
//     SymbolTest sixel      sixel screen (pixel-based graphics)
//
// The text backend is the interesting one here: each glyph is drawn by the
// terminal's own font, so a box in a line is the terminal's missing-glyph
// placeholder for that code point. On the sixel backend the toolkit's raster
// font draws the glyphs (and its empty box marks the ones it does not carry).
//
// Ctrl+A selects the sheet, Ctrl+C copies the selection (the whole sheet when
// nothing is selected) to the system clipboard (Win32 on Windows), Ctrl+Q or
// File > Exit quits. The Look and Feel menu switches the backend in place by
// re-theming the tree and reattaching the frame (the sheet, the caret and the
// scroll position survive the switch).

#include <tui++/BorderLayout.h>
#include <tui++/Clipboard.h>
#include <tui++/Component.h>
#include <tui++/Event.h>
#include <tui++/Frame.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/Symbols.h>
#include <tui++/TextArea.h>
#include <tui++/TextBuffer.h>
#include <tui++/border/EmptyBorder.h>
#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/terminal/Terminal.h>
#include <tui++/util/log.h>

#include <array>
#include <cstdio>
#include <functional>
#include <iostream>
#include <memory>
#include <span>
#include <string>
#include <string_view>

using namespace tui;

namespace {

// The sheet's text area: the toolkit's copy reaches its Clipboard (and the OS
// clipboard on Windows), so the test only adds the whole-sheet fallback for
// when nothing is selected (one Ctrl+C gets the full list).
class SheetArea: public TextArea {
public:
  void copy() override {
    auto text = std::string { };
    if (has_selection()) {
      TextArea::copy();
      text = Clipboard::get_text();
    } else {
      auto buffer = get_buffer();
      text = buffer->read(0, buffer->length());
      Clipboard::set_text(text);
    }

    show_message("copied " + std::to_string(text.size()) + (Clipboard::is_system_enabled() ? " bytes to the clipboard" : " bytes (app clipboard only)"));
  }
};

// The frame, its sheet and the Look and Feel menu's button group, returned to
// main so a switch can swap the sheet's buffer and reattach the frame. The
// group keeps the menu's radio items mutually exclusive for the life of the
// program.
struct SymbolTestApp {
  std::shared_ptr<Frame> frame;
  std::shared_ptr<SheetArea> area;
  std::shared_ptr<ButtonGroup> look_and_feel_group;
};

// One row of the sheet: the glyph and what to call it. The code point and the
// UTF-8 bytes are read back from the glyph, so a row cannot disagree with the
// character it prints.
struct SheetEntry {
  Char glyph;
  char const *name;
};

std::string glyph_text(Char glyph) {
  return std::string(std::string_view(glyph));
}

std::string glyph_bytes(Char glyph) {
  auto bytes = std::string { };
  for (auto byte : std::string_view(glyph)) {
    if (not bytes.empty()) {
      bytes += ' ';
    }
    char buffer[4];
    std::snprintf(buffer, sizeof buffer, "%02X", static_cast<unsigned char>(byte));
    bytes += buffer;
  }
  return bytes;
}

// "U+25BA  ►  E2 96 BA  TRIANGLE_RIGHT_POINTING_BLACK"
std::string sheet_line(Char glyph, std::string_view name) {
  char buffer[16];
  auto length = std::snprintf(buffer, sizeof buffer, "U+%04X", static_cast<unsigned>(glyph.get_code()));
  auto code = std::string { buffer, length > 0 ? std::size_t(length) : 0 };
  return code + "  " + glyph_text(glyph) + "  " + glyph_bytes(glyph) + "  " + std::string(name) + "\n";
}

void append_section(std::string &sheet, std::string_view title, std::span<SheetEntry const> entries) {
  sheet += "\n-- ";
  sheet += title;
  sheet += " --\n";
  for (auto const &entry : entries) {
    sheet += sheet_line(entry.glyph, entry.name);
  }
}

// The glyphs the menu's submenu arrow can be drawn with. The first block is
// what the toolkit declares (Symbols.h); the rest are Unicode alternatives
// worth comparing in the terminal's font.
constexpr SheetEntry SUBMENU_ARROWS[] = {
    { Symbols::TRIANGLE_RIGHT_POINTING_MEDIUM_BLACK, "TRIANGLE_RIGHT_POINTING_MEDIUM_BLACK" },
    { Symbols::TRIANGLE_LEFT_POINTING_MEDIUM_BLACK, "TRIANGLE_LEFT_POINTING_MEDIUM_BLACK" },
    { Symbols::TRIANGLE_UP_POINTING_MEDIUM_BLACK, "TRIANGLE_UP_POINTING_MEDIUM_BLACK" },
    { Symbols::TRIANGLE_DOWN_POINTING_MEDIUM_BLACK, "TRIANGLE_DOWN_POINTING_MEDIUM_BLACK" },
    { Symbols::TRIANGLE_RIGHT_POINTING_BLACK, "TRIANGLE_RIGHT_POINTING_BLACK" },
    { Symbols::TRIANGLE_LEFT_POINTING_BLACK, "TRIANGLE_LEFT_POINTING_BLACK" },
    { Symbols::TRIANGLE_UP_POINTING_BLACK, "TRIANGLE_UP_POINTING_BLACK" },
    { Symbols::TRIANGLE_DOWN_POINTING_BLACK, "TRIANGLE_DOWN_POINTING_BLACK" },
    { Symbols::ARROW_RIGHT, "ARROW_RIGHT" },
    { Symbols::ARROW_LEFT, "ARROW_LEFT" },
    { Symbols::ARROW_UP, "ARROW_UP" },
    { Symbols::ARROW_DOWN, "ARROW_DOWN" },
    { Char(char32_t(0x25B4)), "BLACK UP-POINTING SMALL TRIANGLE" },
    { Char(char32_t(0x25B5)), "WHITE UP-POINTING SMALL TRIANGLE" },
    { Char(char32_t(0x25B6)), "BLACK RIGHT-POINTING TRIANGLE" },
    { Char(char32_t(0x25B7)), "WHITE RIGHT-POINTING TRIANGLE" },
    { Symbols::TRIANGLE_RIGHT_POINTING_SMALL_BLACK, "TRIANGLE_RIGHT_POINTING_SMALL_BLACK" },
    { Char(char32_t(0x25B9)), "WHITE RIGHT-POINTING SMALL TRIANGLE" },
    { Char(char32_t(0x25BB)), "WHITE RIGHT-POINTING POINTER" },
    { Symbols::TRIANGLE_DOWN_POINTING_SMALL_BLACK, "TRIANGLE_DOWN_POINTING_SMALL_BLACK" },
    { Char(char32_t(0x25BF)), "WHITE DOWN-POINTING SMALL TRIANGLE" },
    { Char(char32_t(0x25C0)), "BLACK LEFT-POINTING TRIANGLE" },
    { Char(char32_t(0x25C1)), "WHITE LEFT-POINTING TRIANGLE" },
    { Char(char32_t(0x25C2)), "BLACK LEFT-POINTING SMALL TRIANGLE" },
    { Char(char32_t(0x25C3)), "WHITE LEFT-POINTING SMALL TRIANGLE" },
    { Char(char32_t(0x25C5)), "WHITE LEFT-POINTING POINTER" },
    { Char(char32_t(0x276E)), "HEAVY LEFT-POINTING ANGLE QUOTATION MARK" },
    { Char(char32_t(0x276F)), "HEAVY RIGHT-POINTING ANGLE QUOTATION MARK" },
    { Char(char32_t(0x2039)), "SINGLE LEFT-POINTING ANGLE QUOTATION MARK" },
    { Char(char32_t(0x203A)), "SINGLE RIGHT-POINTING ANGLE QUOTATION MARK" },
    { Char(char32_t(0x00AB)), "LEFT-POINTING DOUBLE ANGLE QUOTATION MARK" },
    { Char(char32_t(0x00BB)), "RIGHT-POINTING DOUBLE ANGLE QUOTATION MARK" },
    { Char(char32_t(0x27A4)), "BLACK RIGHTWARDS ARROWHEAD" },
    { Char(char32_t(0x2794)), "HEAVY WIDE-HEADED RIGHTWARDS ARROW" },
    { Char(char32_t(0x279C)), "HEAVY ROUND-TIPPED RIGHTWARDS ARROW" },
    { Char(char32_t(0x2B95)), "RIGHTWARDS BLACK ARROW" },
};

// The names the toolkit uses for the same glyph in several places.
constexpr SheetEntry TOOLKIT_ALIASES[] = {
    { Symbols::CHECK_BOX, "CHECK_BOX (BALLOT_BOX)" },
    { Symbols::CHECK_BOX_CHECKED, "CHECK_BOX_CHECKED (BALLOT_BOX_WITH_X)" },
    { Symbols::RADIO_BUTTON, "RADIO_BUTTON (CIRCLE_WHITE)" },
    { Symbols::RADIO_BUTTON_CHECKED, "RADIO_BUTTON_CHECKED (CIRCLE_BLACK)" },
    { Symbols::SWITCH_TRACK_LEFT, "SWITCH_TRACK_LEFT" },
    { Symbols::SWITCH_TRACK_RIGHT, "SWITCH_TRACK_RIGHT" },
    { Symbols::SWITCH_THUMB, "SWITCH_THUMB (CIRCLE_BLACK)" },
};

// The shapes and punctuation the widgets paint.
constexpr SheetEntry SHAPES_AND_MARKS[] = {
    { Symbols::FACE_WHITE, "FACE_WHITE" },
    { Symbols::FACE_BLACK, "FACE_BLACK" },
    { Symbols::HEART, "HEART" },
    { Symbols::CLUB, "CLUB" },
    { Symbols::DIAMOND, "DIAMOND" },
    { Symbols::SPADES, "SPADES" },
    { Symbols::BULLET, "BULLET" },
    { Symbols::BULLET_INVERSE, "BULLET_INVERSE" },
    { Symbols::CIRCLE_WHITE, "CIRCLE_WHITE" },
    { Symbols::CIRCLE_BLACK, "CIRCLE_BLACK" },
    { Symbols::CIRCLE_INVERSE_WHITE, "CIRCLE_INVERSE_WHITE" },
    { Symbols::CHECK_MARK, "CHECK_MARK" },
    { Symbols::SQUARE_ROOT, "SQUARE_ROOT" },
    { Symbols::BALLOT_BOX, "BALLOT_BOX" },
    { Symbols::BALLOT_BOX_WITH_CHECK, "BALLOT_BOX_WITH_CHECK" },
    { Symbols::BALLOT_BOX_WITH_X, "BALLOT_BOX_WITH_X" },
    { Symbols::SQUARE_SOLID, "SQUARE_SOLID" },
    { Symbols::SQUARE_SOLID_SMALL, "SQUARE_SOLID_SMALL" },
    { Symbols::SQUARE_OUTLINED, "SQUARE_OUTLINED" },
    { Symbols::SQUARE_OUTLINED_SMALL, "SQUARE_OUTLINED_SMALL" },
    { Symbols::FEMALE, "FEMALE" },
    { Symbols::MALE, "MALE" },
    { Symbols::BLOCK_SOLID, "BLOCK_SOLID" },
    { Symbols::BLOCK_DENSE, "BLOCK_DENSE" },
    { Symbols::BLOCK_MIDDLE, "BLOCK_MIDDLE" },
    { Symbols::BLOCK_SPARSE, "BLOCK_SPARSE" },
    { Symbols::PLUS_MINUS, "PLUS_MINUS" },
    { Symbols::SQUARED_PLUS, "SQUARED_PLUS" },
    { Symbols::SQUARED_MINUS, "SQUARED_MINUS" },
    { Symbols::LESS_THAN_OR_EQUAL_TO, "LESS_THAN_OR_EQUAL_TO" },
    { Symbols::GREATER_THAN_OR_EQUAL_TO, "GREATER_THAN_OR_EQUAL_TO" },
    { Symbols::NOT_EQUAL, "NOT_EQUAL" },
    { Symbols::DEGREES, "DEGREES" },
    { Symbols::PI, "PI" },
};

// The block elements the text image renderer can emit in its full set. The
// safe set is a subset (the half blocks, the shades and the light box
// drawing); a font that lacks a glyph here shows the terminal's placeholder.
constexpr SheetEntry IMAGE_BLOCKS[] = {
    { Char(char32_t(0x2580)), "UPPER HALF BLOCK" },
    { Char(char32_t(0x2581)), "LOWER ONE EIGHTH BLOCK" },
    { Char(char32_t(0x2582)), "LOWER ONE QUARTER BLOCK" },
    { Char(char32_t(0x2583)), "LOWER THREE EIGHTHS BLOCK" },
    { Char(char32_t(0x2584)), "LOWER HALF BLOCK" },
    { Char(char32_t(0x2585)), "LOWER FIVE EIGHTHS BLOCK" },
    { Char(char32_t(0x2586)), "LOWER THREE QUARTERS BLOCK" },
    { Char(char32_t(0x2587)), "LOWER SEVEN EIGHTHS BLOCK" },
    { Char(char32_t(0x2589)), "LEFT SEVEN EIGHTHS BLOCK" },
    { Char(char32_t(0x258A)), "LEFT THREE QUARTERS BLOCK" },
    { Char(char32_t(0x258B)), "LEFT FIVE EIGHTHS BLOCK" },
    { Char(char32_t(0x258C)), "LEFT HALF BLOCK" },
    { Char(char32_t(0x258D)), "LEFT THREE EIGHTHS BLOCK" },
    { Char(char32_t(0x258E)), "LEFT ONE QUARTER BLOCK" },
    { Char(char32_t(0x258F)), "LEFT ONE EIGHTH BLOCK" },
    { Char(char32_t(0x2590)), "RIGHT HALF BLOCK" },
    { Char(char32_t(0x2594)), "UPPER ONE EIGHTH BLOCK" },
    { Char(char32_t(0x2595)), "RIGHT ONE EIGHTH BLOCK" },
    { Char(char32_t(0x2596)), "QUADRANT LOWER LEFT" },
    { Char(char32_t(0x2597)), "QUADRANT LOWER RIGHT" },
    { Char(char32_t(0x2598)), "QUADRANT UPPER LEFT" },
    { Char(char32_t(0x2599)), "QUADRANT UPPER LEFT AND LOWER LEFT AND LOWER RIGHT" },
    { Char(char32_t(0x259A)), "QUADRANT UPPER LEFT AND LOWER RIGHT" },
    { Char(char32_t(0x259B)), "QUADRANT UPPER LEFT AND UPPER RIGHT AND LOWER LEFT" },
    { Char(char32_t(0x259C)), "QUADRANT UPPER LEFT AND UPPER RIGHT AND LOWER RIGHT" },
    { Char(char32_t(0x259D)), "QUADRANT UPPER RIGHT" },
    { Char(char32_t(0x259E)), "QUADRANT UPPER RIGHT AND LOWER LEFT" },
    { Char(char32_t(0x259F)), "QUADRANT UPPER RIGHT AND LOWER RIGHT" },
    { Char(char32_t(0x25AA)), "BLACK SMALL SQUARE" },
};

// Every line and corner the borders and separators can be drawn with.
constexpr SheetEntry BOX_DRAWING[] = {
    { Symbols::DOWN_AND_RIGHT_LIGHT, "DOWN_AND_RIGHT_LIGHT" },
    { Symbols::DOWN_AND_RIGHT_HEAVY, "DOWN_AND_RIGHT_HEAVY" },
    { Symbols::DOWN_AND_RIGHT_DOUBLE, "DOWN_AND_RIGHT_DOUBLE" },
    { Symbols::DOWN_AND_RIGHT_ARC, "DOWN_AND_RIGHT_ARC" },
    { Symbols::DOWN_AND_LEFT_LIGHT, "DOWN_AND_LEFT_LIGHT" },
    { Symbols::DOWN_AND_LEFT_HEAVY, "DOWN_AND_LEFT_HEAVY" },
    { Symbols::DOWN_AND_LEFT_DOUBLE, "DOWN_AND_LEFT_DOUBLE" },
    { Symbols::DOWN_AND_LEFT_ARC, "DOWN_AND_LEFT_ARC" },
    { Symbols::UP_AND_RIGHT_LIGHT, "UP_AND_RIGHT_LIGHT" },
    { Symbols::UP_AND_RIGHT_HEAVY, "UP_AND_RIGHT_HEAVY" },
    { Symbols::UP_AND_RIGHT_DOUBLE, "UP_AND_RIGHT_DOUBLE" },
    { Symbols::UP_AND_RIGHT_ARC, "UP_AND_RIGHT_ARC" },
    { Symbols::UP_AND_LEFT_LIGHT, "UP_AND_LEFT_LIGHT" },
    { Symbols::UP_AND_LEFT_HEAVY, "UP_AND_LEFT_HEAVY" },
    { Symbols::UP_AND_LEFT_DOUBLE, "UP_AND_LEFT_DOUBLE" },
    { Symbols::UP_AND_LEFT_ARC, "UP_AND_LEFT_ARC" },
    { Symbols::VERTICAL_LIGHT, "VERTICAL_LIGHT" },
    { Symbols::VERTICAL_HEAVY, "VERTICAL_HEAVY" },
    { Symbols::VERTICAL_DOUBLE, "VERTICAL_DOUBLE" },
    { Symbols::VERTICAL_LIGHT_DOUBLE_DASH, "VERTICAL_LIGHT_DOUBLE_DASH" },
    { Symbols::VERTICAL_HEAVY_DOUBLE_DASH, "VERTICAL_HEAVY_DOUBLE_DASH" },
    { Symbols::VERTICAL_LIGHT_TRIPLE_DASH, "VERTICAL_LIGHT_TRIPLE_DASH" },
    { Symbols::VERTICAL_HEAVY_TRIPLE_DASH, "VERTICAL_HEAVY_TRIPLE_DASH" },
    { Symbols::VERTICAL_LIGHT_QUADRUPLE_DASH, "VERTICAL_LIGHT_QUADRUPLE_DASH" },
    { Symbols::VERTICAL_HEAVY_QUADRUPLE_DASH, "VERTICAL_HEAVY_QUADRUPLE_DASH" },
    { Symbols::HORIZONTAL_LIGHT, "HORIZONTAL_LIGHT" },
    { Symbols::HORIZONTAL_HEAVY, "HORIZONTAL_HEAVY" },
    { Symbols::HORIZONTAL_DOUBLE, "HORIZONTAL_DOUBLE" },
    { Symbols::HORIZONTAL_LIGHT_DOUBLE_DASH, "HORIZONTAL_LIGHT_DOUBLE_DASH" },
    { Symbols::HORIZONTAL_HEAVY_DOUBLE_DASH, "HORIZONTAL_HEAVY_DOUBLE_DASH" },
    { Symbols::HORIZONTAL_LIGHT_TRIPLE_DASH, "HORIZONTAL_LIGHT_TRIPLE_DASH" },
    { Symbols::HORIZONTAL_HEAVY_TRIPLE_DASH, "HORIZONTAL_HEAVY_TRIPLE_DASH" },
    { Symbols::HORIZONTAL_LIGHT_QUADRUPLE_DASH, "HORIZONTAL_LIGHT_QUADRUPLE_DASH" },
    { Symbols::HORIZONTAL_HEAVY_QUADRUPLE_DASH, "HORIZONTAL_HEAVY_QUADRUPLE_DASH" },
    { Symbols::CROSS_LIGHT, "CROSS_LIGHT" },
    { Symbols::CROSS_HEAVY, "CROSS_HEAVY" },
    { Symbols::CROSS_DOUBLE, "CROSS_DOUBLE" },
    { Symbols::CROSS_HORIZONTAL_DOUBLE_VERTICAL_LIGHT, "CROSS_HORIZONTAL_DOUBLE_VERTICAL_LIGHT" },
    { Symbols::CROSS_HORIZONTAL_LIGHT_VERTICAL_DOUBLE, "CROSS_HORIZONTAL_LIGHT_VERTICAL_DOUBLE" },
    { Symbols::T_UP_LIGHT, "T_UP_LIGHT" },
    { Symbols::T_DOWN_LIGHT, "T_DOWN_LIGHT" },
    { Symbols::T_LEFT_LIGHT, "T_LEFT_LIGHT" },
    { Symbols::T_RIGHT_LIGHT, "T_RIGHT_LIGHT" },
    { Symbols::T_UP_HEAVY, "T_UP_HEAVY" },
    { Symbols::T_DOWN_HEAVY, "T_DOWN_HEAVY" },
    { Symbols::T_LEFT_HEAVY, "T_LEFT_HEAVY" },
    { Symbols::T_RIGHT_HEAVY, "T_RIGHT_HEAVY" },
    { Symbols::T_UP_HORIZONTAL_LIGHT_VERTICAL_DOUBLE, "T_UP_HORIZONTAL_LIGHT_VERTICAL_DOUBLE" },
    { Symbols::T_DOWN_HORIZONTAL_LIGHT_VERTICAL_DOUBLE, "T_DOWN_HORIZONTAL_LIGHT_VERTICAL_DOUBLE" },
    { Symbols::T_RIGHT_HORIZONTAL_DOUBLE_VERTICAL_LIGHT, "T_RIGHT_HORIZONTAL_DOUBLE_VERTICAL_LIGHT" },
    { Symbols::T_LEFT_HORIZONTAL_DOUBLE_VERTICAL_LIGHT, "T_LEFT_HORIZONTAL_DOUBLE_VERTICAL_LIGHT" },
    { Symbols::T_UP_HORIZONTAL_DOUBLE_VERTICAL_LIGHT, "T_UP_HORIZONTAL_DOUBLE_VERTICAL_LIGHT" },
    { Symbols::T_DOWN_HORIZONTAL_DOUBLE_VERTICAL_LIGHT, "T_DOWN_HORIZONTAL_DOUBLE_VERTICAL_LIGHT" },
    { Symbols::T_RIGHT_HORIZONTAL_LIGHT_VERTICAL_DOUBLE, "T_RIGHT_HORIZONTAL_LIGHT_VERTICAL_DOUBLE" },
    { Symbols::T_LEFT_HORIZONTAL_LIGHT_VERTICAL_DOUBLE, "T_LEFT_HORIZONTAL_LIGHT_VERTICAL_DOUBLE" },
    { Symbols::T_UP_DOUBLE, "T_UP_DOUBLE" },
    { Symbols::T_DOWN_DOUBLE, "T_DOWN_DOUBLE" },
    { Symbols::T_RIGHT_DOUBLE, "T_RIGHT_DOUBLE" },
    { Symbols::T_LEFT_DOUBLE, "T_LEFT_DOUBLE" },
};

std::string make_sheet(std::string_view backend) {
  auto sheet = std::string { };
  sheet += "tui++ symbol test - ";
  sheet += backend;
  sheet += " backend\n\n";
  sheet += "Each line:  U+XXXX  <glyph>  <UTF-8 bytes>  <name>\n";
  sheet += "A box in place of a glyph is the terminal's own placeholder for a\n";
  sheet += "code point its font does not carry.\n\n";
  sheet += "Ctrl+A selects the sheet; Ctrl+C copies the selection -- or the whole\n";
  sheet += "sheet when nothing is selected -- to the clipboard. Ctrl+Q or\n";
  sheet += "File > Exit quits.\n";

  append_section(sheet, "submenu arrow candidates", SUBMENU_ARROWS);
  append_section(sheet, "toolkit names for the same glyphs", TOOLKIT_ALIASES);
  append_section(sheet, "shapes and marks", SHAPES_AND_MARKS);
  append_section(sheet, "image block glyphs (full set)", IMAGE_BLOCKS);
  append_section(sheet, "box drawing", BOX_DRAWING);
  return sheet;
}

SymbolTestApp build_symbol_test(std::string_view backend, std::function<void(std::string)> request) {
  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());
  frame->set_name("symbol test frame");

  auto pane = make_component<ScrollPane>();
  pane->set_name("symbol scroll pane");
  pane->set_border(std::make_shared<EmptyBorder>(0, 1, 0, 1));

  auto area = make_component<SheetArea>();
  area->set_name("symbol sheet");
  area->set_readonly(true);
  area->set_line_wrap(true);
  auto buffer = TextBuffer::create_empty();
  buffer->replace(0, 0, make_sheet(backend));
  area->set_buffer(buffer);
  pane->set_viewport_view(area);
  frame->add(pane, BorderLayout::CENTER);

  auto file_menu = make_component<Menu>("File");
  file_menu->set_mnemonic('F');
  auto exit_item = make_component<MenuItem>("Exit", Char { 'x' });
  exit_item->add_listener([](ActionEvent &) {
    terminal.shutdown();
  });
  file_menu->add(exit_item);

  // The Look and Feel menu: Text and Sixel radio items whose pick requests a
  // backend switch. The group keeps the radio items mutually exclusive.
  auto laf_choice = laf::create_look_and_feel_menu(backend, std::move(request));

  auto menu_bar = make_component<MenuBar>();
  menu_bar->add(file_menu);
  menu_bar->add(laf_choice.menu);
  menu_bar->set_name("menu bar");
  frame->set_menu_bar(menu_bar);

  // A click on a top-level menu opens its popup and closes the other's; a
  // re-click of the open menu closes it again.
  auto wire_toggle = [](std::shared_ptr<Menu> const &menu, std::shared_ptr<Menu> const &other) {
    auto weak_self = std::weak_ptr<Menu> { menu };
    auto weak_other = std::weak_ptr<Menu> { other };
    menu->add_listener([weak_self, weak_other](MousePressEvent &e) {
      if (e.id != MousePressEvent::MOUSE_RELEASED) {
        return;
      }
      auto self = weak_self.lock();
      if (not self) {
        return;
      }
      if (auto other = weak_other.lock()) {
        other->set_popup_menu_visible(false);
      }
      self->set_popup_menu_visible(not self->is_popup_menu_visible());
      e.consume();
    });
  };
  wire_toggle(file_menu, laf_choice.menu);
  wire_toggle(laf_choice.menu, file_menu);

  // Ctrl+C is delivered as a key by Terminal::set_ctrl_c_as_key (see main),
  // so the text area copies it like any other text component; Ctrl+Q is the
  // replacement quit of this test.
  frame->add_listener([](KeyEvent &e) {
    if (e.id == KeyEvent::KEY_PRESSED and e.get_key_code() == KeyEvent::VK_Q and (e.modifiers & InputEvent::CTRL_DOWN)) {
      terminal.shutdown();
      e.consume();
    }
  });

  frame->set_visible(true);
  area->request_input_focus();
  return { frame, area, laf_choice.group };
}

int usage(char const *program) {
  std::fprintf(stderr,
               "usage: %s [--log-events] [text | sixel]\n"
               "\n"
               "Symbol test for tui++. Shows every glyph the toolkit paints in a\n"
               "read-only text area, one line per glyph, with its code point, its\n"
               "UTF-8 bytes and its name. Ctrl+A selects the sheet; Ctrl+C copies\n"
               "the selection (the whole sheet when nothing is selected) to the\n"
               "clipboard; Ctrl+Q or File > Exit quits.\n"
               "  text          cell-based escape-sequence terminal (the default;\n"
               "                the terminal's font draws the glyphs)\n"
               "  sixel         pixel-based sixel terminal (the toolkit's raster\n"
               "                font draws them)\n"
               "  --log-events  write an ordered history of dispatched events and\n"
               "                repaints, with timings, to stderr\n",
               program);
  return 1;
}

}

int main(int argc, char *argv[]) {
  auto trace = false;
  auto type = std::string { "text" };
  for (auto i = 1; i < argc; ++i) {
    auto arg = std::string_view { argv[i] };
    if (arg == "sixel" or arg == "text") {
      type = arg;
    } else if (arg == "--log-events" or arg == "-v") {
      trace = true;
    } else {
      return usage(argv[0]);
    }
  }

  if (trace) {
    util::event_log = &std::cerr;
    log_event_ln("[demo] event logging enabled (backend: " << type << ')');
  }

  terminal.set_type(type);
  terminal.set_ctrl_c_as_key(true);

  // The backend the Look and Feel menu last requested; empty until a pick, so
  // the loop re-runs after a switch and quits on any other shutdown (Exit,
  // Ctrl+Q).
  auto requested = std::string { };
  auto app = build_symbol_test(type, [&requested](std::string next) {
    requested = std::move(next);
    terminal.shutdown();
  });

  for (;;) {
    terminal.set_title("tui++ symbol test - " + type);
    terminal.run_event_loop();
    if (requested.empty()) {
      break;
    }
    type = requested;
    requested.clear();
    terminal.set_type(type);
    terminal.set_ctrl_c_as_key(true);

    // Rebuild the sheet for the new backend and best-effort restore the caret
    // and viewport across the switch (set_buffer resets the caret).
    auto caret = app.area->get_caret();
    auto viewport = app.area->get_viewport();
    auto view_x = 0;
    auto view_y = 0;
    if (viewport) {
      view_x = viewport->get_view_position().x;
      view_y = viewport->get_view_position().y;
    }
    auto buffer = TextBuffer::create_empty();
    buffer->replace(0, 0, make_sheet(type));
    app.area->set_buffer(buffer);
    app.area->set_caret(caret);
    if (viewport) {
      viewport->set_view_position(view_x, view_y);
    }

    laf::update_ui_tree(*app.frame);
    laf::reattach_frame(app.frame);
  }
}
