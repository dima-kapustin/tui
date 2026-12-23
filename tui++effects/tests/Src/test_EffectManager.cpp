// Exercises EffectManager: plugin lookup (first match wins), target
// filtering, zero-duration effects, the timer-driven progression and
// completion, and cancel/replace/stop semantics.
#include <tui++/BorderLayout.h>
#include <tui++/Component.h>
#include <tui++/Frame.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/effects/EffectManager.h>
#include <tui++/event/InvocationEvent.h>
#include <tui++/terminal/Terminal.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

using namespace tui;
using namespace tui::effects;

#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    if (not(cond)) {                                                                                                   \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)

namespace {

class RecordingEffect final: public Effect {
public:
  struct Recorder {
    std::vector<double> progress;
    std::vector<std::size_t> target_counts;
    int completed = 0;
    int cancelled = 0;
  };

  explicit RecordingEffect(std::shared_ptr<Recorder> recorder) :
      recorder(std::move(recorder)) {
  }

  void apply(double progress) override {
    this->recorder->progress.push_back(progress);
  }

  void finish(bool completed) override {
    if (completed) {
      ++this->recorder->completed;
    } else {
      ++this->recorder->cancelled;
    }
  }

private:
  std::shared_ptr<Recorder> recorder;
};

class RecordingPlugin final: public EffectPlugin {
public:
  RecordingPlugin(std::shared_ptr<RecordingEffect::Recorder> recorder, std::string name) :
      recorder(std::move(recorder)), name(std::move(name)) {
  }

  bool handles(std::string_view name) const override {
    return name == this->name;
  }

  std::unique_ptr<Effect> create(EffectRequest const &request) const override {
    if (request.targets.empty()) {
      return nullptr;
    }
    this->recorder->target_counts.push_back(request.targets.size());
    return std::make_unique<RecordingEffect>(this->recorder);
  }

private:
  std::shared_ptr<RecordingEffect::Recorder> recorder;
  std::string name;
};

void drain_events() {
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
  std::abort();
}

}

void test_EffectManager() {
  std::fprintf(stderr, "test_EffectManager: plugins, targets, timing and cancellation\n");
  terminal.set_type("text");

  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());
  auto target = make_component<Panel>();
  content->add(target, BorderLayout::CENTER);
  frame->set_visible(true);
  drain_events();

  auto recorder = std::make_shared<RecordingEffect::Recorder>();
  auto other = std::make_shared<RecordingEffect::Recorder>();
  EffectManager manager;
  manager.add_plugin(std::make_shared<RecordingPlugin>(recorder, "record"));
  manager.add_plugin(std::make_shared<RecordingPlugin>(other, "record"));
  CHECK(not manager.is_running());

  auto request = [&](std::string name, std::chrono::milliseconds duration) {
    EffectRequest result;
    result.effect = std::move(name);
    result.targets.push_back(target);
    result.duration = duration;
    return result;
  };

  // Unknown effect names and non-showing targets are refused.
  CHECK(not manager.run(request("missing", std::chrono::milliseconds { 100 })));
  auto hidden = make_component<Panel>();
  auto hidden_request = request("record", std::chrono::milliseconds { 0 });
  hidden_request.targets.push_back(hidden);
  CHECK(manager.run(hidden_request));
  CHECK(recorder->target_counts.back() == 1);
  hidden_request.targets.erase(hidden_request.targets.end() - 1);
  auto alone_hidden = EffectRequest { };
  alone_hidden.effect = "record";
  alone_hidden.targets.push_back(hidden);
  CHECK(not manager.run(alone_hidden));

  // The first registered plugin owns the name; a zero duration applies 0 and
  // 1 and finishes at once.
  CHECK(recorder->progress.size() == 2);
  CHECK(recorder->progress[0] == 0.0);
  CHECK(recorder->progress[1] == 1.0);
  CHECK(recorder->completed == 1);
  CHECK(recorder->cancelled == 0);
  CHECK(other->progress.empty());
  CHECK(not manager.is_running());

  // A timed effect is driven by the screen's timer: it starts at progress 0
  // and completes when the duration has elapsed.
  recorder->progress.clear();
  recorder->completed = 0;
  CHECK(manager.run(request("record", std::chrono::milliseconds { 60 })));
  CHECK(manager.is_running());
  CHECK(manager.is_running(target.get()));
  CHECK(recorder->progress.size() == 1 and recorder->progress.front() == 0.0);

  std::this_thread::sleep_for(std::chrono::milliseconds { 120 });
  screen.run_pending_timers();
  CHECK(not manager.is_running());
  CHECK(not manager.is_running(target.get()));
  CHECK(recorder->completed == 1);
  CHECK(recorder->progress.back() == 1.0);
  CHECK(recorder->progress.size() >= 2);

  // A new effect on the same target cancels the running one; stop() cancels
  // what is left.
  recorder->progress.clear();
  recorder->completed = 0;
  recorder->cancelled = 0;
  CHECK(manager.run(request("record", std::chrono::seconds { 10 })));
  CHECK(recorder->progress.size() == 1);
  CHECK(manager.run(request("record", std::chrono::seconds { 10 })));
  CHECK(recorder->cancelled == 1);
  CHECK(recorder->progress.size() == 2);
  CHECK(manager.is_running(target.get()));

  auto child = make_component<Panel>();
  target->add(child);
  auto second = request("record", std::chrono::seconds { 10 });
  second.targets = { target, child };
  CHECK(manager.run(second));
  CHECK(recorder->cancelled == 2);
  manager.stop(target.get());
  CHECK(recorder->cancelled == 3);
  CHECK(not manager.is_running());

  // stop_all() cancels everything still running.
  auto first_child = request("record", std::chrono::seconds { 10 });
  first_child.targets = { target };
  auto second_child = request("record", std::chrono::seconds { 10 });
  second_child.targets = { child };
  CHECK(manager.run(first_child));
  CHECK(manager.run(second_child));
  CHECK(manager.is_running());
  manager.stop_all();
  CHECK(not manager.is_running());

  frame->set_visible(false);
  drain_events();
}
