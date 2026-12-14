// Exercises the held-key push-to-talk binding: press/repeat/release with a
// focused text field, the measured release fallback, cancel on focus loss and
// detach, and a printable stroke that never reaches the input.
#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/audio/PushToTalk.h>
#include <tui++/Screen.h>
#include <tui++/TextField.h>

#include <tui++/event/InvocationEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/terminal/Terminal.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>

using namespace tui;

#define CHECK(cond)                                                            \
	do {                                                                       \
		if (not(cond)) {                                                       \
			std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__,       \
						 #cond);                                               \
			std::abort();                                                      \
		}                                                                      \
	} while (0)

namespace {

void pump() {
	while (auto event = screen.get_event_queue().pop(
			   std::chrono::milliseconds::zero())) {
		if (event->id == InvocationEvent::INVOCATION) {
			static_cast<InvocationEvent &>(*event).dispatch();
		} else if (auto component =
					   std::dynamic_pointer_cast<Component>(event->source)) {
			component->dispatch_event(*event);
		}
	}
}

void drain() {
	while (screen.get_event_queue().pop(std::chrono::milliseconds::zero())) {
	}
}

auto dispatch_key(std::shared_ptr<Window> const &window, KeyEvent::Type type,
				  KeyEvent::KeyCode code, InputEvent::Modifiers modifiers,
				  EventClock::time_point when) -> bool {
	KeyEvent event{window, type, code, modifiers, when};
	window->dispatch_event(event);
	return event.consumed;
}

auto dispatch_typed(std::shared_ptr<Window> const &window, Char c,
					InputEvent::Modifiers modifiers,
					EventClock::time_point when) -> bool {
	KeyEvent event{window, c, modifiers, when};
	window->dispatch_event(event);
	return event.consumed;
}

auto dispatch_typed_release(std::shared_ptr<Window> const &window, Char c,
							InputEvent::Modifiers modifiers,
							EventClock::time_point when) -> bool {
	KeyEvent event{window, KeyEvent::KEY_RELEASED, c, modifiers, when};
	window->dispatch_event(event);
	return event.consumed;
}

struct Fixture {
	std::shared_ptr<Frame> frame;
	std::shared_ptr<TextField> field;

	Fixture() {
		frame = make_component<Frame>();
		frame->set_size(screen.get_size());
		field = make_component<TextField>("", 20);
		frame->add(field);
		frame->set_visible(true);
		pump();
		field->request_input_focus();
		pump();
	}

	~Fixture() {
		frame->set_visible(false);
		drain();
	}
};

} // namespace

