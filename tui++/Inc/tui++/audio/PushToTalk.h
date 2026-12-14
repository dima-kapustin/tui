#pragma once

#include <tui++/KeyStroke.h>

#include <chrono>
#include <functional>
#include <memory>

namespace tui {

class Window;
class Event;
class Timer;

// Holds a configured key to emit press and release. While attached, the
// configured stroke is reserved: matching presses and typed repeats are
// consumed before the focused text input sees them, so the key works with the
// input focused and never types into it. F9 is bound by default.
//
//   - attach() is idempotent, holds the window weakly and adds a screen key
//     listener; detach() removes it and cancels a held gesture. The stroke is
//     reserved only while attached.
//   - The first press emits on_pressed once; repeats refresh the hold and do
//     not fire again. A release event ends the gesture with on_released.
//     Terminals that report no release (classic conhost, most POSIX terminals)
//     fall back to a repeat gap of Options::release_timeout after the last
//     press; exact-release platforms end immediately.
//   - Focus loss, terminal focus loss, window hide and detach cancel a held
//     gesture with on_cancel. Each press ends with exactly one of on_released
//     or on_cancel.
//   - Callbacks run on the event-dispatch thread.
class PushToTalk {
public:
	struct Options {
		KeyStroke stroke{KeyEvent::VK_F9, InputEvent::NO_MODIFIERS};
		// Long enough to outlast the initial key-repeat delay on terminals that
		// report only repeats and no release.
		EventClock::duration release_timeout{std::chrono::milliseconds{1500}};
	};

	PushToTalk();
	explicit PushToTalk(Options options);
	~PushToTalk();

	PushToTalk(PushToTalk const &) = delete;
	PushToTalk &operator=(PushToTalk const &) = delete;

	void attach(std::shared_ptr<Window> const &window);
	void detach();
	bool is_attached() const;
	bool is_pressed() const;

	void set_on_pressed(std::function<void()> on_pressed);
	void set_on_released(std::function<void()> on_released);
	void set_on_cancel(std::function<void()> on_cancel);

	// Checks the fallback release and focus loss; the internal timer calls it
	// while held, and tests drive it with an explicit time.
	void poll(EventClock::time_point now = EventClock::now());

private:
	struct Listener;
	void process_key(Event &e);
	void finish(bool released);

	Options options;
	std::weak_ptr<Window> window;
	std::shared_ptr<Listener> listener; // non-null while attached
	std::unique_ptr<Timer> timer;
	EventClock::time_point last_press{};
	bool held = false;
	std::function<void()> on_pressed_callback;
	std::function<void()> on_released_callback;
	std::function<void()> on_cancel_callback;

	friend struct Listener;
};

} // namespace tui
