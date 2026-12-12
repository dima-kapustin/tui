// The widgets page: toggles, check boxes, radio buttons, a switch, combo
// boxes, a text field, context menus and the modal/modeless dialogs. The
// Language, Theme and Look-and-Feel menus are the host's, so every label here
// follows the live locale.

#include "../DemoPage.h"
#include "../MenuUtil.h"
#include "../TextLine.h"
#include "Pages.h"

#include <tui++/AbstractButton.h>
#include <tui++/BorderLayout.h>
#include <tui++/BoxLayout.h>
#include <tui++/Button.h>
#include <tui++/ButtonGroup.h>
#include <tui++/CheckBox.h>
#include <tui++/CheckBoxMenuItem.h>
#include <tui++/ComboBox.h>
#include <tui++/Dialog.h>
#include <tui++/FlowLayout.h>
#include <tui++/Menu.h>
#include <tui++/Messages.h>
#include <tui++/Panel.h>
#include <tui++/PopupMenu.h>
#include <tui++/Shadow.h>
#include <tui++/RadioButton.h>
#include <tui++/RadioButtonMenuItem.h>
#include <tui++/Switch.h>
#include <tui++/TextField.h>
#include <tui++/ToggleButton.h>
#include <tui++/border/EmptyBorder.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/PopupMenuEvent.h>
#include <tui++/lookandfeel/LiveSwitch.h>

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace tui;

namespace demo {

namespace {

std::string on_off(bool value) {
  return value ? "on" : "off";
}

class WidgetsPage final: public DemoPage {
public:
  std::string get_title() const override {
    return "Widgets";
  }

  std::vector<std::string> description() const override {
    return {
      "Toggles, check boxes, radio buttons, the switch, combo boxes, a text",
      "field, context menus and the modal/modeless dialogs on one page.",
    };
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    auto view = make_component<Menu>("View");
    view->set_mnemonic('V');
    add_check_item(view, "Word wrap", 'W', this->wrap_on, [this](bool selected) {
      this->wrap_on = selected;
      refresh_status();
    });
    view->add_separator();
    auto density = make_component<Menu>("Density");
    auto group = std::make_shared<ButtonGroup>();
    add_radio_item(density, group, "Compact", 0, this->density == 0, [this] {
      this->density = 0;
      refresh_status();
    });
    add_radio_item(density, group, "Comfortable", 0, this->density == 1, [this] {
      this->density = 1;
      refresh_status();
    });
    add_radio_item(density, group, "Roomier", 0, this->density == 2, [this] {
      this->density = 2;
      refresh_status();
    });
    view->add(density);
    this->density_group = std::move(group);

    auto dialogs = make_component<Menu>("Dialogs");
    dialogs->set_mnemonic('D');
    add_item(dialogs, "Modal Dialog...", 'M', [this] {
      show_edit_comment();
    });
    add_item(dialogs, "Modeless Dialog...", 'o', [this] {
      show_guides();
    });
    return { view, dialogs };
  }

  void deactivate() override {
    if (this->guides_dialog) {
      this->guides_dialog->set_visible(false);
    }
    if (this->edit_dialog) {
      this->edit_dialog->set_visible(false);
    }
  }

  void update_theme() override {
    if (this->guides_dialog) {
      laf::update_ui_tree(*this->guides_dialog);
    }
    if (this->edit_dialog) {
      laf::update_ui_tree(*this->edit_dialog);
    }
  }

  // The controls keep their state across a backend switch; the host's
  // update_ui_tree re-measures them in place (the dialogs through update_theme).
  void apply_backend() override {
    if (this->status) {
      this->status->measure();
    }
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());

    auto bold = make_component<ToggleButton>("Bold");
    auto italic = make_component<CheckBox>("Italic");
    auto underline = make_component<CheckBox>("Underline");

    auto alignment_group = std::make_shared<ButtonGroup>();
    auto align_left = make_component<RadioButton>("Align Left");
    auto align_center = make_component<RadioButton>("Align Center");
    auto align_right = make_component<RadioButton>("Align Right");
    alignment_group->add(align_left);
    alignment_group->add(align_center);
    alignment_group->add(align_right);

