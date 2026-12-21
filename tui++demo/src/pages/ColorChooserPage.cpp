// The color-chooser page: the picker pane embedded in the page, with the
// Color menu opening its dialog and popup hosts. The status line follows the
// picked color and the last accepted value.

#include "../DemoPage.h"
#include "../MenuUtil.h"
#include "../TextLine.h"
#include "Pages.h"

#include <tui++/BorderLayout.h>
#include <tui++/ColorChooser.h>
#include <tui++/Menu.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>

#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

using namespace tui;

namespace tui::demo {

namespace {

std::string describe_color(Color const &color) {
  char text[64];
  std::snprintf(text, sizeof text, "#%02X%02X%02X  r=%d g=%d b=%d", unsigned(color.red()), unsigned(color.green()), unsigned(color.blue()),
                int(color.red()), int(color.green()), int(color.blue()));
  return text;
}

class ColorChooserPage final: public DemoPage {
public:
  std::string get_title() const override {
    return "Color chooser";
  }

  std::vector<std::string> description() const override {
    return {
      "ColorChooser: the embedded pane with a preview, hex and RGB fields,",
      "sliders, scalable palettes and a draggable true-color plane.",
    };
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    auto menu = make_component<Menu>("Color");
    menu->set_mnemonic('C');
    add_item(menu, "Dialog...", 'D', [this] {
      auto frame = this->get_frame();
      if (not frame or not this->chooser) {
        return;
      }
      if (auto picked = ColorChooser::show_dialog(frame, "Color chooser", this->chooser->get_color())) {
        this->chooser->set_color(*picked);
        this->report("dialog: ");
      }
    });
    add_item(menu, "Popup...", 'P', [this] {
      if (not this->chooser) {
        return;
      }
      auto origin = this->chooser->get_location_on_screen();
      if (auto picked = ColorChooser::show_popup(this->chooser, Point { origin.x + 2, origin.y + 2 }, this->chooser->get_color())) {
        this->chooser->set_color(*picked);
        this->report("popup: ");
      }
    });
    add_item(menu, "Reset", 'R', [this] {
      if (this->chooser) {
        this->chooser->set_color(Color { 0x56, 0x94, 0x9F });
        this->report("reset: ");
      }
    });
    return { menu };
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());

    this->chooser = make_component<ColorChooser>();
    this->chooser->set_color(Color { 0x56, 0x94, 0x9F });

    this->status = make_component<TextLine>();
    auto weak_chooser = std::weak_ptr<ColorChooser> { this->chooser };
    auto weak_status = std::weak_ptr<TextLine> { this->status };
    this->chooser->add_listener([weak_chooser, weak_status](ChangeEvent &) {
      auto chooser = weak_chooser.lock();
      auto status = weak_status.lock();
      if (chooser and status) {
        status->set_text("color " + describe_color(chooser->get_color()));
      }
    });
    this->chooser->add_listener([weak_chooser, weak_status](ActionEvent &) {
      auto chooser = weak_chooser.lock();
      auto status = weak_status.lock();
      if (chooser and status) {
        status->set_text("accepted " + describe_color(chooser->get_color()));
      }
    });

    add(this->chooser, BorderLayout::CENTER);
    add(this->status, BorderLayout::SOUTH);
    this->report("color ");
  }

private:
  void report(std::string_view prefix) {
    if (this->chooser and this->status) {
      this->status->set_text(std::string(prefix) + describe_color(this->chooser->get_color()));
    }
  }

  std::shared_ptr<ColorChooser> chooser;
  std::shared_ptr<TextLine> status;
};

}

std::shared_ptr<DemoPage> make_color_chooser_page() {
  return make_component<ColorChooserPage>();
}

}
