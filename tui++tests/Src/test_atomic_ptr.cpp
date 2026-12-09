#include <tui++/util/atomic_ptr.h>

#include <atomic>
#include <cassert>
#include <memory>
#include <thread>

using namespace tui::util;

namespace {

template<typename Atomic>
void check_shared(Atomic &atomic) {
  auto first = std::make_shared<int>(1);
  auto second = std::make_shared<int>(2);

  assert(atomic.load() == nullptr);

  atomic = first;
  assert(atomic.load() == first);

  std::shared_ptr<int> loaded = atomic;
  assert(loaded == first);

  auto old = atomic.exchange(second);
  assert(old == first);
  assert(atomic.load() == second);

  atomic = nullptr;
  assert(atomic.load() == nullptr);
}

template<typename Atomic>
void check_weak(Atomic &atomic) {
  auto value = std::make_shared<int>(1);

  assert(atomic.load().expired());

  atomic = value;
  assert(atomic.load().lock() == value);

  std::weak_ptr<int> loaded = atomic;
  assert(loaded.lock() == value);

  atomic = std::weak_ptr<int> { };
  assert(atomic.load().expired());
}

void check_threads() {
  auto first = std::make_shared<int>(1);
  auto second = std::make_shared<int>(2);
  detail::mutex_atomic_ptr<std::shared_ptr<int>> atomic;
  // The reader must never observe the empty value the pointer starts with:
  // the test checks for torn reads, not the startup state.
  atomic = first;
  auto stop = std::atomic<bool> { false };

  auto writer = std::thread([&] {
    for (auto i = 0; i < 10000; ++i) {
      atomic = i % 2 == 0 ? first : second;
    }
    stop.store(true);
  });

  auto reader = std::thread([&] {
    while (not stop.load()) {
      auto value = atomic.load();
      assert(value == first or value == second);
    }
  });

  writer.join();
  reader.join();
}

}

void test_atomic_ptr() {
  {
    atomic_shared_ptr<int> atomic;
    check_shared(atomic);
  }
  {
    detail::mutex_atomic_ptr<std::shared_ptr<int>> atomic;
    check_shared(atomic);
  }
  {
    atomic_weak_ptr<int> atomic;
    check_weak(atomic);
  }
  {
    detail::mutex_atomic_ptr<std::weak_ptr<int>> atomic;
    check_weak(atomic);
  }
  check_threads();
}