    auto toggles_group = std::make_shared<ButtonGroup>();
    auto snap = make_component<CheckBox>("Snap to grid");
    auto guides = make_component<CheckBox>("Show guides");
    toggles_group->add(snap);
    toggles_group->add(guides);

    auto switch_guides = make_component<Switch>("Show guides");
    switch_guides->add_listener([guides](ActionEvent &e) {
      guides->set_selected(std::static_pointer_cast<AbstractButton>(e.source)->is_selected());
    });
    guides->add_listener([switch_guides, guides](ActionEvent &) {
      switch_guides->set_selected(guides->is_selected());
    });

    auto city = make_component<ComboBox>(std::vector<std::string> { "Paris", "London", "Rome", "Berlin", "Madrid", "Amsterdam", "Prague", "Vienna" });
    city->set_editable(true);
    city->set_selected_index(0);
    auto size = make_component<ComboBox>();
    for (auto i = 8; i <= 24; i += 2) {
      size->add_item(std::to_string(i) + " pt");
    }
    size->set_maximum_row_count(5);
    size->set_selected_index(0);

    auto comment = make_component<TextField>("", 34);
    comment->set_placeholder("type here");

    bold->set_tool_tip_text("Toggle bold text");
    guides->set_tool_tip_text("Show alignment guides");
    this->guides_box = guides;
    city->set_tool_tip_text("Type a city or pick one");
    comment->set_tool_tip_text("The comment the dialogs edit.\nEnter commits the field.");

    auto status = make_component<TextLine>();
    this->status = status;
    auto refresh = [=] {
      auto text = std::string { "bold=" + on_off(bold->is_selected()) + " italic=" + on_off(italic->is_selected()) + " underline=" + on_off(underline->is_selected()) };
      text += " | align=" + std::string(align_left->is_selected() ? "left" : align_center->is_selected() ? "center" : align_right->is_selected() ? "right" : "none");
      text += " | snap=" + on_off(snap->is_selected()) + " guides=" + on_off(guides->is_selected());
      text += " | city=" + city->get_field_text() + " size=" + size->get_selected_item();
      text += " | text=\"" + comment->get_text() + "\"";
      auto locale = Messages::get_locale();
      text += " | lang=" + (locale.empty() ? std::string { "en" } : locale);
      status->set_text(text);
    };
    this->refresh_fn = refresh;
    auto notify = [refresh](auto const &component) {
      component->add_listener([refresh](ActionEvent &) {
        refresh();
      });
    };
    notify(bold);
    notify(italic);
    notify(underline);
    notify(align_left);
    notify(align_center);
    notify(align_right);
    notify(snap);
    notify(guides);
    notify(switch_guides);
    notify(city);
    notify(size);
    notify(comment);
    comment->add_listener([refresh](ChangeEvent &) {
      refresh();
    });

    auto reset = make_component<Button>("Reset");
    reset->set_shadow(Shadow { BLACK_COLOR, 0.5, Point { 2, 1 } });
    reset->add_listener([=](ActionEvent &) {
      bold->set_selected(false);
      italic->set_selected(false);
      underline->set_selected(false);
      snap->set_selected(false);
      guides->set_selected(false);
      switch_guides->set_selected(false);
      refresh();
    });

    auto panel = make_component<Panel>();
    panel->set_layout(std::make_shared<BoxLayout>(panel.get(), BoxLayout::Y));
    auto heading = [](std::string text) {
      return make_component<TextLine>(std::vector<std::string> { std::move(text) });
    };
    auto row = [] {
      auto row = make_component<Panel>();
      row->set_layout(std::make_shared<FlowLayout>(FlowLayout::LEFT, 2, 0));
      return row;
    };

    auto row1 = row();
    row1->add(bold);
    row1->add(italic);
    row1->add(underline);
    panel->add(heading("Text style (toggle button, check boxes):"));
    panel->add(row1);

    auto row2 = row();
    row2->add(align_left);
    row2->add(align_center);
    row2->add(align_right);
    panel->add(heading("Alignment (radio buttons in one group):"));
    panel->add(row2);

