#pragma once

#include <tui++/lookandfeel/ComponentUI.h>

#include <tui++/ComboBox.h>

#include <tui++/Component.h>
#include <tui++/Theme.h>
#include <tui++/Screen.h>

namespace tui {
class Icon;
class Frame;
class List;
class Panel;
class Border;
class BusyIndicator;
class Button;
class ComboBox;
class ColorChooser;
class IconButton;
class Dialog;
class DropDownButton;
class Menu;
class MenuBar;
class MenuItem;
class RootPane;
class PopupMenu;
class PopupMenuSeparator;
class ScrollBar;
class ScrollPane;
class Slider;
class LevelBar;
class ProgressBar;
class SignalWave;
class Separator;
class SearchField;
class SplitPane;
class TabbedPane;
class StatusBar;
class TextArea;
class TextField;
class PathField;
class ToggleButton;
class Switch;
class Tree;
class Table;
class TreeTable;
class MarkdownView;
class GraphView;
class ImageView;
class VideoView;
class FileChooser;
class ToolTip;

class InputMap;
class ActionMap;
}

namespace tui::laf {

class FrameUI;
class PanelUI;
class BusyIndicatorUI;
class ButtonUI;
class IconButtonUI;
class ComboBoxUI;
class ColorChooserUI;
class ComboBoxPopupUI;
class DropDownButtonUI;
class MenuUI;
class MenuBarUI;
class MenuItemUI;
class RootPaneUI;
class PopupMenuUI;
class PopupMenuSeparatorUI;
class SeparatorUI;
class ToggleButtonUI;
class DialogUI;
class SwitchUI;
class TreeUI;
class TableUI;
class TreeTableUI;
class MarkdownViewUI;
class GraphViewUI;
class ImageViewUI;
class VideoViewUI;
class FileChooserUI;
class ListUI;
class ScrollBarUI;
class ScrollPaneUI;
class SliderUI;
class LevelBarUI;
class ProgressBarUI;
class SignalWaveUI;
class SplitPaneUI;
class TabbedPaneUI;
class StatusBarUI;
class TextAreaUI;
class TextFieldUI;
class PathFieldUI;
class SearchFieldUI;
class ToolTipUI;

// Interface for a look-and-feel. The concrete instance is created by (and
// retrieved through) the screen, which is global and always instantiated.
class LookAndFeel {
public:
  // The client property naming a component's theme scope: a theme file nests
  // the keys of the components inside it, and a UI delegate may set the
  // property to name the block its component opens.
  constexpr static const char *SCOPE_PROPERTY = "Theme.Scope";

  virtual ~LookAndFeel() = default;

  // The theme in effect: the scoped preview theme while a ThemeScope is
  // active, otherwise the installed theme.
  std::shared_ptr<Theme> get_theme() const {
    return this->theme_override ? this->theme_override : this->theme;
  }

  // Replaces the theme with a fresh one of this look-and-feel's kind and
  // applies the overrides of `path`; false when the file cannot be read.
  bool load_theme(std::string_view path);

  // Replaces the theme with a fresh one of this look-and-feel's kind and
  // applies the overrides in `text`, as Theme::load_text parses them. Used by
  // a program that holds a theme as text (a theme editor) instead of a file.
  void load_theme_text(std::string_view text);

  // A fresh theme of this look-and-feel's kind with the overrides in `text`
  // applied, without installing it. A caller that paints with the edited
  // theme without replacing its own uses this.
  std::shared_ptr<Theme> make_theme_text(std::string_view text) const;

  // Makes `theme` the active theme for the duration: get_theme() and every
  // LookAndFeel::get call see it, then the previous theme returns. A null
  // theme leaves the current one active. Nested scopes restore the outer one.
  class ThemeScope {
    std::shared_ptr<LookAndFeel> look_and_feel;
    std::shared_ptr<Theme> previous;

  public:
    explicit ThemeScope(std::shared_ptr<Theme> theme);
    ~ThemeScope();
    ThemeScope(ThemeScope const &) = delete;
    ThemeScope &operator=(ThemeScope const &) = delete;
  };

