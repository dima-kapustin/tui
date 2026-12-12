#pragma once

#include <tui++/Panel.h>

#include <string>
#include <vector>

namespace tui {
class Graphics;
}

namespace demo {

// A panel that paints one or more lines of program text and measures itself
// from the active screen's metrics. The description under the tree and the
// demos' one-line status rows share it.
class TextLine: public tui::Panel {
public:
  explicit TextLine(std::vector<std::string> lines = { });

  void set_lines(std::vector<std::string> lines);
  void set_text(std::string text);

  std::vector<std::string> const &get_lines() const {
    return this->lines;
  }

  void measure();

protected:
  void paint(tui::Graphics &g) override;

private:
  std::vector<std::string> lines;
};

}
