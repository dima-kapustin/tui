// The microphone page: the capture level in a LevelBar with a gain fader.
// Opening the page opens the device; leaving it closes the device again.
// `v` or View > Vertical switches the bar and the fader.

#include "../DemoPage.h"
#include "../MenuUtil.h"
#include "../TextLine.h"
#include "Pages.h"

#include <tui++/BorderLayout.h>
#include <tui++/audio/LevelBar.h>
#include <tui++/Menu.h>
#include <tui++/Panel.h>
#include <tui++/Slider.h>
#include <tui++/TextMetrics.h>
#include <tui++/Timer.h>
#include <tui++/audio/Microphone.h>
#include <tui++/Orientation.h>

#include <tui++/event/ChangeEvent.h>
#include <tui++/event/KeyEvent.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <string>
#include <vector>

using namespace tui;

namespace tui::demo {

#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO

namespace {

class MicrophonePage final: public DemoPage {
public:
  std::string get_title() const override {
    return "Microphone";
  }

  std::vector<std::string> description() const override {
    return {
      "Microphone capture in a LevelBar with a gain fader. The device opens",
      "on this page; v or View > Vertical switches the layout.",
    };
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    auto view = make_component<Menu>("View");
    view->set_mnemonic('V');
    add_check_item(view, "Vertical", 'V', this->vertical, [this](bool selected) {
      set_vertical(selected);
    });
    return { view };
  }

  bool handle_key(KeyEvent &e) override {
    if (e.id == KeyEvent::KEY_TYPED and e.get_key_char().get_code() == 'v') {
      set_vertical(not this->vertical);
      return true;
    }
    return false;
  }

  void activate() override {
    if (this->active or not this->microphone) {
      return;
    }
    if (not this->microphone->open() or not this->microphone->start()) {
      this->status->set_text("microphone: " + this->microphone->get_error());
      return;
    }
    this->microphone->set_gain(this->fader->get_value() / 100.0);
    this->timer->start();
    this->active = true;
    this->status->set_text("microphone open; speak, v switches, the fader sets gain");
  }

  void deactivate() override {
    if (this->timer) {
      this->timer->stop();
    }
    if (this->active and this->microphone) {
      this->microphone->stop();
      this->microphone->close();
      this->active = false;
    }
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());
    this->microphone = std::make_shared<Microphone>();

    this->content = make_component<Panel>();
    this->content->set_layout(std::make_shared<BorderLayout>());
    add(this->content, BorderLayout::CENTER);

    this->bar = make_component<LevelBar>(Orientation::HORIZONTAL);
    this->fader = make_component<Slider>(0, 200);
    this->fader->set_value(100);
    this->fader->set_orientation(Orientation::HORIZONTAL);
    this->fader->get_model()->add_listener([this](ChangeEvent &) {
      if (this->microphone and this->active) {
        this->microphone->set_gain(this->fader->get_value() / 100.0);
      }
    });

    this->status = make_component<TextLine>(std::vector<std::string> { "the device opens while this page is shown" });
    add(this->status, BorderLayout::SOUTH);
    apply_metric_sizes();
    apply_orientation();
    this->timer = std::make_unique<Timer>(std::chrono::milliseconds(33), [this] {
      if (this->bar and this->microphone) {
        this->bar->set_level(this->microphone->get_level());
      }
    });
  }

  void apply_backend() override {
    apply_metric_sizes();
  }

private:
  void set_vertical(bool vertical) {
    if (this->vertical == vertical) {
      return;
    }
    this->vertical = vertical;
    apply_orientation();
  }

  void apply_orientation() {
    if (not this->content) {
      return;
    }
    auto orientation = this->vertical ? Orientation::VERTICAL : Orientation::HORIZONTAL;
    if (this->bar and this->bar->get_parent() == this->content) {
      this->content->remove(this->bar);
    }
    if (this->fader and this->fader->get_parent() == this->content) {
      this->content->remove(this->fader);
    }
    this->bar->set_orientation(orientation);
    this->fader->set_orientation(orientation);
    this->content->add(this->bar, BorderLayout::CENTER);
    this->content->add(this->fader, this->vertical ? BorderLayout::EAST : BorderLayout::SOUTH);
  }

  void apply_metric_sizes() {
    if (this->status) {
      auto metrics = screen.get_text_metrics();
      this->status->set_preferred_size(Dimension { 0, metrics ? metrics->get_line_height() : 1 });
    }
  }

  std::shared_ptr<Microphone> microphone;
  std::shared_ptr<Panel> content;
  std::shared_ptr<LevelBar> bar;
  std::shared_ptr<Slider> fader;
  std::shared_ptr<TextLine> status;
  std::unique_ptr<Timer> timer;
  bool vertical = false;
  bool active = false;
};

}

std::shared_ptr<DemoPage> make_microphone_page() {
  return make_component<MicrophonePage>();
}

#else

std::shared_ptr<DemoPage> make_microphone_page() {
  return { };
}

#endif

}
