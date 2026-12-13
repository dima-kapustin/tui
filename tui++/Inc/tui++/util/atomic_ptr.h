#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <utility>

namespace tui::util {

namespace detail {

// The mutex-backed replacement for the P0718 atomics, which libc++ lacks
// (std::atomic<std::shared_ptr<T>> falls into the primary template there and
// requires a trivially copyable type).
//
// The interface is the subset the toolkit uses:
//   - conversion to the pointer, or load(), for reads;
//   - assignment for stores;
//   - exchange for a swap.
template<typename Pointer>
class mutex_atomic_ptr {
  mutable std::mutex mutex;
  Pointer value;

public:
  mutex_atomic_ptr() = default;

  mutex_atomic_ptr(Pointer pointer) :
      value(std::move(pointer)) {
  }

  Pointer load() const {
    std::scoped_lock lock(this->mutex);
    return this->value;
  }

  operator Pointer() const {
    return this->load();
  }

  // The old pointer dies in `desired` after the lock is released, so a
  // destructor that calls back in does not deadlock.
  void operator=(Pointer desired) {
    std::scoped_lock lock(this->mutex);
    this->value.swap(desired);
  }

  Pointer exchange(Pointer desired) {
    std::scoped_lock lock(this->mutex);
    return std::exchange(this->value, std::move(desired));
  }
};

}

#if defined(__cpp_lib_atomic_shared_ptr) and __cpp_lib_atomic_shared_ptr >= 201711L
template<typename Pointer>
using atomic_ptr = std::atomic<Pointer>;
#else
template<typename Pointer>
using atomic_ptr = detail::mutex_atomic_ptr<Pointer>;
#endif

template<typename T>
using atomic_shared_ptr = atomic_ptr<std::shared_ptr<T>>;

template<typename T>
using atomic_weak_ptr = atomic_ptr<std::weak_ptr<T>>;

}
