// The list page: a 200-row list in a scroll pane, its selection and the three
// ListSelectionModel modes.

#include "../DemoPage.h"
#include "../MenuUtil.h"
#include "../TextLine.h"
#include "Pages.h"

#include <tui++/BorderLayout.h>
#include <tui++/ButtonGroup.h>
#include <tui++/List.h>
#include <tui++/ListModel.h>
#include <tui++/ListSelectionModel.h>
#include <tui++/Menu.h>
#include <tui++/RadioButtonMenuItem.h>
#include <tui++/ScrollPane.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace tui;

namespace tui::demo {

namespace {

std::string mode_name(ListSelectionModel::SelectionMode mode) {
  switch (mode) {
  case ListSelectionModel::SINGLE_SELECTION:
    return "single";
  case ListSelectionModel::SINGLE_INTERVAL_SELECTION:
    return "single interval";
  default:
    return "multiple interval";
  }
}

std::string describe_selection(List const &list) {
  auto selection = list.get_selection_model();
  auto indices = selection->get_selected_indices();
  auto text = "mode: " + mode_name(selection->get_selection_mode());
  if (indices.empty()) {
    return text + " | selected: none";
  }
  text += " | selected: " + std::to_string(indices.size());
  text += " | lead: " + std::to_string(selection->get_lead_selection_index());
  if (indices.size() <= 6) {
    text += " [";
    for (auto i = size_t { 0 }; i != indices.size(); ++i) {
      text += (i == 0 ? "" : ", ") + std::to_string(indices[i]);
    }
    text += "]";
  }
  return text;
}

struct Settings {
  ListSelectionModel::SelectionMode mode = ListSelectionModel::MULTIPLE_INTERVAL_SELECTION;
};

class ListPage final: public DemoPage {
public:
  std::string get_title() const override {
    return "List";
  }

  std::vector<std::string> description() const override {
    return {
      "A 200-row List in a ScrollPane: click, Shift+click, Ctrl+click and the",
      "keyboard; the List menu picks the three selection modes.",
    };
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    auto group = std::make_shared<ButtonGroup>();
    auto menu = make_component<Menu>("List");
    menu->set_mnemonic('L');
    auto add_mode = [this, &group, &menu](std::string text, ListSelectionModel::SelectionMode mode) {
      add_radio_item(menu, group, std::move(text), 0, this->settings->mode == mode, [this, mode] {
        this->settings->mode = mode;
        if (this->list) {
          this->list->get_selection_model()->set_selection_mode(mode);
          refresh();
        }
      });
    };
    add_mode("Single", ListSelectionModel::SINGLE_SELECTION);
    add_mode("Single interval", ListSelectionModel::SINGLE_INTERVAL_SELECTION);
    add_mode("Multiple interval", ListSelectionModel::MULTIPLE_INTERVAL_SELECTION);
    this->mode_group = std::move(group);
    return { menu };
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());

    auto model = std::make_shared<DefaultListModel>();
    for (auto i = 1; i <= 200; ++i) {
      model->add_item("Row " + std::to_string(i));
    }
    this->list = make_component<List>(model);
    this->list->get_selection_model()->set_selection_mode(this->settings->mode);

    auto pane = make_component<ScrollPane>();
    pane->set_vertical_scroll_bar_policy(ScrollPane::VERTICAL_SCROLLBAR_AS_NEEDED);
    pane->set_horizontal_scroll_bar_policy(ScrollPane::HORIZONTAL_SCROLLBAR_NEVER);
    pane->set_viewport_view(this->list);

    this->status = make_component<TextLine>();
    auto status = this->status;
    auto weak_list = std::weak_ptr<List> { this->list };
    auto weak_status = std::weak_ptr<TextLine> { status };
    auto refresh = [weak_list, weak_status] {
      auto list = weak_list.lock();
      auto status = weak_status.lock();
      if (list and status) {
        status->set_text(describe_selection(*list));
      }
    };
    this->refresh_fn = refresh;
    this->list->get_selection_model()->add_listener([refresh](ChangeEvent &) {
      refresh();
    });
    this->list->add_listener([weak_list, weak_status](ActionEvent &) {
      auto list = weak_list.lock();
      auto status = weak_status.lock();
      if (not list or not status) {
        return;
      }
      if (auto index = list->get_selected_index()) {
        // The picked row joins the summary instead of replacing it: a click
        // release must not wipe the selection readout the press just wrote.
        status->set_text(describe_selection(*list) + " | picked: " + list->get_model()->get_item_at(*index));
      }
    });

    add(pane, BorderLayout::CENTER);
    add(this->status, BorderLayout::SOUTH);
    refresh();
  }

private:
  void refresh() {
    if (this->refresh_fn) {
      this->refresh_fn();
    }
  }

  std::shared_ptr<Settings> settings = std::make_shared<Settings>();
  std::shared_ptr<List> list;
  std::shared_ptr<TextLine> status;
  std::shared_ptr<ButtonGroup> mode_group;
  std::function<void()> refresh_fn;
};

}

std::shared_ptr<DemoPage> make_list_page() {
  return make_component<ListPage>();
}

}
