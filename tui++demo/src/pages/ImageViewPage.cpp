// The image-view page: one image scaled to fit its bounds, drawn as block art
// on the text backend and at pixel resolution on sixel. File > Open loads a
// picture; arrows pan, +/- zoom, 0 fits.

#include "../DemoPage.h"
#include "../TextLine.h"
#include "Pages.h"

#include <tui++/BorderLayout.h>
#include <tui++/Image.h>
#include <tui++/ImageView.h>
#include <tui++/TextMetrics.h>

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
      auto const grid = (x / 64 + y / 64) % 2 == 0;
      auto *pixel = pixels.data() + (std::size_t(y) * TEST_WIDTH + x) * 4;
      pixel[0] = uint8_t(255 * (grid ? u : 0.5 + 0.5 * std::sin(u * 6.283)));
      pixel[1] = uint8_t(255 * (grid ? 0.5 + 0.5 * std::sin(v * 6.283) : v));
      pixel[2] = uint8_t(255 * (x % 64 < 2 or y % 64 < 2 ? 1.0 : u * v));
      pixel[3] = 255;
    }
  }
  return Image::from_rgba(TEST_WIDTH, TEST_HEIGHT, std::move(pixels));
}

class ImageViewPage final: public DemoPage {
public:
  std::string get_title() const override {
    return "Image view";
  }

  std::vector<std::string> description() const override {
    return {
      "ImageView: one image scaled to fit, block art on text and pixels on",
      "sixel. File > Open loads a picture; arrows pan, +/- zoom, 0 fits.",
    };
  }

  std::optional<OpenRequest> get_open_request() const override {
    return OpenRequest { "Open image", "Image files", { "png", "jpg", "jpeg", "bmp", "gif", "tga" } };
  }

  void open_file(std::filesystem::path const &path) override {
    auto loaded = Image::load(path.string());
    if (not loaded) {
      if (this->status) {
        this->status->set_text("cannot read " + path.string());
      }
      return;
    }
    this->view->set_image(loaded);
    if (this->status) {
      this->status->set_text(path.string());
    }
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    return { };
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());
    this->view = make_component<ImageView>();
    this->view->set_name("image view");
    this->view->set_image(make_test_image());
    add(this->view, BorderLayout::CENTER);

    this->status = make_component<TextLine>(std::vector<std::string> { "a synthesized test grid" });
    add(this->status, BorderLayout::SOUTH);
    apply_metric_sizes();
  }

  void apply_backend() override {
    apply_metric_sizes();
  }

private:
  void apply_metric_sizes() {
    if (this->status) {
      auto metrics = screen.get_text_metrics();
      this->status->set_preferred_size(Dimension { 0, metrics ? metrics->get_line_height() : 1 });
    }
  }

  std::shared_ptr<ImageView> view;
  std::shared_ptr<TextLine> status;
};

}

std::shared_ptr<DemoPage> make_image_view_page() {
  return make_component<ImageViewPage>();
}

}
