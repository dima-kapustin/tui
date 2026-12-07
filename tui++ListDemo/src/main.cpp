// List demo for tui++: a 200-row list in a scroll pane, its selection and the
// three ListSelectionModel modes.
//
//     ListDemo              text screen  (cell-based escape sequences)
//     ListDemo text         same as the default
//     ListDemo sixel        sixel screen (pixel-based graphics)
//
// Mouse: a click selects a row, Shift+click extends the interval from the
// anchor, Ctrl+click toggles a row. Keyboard (the list holds the focus):
// Up/Down/Page/Home/End move the lead row and select it, Shift extends the
// interval, Ctrl+A selects everything and Enter reports the picked row.
// The List menu picks the selection mode; the status line summarizes the
// selection after every change.
//
// The Look & Feel menu switches between the text and sixel backends without
// restarting: the tree is torn down and rebuilt on the new screen, and the
// selection mode carries over. Quit with File > Quit (Ctrl+Q).

#include <tui++/BorderLayout.h>
#include <tui++/ButtonGroup.h>
#include <tui++/Char.h>
#include <tui++/Frame.h>
#include <tui++/Graphics.h>
#include <tui++/KeyStroke.h>
#include <tui++/List.h>
#include <tui++/ListModel.h>
#include <tui++/ListSelectionModel.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/MenuSelectionManager.h>
#include <tui++/Panel.h>
#include <tui++/RadioButtonMenuItem.h>
#include <tui++/Screen.h>
#include <tui++/ScrollPane.h>
#include <tui++/TextMetrics.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/MouseEvent.h>
#include <tui++/event/PopupMenuEvent.h>

#include <tui++/lookandfeel/LiveSwitch.h>
#include <tui++/terminal/Terminal.h>

#include <tui++/util/log.h>

#include <cstdio>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace tui;

namespace {

// The choices a backend switch carries across: nothing here points at a
// component, so the tree can be thrown away and rebuilt.
struct Settings {
  std::string backend = "text";
  std::optional<std::string> requested_backend;
  ListSelectionModel::SelectionMode mode = ListSelectionModel::MULTIPLE_INTERVAL_SELECTION;
};

struct Demo {
  std::shared_ptr<Frame> frame;
  std::shared_ptr<ButtonGroup> laf_group;
  std::shared_ptr<ButtonGroup> mode_group;
};

// A one-line status panel: the demo's own readout, repainted when its text
// changes.
class StatusLine: public Panel {
  std::string text;

public:
  StatusLine(std::string text, Dimension const &preferred) :
      text(std::move(text)) {
    set_preferred_size(preferred);
  }

  void set_text(std::string const &text) {
    if (this->text != text) {
      this->text = text;
      repaint();
    }
  }

