#include <tui++/StatusBar.h>

#include <tui++/lookandfeel/LookAndFeel.h>
#include <tui++/lookandfeel/StatusBarUI.h>

#include <utility>

namespace tui {

namespace {

// The bar paints one row: every control character that would break or shift
// it becomes a space.
std::string fold_single_line(std::string_view text) {
  auto value = std::string(text);
  for (auto &ch : value) {
    if (ch == '\r' or ch == '\n' or ch == '\t') {
      ch = ' ';
    }
  }
  return value;
}

}

StatusBar::StatusBar() {
  set_name("status bar");
}

void StatusBar::set_text(Slot slot, std::string_view text) {
  auto value = fold_single_line(text);
  auto &target = slot_text(slot);
  if (target == value) {
    return;
  }
  target = std::move(value);
  revalidate();
  repaint();
}

std::string const& StatusBar::get_text(Slot slot) const {
  return slot_text(slot);
}

void StatusBar::set_message(std::string_view text, Severity severity, std::chrono::milliseconds timeout) {
  if (text.empty()) {
    clear_message();
    return;
  }
  this->message = fold_single_line(text);
  this->severity = severity;
  if (timeout > std::chrono::milliseconds::zero()) {
    this->message_timer.set_period(timeout);
    this->message_timer.start();
  } else {
    this->message_timer.stop();
  }
  revalidate();
  repaint();
}

void StatusBar::clear_message() {
  this->message_timer.stop();
  if (this->message.empty()) {
    return;
  }
  this->message.clear();
  revalidate();
  repaint();
}

std::shared_ptr<laf::ComponentUI> StatusBar::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

}
