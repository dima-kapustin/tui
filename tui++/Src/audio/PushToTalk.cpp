#include <tui++/audio/PushToTalk.h>

#include <tui++/Component.h>
#include <tui++/Event.h>
#include <tui++/KeyboardFocusManager.h>
#include <tui++/Screen.h>
#include <tui++/Timer.h>
#include <tui++/Window.h>
#include <tui++/event/KeyEvent.h>

#include <chrono>
#include <utility>

namespace tui {

struct PushToTalk::Listener final : EventListener<Event> {
	PushToTalk *owner;

	explicit Listener(PushToTalk *owner) :
		owner(owner) {}

	void event_dispatched(Event &e) override {
		if (this->owner) {
			this->owner->process_key(e);
		}
	}
};

PushToTalk::PushToTalk() :
	PushToTalk(Options{}) {}

PushToTalk::PushToTalk(Options options) :
	options(std::move(options)) {}

PushToTalk::~PushToTalk() { detach(); }

void PushToTalk::attach(std::shared_ptr<Window> const &window) {
	if (this->listener and this->window.lock() == window) {
		return;
	}
	if (this->listener) {
		this->detach();
	}
	if (not window) {
		return;
	}
	this->window = window;
	this->listener = std::make_shared<Listener>(this);
	screen.add_listener(EventType::KEY, this->listener);
}

void PushToTalk::detach() {
	auto const was_held = this->held;
	this->held = false;
	if (this->timer) {
		this->timer->stop();
	}
	if (this->listener) {
		screen.remove_listener(this->listener);
		this->listener->owner = nullptr;
		this->listener.reset();
	}
	this->window.reset();
	if (was_held) {
		auto callback = this->on_cancel_callback;
		if (callback) {
			callback();
		}
	}
}

bool PushToTalk::is_attached() const { return this->listener != nullptr; }

bool PushToTalk::is_pressed() const { return this->held; }

void PushToTalk::set_on_pressed(std::function<void()> on_pressed) {
	this->on_pressed_callback = std::move(on_pressed);
}

void PushToTalk::set_on_released(std::function<void()> on_released) {
	this->on_released_callback = std::move(on_released);
}

void PushToTalk::set_on_cancel(std::function<void()> on_cancel) {
	this->on_cancel_callback = std::move(on_cancel);
}

void PushToTalk::poll(EventClock::time_point now) {
	if (not this->held) {
		return;
	}
	auto window = this->window.lock();
	if (not window or not window->is_showing() or
		not screen.is_terminal_focused() or
		KeyboardFocusManager::single->get_focused_window() != window) {
		this->finish(false);
		return;
	}
	if (now - this->last_press >= this->options.release_timeout) {
		this->finish(true);
	}
}

void PushToTalk::process_key(Event &e) {
	if (e.id != KeyEvent::KEY_PRESSED and e.id != KeyEvent::KEY_TYPED and
		e.id != KeyEvent::KEY_RELEASED) {
		return;
	}
	auto window = this->window.lock();
	if (not window) {
		return;
	}
	auto source = std::dynamic_pointer_cast<Component>(e.source);
	if (not source or source->get_containing_window() != window) {
		return;
	}
	auto &key = static_cast<KeyEvent &>(e);
	if (KeyStroke{key} != this->options.stroke) {
		return;
	}
	if (e.id == KeyEvent::KEY_RELEASED) {
		e.consume();
		if (this->held) {
			this->finish(true);
		}
		return;
	}
	if (this->held) {
		this->last_press = key.when;
		e.consume();
		return;
	}
	this->held = true;
	this->last_press = key.when;
	e.consume();
	if (not this->timer) {
		this->timer = std::make_unique<Timer>(std::chrono::milliseconds{50},
											  [this] { this->poll(); });
	}
	this->timer->start();
	auto callback = this->on_pressed_callback;
	if (callback) {
		callback();
	}
}

void PushToTalk::finish(bool released) {
	if (not this->held) {
		return;
	}
	this->held = false;
	if (this->timer) {
		this->timer->stop();
	}
	auto callback =
		released ? this->on_released_callback : this->on_cancel_callback;
	if (callback) {
		callback();
	}
}

} // namespace tui
