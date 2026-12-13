#include <tui++/EventQueue.h>

#include <algorithm>
#include <condition_variable>
#include <list>
#include <mutex>
#include <utility>

namespace tui {

struct EventQueue::Impl {
  mutable std::mutex mutex;
  std::list<std::shared_ptr<Event>> queue;
  std::condition_variable queue_cv;
};

EventQueue::EventQueue() :
    impl(std::make_unique<Impl>()) {
}

EventQueue::~EventQueue() = default;

void EventQueue::push(const std::shared_ptr<Event> &event) {
  std::unique_lock lock(this->impl->mutex);
  this->impl->queue.emplace_back(event);
  lock.unlock();
  this->impl->queue_cv.notify_one();
}

std::shared_ptr<Event> EventQueue::pop() {
  std::unique_lock lock(this->impl->mutex);
  this->impl->queue_cv.wait(lock, [this] {
    return not this->impl->queue.empty();
  });
  auto event = std::move(this->impl->queue.front());
  this->impl->queue.pop_front();
  set_current_event(event);
  return event;
}

std::shared_ptr<Event> EventQueue::pop(const std::chrono::milliseconds &timeout) {
  std::unique_lock lock(this->impl->mutex);
  if (this->impl->queue.empty() and not this->impl->queue_cv.wait_for(lock, timeout, [this] {
    return not this->impl->queue.empty();
  })) {
    return {};
  }
  auto event = std::move(this->impl->queue.front());
  this->impl->queue.pop_front();
  set_current_event(event);
  return event;
}

bool EventQueue::empty() const {
  return this->impl->queue.empty();
}

void EventQueue::set_current_event(std::shared_ptr<Event> const &event) {
  this->current_event = event;
  this->most_recent_event_time = std::max(this->most_recent_event_time.load(), event->when);
  if (auto key_event = std::dynamic_pointer_cast<KeyEvent>(event)) {
    this->most_recent_key_event_time = event->when;
  }
}

}
