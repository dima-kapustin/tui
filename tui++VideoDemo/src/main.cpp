// Plays a video file into an ImageView. The decoder runs on a worker thread;
// the view shows the latest frame as block art on the text backend or at pixel
// resolution on the sixel backend. When the build has TUI_ENABLE_AUDIO and the
// file carries an audio track, the sound plays in sync with the picture.
//
//   VideoDemo [text|sixel] [--loop] file.mp4
//
// Space pauses, Left/Right seek 5 seconds, Up/Down pan, +/- zoom, 0 fits,
// `l` toggles looping; `q`, Ctrl+Q and Escape quit.
#include <tui++/BorderLayout.h>
#include <tui++/Frame.h>
#include <tui++/video/VideoView.h>

#include <tui++/event/KeyEvent.h>
#include <tui++/terminal/Terminal.h>

#include <cstdio>
#include <string>
#include <string_view>

using namespace tui;

namespace {

int usage(char const *program) {
  std::fprintf(stderr,
               "usage: %s [text | sixel] [--loop] file\n"
               "\n"
               "Video player for tui++ (FFmpeg-backed):\n"
               "  text          cell-based escape-sequence terminal (the default)\n"
               "  sixel         pixel-based sixel terminal\n"
               "  --loop        restart at the end (same as pressing l)\n"
               "\n"
               "A file with an audio track plays its sound when the build has audio support.\n"
               "\n"
               "  space         pause / resume\n"
               "  left / right  seek 5 seconds back / forward\n"
               "  up / down     pan\n"
               "  + / -         zoom in / out\n"
               "  0 / Home      fit the view\n"
               "  l             toggle looping\n"
               "  q             quit (Ctrl+Q and Escape also quit)\n",
               program);
  return 1;
}

}

int main(int argc, char *argv[]) {
  auto backend = std::string { "text" };
  auto path = std::string { };
  auto looping = false;
  for (auto i = 1; i < argc; ++i) {
    auto arg = std::string_view { argv[i] };
    if (arg == "text" or arg == "sixel") {
      backend = arg;
    } else if (arg == "--loop" or arg == "-l") {
      looping = true;
    } else if (path.empty()) {
      path = arg;
    } else {
      return usage(argv[0]);
    }
  }
  if (path.empty()) {
    return usage(argv[0]);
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

  auto video = make_component<VideoView>();
  content->add(video, BorderLayout::CENTER);

  // Open before showing the frame: a bad file then fails with a plain message
  // instead of an alternate screen flashing and closing.
  if (not video->open(path)) {
    std::fprintf(stderr, "VideoDemo: %s\n", video->get_error().c_str());
    return 1;
  }
  video->set_looping(looping);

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
  video->request_focus(FocusEvent::Cause::ACTIVATION);
  video->play();
  terminal.set_title("tui++ video demo - " + path);
  std::fprintf(stderr, "VideoDemo: space pause, left/right seek, l loop, q quits\n");
  terminal.run_event_loop();

  // Join the decoder before the screen and the terminal go away.
  video->close();
  return 0;
}