  virtual std::shared_ptr<FrameUI> create_frame_ui(Frame *c) = 0;
  virtual std::shared_ptr<PanelUI> create_panel_ui(Panel *c) = 0;
  virtual std::shared_ptr<BusyIndicatorUI> create_busy_indicator_ui(BusyIndicator *c) = 0;
  virtual std::shared_ptr<ButtonUI> create_button_ui(Button *c) = 0;
  virtual std::shared_ptr<IconButtonUI> create_icon_button_ui(IconButton *c) = 0;
  virtual std::shared_ptr<MenuItemUI> create_menu_item_ui(MenuItem *c) = 0;
  virtual std::shared_ptr<MenuUI> create_menu_ui(Menu *c) = 0;
  virtual std::shared_ptr<MenuBarUI> create_menu_bar_ui(MenuBar *c) = 0;
  virtual std::shared_ptr<RootPaneUI> create_root_pane_ui(RootPane *c) = 0;
  virtual std::shared_ptr<PopupMenuUI> create_popup_menu_ui(PopupMenu *c) = 0;
  virtual std::shared_ptr<ComboBoxPopupUI> create_combo_box_popup_ui(ComboBox::Popup *c) = 0;
  virtual std::shared_ptr<DropDownButtonUI> create_drop_down_button_ui(DropDownButton *c) = 0;
  virtual std::shared_ptr<PopupMenuSeparatorUI> create_popup_menu_separator_ui(PopupMenuSeparator *c) = 0;
  virtual std::shared_ptr<SeparatorUI> create_separator_ui(Separator *c) = 0;
  virtual std::shared_ptr<ToggleButtonUI> create_toggle_button_ui(ToggleButton *c) = 0;
  virtual std::shared_ptr<DialogUI> create_dialog_ui(Dialog *c) = 0;
  virtual std::shared_ptr<SwitchUI> create_switch_ui(Switch *c) = 0;
  virtual std::shared_ptr<TreeUI> create_tree_ui(Tree *c) = 0;
  virtual std::shared_ptr<TableUI> create_table_ui(Table *c) = 0;
  virtual std::shared_ptr<TreeTableUI> create_tree_table_ui(TreeTable *c) = 0;
  virtual std::shared_ptr<MarkdownViewUI> create_markdown_view_ui(MarkdownView *c) = 0;
  virtual std::shared_ptr<GraphViewUI> create_graph_view_ui(GraphView *c) = 0;
  virtual std::shared_ptr<ImageViewUI> create_image_view_ui(ImageView *c) = 0;
  virtual std::shared_ptr<VideoViewUI> create_video_view_ui(VideoView *c) = 0;
  virtual std::shared_ptr<FileChooserUI> create_file_chooser_ui(FileChooser *c) = 0;
  virtual std::shared_ptr<ComboBoxUI> create_combo_box_ui(ComboBox *c) = 0;
  virtual std::shared_ptr<ColorChooserUI> create_color_chooser_ui(ColorChooser *c) = 0;
  virtual std::shared_ptr<ScrollBarUI> create_scroll_bar_ui(ScrollBar *c) = 0;
  virtual std::shared_ptr<ScrollPaneUI> create_scroll_pane_ui(ScrollPane *c) = 0;
  virtual std::shared_ptr<SliderUI> create_slider_ui(Slider *c) = 0;
  virtual std::shared_ptr<LevelBarUI> create_level_bar_ui(LevelBar *c) = 0;
  virtual std::shared_ptr<ProgressBarUI> create_progress_bar_ui(ProgressBar *c) = 0;
  virtual std::shared_ptr<SignalWaveUI> create_signal_wave_ui(SignalWave *c) = 0;
  virtual std::shared_ptr<SplitPaneUI> create_split_pane_ui(SplitPane *c) = 0;
  virtual std::shared_ptr<TabbedPaneUI> create_tabbed_pane_ui(TabbedPane *c) = 0;
  virtual std::shared_ptr<StatusBarUI> create_status_bar_ui(StatusBar *c) = 0;
  virtual std::shared_ptr<ListUI> create_list_ui(List *c) = 0;
  virtual std::shared_ptr<TextFieldUI> create_text_field_ui(TextField *c) = 0;
  virtual std::shared_ptr<SearchFieldUI> create_search_field_ui(SearchField *c) = 0;
  virtual std::shared_ptr<PathFieldUI> create_path_field_ui(PathField *c) = 0;
  virtual std::shared_ptr<TextAreaUI> create_text_area_ui(TextArea *c) = 0;
  virtual std::shared_ptr<ToolTipUI> create_tool_tip_ui(ToolTip *c) = 0;

protected:
  std::shared_ptr<Theme> theme;
  std::shared_ptr<Theme> theme_override;

  // A fresh, uninitialized theme of this look-and-feel's kind (the text or
  // sixel defaults), used by init_theme and load_theme.
  virtual std::shared_ptr<Theme> create_theme() const = 0;

  void init_theme(std::shared_ptr<Theme> const &theme) {
    this->theme = theme;
    theme->init();
    theme->finalize();
  }

public:
  // ---- static facade (routes through the global screen's look-and-feel) ----

  static std::shared_ptr<LookAndFeel> get_current() {
    return screen.get_look_and_feel();
  }

