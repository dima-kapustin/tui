#pragma once

#include <tui++/Attributes.h>
#include <tui++/HorizontalAlignment.h>
#include <tui++/Panel.h>

#include <string>
#include <vector>

namespace tui {
class Graphics;
}

namespace tui::demo {

// A panel that paints one or more lines of program text and measures itself
// from the active screen's metrics. The description under the tree and the
// demos' one-line status rows share it.
class TextLine: public Panel {
public:
  explicit TextLine(std::vector<std::string> lines = { });

  void set_lines(std::vector<std::string> lines);
  void set_text(std::string text);
  void set_attributes(Attributes attributes);
  void set_alignment(HorizontalAlignment alignment);

  std::vector<std::string> const &get_lines() const {
    return this->lines;
  }

  void measure();
  void update_ui() override;

protected:
  void paint(Graphics &g) override;

private:
  std::vector<std::string> lines;
  Attributes attributes { };
  HorizontalAlignment alignment = HorizontalAlignment::LEFT;
};

}
