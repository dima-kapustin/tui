#pragma once

#include <tui++/lookandfeel/LookAndFeel.h>

#include <tui++/terminal/text/TextTheme.h>

#include <tui++/lookandfeel/PanelUI.h>
#include <tui++/lookandfeel/FrameUI.h>
#include <tui++/lookandfeel/BusyIndicatorUI.h>
#include <tui++/lookandfeel/IconButtonUI.h>
#include <tui++/lookandfeel/DialogUI.h>
#include <tui++/lookandfeel/ButtonUI.h>
#include <tui++/lookandfeel/ComboBoxUI.h>
#include <tui++/lookandfeel/ColorChooserUI.h>
#include <tui++/lookandfeel/ComboBoxPopupUI.h>
#include <tui++/lookandfeel/DropDownButtonUI.h>
#include <tui++/lookandfeel/ListUI.h>
#include <tui++/lookandfeel/RootPaneUI.h>
#include <tui++/lookandfeel/ScrollBarUI.h>
#include <tui++/lookandfeel/ScrollPaneUI.h>
#include <tui++/lookandfeel/SliderUI.h>
#include <tui++/lookandfeel/LevelBarUI.h>
#include <tui++/lookandfeel/ProgressBarUI.h>
#include <tui++/lookandfeel/SignalWaveUI.h>
#include <tui++/lookandfeel/SplitPaneUI.h>
#include <tui++/lookandfeel/TabbedPaneUI.h>
#include <tui++/lookandfeel/StatusBarUI.h>
#include <tui++/lookandfeel/TextAreaUI.h>
#include <tui++/lookandfeel/TextFieldUI.h>
#include <tui++/lookandfeel/SearchFieldUI.h>
#include <tui++/lookandfeel/PathFieldUI.h>
#include <tui++/lookandfeel/ToggleButtonUI.h>
#include <tui++/lookandfeel/SwitchUI.h>
#include <tui++/lookandfeel/TableUI.h>
#include <tui++/lookandfeel/TreeTableUI.h>
#include <tui++/lookandfeel/TreeUI.h>
#include <tui++/lookandfeel/MarkdownViewUI.h>
#include <tui++/graph/GraphViewUI.h>
#include <tui++/lookandfeel/ImageViewUI.h>
#include <tui++/lookandfeel/FileChooserUI.h>
#include <tui++/video/VideoViewUI.h>

#include <tui++/lookandfeel/MenuUI.h>
#include <tui++/lookandfeel/MenuBarUI.h>
#include <tui++/lookandfeel/MenuItemUI.h>
#include <tui++/lookandfeel/PopupMenuUI.h>
#include <tui++/lookandfeel/SeparatorUI.h>
#include <tui++/lookandfeel/PopupMenuSeparatorUI.h>
#include <tui++/lookandfeel/ToolTipUI.h>

namespace tui::laf {

// The default look-and-feel for the "text" (character-cell) terminal. Its UI
// delegates express sizes and positions in terminal cells.
class TextLookAndFeel: public LookAndFeel {
public:
  TextLookAndFeel() {
    init_theme(std::make_shared<TextTheme>());
  }

protected:
  virtual std::shared_ptr<Theme> create_theme() const override {
    return std::make_shared<TextTheme>();
  }

public:

  virtual std::shared_ptr<FrameUI> create_frame_ui(Frame *c) override {
    return std::make_shared<FrameUI>();
  }

  virtual std::shared_ptr<PanelUI> create_panel_ui(Panel *c) override {
    return std::make_shared<PanelUI>();
  }

  virtual std::shared_ptr<BusyIndicatorUI> create_busy_indicator_ui(BusyIndicator *c) override {
    return std::make_shared<BusyIndicatorUI>();
  }

  virtual std::shared_ptr<ButtonUI> create_button_ui(Button *c) override {
    return std::make_shared<ButtonUI>();
  }

  virtual std::shared_ptr<IconButtonUI> create_icon_button_ui(IconButton *c) override {
    return std::make_shared<IconButtonUI>();
  }

  virtual std::shared_ptr<MenuItemUI> create_menu_item_ui(MenuItem *c) override {
    return std::make_shared<MenuItemUI>();
  }

  virtual std::shared_ptr<MenuUI> create_menu_ui(Menu *c) override {
    return std::make_shared<MenuUI>();
  }

  virtual std::shared_ptr<MenuBarUI> create_menu_bar_ui(MenuBar *c) override {
    return std::make_shared<MenuBarUI>();
  }

  virtual std::shared_ptr<RootPaneUI> create_root_pane_ui(RootPane *c) override {
    return std::make_shared<RootPaneUI>();
  }

  virtual std::shared_ptr<PopupMenuUI> create_popup_menu_ui(PopupMenu *c) override {
    return std::make_shared<PopupMenuUI>();
  }

  virtual std::shared_ptr<PopupMenuSeparatorUI> create_popup_menu_separator_ui(PopupMenuSeparator *c) override {
    return std::make_shared<PopupMenuSeparatorUI>();
  }

