// The sound page: plays a decoded clip through the default output device.
// File > Open loads a file; Playback > Play/Pause, Stop and Loop drive it.

#include "../DemoPage.h"
#include "../MenuUtil.h"
#include "../TextLine.h"
#include "Pages.h"

#include <tui++/BorderLayout.h>
#include <tui++/BoxLayout.h>
#include <tui++/Button.h>
#include <tui++/FlowLayout.h>
#include <tui++/Menu.h>
#include <tui++/Panel.h>
#include <tui++/Slider.h>
#include <tui++/TextMetrics.h>
#include <tui++/audio/AudioPlayer.h>
#include <tui++/audio/Sound.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace tui;

namespace tui::demo {

#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO

namespace {

class SoundPage final : public DemoPage {
public:
  std::string get_title() const override {
    return "Sound";
  }

  std::vector<std::string> description() const override {
    return {
      "AudioPlayer over a Sound clip: File > Open loads an audio file, then",
      "Play/Pause, Stop, Loop and the volume slider drive the device.",
    };
  }

  std::optional<OpenRequest> get_open_request() const override {
    auto extensions = std::vector<std::string> { "wav", "mp3", "flac" };
#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO
    // The FFmpeg decoder in a video build also handles these containers.
    extensions.push_back("ogg");
    extensions.push_back("m4a");
#endif
    return OpenRequest { "Open sound", "Sound files", std::move(extensions) };
  }

  void open_file(std::filesystem::path const &path) override {
    auto sound = Sound::load(path.string());
    if (not sound) {
      this->status->set_text(Sound::is_decoding_available()
              ? "cannot read " + path.string()
              : "this build has no audio decoder");
      return;
    }
    if (not this->player->is_open() and not this->player->open()) {
      this->status->set_text(this->player->get_error());
      return;
    }
    this->sound = std::move(sound);
    this->player->play(this->sound, this->looping);
    this->path = path;
    this->status->set_text(path.string() + "  " + std::to_string(int(this->sound->get_duration())) + " s");
    refresh();
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    auto playback = make_component<Menu>("Playback");
    playback->set_mnemonic('P');
    add_item(playback, "Play / Pause", 'P', [this] {
      if (this->player and this->player->is_open()) {
        this->player->toggle_pause();
        refresh();
      }
    });
    add_item(playback, "Stop", 'S', [this] {
      if (this->player) {
        this->player->stop();
        refresh();
      }
    });
    add_check_item(playback, "Loop", 'L', this->looping, [this](bool selected) {
      this->looping = selected;
      if (this->player) {
        this->player->set_looping(selected);
      }
    });
    return { playback };
  }

  void deactivate() override {
    if (this->player) {
      this->player->stop();
      this->player->close();
    }
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());
    this->player = std::make_shared<AudioPlayer>();
    this->player->set_volume(0.8);

    auto controls = make_component<Panel>();
    controls->set_layout(std::make_shared<FlowLayout>(FlowLayout::LEFT, 2, 0));
    auto play = make_component<Button>("Play / Pause");
    auto stop = make_component<Button>("Stop");
    play->add_listener([this](ActionEvent &) {
      if (this->player->is_open()) {
        this->player->toggle_pause();
        refresh();
      }
    });
    stop->add_listener([this](ActionEvent &) {
      this->player->stop();
      refresh();
    });
    controls->add(play);
    controls->add(stop);

    auto volume = make_component<Slider>(0, 100);
    volume->set_value(80);
    volume->set_orientation(Orientation::HORIZONTAL);
    volume->get_model()->add_listener([this, volume](ChangeEvent &) {
      if (this->player) {
        this->player->set_volume(volume->get_value() / 100.0);
      }
    });
    this->volume = volume;

    // The controls and the volume row share the top band: the slider must not
    // fill the center, where its track would run down the whole page.
    auto top = make_component<Panel>();
    top->set_layout(std::make_shared<BoxLayout>(top.get(), BoxLayout::Y));
    top->add(controls);
    auto volume_row = make_component<Panel>();
    volume_row->set_layout(std::make_shared<FlowLayout>(FlowLayout::LEFT, 2, 0));
    volume_row->add(volume);
    top->add(volume_row);
    add(top, BorderLayout::NORTH);

    this->status = make_component<TextLine>(std::vector<std::string> { "File > Open loads a sound file" });
    add(this->status, BorderLayout::SOUTH);
    apply_metric_sizes();
  }

  void apply_backend() override {
    apply_metric_sizes();
  }

private:
  void refresh() {
    if (not this->status or not this->player) {
      return;
    }
    if (this->player->is_playing()) {
      this->status->set_text(this->path.string() + "  playing  " + std::to_string(int(this->player->get_position())) + " / " +
                             std::to_string(int(this->player->get_duration())) + " s");
    }
  }

  void apply_metric_sizes() {
    auto metrics = screen.get_text_metrics();
    auto line_height = metrics ? metrics->get_line_height() : 1;
    if (this->volume) {
      auto width = metrics ? 30 * metrics->get_char_width('M') : 30;
      this->volume->set_preferred_size(Dimension { width, line_height });
    }
    if (this->status) {
      this->status->set_preferred_size(Dimension { 0, line_height });
    }
  }

  std::shared_ptr<Sound> sound;
  std::shared_ptr<AudioPlayer> player;
  std::shared_ptr<Slider> volume;
  std::shared_ptr<TextLine> status;
  std::filesystem::path path;
  bool looping = false;
};

}

std::shared_ptr<DemoPage> make_sound_page() {
  return make_component<SoundPage>();
}

#else

std::shared_ptr<DemoPage> make_sound_page() {
  return { };
}

#endif

}
