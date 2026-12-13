#pragma once

#include <string>
#include <vector>

namespace tui {

// One capture or playback device reported by the audio backend. The name is
// both the label to show and the value the device types' open() accepts; an
// empty name opens the backend default.
//
// Enumeration initializes the backend but opens no device, so it is safe
// without a sound server; the lists are then empty.
struct AudioDevice {
  std::string name;
  bool is_default = false;
};

std::vector<AudioDevice> get_input_devices();
std::vector<AudioDevice> get_output_devices();

}
