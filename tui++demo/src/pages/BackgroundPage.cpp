// The background page: the page's own face is painted with a picture and
// ordinary widgets draw over it. Without a file it synthesizes a gradient.
// File > Open loads an image; `f` cycles FILL/FIT/STRETCH; View > Scale
// offers the same three choices.

#include "../DemoPage.h"
#include "../MenuUtil.h"
#include "Pages.h"

#include <tui++/BorderLayout.h>
#include <tui++/Button.h>
#include <tui++/ButtonGroup.h>
#include <tui++/Graphics.h>
#include <tui++/Image.h>
#include <tui++/Menu.h>
#include <tui++/Panel.h>
#include <tui++/TextMetrics.h>
#include <tui++/ToggleButton.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/KeyEvent.h>

#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace tui;

namespace tui::demo {

namespace {

constexpr auto TEST_WIDTH = 800;
constexpr auto TEST_HEIGHT = 600;

std::shared_ptr<Image> make_test_image() {
  auto pixels = std::vector<uint8_t>(std::size_t(TEST_WIDTH) * TEST_HEIGHT * 4);
  for (auto y = 0; y < TEST_HEIGHT; ++y) {
    for (auto x = 0; x < TEST_WIDTH; ++x) {
      auto const u = double(x) / TEST_WIDTH;
      auto const v = double(y) / TEST_HEIGHT;
      auto *pixel = pixels.data() + (std::size_t(y) * TEST_WIDTH + x) * 4;
      pixel[0] = uint8_t(255 * (0.5 + 0.5 * std::sin(u * 6.283 + v * 2)));
      pixel[1] = uint8_t(255 * (0.5 + 0.5 * std::sin(u * 3.141 + v * 6.283 + 2)));
      pixel[2] = uint8_t(255 * u);
      pixel[3] = 255;
    }
  }
  return Image::from_rgba(TEST_WIDTH, TEST_HEIGHT, std::move(pixels));
}

char const *scale_name(ImageScale scale) {
  switch (scale) {
  case ImageScale::FIT:
    return "FIT";
  case ImageScale::STRETCH:
    return "STRETCH";
  default:
    return "FILL";
  }
}

// A transparent one-line panel over the background image.
class StatusLine: public Panel {
  std::string text;

public:
  void set_text(std::string value) {
    if (this->text != value) {
      this->text = std::move(value);
      repaint();
    }
  }

  void paint(Graphics &g) override {
    g.draw_string(this->text, 0, 0);
  }
};

class BackgroundPage final: public DemoPage {
public:
  std::string get_title() const override {
    return "Background";
  }

  std::vector<std::string> description() const override {
    return {
      "A component face painted with an image, ordinary widgets over it.",
      "File > Open loads a picture; `f` or View > Scale cycles FILL/FIT/STRETCH.",
    };
  }

  std::optional<OpenRequest> get_open_request() const override {
    return OpenRequest { "Open image", "Image files", { "png", "jpg", "jpeg", "bmp", "gif", "tga" } };
  }

  void open_file(std::filesystem::path const &path) override {
    auto loaded = Image::load(path.string());
    if (not loaded) {
      this->last_action = "cannot read " + path.string();
      update_status();
      return;
    }
    this->image = std::move(loaded);
    this->last_action = "opened " + path.filename().string();
    apply_image();
    update_status();
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    auto view = make_component<Menu>("View");
    view->set_mnemonic('V');
    auto group = std::make_shared<ButtonGroup>();
    add_radio_item(view, group, "Fill", 'F', this->scale == ImageScale::FILL, [this] {
      set_scale(ImageScale::FILL);
    });
    add_radio_item(view, group, "Fit", 'i', this->scale == ImageScale::FIT, [this] {
      set_scale(ImageScale::FIT);
    });
    add_radio_item(view, group, "Stretch", 'S', this->scale == ImageScale::STRETCH, [this] {
      set_scale(ImageScale::STRETCH);
    });
    this->scale_group = std::move(group);
    return { view };
  }

  bool handle_key(KeyEvent &e) override {
    if (e.id == KeyEvent::KEY_TYPED and e.get_key_char().get_code() == 'f') {
      set_scale(this->scale == ImageScale::FILL ? ImageScale::FIT
               : this->scale == ImageScale::FIT ? ImageScale::STRETCH
                                                : ImageScale::FILL);
      return true;
    }
    return false;
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());
    if (not this->image) {
      this->image = make_test_image();
    }
    apply_image();

    auto one = make_component<Button>("One");
    auto two = make_component<ToggleButton>("Two");
    auto three = make_component<Button>("Three");
    auto controls = make_component<Panel>();
    controls->add(one);
    controls->add(two);
    controls->add(three);

    this->status = make_component<StatusLine>();
    add(controls, BorderLayout::CENTER);
    add(this->status, BorderLayout::SOUTH);
    apply_metric_sizes();
    update_status();

    auto add_click = [this](std::shared_ptr<AbstractButton> const &button, std::string name) {
      button->add_listener([this, name = std::move(name)](ActionEvent &) {
        this->last_action = "clicked " + name;
        update_status();
      });
    };
    add_click(one, "One");
    add_click(two, "Two");
    add_click(three, "Three");
  }

  void apply_backend() override {
    apply_metric_sizes();
    apply_image();
    update_status();
  }

private:
  void set_scale(ImageScale scale) {
    this->scale = scale;
    apply_image();
    update_status();
  }

  void apply_image() {
    set_background_image(this->image);
    set_background_image_scale(this->scale);
    repaint();
  }

  void apply_metric_sizes() {
    if (this->status) {
      auto metrics = screen.get_text_metrics();
      auto line = metrics ? metrics->get_line_height() : 1;
      this->status->set_preferred_size(Dimension { 1, line });
    }
  }

  void update_status() {
    if (this->status) {
      this->status->set_text(this->last_action + "   f: scale " + scale_name(this->scale));
    }
    repaint();
  }

  std::shared_ptr<Image> image;
  ImageScale scale = ImageScale::FILL;
  std::shared_ptr<StatusLine> status;
  std::shared_ptr<ButtonGroup> scale_group;
  std::string last_action = "click One/Two/Three";
};

}

std::shared_ptr<DemoPage> make_background_page() {
  return make_component<BackgroundPage>();
}

}
