#include "Catalog.h"

#include "pages/Pages.h"

#include <tui++/tree/DefaultMutableTreeNode.h>

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>

namespace tui::demo {

namespace {

std::string_view node_text(std::shared_ptr<TreeNode> const &node) {
  if (auto mutable_node = std::dynamic_pointer_cast<DefaultMutableTreeNode>(node)) {
    if (auto const *text = mutable_node->get_value().get_if<std::string>()) {
      return *text;
    }
  }
  return { };
}

// Sorts each level by its node text and recurses into the groups, so the
// browser reads alphabetically from the root down.
void sort_tree(std::shared_ptr<DefaultMutableTreeNode> const &node) {
  auto children = std::vector<std::shared_ptr<TreeNode>> { };
  auto count = node->get_child_count();
  children.reserve(count);
  for (auto i = std::size_t { 0 }; i != count; ++i) {
    children.push_back(node->get_child(i));
  }

  node->remove_all();
  std::sort(children.begin(), children.end(), [](auto const &left, auto const &right) {
    return node_text(left) < node_text(right);
  });
  for (auto &&child : children) {
    node->add(child);
    if (auto mutable_child = std::dynamic_pointer_cast<DefaultMutableTreeNode>(child)) {
      sort_tree(mutable_child);
    }
  }
}

// The first page in tree order: the browser opens on it, so the selection is
// always a visible leaf rather than a page id that may sort elsewhere.
bool find_first_page(std::shared_ptr<DefaultMutableTreeNode> const &node, Catalog &catalog) {
  if (auto found = catalog.node_page.find(node.get()); found != catalog.node_page.end()) {
    catalog.default_page = catalog.pages[found->second].id;
    return true;
  }
  for (auto i = size_t { 0 }; i != node->get_child_count(); ++i) {
    if (auto child = std::dynamic_pointer_cast<DefaultMutableTreeNode>(node->get_child(i))) {
      if (find_first_page(child, catalog)) {
        return true;
      }
    }
  }
  return false;
}

}

Catalog make_catalog() {
  auto catalog = Catalog { };
  catalog.root = make_tree_node("tui++");

  auto add_category = [&](char const *title) {
    auto node = make_tree_node(title);
    catalog.root->add(node);
    return node;
  };

  auto add_page = [&](std::shared_ptr<DefaultMutableTreeNode> const &category, std::string id, std::string title,
                      std::function<std::shared_ptr<DemoPage>()> make) {
    auto node = make_tree_node(title);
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
  add_page(controls, "progress-bar", "Progress bar", make_progress_bar_page);
  add_page(controls, "tabbed-pane", "Tabbed pane", make_tabbed_pane_page);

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
#if defined(TUI_DEMO_EFFECTS)
  add_page(rendering, "fade", "Fade", make_fade_page);
  add_page(rendering, "text-effects", "Text effects", make_text_effects_page);
#endif

#if (defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO) or (defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO)
  auto media = add_category("Media");
#if defined(TUI_ENABLE_VIDEO) and TUI_ENABLE_VIDEO
  add_page(media, "video", "Video", make_video_page);
#endif
#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO
  add_page(media, "microphone", "Microphone", make_microphone_page);
#endif
#if defined(TUI_ENABLE_AUDIO) and TUI_ENABLE_AUDIO
  add_page(media, "sound", "Sound", make_sound_page);
#endif
#endif

  sort_tree(catalog.root);
  find_first_page(catalog.root, catalog);
  return catalog;
}

}