  static std::shared_ptr<Theme> get_current_theme() {
    return get_current()->get_theme();
  }

  template<typename T>
  static T get(std::string_view const &key, T const &default_value = { }) {
    return get_current_theme()->get<T>(key, default_value);
  }

  // The scoped key that overrides `key` for `c` in the current theme, or an
  // empty string when the theme has no scoped value.
  //   - a component's own Theme.Scope nests the components inside it, so the
  //     key's component prefix is replaced by the scope path;
  //   - the nearest ancestor's Theme.Scope nests its whole subtree, so the
  //     key keeps its component prefix under the scope.
  static std::string find_scoped_key(Component const *c, std::string_view key);

  template<typename T>
  static T get(Component const *c, std::string_view const &key, T const &default_value = { }) {
    if (auto *value = c->get_client_property<T>(key)) {
      return *value;
    }
    if (auto scoped = find_scoped_key(c, key); not scoped.empty()) {
      return get_current_theme()->get<T>(scoped, default_value);
    }
    return get<T>(key, default_value);
  }

  static std::shared_ptr<Icon> get_icon(std::string_view const &key) {
    return get_current_theme()->get_icon(key);
  }

  static std::shared_ptr<Border> get_border(std::string_view const &key) {
    return get_current_theme()->get_border(key);
  }

  static std::shared_ptr<Border> get_border(Component const *c, std::string_view const &key) {
    auto scoped = find_scoped_key(c, key);
    return get_current_theme()->get_border(scoped.empty() ? key : scoped);
  }

  template<typename T>
  static void put(std::string_view const &key, T &&value) {
    get_current_theme()->put(key, std::forward<T>(value));
  }

  template<typename T, typename ... Args>
  static std::shared_ptr<T> make_theme_resource(Args &&... args) {
    return get_current_theme()->make_shared_resource<T>(std::forward<Args>(args)...);
  }

  template<typename T>
  static constexpr std::enable_if_t<std::is_base_of_v<Themable, T>, T&&> make_theme_resource(T &&obj) {
    return get_current_theme()->make_resource(std::move(obj));
  }

  template<typename T>
  static void install(Component *c, const char *key, T &&value) {
    if (auto *property = c->get_property(key)) {
      if (not property->is_value_set()) {
        property->set_value(std::forward<T>(value), true);
      }
    }
  }

  static void install_border(Component *c, std::string_view const &key) {
    if (auto &&border = c->get_border(); not border or is_theme_resource(border)) {
      c->set_border(get_border(c, key));
    }
  }

  static void install_colors(Component *c, std::string_view const &background_color_key, std::string_view const &foreground_color_key) {
    if (auto &&background_color = c->get_background_color(); not background_color or is_theme_resource(background_color.value())) {
      c->set_background_color(get<std::optional<Color>>(background_color_key));
    }

    if (auto &&foreground_color = c->get_foreground_color(); not foreground_color or is_theme_resource(foreground_color.value())) {
      c->set_foreground_color(get<std::optional<Color>>(foreground_color_key));
    }
  }

  static std::shared_ptr<ActionMap> get_action_map(Component const *c);
  static std::shared_ptr<InputMap> get_input_map(Component const *c, Component::InputCondition condition);

  static void replace_input_map(Component *c, Component::InputCondition condition, std::shared_ptr<InputMap> const &new_map);
  static void replace_action_map(Component *c, std::shared_ptr<ActionMap> const &new_map);

