#pragma once

#include <tui++/Event.h>
#include <tui++/Rectangle.h>
#include <tui++/EventQueue.h>

#include <list>
#include <memory>
#include <mutex>
#include <vector>

namespace tui {

class Screen;
extern Screen &screen;

class Frame;
class Dialog;
class Window;
class Component;
class Graphics;
class Timer;
class Font;

namespace laf {
class LookAndFeel;
}
class TextMetrics;

class Screen {
  struct SelectiveListener {
    EventTypeMask event_mask;
    std::shared_ptr<EventListener<Event>> listener;
  };

protected:
  struct DispatchThread;
  std::unique_ptr<DispatchThread> dispatch_thread;
  EventQueue event_queue;

  // The pending Timer firings, in no particular order. Timers register and
  // cancel themselves here (Timer::start/stop); run_pending_timers fires the
  // due entries and re-queues the repeating ones. Only touched on the event
  // dispatch thread.
  struct PendingTimer {
    std::chrono::steady_clock::time_point due;
    Timer *timer;
  };
  std::vector<PendingTimer> timers;

  friend class Timer;

  void add_timer(Timer *timer);
  void remove_timer(Timer *timer);

  // The earliest pending timer deadline, when one is scheduled. The event
  // loops shorten their queue wait to it, so a due timer fires without
  // waiting out the timeout.
  std::optional<std::chrono::steady_clock::time_point> next_timer_due() const;

  std::list<SelectiveListener> selective_listeners;

  bool quit = false;

  // True while the terminal window holds the OS focus. The DECSET 1004
  // reports update it (see Terminal::new_terminal_focus_event); a text view
  // hides its caret and skips blink repaints while it is false.
  bool terminal_focused = true;

  // Outstanding repaint requests, in screen coordinates. Regions are kept
  // separate when they cover very different parts of the screen and merged
  // when doing so is cheap, so a repaint pass does not flush one huge bounding
  // box that mostly contains unchanged content.
  struct DamagedRegion {
    Rectangle rect;

    // The component whose repaint() request recorded this damage, when the
    // request bubbled up through the component tree (a repaint requested
    // straight on the screen has none). Logged when the region is flushed so
    // the log says what is being repainted and why.
    std::shared_ptr<Component> source;
  };
  std::vector<DamagedRegion> damaged_regions;

  // True while a repaint invocation is queued: damage that accumulates until
  // that invocation runs is painted together, at most once per queue pass.
  bool repaint_event_pending = false;

  // When non-zero, repaint requests ride a frame clock instead of an
  // immediate queue invocation: the repaint runs at the next interval
  // boundary after the first damage, so a burst of input (fast mouse motion)
  // paints once -- the latest state -- instead of once per input batch. The
  // event loops set this; a caller that drives repaints directly keeps the
  // immediate (zero) behavior.
  std::chrono::milliseconds repaint_interval { };
  std::chrono::steady_clock::time_point repaint_due { };

  mutable std::recursive_mutex windows_mutex;
  std::list<std::shared_ptr<Window>> windows;

  // The window the pointer's drags and release go to wherever the pointer is:
  // a window whose chrome started a move or resize captures the mouse so the
  // gesture survives the pointer leaving its bounds (see set_mouse_capture).
  // A weak reference, so a window taken down mid-gesture is not kept alive.
  std::weak_ptr<Window> mouse_capture_window;

  Dimension size { };

private:
  void show_window(const std::shared_ptr<Window> &window);
  void hide_window(const std::shared_ptr<Window> &window);

  // Takes the showing windows of the screen this one replaces (see
  // Terminal::set_type): the new screen never saw their show() calls, so it
  // puts them in its stack and drops the pointer state the old screen's
  // listeners carried. The caller repaints afterwards.
  void adopt_windows(std::list<std::shared_ptr<Window>> windows);

  void to_front(const std::shared_ptr<Window> &window);

  void focus(const std::shared_ptr<Window> &gained, const std::shared_ptr<Window> &lost);

  friend class Window;
  friend class Terminal;

  // Only the terminal starts the main loop: starting it takes the display
  // over first (alternate buffer, mouse modes, hidden cursor), and a screen
  // started behind the terminal's back would render into the user's main
  // buffer. The modal pump below stays public: it only runs inside a loop
  // that is already started.
  virtual void run_event_loop() = 0;

protected:
  Screen();
  Screen(Screen const&) = delete;
  Screen(Screen&&) = delete;

  virtual ~Screen();

  Screen& operator=(Screen const&) = delete;
  Screen& operator=(Screen&&) = delete;

  void set_event_dispatching_thread();

  void post_system(const std::shared_ptr<Event> &event) {
    event->system_generated = true;
    post(event);
  }

