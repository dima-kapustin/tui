#include <tui++/ButtonModel.h>
#include <tui++/Panel.h>
#include <tui++/event/ContainerEvent.h>

#include <cassert>
#include <memory>

using namespace tui;

void test_Event() {
  {
    auto model = std::make_shared<ButtonModel>();
    auto item = std::shared_ptr<Object> { };
    model->add_listener([&item](ItemEvent &e) {
      item = e.item;
    });
    model->set_selected(true);
    assert(item == model);
  }
  {
    auto container = make_component<Panel>();
    auto child = make_component<Panel>();
    auto event = ContainerEvent { container, ContainerEvent::COMPONENT_ADDED, child };
    assert(event.child == child);
  }
}