  static std::shared_ptr<FrameUI> create_ui(Frame *c) {
    return get_current()->create_frame_ui(c);
  }
  static std::shared_ptr<PanelUI> create_ui(Panel *c) {
    return get_current()->create_panel_ui(c);
  }
  static std::shared_ptr<BusyIndicatorUI> create_ui(BusyIndicator *c) {
    return get_current()->create_busy_indicator_ui(c);
  }
  static std::shared_ptr<ButtonUI> create_ui(Button *c) {
    return get_current()->create_button_ui(c);
  }
  static std::shared_ptr<IconButtonUI> create_ui(IconButton *c) {
    return get_current()->create_icon_button_ui(c);
  }
  static std::shared_ptr<MenuItemUI> create_ui(MenuItem *c) {
    return get_current()->create_menu_item_ui(c);
  }
  static std::shared_ptr<MenuUI> create_ui(Menu *c) {
    return get_current()->create_menu_ui(c);
  }
  static std::shared_ptr<MenuBarUI> create_ui(MenuBar *c) {
    return get_current()->create_menu_bar_ui(c);
  }
  static std::shared_ptr<RootPaneUI> create_ui(RootPane *c) {
    return get_current()->create_root_pane_ui(c);
  }
  static std::shared_ptr<PopupMenuUI> create_ui(PopupMenu *c) {
    return get_current()->create_popup_menu_ui(c);
  }
  static std::shared_ptr<ComboBoxPopupUI> create_ui(ComboBox::Popup *c) {
    return get_current()->create_combo_box_popup_ui(c);
  }
  static std::shared_ptr<DropDownButtonUI> create_ui(DropDownButton *c) {
    return get_current()->create_drop_down_button_ui(c);
  }
  static std::shared_ptr<PopupMenuSeparatorUI> create_ui(PopupMenuSeparator *c) {
    return get_current()->create_popup_menu_separator_ui(c);
  }
  static std::shared_ptr<SeparatorUI> create_ui(Separator *c) {
    return get_current()->create_separator_ui(c);
  }
  static std::shared_ptr<ToggleButtonUI> create_ui(ToggleButton *c) {
    return get_current()->create_toggle_button_ui(c);
  }
  static std::shared_ptr<DialogUI> create_ui(Dialog *c) {
    return get_current()->create_dialog_ui(c);
  }
  static std::shared_ptr<SwitchUI> create_ui(Switch *c) {
    return get_current()->create_switch_ui(c);
  }
  static std::shared_ptr<TreeUI> create_ui(Tree *c) {
    return get_current()->create_tree_ui(c);
  }
  static std::shared_ptr<TableUI> create_ui(Table *c) {
    return get_current()->create_table_ui(c);
  }
  static std::shared_ptr<TreeTableUI> create_ui(TreeTable *c) {
    return get_current()->create_tree_table_ui(c);
  }
  static std::shared_ptr<MarkdownViewUI> create_ui(MarkdownView *c) {
    return get_current()->create_markdown_view_ui(c);
  }
  static std::shared_ptr<GraphViewUI> create_ui(GraphView *c) {
    return get_current()->create_graph_view_ui(c);
  }
  static std::shared_ptr<ImageViewUI> create_ui(ImageView *c) {
    return get_current()->create_image_view_ui(c);
  }
  static std::shared_ptr<VideoViewUI> create_ui(VideoView *c) {
    return get_current()->create_video_view_ui(c);
  }
  static std::shared_ptr<FileChooserUI> create_ui(FileChooser *c) {
    return get_current()->create_file_chooser_ui(c);
  }
  static std::shared_ptr<ComboBoxUI> create_ui(ComboBox *c) {
    return get_current()->create_combo_box_ui(c);
  }
  static std::shared_ptr<ColorChooserUI> create_ui(ColorChooser *c) {
    return get_current()->create_color_chooser_ui(c);
  }
  static std::shared_ptr<ScrollBarUI> create_ui(ScrollBar *c) {
    return get_current()->create_scroll_bar_ui(c);
  }
  static std::shared_ptr<ScrollPaneUI> create_ui(ScrollPane *c) {
    return get_current()->create_scroll_pane_ui(c);
  }
  static std::shared_ptr<SliderUI> create_ui(Slider *c) {
    return get_current()->create_slider_ui(c);
  }
  static std::shared_ptr<LevelBarUI> create_ui(LevelBar *c) {
    return get_current()->create_level_bar_ui(c);
  }
  static std::shared_ptr<ProgressBarUI> create_ui(ProgressBar *c) {
    return get_current()->create_progress_bar_ui(c);
  }
  static std::shared_ptr<SignalWaveUI> create_ui(SignalWave *c) {
    return get_current()->create_signal_wave_ui(c);
  }
  static std::shared_ptr<SplitPaneUI> create_ui(SplitPane *c) {
    return get_current()->create_split_pane_ui(c);
  }
  static std::shared_ptr<TabbedPaneUI> create_ui(TabbedPane *c) {
    return get_current()->create_tabbed_pane_ui(c);
  }
  static std::shared_ptr<StatusBarUI> create_ui(StatusBar *c) {
    return get_current()->create_status_bar_ui(c);
  }
  static std::shared_ptr<ListUI> create_ui(List *c) {
    return get_current()->create_list_ui(c);
  }
  static std::shared_ptr<TextFieldUI> create_ui(TextField *c) {
    return get_current()->create_text_field_ui(c);
  }
  static std::shared_ptr<SearchFieldUI> create_ui(SearchField *c) {
    return get_current()->create_search_field_ui(c);
  }
  static std::shared_ptr<PathFieldUI> create_ui(PathField *c) {
    return get_current()->create_path_field_ui(c);
  }
  static std::shared_ptr<TextAreaUI> create_ui(TextArea *c) {
    return get_current()->create_text_area_ui(c);
  }
  static std::shared_ptr<ToolTipUI> create_ui(ToolTip *c) {
    return get_current()->create_tool_tip_ui(c);
  }
};

}