  template<typename T, typename Component, typename ... Args>
  void post_system(const std::shared_ptr<Component> &source, Args &&... args) {
    post_system(std::make_shared<T>(source, std::forward<Args>(args)...));
  }

  void paint(Graphics &g);

  void dispatch_event(Event &event);

  // Called around a repaint pass (the flush of all accumulated damaged
  // regions). Screens whose region flush is expensive use these to batch:
  // TextScreen defers its terminal flush to the end of the pass and skips it
  // entirely when no cell changed (see TextScreen::repaint_pass_end).
  virtual void repaint_pass_begin() {
  }

  virtual void repaint_pass_end() {
  }

  // The event loops' common tail: fire the due timers (the caret blink, ...)
  // and paint the frame once its boundary is due, in that order so a timer's
  // damage is painted by the same iteration. Both loops call it, so a loop
  // cannot forget the timers.
  void run_timers_and_repaint();

  // The windows covering `area` were removed from the screen (hide_window)
  // and the windows underneath are about to be repainted. Their repaint only
  // overwrites the cells they draw, so a screen with a back buffer must drop
  // the removed windows' cells here: cells nothing repaints would otherwise
  // keep the removed window's content in the buffer (and on the terminal)
  // forever -- a closed popup's rows floating over a background nothing
  // paints. `area` is the union of the removed windows' bounds, in screen
  // coordinates.
  virtual void on_window_removed(Rectangle const &area) {
  }

public:
  EventQueue& get_event_queue() {
    return event_queue;
  }

  bool is_terminal_focused() const {
    return this->terminal_focused;
  }

  // Fires the timers whose time has come; the event loops call this on every
  // iteration, so timers keep firing while the loop idles. Callbacks run on
  // the calling (event dispatch) thread. Public so a caller can drive timers
  // without running a full event loop.
  void run_pending_timers();

  /**
   * @return true iff the calling thread is the event dispatching thread
   */
  bool is_event_dispatching_thread();

  // Pumps events until `modal_window` is no longer showing: the nested loop a
  // modal dialog's show() runs while the dialog is up. The concrete screens
  // implement it with their own input reading, exactly as their run_event_loop
  // does; a screen that has not been pumped before reads input the same way.
  virtual void run_modal_event_loop(const std::shared_ptr<Window> &modal_window) = 0;

  virtual std::unique_ptr<Graphics> get_graphics() = 0;
  virtual std::unique_ptr<Graphics> get_graphics(Rectangle const& clip) = 0;

  // The look-and-feel (and text metrics) installed by this screen.
  virtual std::shared_ptr<laf::LookAndFeel> get_look_and_feel() const = 0;

  // A new theme was installed in the look-and-feel. A screen that caches
  // values derived from the theme (the pixel backend's font and metrics)
  // rebuilds them here; the callers re-theme and repaint afterwards.
  virtual void theme_changed() {
  }

  virtual std::shared_ptr<TextMetrics> get_text_metrics() const = 0;

  // Text metrics for another font: the text backend measures in cells and
  // keeps its current metrics; the pixel backend measures the font's pixel
  // size.
  virtual std::shared_ptr<TextMetrics> get_text_metrics(Font const &) const {
    return get_text_metrics();
  }

  int get_width() const {
    return this->size.width;
  }

  int get_height() const {
    return this->size.height;
  }

  const Dimension& get_size() const {
    return this->size;
  }

  void post(const std::shared_ptr<Event> &event) {
    event_queue.push(event);
  }

  template<typename T, typename Component, typename ... Args>
  void post(const std::shared_ptr<Component> &source, Args &&... args) {
    post(std::make_shared<T>(source, std::forward<Args>(args)...));
  }

  void post(std::function<void()> fn) {
    post(std::make_shared<InvocationEvent>(fn));
  }

  std::shared_ptr<Window> get_window_at(int x, int y) const;
  std::shared_ptr<Window> get_window_at(const Point &p) const {
    return get_window_at(p.x, p.y);
  }

  // Captures the mouse for `window`: the terminal then routes pointer drags
  // and the button release to it wherever the pointer is, the way a mouse
  // capture works. The chrome's move and resize gestures take it on the press
  // and release it on the release (a null capture), so a title dragged past the
  // window's edge or a border dragged past the screen keeps the gesture alive.
  // Hiding the window drops the capture too. The window list lock guards it:
  // the terminal translates reports on the input thread.
  void set_mouse_capture(const std::shared_ptr<Window> &window);
  std::shared_ptr<Window> get_mouse_capture() const;

  // The showing modal window that blocks `window`, or null. The topmost blocker
  // is the one reported: it is the window the user is working with. The caller
  // must not hold the window list lock.
  std::shared_ptr<Window> get_modal_blocker(const std::shared_ptr<Window> &window) const;