    auto row3 = row();
    row3->add(snap);
    row3->add(guides);
    panel->add(heading("Snapping (grouped check boxes):"));
    panel->add(row3);

    auto row4 = row();
    row4->add(city);
    row4->add(size);
    panel->add(heading("Combo boxes (editable lookup / dropdown):"));
    panel->add(row4);

    auto row5 = row();
    row5->add(comment);
    panel->add(heading("Text field (caret, selection, clipboard, context menu):"));
    panel->add(row5);

    auto row6 = row();
    row6->add(switch_guides);
    row6->add(reset);
    panel->add(heading("Switch (rounded track) and a shadowed button:"));
    panel->add(row6);

    // The context menu: a check row, plain rows, a separator, a radio
    // submenu and the dialog rows.
    auto context_menu = make_component<PopupMenu>();
    auto context_bold = make_component<CheckBoxMenuItem>("Bold");
    context_bold->add_listener([bold](ActionEvent &) {
      bold->do_click(std::chrono::milliseconds::zero());
    });
    context_menu->add(context_bold);
    context_menu->add_separator();
    context_menu->add("Select All in Comment")->add_listener([comment](ActionEvent &) {
      comment->select_all();
    });
    context_menu->add("Clear Comment")->add_listener([comment](ActionEvent &) {
      comment->set_text("");
    });
    context_menu->add_separator();
    auto align_menu = make_component<Menu>("Alignment");
    auto align_group = std::make_shared<ButtonGroup>();
    auto align_menu_left = make_component<RadioButtonMenuItem>("Align Left");
    auto align_menu_center = make_component<RadioButtonMenuItem>("Align Center");
    auto align_menu_right = make_component<RadioButtonMenuItem>("Align Right");
    align_group->add(align_menu_left);
    align_group->add(align_menu_center);
    align_group->add(align_menu_right);
    align_menu_left->add_listener([align_left](ActionEvent &) {
      align_left->do_click(std::chrono::milliseconds::zero());
    });
    align_menu_center->add_listener([align_center](ActionEvent &) {
      align_center->do_click(std::chrono::milliseconds::zero());
    });
    align_menu_right->add_listener([align_right](ActionEvent &) {
      align_right->do_click(std::chrono::milliseconds::zero());
    });
    align_menu->add(align_menu_left);
    align_menu->add(align_menu_center);
    align_menu->add(align_menu_right);
    context_menu->add(align_menu);
    context_menu->add_separator();
    context_menu->add("Modal Dialog...")->add_listener([this](ActionEvent &) {
      show_edit_comment();
    });
    context_menu->add("Modeless Dialog...")->add_listener([this](ActionEvent &) {
      show_guides();
    });
    context_menu->add_listener([=](PopupMenuEvent &e) {
      if (e.id == PopupMenuEvent::BECOMES_VISIBLE) {
        context_bold->set_selected(bold->is_selected());
        align_menu_left->set_selected(align_left->is_selected());
        align_menu_center->set_selected(align_center->is_selected());
        align_menu_right->set_selected(align_right->is_selected());
      }
    });
    panel->set_component_popup_menu(context_menu);

    add(panel, BorderLayout::CENTER);
    add(status, BorderLayout::SOUTH);

