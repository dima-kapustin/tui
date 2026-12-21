// The widgets page: toggles, check boxes, radio buttons, a switch, combo
// boxes, a text field, context menus and the modal/modeless dialogs. The
// Language, Theme and Look-and-Feel menus are the host's, so every label here
// follows the live locale.

#include "../DemoPage.h"
#include "../MenuUtil.h"
#include "../TextLine.h"
#include "Pages.h"

#include <tui++/AbstractButton.h>
#include <tui++/Attributes.h>
#include <tui++/BorderLayout.h>
#include <tui++/BoxLayout.h>
#include <tui++/Button.h>
#include <tui++/ButtonGroup.h>
#include <tui++/CheckBox.h>
#include <tui++/CheckBoxMenuItem.h>
#include <tui++/ComboBox.h>
#include <tui++/Dialog.h>
#include <tui++/FlowLayout.h>
#include <tui++/HorizontalAlignment.h>
#include <tui++/Menu.h>
#include <tui++/Messages.h>
#include <tui++/Panel.h>
#include <tui++/PopupMenu.h>
#include <tui++/Shadow.h>
#include <tui++/RadioButton.h>
#include <tui++/RadioButtonMenuItem.h>
#include <tui++/Screen.h>
#include <tui++/Switch.h>
#include <tui++/TextField.h>
#include <tui++/TextMetrics.h>
#include <tui++/ToggleButton.h>
#include <tui++/border/EmptyBorder.h>

#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/PopupMenuEvent.h>
#include <tui++/lookandfeel/LiveSwitch.h>

#include <algorithm>
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace tui;

namespace tui::demo {

namespace {

std::string on_off(bool value) {
  return value ? "on" : "off";
}

std::string group_title(WidgetGroup group) {
  switch (group) {
  case WidgetGroup::TEXT_STYLE:
    return "Text style";
  case WidgetGroup::ALIGNMENT:
    return "Alignment";
  case WidgetGroup::SNAPPING:
    return "Snapping";
  case WidgetGroup::COMBO_BOXES:
    return "Combo boxes";
  case WidgetGroup::TEXT_FIELD:
    return "Text field";
  case WidgetGroup::SWITCH_BUTTON:
    return "Switch and button";
  case WidgetGroup::DIALOGS:
    return "Dialogs";
  }
  return "Widgets";
}

std::vector<std::string> group_description(WidgetGroup group) {
  switch (group) {
  case WidgetGroup::TEXT_STYLE:
    return { "Bold, italic, underline and strikethrough toggles over a live preview.", "View > Density spaces the heading, controls and preview." };
  case WidgetGroup::ALIGNMENT:
    return { "Radio buttons in one group align the sample text.", "View > Density spaces the heading, controls and preview." };
  case WidgetGroup::SNAPPING:
    return { "Grouped check boxes for grid snapping and guides.", "View > Density spaces the heading and controls." };
  case WidgetGroup::COMBO_BOXES:
    return { "An editable lookup and a fixed dropdown, both with", "the keyboard and mouse paths." };
  case WidgetGroup::TEXT_FIELD:
    return { "Caret, selection, clipboard and the context menu on a", "text field; the dialogs edit the same comment." };
  case WidgetGroup::SWITCH_BUTTON:
    return { "A rounded switch and a shadowed button side by side." };
  case WidgetGroup::DIALOGS:
    return { "Modal and modeless dialogs owned by the frame; clicking outside the", "modal one flashes it. The status row tracks the state they edit." };
  }
  return { };
}

class WidgetsPage final: public DemoPage {
public:
  explicit WidgetsPage(WidgetGroup group) :
      group(group) {
  }

  std::string get_title() const override {
    return group_title(this->group);
  }

  std::vector<std::string> description() const override {
    return group_description(this->group);
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    auto view = make_component<Menu>("View");
    view->set_mnemonic('V');
    auto density = make_component<Menu>("Density");
    auto density_group = std::make_shared<ButtonGroup>();
    add_radio_item(density, density_group, "Compact", 0, this->density == 0, [this] {
      set_density(0);
    });
    add_radio_item(density, density_group, "Comfortable", 0, this->density == 1, [this] {
      set_density(1);
    });
    add_radio_item(density, density_group, "Roomier", 0, this->density == 2, [this] {
      set_density(2);
    });
    view->add(density);
    this->density_group = std::move(density_group);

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
    for (auto &&label : this->labels) {
      label->measure();
    }
    if (this->preview) {
      this->preview->measure();
    }
    if (this->status) {
      this->status->measure();
    }
    apply_density();
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());

