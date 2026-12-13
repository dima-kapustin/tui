// Tests of PathField: completion's unique fill, the candidate popup, the
// extension filter, the Escape/Enter gestures and submitting the typed path.
// The cases run against temporary directories.

#include <tui++/BorderLayout.h>
#include <tui++/Frame.h>
#include <tui++/PathField.h>
#include <tui++/Screen.h>
#include <tui++/event/InvocationEvent.h>
#include <tui++/event/KeyEvent.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

using namespace tui;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

namespace {

namespace fs = std::filesystem;

struct TempDir {
  fs::path path;

  TempDir() {
    auto name = "tui++_path_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    this->path = fs::temp_directory_path() / name;
    std::error_code error;
    fs::remove_all(this->path, error);
    fs::create_directories(this->path / "alpha", error);
    fs::create_directories(this->path / "gamma", error);
    fs::create_directories(this->path / "box", error);
    fs::create_directories(this->path / "missing" / "deeper", error);
    fs::create_directories(this->path / "empty", error);
    std::FILE *file = nullptr;
    for (auto const &name : { "apple.txt", "banana.md", "beta.txt" }) {
      auto full = this->path / name;
      file = std::fopen(full.string().c_str(), "wb");
      if (file) {
        std::fputs("x", file);
        std::fclose(file);
      }
    }
  }

  ~TempDir() {
    std::error_code error;
    fs::remove_all(this->path, error);
  }
};

void drain() {
  auto &queue = screen.get_event_queue();
  for (auto i = 0; i < 2000; ++i) {
    auto event = queue.pop(std::chrono::milliseconds(2));
    if (not event) {
      return;
    }
    if (event->id == InvocationEvent::INVOCATION) {
      static_cast<InvocationEvent&>(*event).dispatch();
    }
  }
  CHECK(not "event queue did not drain");
}

void press(std::shared_ptr<Frame> const &frame, KeyEvent::KeyCode code) {
  drain();
  screen.post<KeyEvent>(frame, KeyEvent::KEY_PRESSED, code, InputEvent::NO_MODIFIERS);
  frame->dispatch_event(*screen.get_event_queue().pop());
  drain();
}

}

void test_PathField() {
  std::fprintf(stderr, "test_PathField: completion, filtering and submit\n");
  auto temp = TempDir { };

  auto frame = make_component<Frame>();
  frame->set_size({ 80, 10 });
  auto field = make_component<PathField>(30);
  frame->get_content_pane()->add(field, BorderLayout::NORTH);
  frame->set_visible(true);
  drain();
  field->request_focus(FocusEvent::Cause::ACTIVATION);
  drain();
  CHECK(field->is_focus_owner());

  // A prefix shared by several entries lists them in the popup.
  field->set_path(temp.path / "a");
  drain();
  CHECK(field->get_candidates().size() == 2); // alpha and apple.txt
  CHECK(field->is_completion_open());

  // Escape closes the popup and keeps the text.
  auto text_before = field->get_text();
  press(frame, KeyEvent::VK_ESCAPE);
  CHECK(not field->is_completion_open());
  CHECK(field->get_text() == text_before);

  // A unique file match fills the field and leaves the caret at the end.
  field->set_path(temp.path / "ban");
  drain();
  CHECK(field->get_text() == (temp.path / "banana.md").string());
  CHECK(field->get_caret_position() == field->get_text().size());
  CHECK(not field->is_completion_open());

  // A unique directory match gains its separator.
  field->set_path(temp.path / "gam");
  drain();
  auto gamma = (temp.path / "gamma").string();
  gamma.push_back(char(fs::path::preferred_separator));
  CHECK(field->get_text() == gamma);

  // The extension filter leaves directories reachable and drops other files.
  field->set_path({});
  field->set_extensions({ "txt" });
  field->set_path(temp.path / "b");
  drain();
  auto names = std::vector<std::string> { };
  for (auto const &candidate : field->get_candidates()) {
    names.push_back(candidate.filename().string());
  }
  CHECK(std::find(names.begin(), names.end(), "beta.txt") != names.end());
  CHECK(std::find(names.begin(), names.end(), "box") != names.end());
  CHECK(std::find(names.begin(), names.end(), "banana.md") == names.end());

  // A missing directory simply offers nothing.
  field->set_path(temp.path / "no-such-dir" / "x");
  drain();
  CHECK(field->get_candidates().empty());
  CHECK(not field->is_completion_open());

  // Enter submits the typed path when no popup owns the key.
  auto submitted = fs::path { };
  field->set_submit_handler([&submitted](fs::path const &path) {
    submitted = path;
  });
  field->set_path(temp.path / "apple.txt");
  drain();
  press(frame, KeyEvent::VK_ENTER);
  CHECK(submitted == temp.path / "apple.txt");

  frame->set_visible(false);
  drain();
  std::fprintf(stderr, "test_PathField: ok\n");
}