void test_PushToTalk() {
	std::fprintf(
		stderr, "test_PushToTalk: held key, repeats, release, cancel and input "
				"focus\n");
	terminal.set_type("text");
	drain();

	// A held key works while the text field has the focus, repeats do not
	// retrigger, and a release ends the gesture once.
	{
		auto fixture = Fixture{};
		auto const &frame = fixture.frame;
		auto const &field = fixture.field;
		CHECK(field->is_focus_owner());
		auto const before = field->get_text();

		auto ptt = PushToTalk{};
		auto pressed = 0;
		auto released = 0;
		auto cancelled = 0;
		ptt.set_on_pressed([&] { ++pressed; });
		ptt.set_on_released([&] { ++released; });
		ptt.set_on_cancel([&] { ++cancelled; });
		ptt.attach(frame);
		ptt.attach(frame); // idempotent
		CHECK(ptt.is_attached());

		auto const t0 = EventClock::now();
		CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_F9,
						   InputEvent::NO_MODIFIERS, t0));
		CHECK(pressed == 1);
		CHECK(released == 0);
		CHECK(ptt.is_pressed());

		for (auto i = 1; i <= 3; ++i) {
			CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_F9,
							   InputEvent::NO_MODIFIERS,
							   t0 + std::chrono::milliseconds{40 * i}));
		}
		CHECK(pressed == 1);
		CHECK(field->get_text() == before);

		CHECK(dispatch_key(frame, KeyEvent::KEY_RELEASED, KeyEvent::VK_F9,
						   InputEvent::NO_MODIFIERS,
						   t0 + std::chrono::milliseconds{200}));
		CHECK(released == 1);
		CHECK(not ptt.is_pressed());
		CHECK(dispatch_key(frame, KeyEvent::KEY_RELEASED, KeyEvent::VK_F9,
						   InputEvent::NO_MODIFIERS,
						   t0 + std::chrono::milliseconds{240}));
		CHECK(released == 1);

		// With no release event, the repeat gap ends the hold.
		CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_F9,
						   InputEvent::NO_MODIFIERS, t0));
		CHECK(pressed == 2);
		ptt.poll(t0 + std::chrono::milliseconds{1499});
		CHECK(ptt.is_pressed());
		ptt.poll(t0 + std::chrono::milliseconds{1500});
		CHECK(not ptt.is_pressed());
		CHECK(released == 2);
		CHECK(cancelled == 0);

		// Losing the terminal focus cancels a held gesture.
		CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_F9,
						   InputEvent::NO_MODIFIERS, t0));
		CHECK(pressed == 3);
		terminal.new_terminal_focus_event(false);
		pump();
		ptt.poll(t0 + std::chrono::milliseconds{10});
		CHECK(cancelled == 1);
		CHECK(released == 2);
		CHECK(not ptt.is_pressed());
		terminal.new_terminal_focus_event(true);
		pump();

		// Detach cancels a held gesture and is idempotent.
		CHECK(dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_F9,
						   InputEvent::NO_MODIFIERS, t0));
		CHECK(pressed == 4);
		ptt.detach();
		CHECK(cancelled == 2);
		CHECK(not ptt.is_attached());
		ptt.detach();
		CHECK(cancelled == 2);
		CHECK(not dispatch_key(frame, KeyEvent::KEY_PRESSED, KeyEvent::VK_F9,
							   InputEvent::NO_MODIFIERS, t0));
		CHECK(pressed == 4);
		CHECK(field->get_text() == before);
	}

	// A printable stroke is consumed before the focused text field, so it
	// never types while the key is held or on its release.
	{
		auto fixture = Fixture{};
		auto const &frame = fixture.frame;
		auto const &field = fixture.field;
		CHECK(field->is_focus_owner());
		auto const before = field->get_text();

		auto options = PushToTalk::Options{};
		options.stroke = KeyStroke{'`'};
		auto ptt = PushToTalk{options};
		auto pressed = 0;
		auto released = 0;
		ptt.set_on_pressed([&] { ++pressed; });
		ptt.set_on_released([&] { ++released; });
		ptt.attach(frame);

		auto const t0 = EventClock::now();
		CHECK(dispatch_typed(frame, Char{'`'}, InputEvent::NO_MODIFIERS, t0));
		CHECK(pressed == 1);
		CHECK(field->get_text() == before);

		CHECK(dispatch_typed(frame, Char{'`'}, InputEvent::NO_MODIFIERS,
							 t0 + std::chrono::milliseconds{40}));
		CHECK(pressed == 1);
		CHECK(field->get_text() == before);

		CHECK(dispatch_typed_release(frame, Char{'`'}, InputEvent::NO_MODIFIERS,
									 t0 + std::chrono::milliseconds{80}));
		CHECK(released == 1);
		CHECK(not ptt.is_pressed());
		CHECK(field->get_text() == before);
	}

	// Moving the window focus to another window cancels too.
	{
		auto fixture = Fixture{};
		auto second = make_component<Frame>();
		second->set_size({40, 10});
		second->set_visible(true);
		pump();

		auto ptt = PushToTalk{};
		auto released = 0;
		auto cancelled = 0;
		ptt.set_on_released([&] { ++released; });
		ptt.set_on_cancel([&] { ++cancelled; });
		ptt.attach(fixture.frame);

		auto const t0 = EventClock::now();
		CHECK(dispatch_key(fixture.frame, KeyEvent::KEY_PRESSED,
						   KeyEvent::VK_F9, InputEvent::NO_MODIFIERS, t0));
		ptt.poll(t0 + std::chrono::milliseconds{1});
		CHECK(cancelled == 1);
		CHECK(released == 0);
		CHECK(not ptt.is_pressed());

		second->set_visible(false);
		pump();
	}

	std::fprintf(stderr, "test_PushToTalk: ok\n");
}
