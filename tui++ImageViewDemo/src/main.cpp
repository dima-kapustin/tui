// Shows one image in an ImageView. On the text backend the image is rendered
// as full-block cell art; on the sixel backend it is drawn at pixel
// resolution.
//
//   ImageViewDemo [text|sixel] [image]
//
// Without an image path the demo synthesizes a grid, so it runs anywhere.
// Arrows pan, `+`/`-` zoom, `0`/Home fit; `q`, Ctrl+Q and Escape quit.
#include <tui++/BorderLayout.h>
#include <tui++/Frame.h>
#include <tui++/Image.h>
#include <tui++/ImageView.h>

#include <tui++/event/KeyEvent.h>
#include <tui++/terminal/Terminal.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace tui;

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

int usage(char const *program) {
  std::fprintf(stderr,
               "usage: %s [text | sixel] [image]\n"
               "\n"
               "Image viewer for tui++:\n"
               "  text          cell-based escape-sequence terminal (the default)\n"
               "  sixel         pixel-based sixel terminal\n"
               "  image         a PNG/JPEG/BMP/... to show (default: a test grid)\n"
               "\n"
               "  arrows        pan\n"
               "  + / -         zoom in / out\n"
               "  0 / Home      fit the view\n"
               "  q             quit (Ctrl+Q and Escape also quit)\n",
               program);
  return 1;
}

}

int main(int argc, char *argv[]) {
  auto backend = std::string { "text" };
  auto image_path = std::string { };
  for (auto i = 1; i < argc; ++i) {
    auto arg = std::string_view { argv[i] };
    if (arg == "text" or arg == "sixel") {
      backend = arg;
    } else if (image_path.empty()) {
      image_path = arg;
    } else {
      return usage(argv[0]);
    }
  }

  auto image = image_path.empty() ? make_test_image() : Image::load(image_path);
  if (not image) {
    std::fprintf(stderr, "ImageViewDemo: cannot read '%s'\n", image_path.c_str());
    return 1;
  }

  terminal.set_type(backend);

  auto frame = make_component<Frame>();
  frame->add_listener([](WindowEvent &e) {
    if (e.id == WindowEvent::WINDOW_CLOSED) {
      terminal.shutdown();
    }
  });
  frame->set_size(screen.get_size());

  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());

  auto view = make_component<ImageView>();
  view->set_image(image);
  content->add(view, BorderLayout::CENTER);

  frame->add_listener([](KeyEvent &e) {
    if (e.id == KeyEvent::KEY_TYPED) {
      switch (e.get_key_char().get_code()) {
      case 'q':
        terminal.shutdown();
        break;
      default:
        break;
      }
    } else if (e.id == KeyEvent::KEY_PRESSED) {
      auto const ctrl = bool(e.modifiers & InputEvent::CTRL_DOWN);
      if (e.get_key_code() == KeyEvent::VK_ESCAPE or (e.get_key_code() == KeyEvent::VK_Q and ctrl)) {
        terminal.shutdown();
      }
    }
  });

  frame->set_visible(true);
  view->request_focus(FocusEvent::Cause::ACTIVATION);
  terminal.set_title("tui++ image view demo - " + backend);
  std::fprintf(stderr, "ImageViewDemo: arrows pan, +/- zoom, 0 fit, q quits\n");
  terminal.run_event_loop();
  return 0;
}
