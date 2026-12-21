// The video page: a file decoded into a VideoView, with its audio track when
// the build has one. File > Open loads a video; space or Playback > Pause
// toggles, arrows seek, +/- zoom, 0 fits.

#include "../DemoPage.h"
#include "../MenuUtil.h"
#include "../TextLine.h"
#include "Pages.h"

#include <tui++/BorderLayout.h>
#include <tui++/Menu.h>
#include <tui++/TextMetrics.h>
#include <tui++/video/VideoView.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace tui;

namespace tui::demo {

#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO

namespace {

class VideoPage final: public DemoPage {
public:
  std::string get_title() const override {
    return "Video";
  }

  std::vector<std::string> description() const override {
    return {
      "VideoView: a file decoded into an image view, its audio track through",
      "AudioPlayer. File > Open loads it; space pauses, arrows seek, l loops.",
    };
  }

  std::optional<OpenRequest> get_open_request() const override {
    return OpenRequest { "Open video", "Video files", { "mp4", "mkv", "webm", "avi", "mov", "m4v" } };
  }

  void open_file(std::filesystem::path const &path) override {
    if (not this->view) {
      return;
    }
    if (not this->view->open(path.string())) {
      this->status->set_text(this->view->get_error());
      return;
    }
    this->path = path;
    this->view->set_looping(this->looping);
    this->view->play();
    this->status->set_text(path.string());
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    auto playback = make_component<Menu>("Playback");
    playback->set_mnemonic('P');
    add_item(playback, "Play / Pause", 'P', [this] {
      if (this->view) {
        this->view->toggle_pause();
      }
    });
    add_check_item(playback, "Loop", 'L', this->looping, [this](bool selected) {
      this->looping = selected;
      if (this->view) {
        this->view->set_looping(selected);
      }
    });
    return { playback };
  }

  void deactivate() override {
    if (this->view) {
      this->view->pause();
    }
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());
    this->view = make_component<VideoView>();
    this->view->set_name("video view");
    add(this->view, BorderLayout::CENTER);
    this->status = make_component<TextLine>(std::vector<std::string> { "File > Open loads a video" });
    add(this->status, BorderLayout::SOUTH);
    apply_metric_sizes();
  }

  void apply_backend() override {
    apply_metric_sizes();
  }

  void update_theme() override {
  }

private:
  void apply_metric_sizes() {
    if (this->status) {
      auto metrics = screen.get_text_metrics();
      this->status->set_preferred_size(Dimension { 0, metrics ? metrics->get_line_height() : 1 });
    }
  }

  std::shared_ptr<VideoView> view;
  std::shared_ptr<TextLine> status;
  std::filesystem::path path;
  bool looping = false;
};

}

std::shared_ptr<DemoPage> make_video_page() {
  return make_component<VideoPage>();
}

#else

std::shared_ptr<DemoPage> make_video_page() {
  return { };
}

#endif

}
