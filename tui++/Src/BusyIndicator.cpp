#include <tui++/BusyIndicator.h>

#include <tui++/lookandfeel/BusyIndicatorUI.h>
#include <tui++/lookandfeel/LookAndFeel.h>

#include <algorithm>
#include <utility>

namespace tui {

BusyIndicator::BusyIndicator(std::string_view label, std::span<std::string_view const> frames) :
    label(label) {
  this->frames.reserve(frames.size());
  for (auto frame : frames) {
    this->frames.emplace_back(frame);
  }
  set_name("busy indicator");
}

void BusyIndicator::set_running(bool running) {
  if (this->running == running) {
    return;
  }
  this->running = running;
  if (running) {
    this->frame_index = 0;
    this->timer.set_period(this->frame_interval);
    this->timer.start();
  } else {
    this->timer.stop();
  }
  repaint();
}

void BusyIndicator::set_label(std::string_view label) {
  // The indicator paints one row; a line break becomes a space.
  auto value = std::string(label);
  for (auto &ch : value) {
    if (ch == '\r' or ch == '\n') {
      ch = ' ';
    }
  }
  if (this->label == value) {
    return;
  }
  this->label = std::move(value);
  revalidate();
  repaint();
}

void BusyIndicator::set_frame_interval(std::chrono::milliseconds interval) {
  this->frame_interval = std::max(std::chrono::milliseconds::zero(), interval);
  this->timer.set_period(this->frame_interval);
  if (this->running) {
    // Apply the new period now instead of after the old one has elapsed.
    this->timer.start();
  }
}

std::shared_ptr<laf::ComponentUI> BusyIndicator::create_ui() {
  return laf::LookAndFeel::create_ui(this);
}

void BusyIndicator::tick() {
  if (not this->running or this->frames.empty()) {
    return;
  }
  this->frame_index = (this->frame_index + 1) % this->frames.size();
  repaint();
}

}