    auto bold = make_component<ToggleButton>("Bold");
    auto italic = make_component<CheckBox>("Italic");
    auto underline = make_component<CheckBox>("Underline");
    auto strikethrough = make_component<CheckBox>("Strikethrough");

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

    auto preview = make_component<TextLine>(std::vector<std::string> { "The quick brown fox jumps over the lazy dog." });
    this->preview = preview;

    bold->set_tool_tip_text("Toggle bold text");
    guides->set_tool_tip_text("Show alignment guides");
    this->guides_box = guides;
    city->set_tool_tip_text("Type a city or pick one");
    comment->set_tool_tip_text("The comment the dialogs edit.\nEnter commits the field.");

    auto status = make_component<TextLine>();
    this->status = status;
    auto update_preview = [preview, bold, italic, underline, strikethrough, align_left, align_center, align_right] {
      auto attributes = Attributes { };
      if (bold->is_selected()) {
        attributes |= Attribute::BOLD;
      }
      if (italic->is_selected()) {
        attributes |= Attribute::ITALIC;
      }
      if (underline->is_selected()) {
        attributes |= Attribute::UNDERLINE;
      }
      if (strikethrough->is_selected()) {
        attributes |= Attribute::CROSSED_OUT;
      }
      preview->set_attributes(attributes);
      auto alignment = align_center->is_selected() ? HorizontalAlignment::CENTER
          : align_right->is_selected()         ? HorizontalAlignment::RIGHT
                                                : HorizontalAlignment::LEFT;
      preview->set_alignment(alignment);
    };
    auto refresh = [this, update_preview, bold, italic, underline, strikethrough, align_left, align_center, align_right, snap, guides, city, size, comment, status] {
      update_preview();
      auto text = std::string { "bold=" + on_off(bold->is_selected()) + " italic=" + on_off(italic->is_selected()) + " underline=" + on_off(underline->is_selected()) };
      text += " strike=" + on_off(strikethrough->is_selected());
      text += " | align=" + std::string(align_left->is_selected() ? "left" : align_center->is_selected() ? "center" : align_right->is_selected() ? "right" : "none");
      text += " | snap=" + on_off(snap->is_selected()) + " guides=" + on_off(guides->is_selected());
      text += " | city=" + city->get_field_text() + " size=" + size->get_selected_item();
      text += " | text=\"" + comment->get_text() + "\"";
      text += " | density=" + density_name();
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
    notify(strikethrough);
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
      strikethrough->set_selected(false);
      snap->set_selected(false);
      guides->set_selected(false);
      switch_guides->set_selected(false);
      refresh();
    });

    // View > Density owns the blank rows between the leaf's blocks: each
    // spacer's height is the density count times the backend's line height.
    this->gaps.clear();
    this->labels.clear();
    auto panel = make_component<Panel>();
    panel->set_layout(std::make_shared<BoxLayout>(panel.get(), BoxLayout::Y));
    this->blocks = panel;
    auto line_height = screen.get_text_metrics() ? screen.get_text_metrics()->get_line_height() : 1;
    auto heading = [](std::string text) {
      return make_component<TextLine>(std::vector<std::string> { std::move(text) });
    };
    auto row = [] {
      auto row = make_component<Panel>();
      row->set_layout(std::make_shared<FlowLayout>(FlowLayout::LEFT, 2, 0));
      return row;
    };
    auto gap = [this, line_height] {
      auto spacer = make_component<Panel>();
      auto height = this->density * line_height;
      spacer->set_preferred_size(Dimension { 0, height });
      spacer->set_maximum_size(Dimension { Dimension::max().width, height });
      this->gaps.push_back(spacer);
      return spacer;
    };
    auto block = [&](std::string text, std::shared_ptr<Component> const &content) {
      auto label = heading(std::move(text));
      this->labels.push_back(label);
      panel->add(label);
      panel->add(gap());
      panel->add(content);
    };

