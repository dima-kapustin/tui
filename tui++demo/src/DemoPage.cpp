#include "DemoPage.h"

#include <tui++/Component.h>

namespace tui::demo {

void DemoPage::set_backend(std::string backend) {
  this->backend = std::move(backend);
  if (this->built) {
    apply_backend();
  }
}

void DemoPage::rebuild() {
  clear_children();
  build();
  this->built = true;
}

void DemoPage::clear_children() {
  while (not get_components().empty()) {
    remove(get_components().size() - 1);
  }
}

}
