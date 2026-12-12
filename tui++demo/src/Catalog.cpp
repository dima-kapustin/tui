#include "Catalog.h"

#include "pages/Pages.h"

#include <tui++/tree/DefaultMutableTreeNode.h>

#include <utility>

namespace demo {

Catalog make_catalog() {
  auto catalog = Catalog { };
  catalog.root = tui::make_tree_node("tui++");

  auto add_category = [&](char const *title) {
    auto node = tui::make_tree_node(title);
    catalog.root->add(node);
    return node;
  };

  auto add_page = [&](std::shared_ptr<tui::DefaultMutableTreeNode> const &category, std::string id, std::string title,
                      std::function<std::shared_ptr<DemoPage>()> make) {
    auto node = tui::make_tree_node(title);
    category->add(node);
    auto index = catalog.pages.size();
    catalog.node_page[node.get()] = index;
    catalog.pages.push_back(PageEntry { std::move(id), std::move(title), std::move(make), node });
    return node;
  };

  auto controls = add_category("Controls");
  add_page(controls, "text-style", "Text style", [] {
    return make_widgets_page(WidgetGroup::TEXT_STYLE);
  });
  add_page(controls, "alignment", "Alignment", [] {
    return make_widgets_page(WidgetGroup::ALIGNMENT);
  });
  add_page(controls, "snapping", "Snapping", [] {
    return make_widgets_page(WidgetGroup::SNAPPING);
  });
  add_page(controls, "combo-boxes", "Combo boxes", [] {
    return make_widgets_page(WidgetGroup::COMBO_BOXES);
  });
  add_page(controls, "text-field", "Text field", [] {
    return make_widgets_page(WidgetGroup::TEXT_FIELD);
  });
  add_page(controls, "switch", "Switch and button", [] {
    return make_widgets_page(WidgetGroup::SWITCH_BUTTON);
  });
  add_page(controls, "dialogs", "Dialogs", [] {
    return make_widgets_page(WidgetGroup::DIALOGS);
  });
  add_page(controls, "color-chooser", "Color chooser", make_color_chooser_page);
  add_page(controls, "button", "Button", make_button_page);
  add_page(controls, "list", "List", make_list_page);

  auto views = add_category("Views");
  add_page(views, "tree", "Tree", make_tree_page);
  auto table = add_page(views, "table", "Table", make_table_page);
  add_page(table, "tree-table", "Tree table", make_tree_table_page);
  add_page(table, "cell-spans", "Cell spans", make_cell_spans_page);
  add_page(views, "text-area", "Text area", make_text_area_page);
  add_page(views, "markdown", "Markdown", make_markdown_page);
  add_page(views, "scroll-pane", "Scroll pane", make_scroll_pane_page);

  auto application = add_category("Application");
  add_page(application, "menu-bar", "Menu bar", make_menu_bar_page);
  add_page(application, "status-bar", "Status bar", make_status_bar_page);
  add_page(application, "file-chooser", "File chooser", make_file_chooser_page);

  auto rendering = add_category("Rendering");
  add_page(rendering, "background", "Background", make_background_page);
  add_page(rendering, "image-view", "Image view", make_image_view_page);
  add_page(rendering, "symbols", "Symbols", make_symbols_page);
  add_page(rendering, "sixel-font", "Sixel font", make_sixel_font_page);

#if (defined(TUI_ENABLE_VIDEO) && TUI_ENABLE_VIDEO) || (defined(TUI_ENABLE_AUDIO) && TUI_ENABLE_AUDIO)
  auto media = add_category("Media");
#if defined(TUI_ENABLE_VIDEO) && TUI_ENABLE_VIDEO
  add_page(media, "video", "Video", make_video_page);
#endif
#if defined(TUI_ENABLE_AUDIO) && TUI_ENABLE_AUDIO
  add_page(media, "microphone", "Microphone", make_microphone_page);
#endif
#if defined(TUI_ENABLE_VIDEO) && TUI_ENABLE_VIDEO && defined(TUI_ENABLE_AUDIO) && TUI_ENABLE_AUDIO
  add_page(media, "sound", "Sound", make_sound_page);
#endif
#endif

  catalog.default_page = "text-style";
  return catalog;
}

}