    auto row1 = row();
    row1->add(bold);
    row1->add(italic);
    row1->add(underline);
    row1->add(strikethrough);

    auto row2 = row();
    row2->add(align_left);
    row2->add(align_center);
    row2->add(align_right);

    auto row3 = row();
    row3->add(snap);
    row3->add(guides);

    auto row4 = row();
    row4->add(city);
    row4->add(size);

    auto row5 = row();
    row5->add(comment);

    auto row6 = row();
    row6->add(switch_guides);
    row6->add(reset);

    switch (this->group) {
    case WidgetGroup::TEXT_STYLE:
      block("Bold, italic, underline and strikethrough (toggle button, check boxes):", row1);
      panel->add(gap());
      panel->add(preview);
      break;
    case WidgetGroup::ALIGNMENT:
      block("Alignment (radio buttons in one group):", row2);
      panel->add(gap());
      panel->add(preview);
      break;
    case WidgetGroup::SNAPPING:
      block("Snapping (grouped check boxes):", row3);
      break;
    case WidgetGroup::COMBO_BOXES:
      block("Combo boxes (editable lookup / dropdown):", row4);
      break;
    case WidgetGroup::TEXT_FIELD:
      block("Text field (caret, selection, clipboard, context menu):", row5);
      break;
    case WidgetGroup::SWITCH_BUTTON:
      block("Switch (rounded track) and a shadowed button:", row6);
      break;
    case WidgetGroup::DIALOGS: {
      auto dialogs_row = row();
      auto modal = make_component<Button>("Modal Dialog...");
      modal->add_listener([this](ActionEvent &) {
        show_edit_comment();
      });
      auto modeless = make_component<Button>("Modeless Dialog...");
      modeless->add_listener([this](ActionEvent &) {
        show_guides();
      });
      dialogs_row->add(modal);
      dialogs_row->add(modeless);
      block("Modal and modeless dialogs:", dialogs_row);
      break;
    }
    }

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
    edit_content->add(make_component<TextLine>(std::vector<std::string> { "Click outside to flash." }));
    auto edit_buttons = make_component<Panel>();
    edit_buttons->set_layout(std::make_shared<FlowLayout>(FlowLayout::LEFT, 2, 0));
    auto edit_ok = make_component<Button>("OK");
    auto edit_cancel = make_component<Button>("Cancel");
    auto edit_flash = make_component<Button>("Flash");
    edit_buttons->add(edit_ok);
    edit_buttons->add(edit_cancel);
    edit_buttons->add(edit_flash);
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
    edit_flash->add_listener([weak_edit_dialog](ActionEvent &) {
      if (auto dialog = weak_edit_dialog.lock()) {
        dialog->flash();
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

  void set_density(int value) {
    if (this->density == value) {
      return;
    }
    this->density = value;
    apply_density();
    refresh_status();
  }

  // Re-sizes every spacer from the current density and the backend's line
  // height; called when either changes.
  void apply_density() {
    auto line_height = screen.get_text_metrics() ? screen.get_text_metrics()->get_line_height() : 1;
    auto height = this->density * line_height;
    for (auto &&gap : this->gaps) {
      gap->set_preferred_size(Dimension { 0, height });
      // The spacer must not absorb the page's spare height: its maximum keeps
      // the gap exactly the density's size, so the setting is visible.
      gap->set_maximum_size(Dimension { Dimension::max().width, height });
    }
    if (this->blocks) {
      this->blocks->invalidate();
    }
    revalidate();
  }

  std::string density_name() const {
    switch (this->density) {
    case 0:
      return "compact";
    case 2:
      return "roomier";
    default:
      return "comfortable";
    }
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
  std::shared_ptr<TextLine> preview;
  std::shared_ptr<Panel> blocks;
  std::shared_ptr<ButtonGroup> density_group;
  std::function<void()> refresh_fn;
  std::vector<std::shared_ptr<TextLine>> labels;
  std::vector<std::shared_ptr<Panel>> gaps;
  WidgetGroup group;
  int density = 1;
};

}

std::shared_ptr<DemoPage> make_widgets_page(WidgetGroup group) {
  return make_component<WidgetsPage>(group);
}

}
