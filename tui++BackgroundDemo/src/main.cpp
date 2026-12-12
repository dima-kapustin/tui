// Shows a component background image: the frame's content panel is painted
// with a picture, and ordinary widgets draw over it.
//
//   BackgroundDemo [text|sixel] [image]
//
// Without an image path the demo synthesizes a gradient, so it runs anywhere.
// `f` cycles FILL/FIT/STRETCH; `q`, Ctrl+Q and Escape quit.
#include <tui++/BorderLayout.h>
#include <tui++/Button.h>
#include <tui++/Frame.h>
#include <tui++/Graphics.h>
#include <tui++/Image.h>
#include <tui++/Panel.h>
#include <tui++/TextMetrics.h>
#include <tui++/ToggleButton.h>

#include <tui++/event/ActionEvent.h>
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
      auto *pixel = pixels.data() + (std::size_t(y) * TEST_WIDTH + x) * 4;
      pixel[0] = uint8_t(255 * (0.5 + 0.5 * std::sin(u * 6.283 + v * 2)));
      pixel[1] = uint8_t(255 * (0.5 + 0.5 * std::sin(u * 3.141 + v * 6.283 + 2)));
      pixel[2] = uint8_t(255 * u);
      pixel[3] = 255;
    }
  }
  return Image::from_rgba(TEST_WIDTH, TEST_HEIGHT, std::move(pixels));
}

const char *scale_name(ImageScale scale) {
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

int usage(char const *program) {
  std::fprintf(stderr,
               "usage: %s [text | sixel] [image]\n"
               "\n"
               "Background demo for tui++. Paints the content panel's face with an\n"
               "image and puts ordinary widgets over it:\n"
               "  text          cell-based escape-sequence terminal (the default)\n"
               "  sixel         pixel-based sixel terminal\n"
               "  image         a PNG/JPEG/BMP/... to show (default: a gradient)\n"
               "\n"
               "  f             cycle FILL / FIT / STRETCH\n"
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
    std::fprintf(stderr, "BackgroundDemo: cannot read '%s'\n", image_path.c_str());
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
  content->set_background_image(image);
  content->set_background_image_scale(ImageScale::FILL);

  auto one = make_component<Button>("One");
  auto two = make_component<ToggleButton>("Two");
  auto three = make_component<Button>("Three");
  auto controls = make_component<Panel>();
  controls->add(one);
  controls->add(two);
  controls->add(three);

  auto status = make_component<StatusLine>();
  auto const line_height = screen.get_text_metrics() ? screen.get_text_metrics()->get_line_height() : 1;
  status->set_preferred_size(Dimension { 1, line_height });
  auto scale = std::make_shared<ImageScale>(ImageScale::FILL);
  auto last_action = std::make_shared<std::string>("click One/Two/Three");
  auto update_status = [status, scale, last_action] {
    status->set_text(*last_action + "   f: scale " + scale_name(*scale) + "   q: quit");
  };
  update_status();

  // The buttons exist to show the image behind ordinary widgets; their click
  // also proves the hit test reaches through the transparent controls panel.
  auto add_click = [last_action, update_status](std::shared_ptr<AbstractButton> const &button, std::string name) {
    button->add_listener([last_action, update_status, name = std::move(name)](ActionEvent &) {
      *last_action = "clicked " + name;
      update_status();
    });
  };
  add_click(one, "One");
  add_click(two, "Two");
  add_click(three, "Three");

  content->add(controls, BorderLayout::CENTER);
  content->add(status, BorderLayout::SOUTH);

  frame->add_listener([content, scale, update_status](KeyEvent &e) {
    if (e.id == KeyEvent::KEY_TYPED) {
      switch (e.get_key_char().get_code()) {
      case 'f':
        *scale = *scale == ImageScale::FILL ? ImageScale::FIT : (*scale == ImageScale::FIT ? ImageScale::STRETCH : ImageScale::FILL);
        content->set_background_image_scale(*scale);
        update_status();
        content->repaint();
        break;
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
  terminal.set_title("tui++ background demo - " + backend);
  std::fprintf(stderr, "BackgroundDemo: f cycles FILL/FIT/STRETCH, q quits\n");
  terminal.run_event_loop();
  return 0;
}
