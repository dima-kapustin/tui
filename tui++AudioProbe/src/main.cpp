// Plays a sound file through the default output device, without a view.
//
//   AudioProbe [--loop] file
//
// The file is decoded to the canonical format (48 kHz, stereo, float32) and
// played from memory; the process exits when the clip ends unless --loop is
// given, in which case it plays until interrupted.
#include <tui++/audio/AudioPlayer.h>
#include <tui++/audio/Sound.h>

#include <chrono>
#include <cstdio>
#include <string>
#include <string_view>
#include <thread>

using namespace tui;

namespace {

int usage(char const *program) {
  std::fprintf(stderr,
               "usage: %s [--loop] file\n"
               "\n"
               "Headless sound player for tui++:\n"
               "  --loop        restart at the end until interrupted\n"
               "\n"
               "Playback needs TUI_ENABLE_AUDIO and decoding needs "
               "TUI_ENABLE_VIDEO.\n",
               program);
  return 1;
}

}

int main(int argc, char *argv[]) {
  auto path = std::string{};
  auto looping = false;
  for (auto i = 1; i < argc; ++i) {
    auto const arg = std::string_view{argv[i]};
    if (arg == "--loop" or arg == "-l") {
      looping = true;
    } else if (path.empty()) {
      path = arg;
    } else {
      return usage(argv[0]);
    }
  }
  if (path.empty()) {
    return usage(argv[0]);
  }

  auto sound = Sound::load(path);
  if (not sound) {
    std::fprintf(stderr, "AudioProbe: cannot read '%s'%s\n", path.c_str(),
                 Sound::is_decoding_available()
                     ? ""
                     : " (no audio decoder in this build)");
    return 1;
  }

  AudioPlayer player;
  if (not player.open()) {
    std::fprintf(stderr, "AudioProbe: %s\n", player.get_error().c_str());
    return 1;
  }
  if (not player.play(sound, looping)) {
    std::fprintf(stderr, "AudioProbe: %s\n", player.get_error().c_str());
    return 1;
  }

  std::fprintf(stderr, "AudioProbe: playing %.1f s%s\n",
               sound->get_duration(), looping ? " (looping)" : "");
  while (player.is_playing()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  player.close();
  return 0;
}
