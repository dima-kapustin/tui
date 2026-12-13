#include "ThemeTreeModel.h"

#include "ThemeUtil.h"

#include <tui++/event/ChangeEvent.h>
#include <tui++/theme/BorderType.h>

#include <algorithm>
#include <cctype>
#include <string_view>
#include <utility>

namespace editor {

namespace {

std::string trim(std::string_view text) {
  while (not text.empty() and std::isspace(static_cast<unsigned char>(text.front()))) {
    text.remove_prefix(1);
  }
  while (not text.empty() and std::isspace(static_cast<unsigned char>(text.back()))) {
    text.remove_suffix(1);
  }
  return std::string(text);
}

// A one-line `Name: Color #RRGGBB` declaration is a root property, not a
// block, but it declares a value like a block does.
bool is_color_declaration(tui::ThemeDocument::Node const &node) {
  return node.is_property() and std::string_view(node.get_value()).starts_with("Color ");
}

bool is_global_item(tui::ThemeDocument::NodePtr const &node) {
  if (not node) {
    return false;
  }
  if (node->is_property()) {
    return true;
  }
  if (not node->is_block()) {
    return false;
  }
  return node->get_name() == "Font" or node->get_name() == "Shadow" or node->is_declaration();
}

// Display order inside a view-level group; the document keeps the order its
// lines were written in.
bool by_name(std::shared_ptr<ThemeItemNode> const &left, std::shared_ptr<ThemeItemNode> const &right) {
  return left->name < right->name;
}

// Rewrites a border block's fields to the class the header now names. The
// fields of the class left behind are meaningless for the new one; colors
// that have no fixed default follow the owning component.
void rewrite_border_fields(tui::ThemeDocument &document, editor::ThemeItemNode const &node, tui::theme::BorderType const &type) {
  auto block = node.source;
  if (not block or not block->is_block()) {
    return;
  }
  auto path = block->get_path();
  auto find_field = [&](std::string_view name) {
    return document.find(path + "." + std::string(name));
  };
  for (auto const &other : tui::theme::border_types()) {
    if (other.kind == type.kind) {
      continue;
    }
    for (auto const &field : other.fields) {
      auto kept = false;
      for (auto const &entry : type.fields) {
        kept = kept or entry.name == field.name;
      }
      if (not kept) {
        if (auto child = find_field(field.name); child and child->is_property()) {
          document.remove_property(child);
        }
      }
    }
  }
  auto foreground = std::string("#000000");
  for (auto ancestor = std::dynamic_pointer_cast<tui::ThemeDocument::Node>(block->get_parent()); ancestor;
       ancestor = std::dynamic_pointer_cast<tui::ThemeDocument::Node>(ancestor->get_parent())) {
    if (ancestor->get_path().empty()) {
      continue;
    }
    if (auto color = document.find(ancestor->get_path() + ".ForegroundColor"); color and color->is_property()) {
      foreground = color->get_value();
      break;
    }
  }
  for (auto const &field : type.fields) {
    if (find_field(field.name)) {
      continue;
    }
    auto value = std::string(field.default_value);
    if (value.empty()) {
      value = field.name == "HighlightColor" ? "#ffffff" : field.name == "ShadowColor" ? "#000000" : foreground;
    }
    document.add_property(block, field.name, value);
  }
}

}

std::string ThemeItemNode::raw_value() const {
  if (this->removed) {
    return this->removed_value;
  }
  return this->source ? this->source->get_value() : std::string { };
}

std::string const &ThemeItemNode::base() const {
  static auto const empty = std::string { };
  return this->source ? this->source->get_base() : empty;
}

std::string ThemeItemNode::declaration_type() const {
  if (not this->source) {
    return { };
  }
  if (is_color_declaration(*this->source)) {
    return "Color";
  }
  return this->source->declaration_type();
}

std::string ThemeItemNode::preview_target() const {
  if (this->is_global()) {
    return "Global";
  }
  return this->is_component_block() ? this->path : std::string { };
}

void ThemeItemNode::refresh_values() {
  if (this->source) {
    // The cached role follows the document: naming the Font/Shadow default
    // turns it into a declaration, and a one-line color declaration is one
    // even though it parses as a property.
    this->declaration = not this->declaration_type().empty();
    this->value_block = this->source->is_block() and editor::is_value_block(this->name);
  }
  this->name_value = tui::CellValue(this->name);

  if (this->is_property()) {
    auto raw = this->raw_value();
    this->value_value = editor::is_bool_value(raw) ? tui::CellValue(raw == "true") : tui::CellValue(raw);
  } else if (this->is_block()) {
    if (this->declaration) {
      this->value_value = tui::CellValue(": " + this->base());
    } else if (this->is_component_block() or this->is_border_block() or this->is_shadow_block()) {
      // The value cell shows the optional named base. A border block without
      // one is the default line border, the class the theme builds for it.
      auto base = this->base();
      if (base.empty() and this->is_border_block()) {
        base = "LineBorder";
      }
      this->value_value = base.empty() ? tui::CellValue() : tui::CellValue(": " + base);
    } else {
      this->value_value = tui::CellValue();
    }
  } else {
    this->value_value = tui::CellValue();
  }

  this->preview_value = tui::CellValue(this->preview_target());

  for (auto const &child : this->children) {
    child->refresh_values();
  }
}

ThemeTreeModel::ThemeTreeModel(std::shared_ptr<tui::ThemeDocument> document, bool show_inherited,
                               std::map<std::string, RemovedProperty> removed) :
    document(std::move(document)),
    show_inherited(show_inherited),
    removed_properties(std::move(removed)) {
  this->root = std::make_shared<ThemeItemNode>();
  this->root->kind = ThemeItemNode::Kind::ROOT;
  this->root->name = "Theme";

  auto global = std::make_shared<ThemeItemNode>();
  global->kind = ThemeItemNode::Kind::GLOBAL;
  global->name = "Global";
  global->path.clear();
  global->parent = this->root;
  this->root->children.push_back(global);

  if (auto doc_root = this->document->get_root()) {
    for (auto index = size_t { 0 }; index != doc_root->get_child_count(); ++index) {
      auto source = std::dynamic_pointer_cast<tui::ThemeDocument::Node>(doc_root->get_child(index));
      if (not source) {
        continue;
      }
      auto parent = is_global_item(source) ? global : this->root;
      auto view = build(source, parent);
      if (view) {
        parent->children.push_back(std::move(view));
      }
    }
  }
  add_removed_children(*global);
  // Global stays first - it is a view-level group, not a theme block - and the
  // rest of the root's children sort by name, as do the declarations inside
  // Global. Save still writes the document's file order.
  std::sort(this->root->children.begin() + 1, this->root->children.end(), by_name);
  std::sort(global->children.begin(), global->children.end(), by_name);
  refresh();
}

std::shared_ptr<ThemeItemNode> ThemeTreeModel::build(tui::ThemeDocument::NodePtr const &source, std::shared_ptr<ThemeItemNode> const &parent) {
  if (not source) {
    return { };
  }
  auto node = std::make_shared<ThemeItemNode>();
  node->kind = source->is_block() ? ThemeItemNode::Kind::BLOCK : ThemeItemNode::Kind::PROPERTY;
  node->source = source;
  node->name = source->get_name();
  node->path = source->get_path();
  node->declaration = source->is_declaration();
  node->value_block = source->is_block() and editor::is_value_block(node->name);
  node->parent = parent;
  if (source->is_block()) {
    build_children(*node);
  }
  return node;
}

void ThemeTreeModel::build_children(ThemeItemNode &node) {
  if (not node.source) {
    return;
  }
  for (auto index = size_t { 0 }; index != node.source->get_child_count(); ++index) {
    auto source = std::dynamic_pointer_cast<tui::ThemeDocument::Node>(node.source->get_child(index));
    auto parent = node.shared_from_this();
    auto child = build(source, parent);
    if (child) {
      node.children.push_back(std::move(child));
    }
  }
  add_removed_children(node);
  if (this->show_inherited) {
    build_inherited(node);
  }
}

void ThemeTreeModel::add_removed_children(ThemeItemNode &node) {
  auto removed = std::vector<std::pair<size_t, RemovedProperty const *>> { };
  for (auto const &[path, property] : this->removed_properties) {
    if (property.parent_path == node.path and not this->document->find(path)) {
      removed.emplace_back(property.position, &property);
    }
  }
  std::sort(removed.begin(), removed.end(), [](auto const &left, auto const &right) {
    return left.first < right.first;
  });
  for (auto const &[position, property] : removed) {
    auto row = std::make_shared<ThemeItemNode>();
    row->kind = ThemeItemNode::Kind::PROPERTY;
    row->name = property->name;
    row->path = property->parent_path.empty() ? property->name : property->parent_path + "." + property->name;
    row->removed = true;
    row->removed_value = property->value;
    row->parent = node.shared_from_this();
    auto at = std::min(position, node.children.size());
    node.children.insert(node.children.begin() + at, std::move(row));
  }
}

void ThemeTreeModel::rebuild_children(ThemeItemNode &node) {
  node.children.clear();
  build_children(node);
}

void ThemeTreeModel::collect_effective(std::string const &block_path, std::string const &prefix, std::map<std::string, tui::ThemeDocument::NodePtr> &out, std::unordered_set<std::string> &visiting) const {
  auto block = this->document->find(block_path);
  if (not block or not block->is_block() or not visiting.insert(block_path).second) {
    return;
  }
  if (auto base = this->document->resolve_base(block_path); not base.empty() and base != block_path) {
    collect_effective(base, prefix, out, visiting);
  }
  for (auto index = size_t { 0 }; index != block->get_child_count(); ++index) {
    auto child = std::dynamic_pointer_cast<tui::ThemeDocument::Node>(block->get_child(index));
    if (not child) {
      continue;
    }
    if (child->is_property()) {
      out[prefix + child->get_name()] = child;
    } else if (child->is_block()) {
      collect_effective(child->get_path(), prefix + child->get_name() + ".", out, visiting);
    }
  }
  visiting.erase(block_path);
}

bool ThemeTreeModel::is_cleared(std::string const &path) const {
  for (auto dot = path.find('.'); dot != std::string::npos; dot = path.find('.', dot + 1)) {
    auto node = this->document->find(path.substr(0, dot));
    if (node and node->is_property() and node->get_value() == "none") {
      return true;
    }
  }
  return false;
}

void ThemeTreeModel::build_inherited(ThemeItemNode &node) {
  auto value_block = node.is_border_block() or node.is_shadow_block();
  if (not node.is_component_block() and not value_block) {
    return;
  }
  auto base_path = this->document->resolve_base(node.path);
  if (base_path.empty()) {
    return;
  }
  auto base = this->document->find(base_path);
  if (not base or not base->is_block()) {
    return;
  }
  if (value_block) {
    // A value block may inherit a declaration of its own kind; the class a
    // border names (`Border: LineBorder`) is not a document block.
    auto expected = node.is_border_block() ? std::string("Border") : std::string("Shadow");
    if (not base->is_declaration() or base->declaration_type() != expected) {
      return;
    }
  } else if (base->is_declaration() or editor::is_value_block(base->get_name())) {
    return;
  }

  auto inherited = std::map<std::string, tui::ThemeDocument::NodePtr> { };
  auto visiting = std::unordered_set<std::string> { };
  collect_effective(base_path, { }, inherited, visiting);

  for (auto const &[relative, source] : inherited) {
    auto path = node.path + "." + relative;
    if (this->document->find(path) or this->removed_properties.contains(path) or this->is_cleared(path)) {
      continue;
    }
    // A whole structured value set on the derived block shadows every field
    // the base would otherwise contribute under that key.
    auto shadowed = false;
    for (auto dot = path.find('.'); dot != std::string::npos; dot = path.find('.', dot + 1)) {
      auto candidate = this->document->find(path.substr(0, dot));
      if (candidate and candidate->is_property()) {
        shadowed = true;
        break;
      }
    }
    if (shadowed) {
      continue;
    }

    auto row = std::make_shared<ThemeItemNode>();
    row->kind = ThemeItemNode::Kind::PROPERTY;
    row->source = source;
    row->name = relative;
    row->path = std::move(path);
    row->inherited = true;
    row->inherited_from = base_path;
    row->parent = node.shared_from_this();
    node.children.push_back(std::move(row));
  }
}

std::shared_ptr<tui::TreeNode> ThemeTreeModel::get_root() const {
  return this->root;
}

tui::CellValue const *ThemeTreeModel::get_value(std::shared_ptr<tui::TreeNode> const &node) const {
  return get_value_at(node, 0);
}

tui::CellValue const *ThemeTreeModel::get_value_at(std::shared_ptr<tui::TreeNode> const &node, size_t column) const {
  auto item = std::dynamic_pointer_cast<ThemeItemNode>(node);
  if (not item) {
    return &tui::empty_cell_value();
  }
  if (column == 0) {
    return &item->name_value;
  }
  if (column == 1) {
    return &item->value_value;
  }
  if (column == 2) {
    return &item->preview_value;
  }
  return &tui::empty_cell_value();
}

bool ThemeTreeModel::is_cell_editable(std::shared_ptr<tui::TreeNode> const &node, size_t column) const {
  auto item = std::dynamic_pointer_cast<ThemeItemNode>(node);
  if (not item or (column != 0 and column != 1)) {
    return false;
  }
  if (column == 0) {
    return item->is_renamable_global();
  }
  return item->is_base_editable() or (item->is_property() and not item->inherited and not item->removed);
}

tui::CellValue ThemeTreeModel::value_from_text(std::shared_ptr<tui::TreeNode> const &, size_t, std::string_view text) const {
  return tui::CellValue(std::string(text));
}

bool ThemeTreeModel::would_cycle(std::shared_ptr<ThemeItemNode> const &node, std::string_view descriptor) const {
  auto target = std::string(descriptor);
  if (auto dot = node->path.rfind('.'); dot != std::string::npos) {
    auto sibling = node->path.substr(0, dot + 1) + target;
    if (this->document->find(sibling)) {
      target = std::move(sibling);
    }
  }
  if (not this->document->find(target)) {
    return true;
  }
  auto current = target;
  for (auto guard = size_t { 0 }; guard != 64; ++guard) {
    if (current == node->path) {
      return true;
    }
    auto next = this->document->resolve_base(current);
    if (next.empty() or next == current) {
      return false;
    }
    current = std::move(next);
  }
  return true;
}

bool ThemeTreeModel::is_preceding(ThemeItemNode const &node, std::string_view candidate) const {
  if (not node.declaration or not node.source) {
    return true;
  }
  auto root = this->document->get_root();
  auto index_of = [root](std::string_view name) {
    for (auto index = size_t { 0 }; index != root->get_child_count(); ++index) {
      auto child = std::dynamic_pointer_cast<tui::ThemeDocument::Node>(root->get_child(index));
      if (child and child->is_block() and child->get_name() == name) {
        return index;
      }
    }
    return size_t(-1);
  };
  auto node_index = index_of(node.source->get_name());
  auto candidate_index = index_of(candidate);
  // The one-pass parser resolves an alias only against a declaration it has
  // already read.
  return node_index != size_t(-1) and candidate_index != size_t(-1) and candidate_index < node_index;
}

std::vector<std::string> ThemeTreeModel::base_candidates(std::shared_ptr<ThemeItemNode> const &node) const {
  auto result = std::vector<std::string> { };
  if (not node or not node->is_base_editable()) {
    return result;
  }
  auto add = [&](std::string const &descriptor, bool allow_missing) {
    if (descriptor.empty()) {
      return;
    }
    if (std::find(result.begin(), result.end(), descriptor) != result.end()) {
      return;
    }
    if (not allow_missing and would_cycle(node, descriptor)) {
      return;
    }
    result.push_back(descriptor);
  };

  if (node->is_border_block()) {
    for (auto const &type : tui::theme::border_types()) {
      add(std::string(type.name), true);
    }
    for (auto const &name : this->declarations("Border")) {
      if (name != node->name and this->is_preceding(*node, name)) {
        add(name, false);
      }
    }
    add(node->base(), true);
    return result;
  }
  if (node->is_shadow_block()) {
    for (auto const &name : this->declarations("Shadow")) {
      if (name != node->name and this->is_preceding(*node, name)) {
        add(name, false);
      }
    }
    add(node->base(), true);
    return result;
  }

  auto parent = node->parent.lock();
  // A known component inherits only from its own superclass (see
  // component_base); a component the themes do not know is left unfiltered.
  auto known = editor::is_known_component(node->name);
  auto mapped = editor::component_base(node->name);
  auto allowed = [known, mapped](std::string const &descriptor) {
    return not known or (mapped and descriptor == *mapped);
  };
  if (parent) {
    for (auto const &sibling : parent->children) {
      if (sibling != node and sibling->is_component_block() and allowed(sibling->name)) {
        add(sibling->name, false);
      }
    }
  }

  for (auto const &candidate : this->root->children) {
    if (candidate == node or not candidate->is_component_block() or not allowed(candidate->name)) {
      continue;
    }
    auto shadowed = false;
    if (parent and parent != this->root) {
      for (auto const &sibling : parent->children) {
        if (sibling != node and sibling->name == candidate->name) {
          shadowed = true;
          break;
        }
      }
    }
    if (not shadowed) {
      add(candidate->name, false);
    }
  }

  // A base the file already names stays selectable even when it is missing or
  // becomes a cycle after an external edit.
  add(node->base(), true);
  return result;
}

std::vector<std::string> ThemeTreeModel::declarations(std::string_view type) const {
  auto result = std::vector<std::string> { };
  auto root = this->document->get_root();
  for (auto index = size_t { 0 }; root and index != root->get_child_count(); ++index) {
    auto node = std::dynamic_pointer_cast<tui::ThemeDocument::Node>(root->get_child(index));
    if (not node) {
      continue;
    }
    if (node->is_block() and node->declaration_type() == std::string(type)) {
      result.push_back(node->get_name());
    } else if (type == "Color" and node->is_property() and std::string_view(node->get_value()).starts_with("Color ")) {
      result.push_back(node->get_name());
    }
  }
  return result;
}

std::optional<tui::Color> ThemeTreeModel::declared_color(std::string_view name) const {
  auto path = std::string(name);
  for (auto guard = size_t { 0 }; guard != 64; ++guard) {
    auto node = this->document->find(path);
    if (not node) {
      return std::nullopt;
    }
    auto value = std::string { };
    if (node->is_property()) {
      value = node->get_value();
      if (std::string_view(value).starts_with("Color ")) {
        value.erase(0, 6);
      }
    } else if (node->is_declaration() and node->get_base() == "Color") {
      auto inner = this->document->find(path + ".Value");
      if (not inner or not inner->is_property()) {
        return std::nullopt;
      }
      value = inner->get_value();
    } else {
      return std::nullopt;
    }
    if (is_hex_color(value)) {
      return parse_hex_color(value);
    }
    // The declaration names another one; resolve that the same way.
    if (value.empty() or value == path) {
      return std::nullopt;
    }
    path = std::move(value);
  }
  return std::nullopt;
}

void ThemeTreeModel::value_changed(std::shared_ptr<tui::TreeNode> const &node, size_t column, tui::CellValue value) {
  auto item = std::dynamic_pointer_cast<ThemeItemNode>(node);
  if (not item or not item->source) {
    return;
  }

  auto text = std::string { };
  if (auto string = value.get_if<std::string>()) {
    text = *string;
  } else if (auto flag = value.get_if<bool>()) {
    text = *flag ? "true" : "false";
  } else {
    tui::format_cell_value(value, text);
  }

  if (column == 0) {
    if (not item->is_renamable_global()) {
      return;
    }
    auto name = trim(text);
    if (name == item->name or not is_identifier(name) or is_reserved_declaration_name(name)) {
      refresh();
      return;
    }
    // Naming an unnamed default keeps its type in the header: Font { becomes
    // Body: Font {.
    if (item->source->is_block() and item->source->get_base().empty() and
        (item->name == "Font" or item->name == "Shadow")) {
      this->document->set_base(item->source, item->name);
    }
    if (not this->document->rename_declaration(item->source, name)) {
      refresh();
      return;
    }
    // The document renamed its block or property and every reference; the view
    // nodes mirror the document paths, which the rename moved.
    auto update = [](ThemeItemNode &current, auto &self) -> void {
      if (current.source) {
        current.name = current.source->get_name();
        current.path = current.source->get_path();
      }
      for (auto const &child : current.children) {
        self(*child, self);
      }
    };
    update(*item, update);
    // A renamed declaration moves to its place in the sorted Global group; the
    // change event rebuilds the rows and follows the selected node.
    if (auto parent = item->parent.lock(); parent and parent->is_global()) {
      std::sort(parent->children.begin(), parent->children.end(), by_name);
    }
    refresh();
    fire_event<tui::ChangeEvent>(shared_from_this());
    return;
  }
  if (column != 1) {
    return;
  }

  if (item->is_property()) {
    this->document->set_value(item->source, text);
  } else if (item->is_base_editable()) {
    auto base = trim(text);
    if (base == ":" or base == ": (none)") {
      base.clear();
    } else if (base.starts_with(": ")) {
      base = trim(std::string_view(base).substr(2));
      if (base == "(none)") {
        base.clear();
      }
    }
    auto previous = item->base();
    // The `: LineBorder` item names the default an empty suffix already
    // means; picking it on such a block must not write the suffix.
    if (item->is_border_block() and base == "LineBorder" and previous.empty()) {
      base.clear();
    }
    this->document->set_base(item->source, base);
    if (item->is_border_block() and base != previous) {
      if (auto type = tui::theme::border_type(base)) {
        rewrite_border_fields(*this->document, *item, *type);
      }
    }
    if (item->is_border_block() or item->is_shadow_block()) {
      this->rebuild_children(*item);
    }
  } else {
    return;
  }

  refresh();
  fire_event<tui::ChangeEvent>(shared_from_this());
}

void ThemeTreeModel::refresh() {
  this->root->refresh_values();
}

}
