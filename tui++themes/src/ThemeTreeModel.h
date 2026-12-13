#pragma once

#include <tui++/CellValue.h>
#include <tui++/Color.h>
#include <tui++/theme/ThemeDocument.h>
#include <tui++/table/TreeTableModel.h>
#include <tui++/tree/TreeNode.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace editor {

// One row of the editor's tree. A real row points at the ThemeDocument node it
// wraps; the root and the Global group are view-level nodes, and the editor
// hides the root so its children are the top-level rows. The cached cell
// values are refreshed from the document whenever the model changes.
class ThemeItemNode: public tui::TreeNode, public std::enable_shared_from_this<ThemeItemNode> {
public:
  enum class Kind {
    ROOT,
    GLOBAL,
    BLOCK,
    PROPERTY
  };

  Kind kind = Kind::ROOT;
  std::shared_ptr<tui::ThemeDocument::Node> source;
  std::string name;
  std::string path;
  bool declaration = false;
  bool value_block = false;
  bool inherited = false;
  // A property the editor reverted: its document node is gone (the source is
  // null), but the view keeps the row so '+' can put it back.
  bool removed = false;
  std::string removed_value;
  std::string inherited_from;
  std::weak_ptr<ThemeItemNode> parent;
  std::vector<std::shared_ptr<ThemeItemNode>> children;

  tui::CellValue name_value;
  tui::CellValue value_value;
  tui::CellValue preview_value;

  std::shared_ptr<tui::TreeNode> get_parent() const override {
    return this->parent.lock();
  }

  size_t get_child_count() const override {
    return this->children.size();
  }

  std::shared_ptr<tui::TreeNode> get_child(size_t index) const override {
    return index < this->children.size() ? this->children[index] : nullptr;
  }

  bool is_root() const {
    return this->kind == Kind::ROOT;
  }

  bool is_global() const {
    return this->kind == Kind::GLOBAL;
  }

  bool is_block() const {
    return this->kind == Kind::BLOCK;
  }

  bool is_property() const {
    return this->kind == Kind::PROPERTY;
  }

  bool is_removed() const {
    return this->removed;
  }

  bool is_component_block() const {
    return this->is_block() and not this->declaration and not this->value_block;
  }

  // A border or shadow value block: the inline `Border { ... }` / `Shadow { ... }`
  // under a component, or a top-level declaration of either.
  bool is_border_block() const {
    return this->is_block() and this->source and
        (this->name == "Border" or this->source->declaration_type() == "Border");
  }

  bool is_shadow_block() const {
    return this->is_block() and this->source and
        (this->name == "Shadow" or this->source->declaration_type() == "Shadow");
  }

  bool is_base_editable() const {
    return this->source != nullptr and
        (this->is_component_block() or this->is_border_block() or this->is_shadow_block());
  }

  // A root declaration (`Thin: LineBorder`, `Accent: Color #...`) or one of
  // the two unnamed defaults (`Font { }`, `Shadow { }`): a row whose name the
  // tree edits in place.
  bool is_renamable_global() const {
    if (not this->source or this->is_root() or this->is_global()) {
      return false;
    }
    auto parent = std::dynamic_pointer_cast<tui::ThemeDocument::Node>(this->source->get_parent());
    if (not parent or not parent->is_root()) {
      return false;
    }
    if (this->declaration) {
      return true;
    }
    return this->source->is_block() and this->source->get_base().empty() and
        (this->name == "Font" or this->name == "Shadow");
  }

  std::string raw_value() const;

  std::string const &base() const;

  // The value type this row declares (`Border`, `Color`, `Font`), or empty.
  // A one-line `Accent: Color #RRGGBB` root property declares a color just as
  // a block declares its type.
  std::string declaration_type() const;

  std::string preview_target() const;

  void refresh_values();
};

// A property the editor removed from the document but still shows, struck out,
// so '+' can restore it. `position` is the child index it held in its block.
struct RemovedProperty {
  std::string parent_path;
  std::string name;
  std::string value;
  size_t position = 0;
};

class ThemeTreeModel: public tui::TreeTableModel {
public:
  explicit ThemeTreeModel(std::shared_ptr<tui::ThemeDocument> document, bool show_inherited = false,
                          std::map<std::string, RemovedProperty> removed = { });

  std::shared_ptr<tui::TreeNode> get_root() const override;

  tui::CellValue const *get_value(std::shared_ptr<tui::TreeNode> const &node) const override;

  tui::CellValue const *get_value_at(std::shared_ptr<tui::TreeNode> const &node, size_t column) const override;

  bool is_cell_editable(std::shared_ptr<tui::TreeNode> const &node, size_t column) const override;

  tui::CellValue value_from_text(std::shared_ptr<tui::TreeNode> const &node, size_t column, std::string_view text) const override;

  void value_changed(std::shared_ptr<tui::TreeNode> const &node, size_t column, tui::CellValue value) override;

  // The descriptors a block's `: Name` suffix may name, in display order. A
  // component gets sibling blocks first, then the unshadowed root blocks; a
  // border or shadow block gets its class names and the declarations of its
  // kind. The current base is kept even when it is missing or a cycle.
  std::vector<std::string> base_candidates(std::shared_ptr<ThemeItemNode> const &node) const;

  // The names of the top-level declarations of `type`, in file order: a block
  // declaring that value type or a border class, an alias of one, and for
  // "Color" also the one-line `Name: Color #RRGGBB` properties.
  std::vector<std::string> declarations(std::string_view type) const;

  // The color declaration `name` resolves to, following a reference to another
  // color declaration; empty when `name` declares no color.
  std::optional<tui::Color> declared_color(std::string_view name) const;

  // Refreshes every row's cached values; called after a document edit.
  void refresh();

  std::shared_ptr<ThemeItemNode> get_root_item() const {
    return this->root;
  }

private:
  std::shared_ptr<tui::ThemeDocument> document;
  std::shared_ptr<ThemeItemNode> root;
  bool show_inherited = false;
  std::map<std::string, RemovedProperty> removed_properties;

  std::shared_ptr<ThemeItemNode> build(tui::ThemeDocument::NodePtr const &source, std::shared_ptr<ThemeItemNode> const &parent);
  bool is_preceding(ThemeItemNode const &node, std::string_view candidate) const;
  void build_children(ThemeItemNode &node);
  void add_removed_children(ThemeItemNode &node);
  void rebuild_children(ThemeItemNode &node);
  void build_inherited(ThemeItemNode &node);
  void collect_effective(std::string const &block_path, std::string const &prefix, std::map<std::string, tui::ThemeDocument::NodePtr> &out, std::unordered_set<std::string> &visiting) const;
  bool is_cleared(std::string const &path) const;
  bool would_cycle(std::shared_ptr<ThemeItemNode> const &node, std::string_view descriptor) const;
};

}
