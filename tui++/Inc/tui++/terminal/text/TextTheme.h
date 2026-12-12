#pragma once

#include <tui++/Theme.h>

namespace tui {

class TextTheme: public Theme {
protected:
  // The built-in window accent: the frame and dialog borders, the title strip
  // and the menu system share it, so a window's chrome reads as one surface.
  // Themes override the keys they name; the chrome's controls and grip
  // derive their colors from the border (see RootPaneUI).
  static constexpr Color ACCENT_FACE { 0x02, 0x3E, 0x8A };   // cobalt
  static constexpr Color ACCENT_LINE { 0x90, 0xE0, 0xEF };   // ice
  static constexpr Color ACCENT_TEXT { 0xE8, 0xF1, 0xF8 };   // near-white
  static constexpr Color ACCENT_MUTED { 0x8F, 0xA9, 0xBF };  // disabled on the face

  virtual void init() override;

private:
  void init_system_color_defaults();
  void init_component_defaults();
};

}