    // The dialogs are windows owned by the host frame.
    auto frame = get_frame();
    if (not frame) {
      return;
    }
    auto edit_dialog = make_component<Dialog>(frame, "Edit comment", Dialog::ModalityType::APPLICATION_MODAL);
    auto edit_content = make_component<Panel>();
    edit_content->set_layout(std::make_shared<BoxLayout>(edit_content.get(), BoxLayout::Y));
    edit_content->set_border(std::make_shared<EmptyBorder>(0, 1, 1, 1));
    edit_content->add(make_component<TextLine>(std::vector<std::string> { "The comment line:" }));
    auto edit_field = make_component<TextField>("", 34);
    edit_field->set_placeholder("type here");
    edit_content->add(edit_field);
    auto edit_buttons = make_component<Panel>();
    edit_buttons->set_layout(std::make_shared<FlowLayout>(FlowLayout::LEFT, 2, 0));
    auto edit_ok = make_component<Button>("OK");
    auto edit_cancel = make_component<Button>("Cancel");
    edit_buttons->add(edit_ok);
    edit_buttons->add(edit_cancel);
    edit_content->add(edit_buttons);
    edit_dialog->add(edit_content);
    edit_dialog->get_root_pane()->set_default_dutton(edit_ok);
    auto weak_edit_dialog = std::weak_ptr<Dialog> { edit_dialog };
    edit_ok->add_listener([comment, edit_field, weak_edit_dialog](ActionEvent &) {
      comment->set_text(edit_field->get_text());
      if (auto dialog = weak_edit_dialog.lock()) {
        dialog->set_visible(false);
      }
    });
    edit_cancel->add_listener([weak_edit_dialog](ActionEvent &) {
      if (auto dialog = weak_edit_dialog.lock()) {
        dialog->set_visible(false);
      }
    });
    edit_dialog->add_listener([weak_edit_dialog](KeyEvent &e) {
      if (e.id == KeyEvent::KEY_PRESSED and e.get_key_code() == KeyEvent::VK_ESCAPE) {
        if (auto dialog = weak_edit_dialog.lock()) {
          dialog->set_visible(false);
        }
        e.consume();
      }
    });
    this->edit_dialog = edit_dialog;
    this->edit_field = edit_field;

    auto guides_dialog = make_component<Dialog>(frame, "Guides", Dialog::ModalityType::MODELESS);
    auto guides_content = make_component<Panel>();
    guides_content->set_layout(std::make_shared<BoxLayout>(guides_content.get(), BoxLayout::Y));
    guides_content->set_border(std::make_shared<EmptyBorder>(0, 1, 1, 1));
    guides_content->add(make_component<TextLine>(std::vector<std::string> { "The dialog and the frame stay live:" }));
    auto dialog_guides = make_component<CheckBox>("Show guides");
    guides_content->add(dialog_guides);
    auto guides_close = make_component<Button>("Close");
    guides_content->add(guides_close);
    guides_dialog->add(guides_content);
    dialog_guides->add_listener([guides](ActionEvent &) {
      guides->do_click(std::chrono::milliseconds::zero());
    });
    guides->add_listener([dialog_guides, guides](ActionEvent &) {
      dialog_guides->set_selected(guides->is_selected());
    });
    auto weak_guides_dialog = std::weak_ptr<Dialog> { guides_dialog };
    guides_close->add_listener([weak_guides_dialog](ActionEvent &) {
      if (auto dialog = weak_guides_dialog.lock()) {
        dialog->set_visible(false);
      }
    });
    this->guides_dialog = guides_dialog;
    this->comment = comment;
    this->dialog_guides = dialog_guides;

    refresh();
  }

private:
  void show_edit_comment() {
    auto frame = get_frame();
    if (not frame or not this->edit_dialog) {
      return;
    }
    this->edit_field->set_text(this->comment->get_text());
    this->edit_field->select_all();
    this->edit_dialog->pack();
    this->edit_dialog->set_location_relative_to(frame);
    this->edit_dialog->set_visible(true);
  }

  void show_guides() {
    auto frame = get_frame();
    if (not frame or not this->guides_dialog) {
      return;
    }
    if (this->guides_box) {
      this->dialog_guides->set_selected(this->guides_box->is_selected());
    }
    this->guides_dialog->pack();
    this->guides_dialog->set_location_relative_to(frame);
    this->guides_dialog->set_visible(true);
  }

  void refresh_status() {
    if (this->refresh_fn) {
      this->refresh_fn();
    }
  }

  std::shared_ptr<Dialog> edit_dialog;
  std::shared_ptr<Dialog> guides_dialog;
  std::shared_ptr<TextField> edit_field;
  std::shared_ptr<TextField> comment;
  std::shared_ptr<CheckBox> guides_box;
  std::shared_ptr<CheckBox> dialog_guides;
  std::shared_ptr<TextLine> status;
  std::shared_ptr<ButtonGroup> density_group;
  std::function<void()> refresh_fn;
  bool wrap_on = true;
  int density = 1;
};

}

std::shared_ptr<DemoPage> make_widgets_page() {
  return make_component<WidgetsPage>();
}

}