  virtual std::shared_ptr<SeparatorUI> create_separator_ui(Separator *c) override {
    return std::make_shared<SeparatorUI>();
  }

  virtual std::shared_ptr<ToggleButtonUI> create_toggle_button_ui(ToggleButton *c) override {
    return std::make_shared<ToggleButtonUI>();
  }

  virtual std::shared_ptr<DialogUI> create_dialog_ui(Dialog *c) override {
    return std::make_shared<DialogUI>();
  }

  virtual std::shared_ptr<SwitchUI> create_switch_ui(Switch *c) override {
    return std::make_shared<SwitchUI>();
  }

  virtual std::shared_ptr<TreeUI> create_tree_ui(Tree *c) override {
    return std::make_shared<TreeUI>();
  }

  virtual std::shared_ptr<TableUI> create_table_ui(Table *c) override {
    return std::make_shared<TableUI>();
  }

  virtual std::shared_ptr<TreeTableUI> create_tree_table_ui(TreeTable *c) override {
    return std::make_shared<TreeTableUI>();
  }

  virtual std::shared_ptr<MarkdownViewUI> create_markdown_view_ui(MarkdownView *c) override {
    return std::make_shared<MarkdownViewUI>();
  }

  virtual std::shared_ptr<GraphViewUI> create_graph_view_ui(GraphView *c) override {
    return std::make_shared<GraphViewUI>();
  }

  virtual std::shared_ptr<ImageViewUI> create_image_view_ui(ImageView *c) override {
    return std::make_shared<ImageViewUI>();
  }

  virtual std::shared_ptr<VideoViewUI> create_video_view_ui(VideoView *c) override {
    return std::make_shared<VideoViewUI>();
  }

  virtual std::shared_ptr<FileChooserUI> create_file_chooser_ui(FileChooser *c) override {
    return std::make_shared<FileChooserUI>();
  }

  virtual std::shared_ptr<ComboBoxUI> create_combo_box_ui(ComboBox *c) override {
    return std::make_shared<ComboBoxUI>();
  }

  virtual std::shared_ptr<ColorChooserUI> create_color_chooser_ui(ColorChooser *c) override {
    return std::make_shared<ColorChooserUI>();
  }

  virtual std::shared_ptr<ComboBoxPopupUI> create_combo_box_popup_ui(ComboBox::Popup *c) override {
    return std::make_shared<ComboBoxPopupUI>();
  }

  virtual std::shared_ptr<DropDownButtonUI> create_drop_down_button_ui(DropDownButton *c) override {
    return std::make_shared<DropDownButtonUI>();
  }

  virtual std::shared_ptr<ScrollBarUI> create_scroll_bar_ui(ScrollBar *c) override {
    return std::make_shared<ScrollBarUI>();
  }

  virtual std::shared_ptr<ScrollPaneUI> create_scroll_pane_ui(ScrollPane *c) override {
    return std::make_shared<ScrollPaneUI>();
  }

  virtual std::shared_ptr<SliderUI> create_slider_ui(Slider *c) override {
    return std::make_shared<SliderUI>();
  }

  virtual std::shared_ptr<LevelBarUI> create_level_bar_ui(LevelBar *c) override {
    return std::make_shared<LevelBarUI>();
  }

  virtual std::shared_ptr<ProgressBarUI> create_progress_bar_ui(ProgressBar *c) override {
    return std::make_shared<ProgressBarUI>();
  }

  virtual std::shared_ptr<SignalWaveUI> create_signal_wave_ui(SignalWave *c) override {
    return std::make_shared<SignalWaveUI>();
  }

  virtual std::shared_ptr<SplitPaneUI> create_split_pane_ui(SplitPane *c) override {
    return std::make_shared<SplitPaneUI>();
  }

  virtual std::shared_ptr<TabbedPaneUI> create_tabbed_pane_ui(TabbedPane *c) override {
    return std::make_shared<TabbedPaneUI>();
  }

  virtual std::shared_ptr<StatusBarUI> create_status_bar_ui(StatusBar *c) override {
    return std::make_shared<StatusBarUI>();
  }

  virtual std::shared_ptr<ListUI> create_list_ui(List *c) override {
    return std::make_shared<ListUI>();
  }

  virtual std::shared_ptr<TextFieldUI> create_text_field_ui(TextField *c) override {
    return std::make_shared<TextFieldUI>();
  }

  virtual std::shared_ptr<SearchFieldUI> create_search_field_ui(SearchField *c) override {
    return std::make_shared<SearchFieldUI>();
  }

  virtual std::shared_ptr<PathFieldUI> create_path_field_ui(PathField *c) override {
    return std::make_shared<PathFieldUI>();
  }

  virtual std::shared_ptr<TextAreaUI> create_text_area_ui(TextArea *c) override {
    return std::make_shared<TextAreaUI>();
  }

  virtual std::shared_ptr<ToolTipUI> create_tool_tip_ui(ToolTip *c) override {
    return std::make_shared<ToolTipUI>();
  }
};

}