  // Whether any window is showing. A screen with nothing on it paints
  // nothing: a full repaint then only writes the terminal blank, which a
  // caller asking for one (e.g. Shadow::set_enabled before the first window)
  // would not want.
  bool has_windows() const {
    std::unique_lock lock(this->windows_mutex);
    return not this->windows.empty();
  }

  // Drops the cached layout of every window's tree, so a screen-wide change a
  // component's size depends on -- the shadow switch, whose room a button's
  // border reserves, or a translation, whose texts size the widgets -- reaches
  // the layouts, not only the next repaint. The window's own invalidate, not
  // revalidate(): a window has no parent to carry the invalidation, and the
  // window is the root of the tree to rebuild.
  void revalidate_windows();

  // Converts a terminal mouse position (reported in text cells) into this
  // screen's coordinate system: identity for the text screen, whose layout is
  // measured in cells; pixels for the graphic (sixel) screen, whose layout is
  // measured in pixels. The point is the centre of the reported cell: the
  // terminal does not say where inside the cell the pointer was, so event
  // coordinates use the middle, while window lookup (get_window_at) and the
  // window dispatcher hit-test the whole cell (see get_mouse_cell_size) so a
  // window or widget whose box straddles two cells stays reachable from either.
  virtual Point convert_mouse_point(int x, int y) const {
    return { x, y };
  }

  // The size of one mouse-report cell in this screen's coordinates: one unit
  // on the cell-based text screen, the terminal's cell in pixels on the
  // graphic one. The terminal identifies a cell, not a pixel, so window lookup
  // and component hit-testing test this whole cell around the reported point.
  virtual Dimension get_mouse_cell_size() const {
    return { 1, 1 };
  }

  // The region a reported pointer point stands for: the whole cell around it
  // (see get_mouse_cell_size).
  Rectangle get_mouse_cell(Point const &center) const {
    auto cell = get_mouse_cell_size();
    return { center.x - cell.width / 2, center.y - cell.height / 2, cell.width, cell.height };
  }

  // The height of one drawing unit relative to its width, for code that has
  // to keep a shape's display aspect: the text screen measures in cells,
  // where a conventional cell is twice as tall as wide; the pixel screen's
  // units are square (or as the terminal displays them when it stretches its
  // sixel cell).
  virtual double get_unit_aspect_ratio() const {
    return 2.0;
  }

  virtual void refresh() = 0;

  // The terminal no longer shows what the screen last emitted -- the display
  // was just taken over into a fresh alternate buffer: the next paint must
  // write every cell/pixel, not only the change since the last flush.
  virtual void forget_terminal_content() {
  }

  // Repaints and flushes only `rect` (screen coordinates). The default
  // implementation repaints everything; pixel-level screens repaint just the
  // damaged region so small edits do not re-encode the whole image.
  virtual void repaint_region(Rectangle const &rect) {
    refresh();
  }

  // Records a repaint request for `rect` (screen coordinates) and schedules a
  // single repaint invocation on the event queue. Repainting then happens on
  // the dispatch thread, ordered with the mouse/key events that caused the
  // damage, and all damage that accumulates until the invocation runs is
  // painted together.
  void add_damage(Rectangle const &rect);

  // Records a repaint request on behalf of `source` -- the component whose
  // repaint() call caused the damage -- so the repaint log can say what is
  // being repainted.
  void add_damage(Rectangle const &rect, std::shared_ptr<Component> const &source);

  void add_damage(int x, int y, int width, int height) {
    add_damage(Rectangle { x, y, width, height });
  }

  void add_damage(int x, int y, int width, int height, std::shared_ptr<Component> const &source) {
    add_damage(Rectangle { x, y, width, height }, source);
  }

  // Repaints the accumulated damaged regions now and clears them. Called by
  // the queued repaint invocation; a no-op when nothing is damaged.
  void repaint_damaged();

  // Runs the pending repaint once its frame boundary is due. The event loops
  // call this after every input batch (see repaint_interval).
  void repaint_if_due();

  // How long repaint requests ride the frame clock: zero paints on the next
  // loop turn. The event loops set 16 ms; an app whose damage is timer-driven
  // rather than an input burst may override it at run time.
  void set_repaint_interval(std::chrono::milliseconds interval);
  std::chrono::milliseconds get_repaint_interval() const {
    return this->repaint_interval;
  }

  // Notifies the screen that the terminal was resized. Screens that poll the
  // size themselves (e.g. the pixel-level screens) may leave this empty.
  virtual void resized() {
  }

  void add_listener(const EventTypeMask &event_mask, const std::shared_ptr<EventListener<Event>> &listener);
  void remove_listener(const std::shared_ptr<EventListener<Event>> &listener);
  void notify_listeners(Event &e);
};

}
