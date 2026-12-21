#include "../DemoPage.h"
#include "../MenuUtil.h"
#include "../TextLine.h"
#include "Pages.h"

#include <tui++/BorderLayout.h>
#include <tui++/BoxLayout.h>
#include <tui++/Button.h>
#include <tui++/CheckBox.h>
#include <tui++/FlowLayout.h>
#include <tui++/Graphics.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/StatusBar.h>
#include <tui++/TextField.h>
#include <tui++/TextMetrics.h>

#include <chrono>
#include <memory>
#include <string>
#include <vector>

using namespace tui;

namespace tui::demo {

namespace {

std::shared_ptr<Panel> make_row(int gap = 2) {
  auto row = make_component<Panel>();
  row->set_layout(std::make_shared<FlowLayout>(FlowLayout::LEFT, gap, 0));
  return row;
}

class StatusBarPage final: public DemoPage {
public:
  std::string get_title() const override {
    return "Status bar";
  }

  std::vector<std::string> description() const override {
    return {
      "StatusBar: start, center and end slots, and the transient",
      "info/warning/error messages with the bar's own timeout.",
    };
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    return { };
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());

    auto intro = make_component<TextLine>(std::vector<std::string> {
        "StatusBar demo",
        "The start slot follows the field; the buttons post a message over the center",
        "slot. The bar's timer clears a message after three seconds; Clear removes it",
        "at once and the persistent center text returns.",
    });

    auto bar = make_component<StatusBar>();
    bar->set_text(StatusBar::Slot::START, "StatusBar demo");
    bar->set_text(StatusBar::Slot::CENTER, "center: steady");
    bar->set_text(StatusBar::Slot::END, "ready");

    auto controls = make_component<Panel>();
    controls->set_layout(std::make_shared<BoxLayout>(controls.get(), BoxLayout::Y));

    auto start_row = make_row(1);
    auto start_label = make_component<TextLine>(std::vector<std::string> { "Start slot:" });
    auto start_field = make_component<TextField>("StatusBar demo", 24);
    start_row->add(start_label);
    start_row->add(start_field);

    auto end_row = make_row();
    auto end_toggle = make_component<CheckBox>("Show end slot");
    end_toggle->set_selected(true);
    end_row->add(end_toggle);

    auto message_row = make_row();
    auto info = make_component<Button>("Info 3s");
    auto warn = make_component<Button>("Warning 3s");
    auto error = make_component<Button>("Error 3s");
    auto sticky = make_component<Button>("Sticky info");
    auto clear = make_component<Button>("Clear");
    message_row->add(info);
    message_row->add(warn);
    message_row->add(error);
    message_row->add(sticky);
    message_row->add(clear);

    controls->add(intro);
    controls->add(start_row);
    controls->add(end_row);
    controls->add(message_row);

    add(controls, BorderLayout::NORTH);
    add(bar, BorderLayout::SOUTH);

    auto weak_bar = std::weak_ptr<StatusBar> { bar };
    start_field->add_listener([weak_bar, start_field = start_field.get()](ChangeEvent &) {
      if (auto bar = weak_bar.lock()) {
        bar->set_text(StatusBar::Slot::START, start_field->get_text());
      }
    });
    end_toggle->add_listener([weak_bar, end_toggle = end_toggle.get()](ActionEvent &) {
      if (auto bar = weak_bar.lock()) {
        bar->set_text(StatusBar::Slot::END, end_toggle->is_selected() ? "ready" : "");
      }
    });

    auto post = [weak_bar](std::string text, StatusBar::Severity severity,
                           std::chrono::milliseconds timeout = StatusBar::DEFAULT_MESSAGE_TIMEOUT) {
      if (auto bar = weak_bar.lock()) {
        bar->set_message(text, severity, timeout);
      }
    };
    info->add_listener([post](ActionEvent &) {
      post("Saved: all changes are synced.", StatusBar::Severity::INFO);
    });
    warn->add_listener([post](ActionEvent &) {
      post("Warning: the scratch space is almost full.", StatusBar::Severity::WARN);
    });
    error->add_listener([post](ActionEvent &) {
      post("Error: the device did not respond.", StatusBar::Severity::ERROR);
    });
    sticky->add_listener([post](ActionEvent &) {
      post("Sticky info: press Clear when you are done.", StatusBar::Severity::INFO, std::chrono::milliseconds::zero());
    });
    clear->add_listener([weak_bar](ActionEvent &) {
      if (auto bar = weak_bar.lock()) {
        bar->clear_message();
      }
    });
  }


};

}

std::shared_ptr<DemoPage> make_status_bar_page() {
  return make_component<StatusBarPage>();
}

}
