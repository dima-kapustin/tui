// The progress bar page: a determinate bar with its percentage string stepped
// by a page-owned timer, a vertical bar following it, and an indeterminate bar
// toggled by a check box.

#include "../DemoPage.h"
#include "../TextLine.h"
#include "Pages.h"

#include <tui++/BorderLayout.h>
#include <tui++/BoxLayout.h>
#include <tui++/Button.h>
#include <tui++/CheckBox.h>
#include <tui++/FlowLayout.h>
#include <tui++/Panel.h>
#include <tui++/ProgressBar.h>
#include <tui++/Screen.h>
#include <tui++/TextMetrics.h>
#include <tui++/Timer.h>

#include <tui++/event/ActionEvent.h>

#include <chrono>
#include <memory>
#include <string>
#include <vector>

using namespace tui;

namespace tui::demo {

namespace {

class ProgressBarPage final: public DemoPage {
public:
  std::string get_title() const override {
    return "Progress bar";
  }

  std::vector<std::string> description() const override {
    return {
      "ProgressBar: a determinate bar with its percentage string stepping to 100, a",
      "vertical bar that follows it, and an indeterminate bar that bounces a block.",
    };
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    return { };
  }

  void activate() override {
    if (this->timer) {
      this->timer->start();
    }
  }

  void deactivate() override {
    if (this->timer) {
      this->timer->stop();
    }
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());

    auto intro = make_component<TextLine>(std::vector<std::string> {
        "ProgressBar demo",
        "The horizontal bar steps 1% per tick and wraps at 100; the vertical bar follows it.",
        "Indeterminate replaces the fill with a block bouncing between the ends of the track.",
    });

    auto metrics = screen.get_text_metrics();
    auto const cell = metrics ? metrics->get_char_width('M') : 1;
    auto const line = metrics ? metrics->get_line_height() : 1;

    this->horizontal = make_component<ProgressBar>(Orientation::HORIZONTAL, 0, 100);
    this->horizontal->set_preferred_size(Dimension { 40 * cell, line });
    this->horizontal->set_string_painted(true);

    this->vertical = make_component<ProgressBar>(Orientation::VERTICAL, 0, 100);
    this->vertical->set_preferred_size(Dimension { cell, 8 * line });

    this->indeterminate_bar = make_component<ProgressBar>(Orientation::HORIZONTAL, 0, 100);
    this->indeterminate_bar->set_preferred_size(Dimension { 20 * cell, line });

    auto controls = make_component<Panel>();
    controls->set_layout(std::make_shared<BoxLayout>(controls.get(), BoxLayout::Y));

    auto bars = make_component<Panel>();
    bars->set_layout(std::make_shared<FlowLayout>(FlowLayout::LEFT, 2, 0));
    bars->add(this->vertical);
    bars->add(this->indeterminate_bar);

    auto buttons = make_component<Panel>();
    buttons->set_layout(std::make_shared<FlowLayout>(FlowLayout::LEFT, 1, 0));
    auto reset = make_component<Button>("Reset");
    auto indeterminate = make_component<CheckBox>("Indeterminate");
    buttons->add(reset);
    buttons->add(indeterminate);

    controls->add(intro);
    controls->add(this->horizontal);
    controls->add(bars);
    controls->add(buttons);

    add(controls, BorderLayout::NORTH);

    reset->add_listener([this](ActionEvent &) {
      set_step(0);
    });
    indeterminate->add_listener([this, indeterminate = indeterminate.get()](ActionEvent &) {
      if (this->indeterminate_bar) {
        this->indeterminate_bar->set_indeterminate(indeterminate->is_selected());
      }
    });

    this->timer = std::make_unique<Timer>(std::chrono::milliseconds(60), [this] {
      set_step((this->step + 1) % 101);
    });
    set_step(this->step);
  }

private:
  void set_step(int step) {
    this->step = step;
    if (this->horizontal) {
      this->horizontal->set_value(this->step);
    }
    if (this->vertical) {
      this->vertical->set_value(this->step);
    }
  }

  std::shared_ptr<ProgressBar> horizontal;
  std::shared_ptr<ProgressBar> vertical;
  std::shared_ptr<ProgressBar> indeterminate_bar;
  std::unique_ptr<Timer> timer;
  int step = 35;
};

}

std::shared_ptr<DemoPage> make_progress_bar_page() {
  return make_component<ProgressBarPage>();
}

}