  void paint(Graphics &g) override {
    g.draw_string(this->text, 0, 0);
  }
};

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

// Demo-style popup wiring (see the MenuBar demo): a click on a top-level menu
// opens its popup and closes the others'; a re-click of a popup this wiring
// opened closes it again.
void wire_menu_click(std::shared_ptr<Menu> const &menu, std::vector<std::shared_ptr<Menu>> const &menus) {
  auto weak_self = std::weak_ptr<Menu> { menu };
  auto weak_others = std::vector<std::weak_ptr<Menu>> { };
  for (auto &&other : menus) {
    if (other != menu) {
      weak_others.emplace_back(other);
    }
  }
  auto clicked_open = std::make_shared<bool>(false);
  if (auto popup_menu = menu->get_popup_menu()) {
    popup_menu->add_listener([clicked_open](PopupMenuEvent &e) {
      if (e.id == PopupMenuEvent::BECOMES_INVISIBLE) {
        *clicked_open = false;
      }
    });
  }
  menu->add_listener([weak_self, weak_others, clicked_open](MousePressEvent &e) {
    if (e.id != MousePressEvent::MOUSE_RELEASED) {
      return;
    }
    auto self = weak_self.lock();
    if (not self) {
      return;
    }
    if (self->is_popup_menu_visible() and *clicked_open) {
      self->set_popup_menu_visible(false);
    } else if (not self->is_popup_menu_visible()) {
      for (auto &&weak_other : weak_others) {
        if (auto other = weak_other.lock()) {
          other->set_popup_menu_visible(false);
        }
      }
      self->set_popup_menu_visible(true);
      *clicked_open = true;
    }
    self->set_armed(true);
    self->repaint();
    e.consume();
  });
}

// Builds the demo tree on the currently selected backend and shows it.
Demo build_demo(std::shared_ptr<Settings> const &settings) {
  auto metrics = screen.get_text_metrics();
  auto line = metrics->get_line_height();

  auto frame = make_component<Frame>();
  frame->set_size(screen.get_size());

  // ---- the list and its status line ----
  auto model = std::make_shared<DefaultListModel>();
  for (auto i = 1; i <= 200; ++i) {
    model->add_item("Row " + std::to_string(i));
  }
  auto list = make_component<List>(model);
  list->get_selection_model()->set_selection_mode(settings->mode);

  auto scroll_pane = make_component<ScrollPane>();
  scroll_pane->set_vertical_scroll_bar_policy(ScrollPane::VERTICAL_SCROLLBAR_AS_NEEDED);
  scroll_pane->set_horizontal_scroll_bar_policy(ScrollPane::HORIZONTAL_SCROLLBAR_NEVER);
  scroll_pane->set_viewport_view(list);

  auto status = make_component<StatusLine>("", Dimension { 0, line });

  // The listeners capture the tree weakly: a listener a component owns must
  // not keep the tree alive, or a rebuild on a backend switch leaks it.
  auto weak_list = std::weak_ptr<List> { list };
  auto weak_status = std::weak_ptr<StatusLine> { status };
  auto refresh = [weak_list, weak_status] {
    auto list = weak_list.lock();
    auto status = weak_status.lock();
    if (list and status) {
      status->set_text(describe_selection(*list));
    }
  };
  list->get_selection_model()->add_listener([refresh](ChangeEvent &) {
    refresh();
  });
  list->add_listener([weak_list, weak_status](ActionEvent &) {
    auto list = weak_list.lock();
    auto status = weak_status.lock();
    if (not list or not status) {
      return;
    }
    if (auto index = list->get_selected_index()) {
      status->set_text("picked: " + list->get_model()->get_item_at(*index));
    }
  });

  // ---- the menu bar: File > Quit, the selection mode, the backend ----
  auto file_menu = make_component<Menu>("File");
  file_menu->set_mnemonic('F');
  auto quit = make_component<MenuItem>("Quit", Char { 'Q' });
  quit->set_accelerator(KeyStroke { KeyEvent::VK_Q, InputEvent::CTRL_DOWN });
  quit->add_listener([](ActionEvent &) {
    terminal.shutdown();
  });
  file_menu->add(quit);

  auto mode_group = std::make_shared<ButtonGroup>();
  auto list_menu = make_component<Menu>("List");
  list_menu->set_mnemonic('L');
  auto add_mode = [&](std::string text, ListSelectionModel::SelectionMode mode) {
    auto item = make_component<RadioButtonMenuItem>(std::move(text));
    mode_group->add(item);
    item->set_selected(settings->mode == mode);
    item->add_listener([settings, weak_list, mode, refresh](ActionEvent &) {
      settings->mode = mode;
      if (auto list = weak_list.lock()) {
        list->get_selection_model()->set_selection_mode(mode);
        refresh();
      }
    });
    list_menu->add(item);
    return item;
  };
  add_mode("Single", ListSelectionModel::SINGLE_SELECTION);
  add_mode("Single interval", ListSelectionModel::SINGLE_INTERVAL_SELECTION);
  add_mode("Multiple interval", ListSelectionModel::MULTIPLE_INTERVAL_SELECTION);

  // Choosing the other backend records the request and stops the loop; main
  // tears the tree down and rebuilds it for the new screen.
  auto laf_menu = laf::create_look_and_feel_menu(settings->backend, [settings](std::string backend) {
    settings->requested_backend = std::move(backend);
    terminal.shutdown();
  });

  auto menu_bar = make_component<MenuBar>();
  menu_bar->add(file_menu);
  menu_bar->add(list_menu);
  menu_bar->add(laf_menu.menu);
  frame->set_menu_bar(menu_bar);
  auto menus = std::vector<std::shared_ptr<Menu>> { file_menu, list_menu, laf_menu.menu };
  for (auto &&menu : menus) {
    wire_menu_click(menu, menus);
  }

  // ---- the content: the list over the status line ----
  auto content = frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());
  content->add(scroll_pane, BorderLayout::CENTER);
  content->add(status, BorderLayout::SOUTH);
  frame->set_visible(true);
  list->request_focus(FocusEvent::Cause::ACTIVATION);
  refresh();

  return Demo { frame, laf_menu.group, mode_group };
}

int usage(const char *program) {
  std::fprintf(stderr,
               "usage: %s [--log-events] [text | sixel]\n"
               "\n"
               "List demo for tui++. Shows a 200-row List in a ScrollPane and\n"
               "its selection on either terminal backend:\n"
               "  text          cell-based escape-sequence terminal (the default)\n"
               "  sixel         pixel-based sixel terminal\n"
               "  --log-events  write an ordered history of dispatched events and\n"
               "                repaints to stderr (-v is the same)\n",
               program);
  return 1;
}

}

int main(int argc, char *argv[]) {
  auto settings = std::make_shared<Settings>();
  auto trace = false;
  for (auto i = 1; i < argc; ++i) {
    auto arg = std::string_view { argv[i] };
    if (arg == "sixel" or arg == "text") {
      settings->backend.assign(arg);
    } else if (arg == "--log-events" or arg == "-v") {
      trace = true;
    } else {
      return usage(argv[0]);
    }
  }

  if (trace) {
    util::event_log = &std::cerr;
    log_event_ln("[demo] event logging enabled (backend: " << settings->backend << ')');
  }

  // One tree per backend: rebuild after the Look & Feel menu requests a
  // switch, carrying the settings across.
  for (;;) {
    terminal.set_type(settings->backend);
    auto demo = build_demo(settings);
    terminal.set_title("tui++ List demo - " + settings->backend);
    terminal.run_event_loop();

    if (not settings->requested_backend) {
      break;
    }
    MenuSelectionManager::single->clear_selected_path();
    demo.frame->set_visible(false);
    demo.frame.reset();
    demo.laf_group.reset();
    demo.mode_group.reset();
    settings->backend = std::move(*settings->requested_backend);
    settings->requested_backend.reset();
  }
}
