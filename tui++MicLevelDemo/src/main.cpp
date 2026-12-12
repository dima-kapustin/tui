// Shows the microphone level in a LevelBar and controls the capture gain with
// a Slider (the fader). The bar and the fader share their orientation.
//
//   MicLevelDemo [text|sixel] [--vertical]
//
// `v` switches both between horizontal and vertical, the fader sets the gain,
// and `q`, Ctrl+Q or Escape quit.
#include <tui++/BorderLayout.h>
#include <tui++/Frame.h>
#include <tui++/Slider.h>
#include <tui++/Timer.h>

#include <tui++/audio/LevelBar.h>
#include <tui++/audio/Microphone.h>

#include <tui++/event/KeyEvent.h>
#include <tui++/terminal/Terminal.h>

#include <chrono>
#include <cstdio>
#include <string>
#include <string_view>

using namespace tui;

namespace {

int usage(char const *program) {
  std::fprintf(
      stderr,
      "usage: %s [text | sixel] [--vertical]\n"
      "\n"
      "Microphone level meter for tui++:\n"
      "  text          cell-based escape-sequence terminal (the default)\n"
      "  sixel         pixel-based sixel terminal\n"
      "  --vertical    start with a vertical bar and fader\n"
      "\n"
      "  v             switch the bar and fader orientation\n"
      "  fader         microphone gain (0-200%%)\n"
      "  q             quit (Ctrl+Q and Escape also quit)\n",
      program);
  return 1;
}

}

int main(int argc, char *argv[]) {
  auto backend = std::string{"text"};
  auto vertical = false;
  for (auto i = 1; i < argc; ++i) {
    auto const arg = std::string_view{argv[i]};
    if (arg == "text" or arg == "sixel") {
      backend = arg;
    } else if (arg == "--vertical" or arg == "-v") {
      vertical = true;
    } else {
      return usage(argv[0]);
    }
  }

  terminal.set_type(backend);

  auto microphone = std::make_shared<Microphone>();
  if (not microphone->open() or not microphone->start()) {
    std::fprintf(stderr, "MicLevelDemo: %s\n",
                 microphone->get_error().c_str());
    return 1;
  }

  auto frame = make_component<Frame>();
  frame->add_listener([](WindowEvent &e) {
    if (e.id == WindowEvent::WINDOW_CLOSED) {
      terminal.shutdown();
    }
  });
  frame->set_size(screen.get_size());

  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());

  auto orientation =
      vertical ? Orientation::VERTICAL : Orientation::HORIZONTAL;
  auto bar = make_component<LevelBar>(orientation);
  auto fader = make_component<Slider>(0, 200);
  fader->set_value(100);
  fader->set_orientation(orientation);

  content->add(bar, BorderLayout::CENTER);
  content->add(fader, vertical ? BorderLayout::EAST : BorderLayout::SOUTH);

  auto update_title = [&] {
    terminal.set_title("tui++ mic level - gain " +
                       std::to_string(fader->get_value()) + "%");
  };
  fader->get_model()->add_listener([&](ChangeEvent &) {
    microphone->set_gain(fader->get_value() / 100.0);
    update_title();
  });
  microphone->set_gain(fader->get_value() / 100.0);

  auto timer = Timer(std::chrono::milliseconds(33),
                     [&] { bar->set_level(microphone->get_level()); });
  timer.start();

  frame->add_listener([&](KeyEvent &e) {
    if (e.id == KeyEvent::KEY_TYPED) {
      switch (e.get_key_char().get_code()) {
      case 'q':
        terminal.shutdown();
        break;
      case 'v': {
        auto const next =
            bar->get_orientation() == Orientation::HORIZONTAL
                ? Orientation::VERTICAL
                : Orientation::HORIZONTAL;
        content->remove(fader);
        bar->set_orientation(next);
        fader->set_orientation(next);
        content->add(fader, next == Orientation::VERTICAL
                                ? BorderLayout::EAST
                                : BorderLayout::SOUTH);
        fader->request_focus(FocusEvent::Cause::ACTIVATION);
        break;
      }
      default:
        break;
      }
    } else if (e.id == KeyEvent::KEY_PRESSED) {
      auto const ctrl = bool(e.modifiers & InputEvent::CTRL_DOWN);
      if (e.get_key_code() == KeyEvent::VK_ESCAPE or
          (e.get_key_code() == KeyEvent::VK_Q and ctrl)) {
        terminal.shutdown();
      }
    }
  });

  frame->set_visible(true);
  fader->request_focus(FocusEvent::Cause::ACTIVATION);
  update_title();
  std::fprintf(stderr, "MicLevelDemo: speak; v switches orientation, the "
                       "fader sets gain, q quits\n");
  terminal.run_event_loop();

  timer.stop();
  microphone->stop();
  microphone->close();
  return 0;
}
