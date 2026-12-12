#pragma once

#include <tui++/Panel.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace tui {
class Frame;
class KeyEvent;
class Menu;
}

namespace demo {

// What File > Open offers on a page that reads a file: the chooser title, the
// filter combo's label for the extension group, and the extensions it lists.
// A page without a request gets no Open item.
struct OpenRequest {
  std::string title;
  std::string filter;
  std::vector<std::string> extensions;
};

// One page of the browser: a Panel that is the right side of the split, plus
// the demo-specific menu bar rows and lifecycle the host drives.
class DemoPage: public tui::Panel {
public:
  ~DemoPage() override = default;

  virtual std::string get_title() const = 0;
  virtual std::vector<std::string> description() const = 0;

  // Fresh menus every call: the host rebuilds its menu bar on every page
  // selection, so a menu is never moved between two bars.
  virtual std::vector<std::shared_ptr<tui::Menu>> create_menus() = 0;

  virtual std::optional<OpenRequest> get_open_request() const {
    return std::nullopt;
  }

  virtual void open_file(std::filesystem::path const &) {
  }

  // The host calls this before the page is shown and after the terminal
  // backend changed. The default rebuilds the page's tree from the state the
  // page kept.
  void set_backend(std::string backend);

  std::string const &get_backend() const {
    return this->backend;
  }

  bool is_built() const {
    return this->built;
  }

  // Drops the current children and builds them again for the current backend.
  void rebuild();

  virtual void activate() {
  }

  // Stops timers and devices, hides dialogs and drops other resources that
  // must not outlive the page's stay on screen.
  virtual void deactivate() {
  }

  // Page-wide shortcuts the demo used to handle on its frame.
  virtual bool handle_key(tui::KeyEvent &) {
    return false;
  }

  // Re-themes windows the page owns outside its tree (dialogs).
  virtual void update_theme() {
  }

  void set_host(std::shared_ptr<tui::Frame> frame, std::string backend) {
    this->host = std::move(frame);
    this->backend = std::move(backend);
  }

protected:
  // Builds the page's children and its menu state for get_backend().
  virtual void build() = 0;

  // Reapplies the sizes the active backend's cell metrics determine, without
  // discarding the page's models and view state. The default rebuilds.
  virtual void apply_backend() {
    rebuild();
  }

  std::shared_ptr<tui::Frame> get_frame() const {
    return this->host.lock();
  }

private:
  void clear_children();

  std::weak_ptr<tui::Frame> host;
  std::string backend = "text";
  bool built = false;
};

}
