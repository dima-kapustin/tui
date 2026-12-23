#pragma once

#include <memory>

namespace tui::demo {

class DemoPage;

enum class WidgetGroup {
  TEXT_STYLE,
  ALIGNMENT,
  SNAPPING,
  COMBO_BOXES,
  TEXT_FIELD,
  SWITCH_BUTTON,
  DIALOGS,
};

std::shared_ptr<DemoPage> make_background_page();
std::shared_ptr<DemoPage> make_button_page();
std::shared_ptr<DemoPage> make_color_chooser_page();
std::shared_ptr<DemoPage> make_fade_page();
std::shared_ptr<DemoPage> make_file_chooser_page();
std::shared_ptr<DemoPage> make_image_view_page();
std::shared_ptr<DemoPage> make_list_page();
std::shared_ptr<DemoPage> make_markdown_page();
std::shared_ptr<DemoPage> make_menu_bar_page();
std::shared_ptr<DemoPage> make_microphone_page();
std::shared_ptr<DemoPage> make_progress_bar_page();
std::shared_ptr<DemoPage> make_scroll_pane_page();
std::shared_ptr<DemoPage> make_sixel_font_page();
std::shared_ptr<DemoPage> make_sound_page();
std::shared_ptr<DemoPage> make_status_bar_page();
std::shared_ptr<DemoPage> make_symbols_page();
std::shared_ptr<DemoPage> make_tabbed_pane_page();
std::shared_ptr<DemoPage> make_table_page();
std::shared_ptr<DemoPage> make_tree_table_page();
std::shared_ptr<DemoPage> make_cell_spans_page();
std::shared_ptr<DemoPage> make_text_area_page();
std::shared_ptr<DemoPage> make_text_effects_page();
std::shared_ptr<DemoPage> make_tree_page();
std::shared_ptr<DemoPage> make_video_page();
std::shared_ptr<DemoPage> make_widgets_page(WidgetGroup group);

}
