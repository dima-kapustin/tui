#pragma once

#include <tui++/InputMap.h>

namespace tui {

class Component;

class ComponentInputMap: public InputMap {
public:
  ComponentInputMap(Component *) {
  }
};

}
