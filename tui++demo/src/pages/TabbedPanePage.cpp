// The tabbed pane page: ordinary, empty and disabled tabs, the controls that
// flip the strip between the top and the left and add or remove tabs, and a
// status line reporting the selection.

#include "../DemoPage.h"
#include "../TextLine.h"
#include "Pages.h"

#include <tui++/BorderLayout.h>
#include <tui++/BoxLayout.h>
#include <tui++/Button.h>
#include <tui++/CheckBox.h>
#include <tui++/ComboBox.h>
#include <tui++/FlowLayout.h>
#include <tui++/Panel.h>
#include <tui++/TabbedPane.h>
#include <tui++/border/EmptyBorder.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>

#include <memory>
#include <string>
#include <vector>

using namespace tui;

namespace tui::demo {

namespace {

class TabbedPanePage final: public DemoPage {
public:
  std::string get_title() const override {
    return "Tabbed pane";
  }

  std::vector<std::string> description() const override {
    return {
      "TabbedPane: a strip of tabs across the top or down the left, the selected",
      "tab's content in the remaining area, clicks and Ctrl+PageUp/PageDown.",
    };
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    return { };
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());

    auto intro = make_component<TextLine>(std::vector<std::string> {
        "TabbedPane demo",
        "Click a tab or press Ctrl+PageDown/Ctrl+PageUp to switch; disabled tabs are skipped.",
    });

    this->pane = make_component<TabbedPane>();
    add_content_tab("Overview");
    add_content_tab("Details");
    this->pane->add_tab("Empty");
    add_content_tab("Disabled");
    this->pane->set_tab_enabled_at(this->pane->get_tab_count() - 1, false);

    auto status = make_component<TextLine>(std::vector<std::string> { "" });
    auto vertical = make_component<CheckBox>("Vertical tabs");
    auto alignment_box = make_component<ComboBox>(std::vector<std::string> { "Align left", "Align center", "Align right" });
    alignment_box->set_selected_index(1);
    auto add_button = make_component<Button>("Add tab");
    auto remove_button = make_component<Button>("Remove tab");

    auto controls = make_component<Panel>();
    controls->set_layout(std::make_shared<FlowLayout>(FlowLayout::LEFT, 2, 0));
    controls->add(vertical);
    controls->add(alignment_box);
    controls->add(add_button);
    controls->add(remove_button);

    auto header = make_component<Panel>();
    header->set_layout(std::make_shared<BoxLayout>(header.get(), BoxLayout::Y));
    header->add(intro);
    header->add(controls);
    // Keep the controls a whole mouse cell clear of the tab strip: on sixel
    // the header's pixel height is off the terminal cell grid (the control
    // margins end it 8 px into a cell), so a pointer reported on the tab strip
    // would share its cell with the deeper controls above and hit them
    // instead.
    header->set_border(std::make_shared<EmptyBorder>(0, 0, screen.get_mouse_cell_size().height, 0));

    add(header, BorderLayout::NORTH);
    add(this->pane, BorderLayout::CENTER);
    add(status, BorderLayout::SOUTH);

    auto refresh = [this, weak_status = std::weak_ptr<TextLine> { status }] {
      auto status = weak_status.lock();
      if (not status or not this->pane) {
        return;
      }
      auto text = "tabs=" + std::to_string(this->pane->get_tab_count());
      if (auto index = this->pane->get_selected_index()) {
        text += " selected=" + std::to_string(*index) + " \"" + this->pane->get_title_at(*index) + "\"";
      } else {
        text += " selected=(none)";
      }
      text += this->pane->get_orientation() == Orientation::HORIZONTAL ? " layout=horizontal" : " layout=vertical";
      status->set_text(text);
    };

    vertical->add_listener([this, refresh](ActionEvent &e) {
      if (this->pane) {
        auto const checked = std::static_pointer_cast<AbstractButton>(e.source)->is_selected();
        this->pane->set_orientation(checked ? Orientation::VERTICAL : Orientation::HORIZONTAL);
        refresh();
      }
    });
    alignment_box->add_listener([this, refresh](ActionEvent &e) {
      if (this->pane) {
        auto const index = std::static_pointer_cast<ComboBox>(e.source)->get_selected_index().value_or(1);
        auto const alignment = index == 0 ? HorizontalAlignment::LEFT
            : index == 2 ? HorizontalAlignment::RIGHT
                         : HorizontalAlignment::CENTER;
        this->pane->set_tab_alignment(alignment);
        refresh();
      }
    });
    add_button->add_listener([this, refresh](ActionEvent &) {
      if (this->pane) {
        add_content_tab("Tab " + std::to_string(this->pane->get_tab_count() + 1));
        refresh();
      }
    });
    remove_button->add_listener([this, refresh](ActionEvent &) {
      if (this->pane) {
        if (auto index = this->pane->get_selected_index()) {
          this->pane->remove_tab(*index);
        }
        refresh();
      }
    });
    this->pane->add_listener([refresh](ChangeEvent &) {
      refresh();
    });
    refresh();
  }

private:
  void add_content_tab(std::string const &title) {
    auto content = make_component<Panel>();
    content->set_layout(std::make_shared<BoxLayout>(content.get(), BoxLayout::Y));
    content->add(make_component<TextLine>(std::vector<std::string> { title, "Controls inside a tab keep the keyboard focus here." }));
    content->add(make_component<Button>("Button in " + title));
    this->pane->add_tab(title, content);
  }

  std::shared_ptr<TabbedPane> pane;
};

}

std::shared_ptr<DemoPage> make_tabbed_pane_page() {
  return make_component<TabbedPanePage>();
}

}
