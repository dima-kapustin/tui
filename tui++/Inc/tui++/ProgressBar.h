#pragma once

#include <tui++/BoundedRangeModel.h>
#include <tui++/Component.h>
#include <tui++/Orientation.h>
#include <tui++/Timer.h>

#include <chrono>
#include <memory>
#include <string>
#include <string_view>

namespace tui {

namespace laf {
class ProgressBarUI;
}

// A progress bar: the model's value as a filled bar along the track, horizontal
// or vertical, with an optional centered string and an indeterminate state for
// work of unknown length. The range comes from the model and defaults to
// 0..100.
//
//   - The track is the component's background and the fill its foreground,
//     installed from "ProgressBar.TrackColor" and "ProgressBar.FillColor"; a
//     vertical bar fills from the bottom up.
//   - When string_painted is on, get_string() is centered over the bar: the
//     percentage ("NN%") unless set_string names another text. Over the fill
//     it takes "ProgressBar.FilledTextColor", over the track
//     "ProgressBar.TextColor"; a vertical bar paints no string.
//   - Indeterminate mode ignores the model and bounces a block along the track;
//     the bar owns the timer, so the host needs no external tick.
//
// The bar is a meter, not a control: a program sets the value from a worker or
// a timer. For an adjustable value use Slider, which shares the same model.
class ProgressBar: public Component {
  using base = Component;

public:
  explicit ProgressBar(Orientation orientation = Orientation::HORIZONTAL, int minimum = 0, int maximum = 100);

  std::shared_ptr<laf::ProgressBarUI> get_ui() const;

  std::shared_ptr<BoundedRangeModel> get_model() const {
    return this->model;
  }

  int get_value() const {
    return this->model->get_value();
  }

  void set_value(int value) {
    this->model->set_value(value);
  }

  int get_minimum() const {
    return this->model->get_minimum();
  }

  void set_minimum(int minimum) {
    this->model->set_minimum(minimum);
  }

  int get_maximum() const {
    return this->model->get_maximum();
  }

  void set_maximum(int maximum) {
    this->model->set_maximum(maximum);
  }

  // The completed fraction in 0..1; a zero range reads as complete.
  double get_percent_complete() const;

  // The axis the bar runs along; HORIZONTAL by default. A vertical bar takes a
  // one-cell-wide, ten-line-tall preferred size.
  void set_orientation(Orientation orientation);
  Orientation get_orientation() const {
    return this->axis;
  }

  // Paints get_string() centered over the bar; off by default.
  void set_string_painted(bool painted);
  bool is_string_painted() const {
    return this->string_painted;
  }

  // Replaces the default percentage text; an empty text restores it. Line
  // breaks become spaces: the bar paints one row.
  void set_string(std::string_view text);
  std::string get_string() const;

  // Unknown-duration mode: a block bounces along the track instead of filling
  // to the model's value. Starting resets the block to the start of the track
  // and starts the timer; stopping cancels the timer.
  void set_indeterminate(bool indeterminate);
  bool is_indeterminate() const {
    return this->indeterminate;
  }

  // The period between animation steps (the default is 100 ms). A change while
  // the bar is indeterminate restarts the cycle from now.
  void set_animation_interval(std::chrono::milliseconds interval);

protected:
  void init() override;

  virtual std::shared_ptr<laf::ComponentUI> create_ui() override;

  template<typename T, typename ... Args>
  requires (is_component_v<T> )
  friend auto make_component(Args&&...);

private:
  friend class laf::ProgressBarUI;

  // The steps of one indeterminate cycle: the block travels from one end of
  // the track to the other and back.
  constexpr static int ANIMATION_STEPS = 200;

  void tick();
  void update_preferred_size();

  std::shared_ptr<DefaultBoundedRangeModel> model = std::make_shared<DefaultBoundedRangeModel>();
  Orientation axis = Orientation::HORIZONTAL;
  std::string text;
  std::chrono::milliseconds animation_interval { 100 };
  int animation_index = 0;
  bool string_painted = false;
  bool indeterminate = false;
  Timer timer { std::chrono::milliseconds::zero(), [this] {
                 tick();
               } };
};

}
