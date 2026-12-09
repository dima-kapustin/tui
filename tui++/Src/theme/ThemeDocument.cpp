#include <tui++/theme/ThemeDocument.h>

#include <tui++/theme/BorderType.h>

#include "ThemeSyntax.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <utility>

namespace tui {

using theme_syntax::is_identifier;
using theme_syntax::trim;

bool ThemeDocument::Node::theme_value_type(std::string_view text) {
  return theme_syntax::is_value_type(text);
}

std::string ThemeDocument::Node::declaration_type() const {
  auto owner = this->parent.lock();
  if (this->kind != Kind::BLOCK or not owner or not owner->is_root()) {
    return { };
  }
  // The root children are in file order, and the parser resolves a name only
  // after its declaration: an alias may name a preceding declaration only.
  auto self_index = size_t(-1);
  for (auto index = size_t { 0 }; index != owner->get_child_count(); ++index) {
    if (owner->get_child(index).get() == this) {
      self_index = index;
      break;
    }
  }
  if (self_index == size_t(-1)) {
    return { };
  }
  auto limit = self_index;
  auto name = this->base;
  for (auto guard = size_t { 0 }; guard != 64 and not name.empty(); ++guard) {
    if (theme_value_type(name)) {
      return name;
    }
    if (tui::theme::is_border_type(name)) {
      return "Border";
    }
    auto found = std::shared_ptr<Node> { };
    auto found_index = size_t(-1);
    for (auto index = size_t { 0 }; index != limit; ++index) {
      auto child = std::dynamic_pointer_cast<Node>(owner->get_child(index));
      if (not child or child->name != name) {
        continue;
      }
      if (child->kind == Kind::BLOCK) {
        found = std::move(child);
        found_index = index;
        break;
      }
      // A one-line `Name: Color #RRGGBB` declaration is a property.
      if (child->kind == Kind::PROPERTY and std::string_view(child->value).starts_with("Color ")) {
        return "Color";
      }
      break;
    }
    if (found_index == size_t(-1)) {
      return { };
    }
    limit = found_index;
    name = found->base;
  }
  return { };
}

std::shared_ptr<TreeNode> ThemeDocument::Node::get_parent() const {
  return this->parent.lock();
}

size_t ThemeDocument::Node::get_child_count() const {
  return this->children.size();
}

std::shared_ptr<TreeNode> ThemeDocument::Node::get_child(size_t index) const {
  return index < this->children.size() ? this->children[index] : nullptr;
}

ThemeDocument::ThemeDocument() :
    root(std::make_shared<Node>()) {
}

bool ThemeDocument::load_file(std::string_view path) {
  auto file = std::ifstream { std::string(path), std::ios::binary };
  if (not file) {
    return false;
  }
  auto buffer = std::stringstream { };
  buffer << file.rdbuf();
  load_text(buffer.str());
  return true;
}

void ThemeDocument::load_text(std::string_view text) {
  this->lines.clear();
  this->insertions.clear();
  this->deleted_lines.clear();
  this->root = std::make_shared<Node>();
  this->line_ending = text.find("\r\n") != std::string_view::npos ? "\r\n" : "\n";

  for (auto offset = std::size_t { 0 }; offset <= text.size();) {
    auto end = text.find('\n', offset);
    if (end == std::string_view::npos) {
      this->lines.emplace_back(text.substr(offset));
      break;
    }
    auto line = text.substr(offset, end - offset);
    if (not line.empty() and line.back() == '\r') {
      line.remove_suffix(1);
    }
    this->lines.emplace_back(line);
    offset = end + 1;
  }

  auto stack = std::vector<NodePtr> { this->root };
  for (auto line_index = size_t { 0 }; line_index != this->lines.size(); ++line_index) {
    auto raw = std::string_view { this->lines[line_index] };
    auto line = trim(raw);
    if (line.empty() or line.starts_with("#") or line.starts_with("//")) {
      continue;
    }
    if (line == "}") {
      if (stack.size() > 1) {
        stack.back()->end_line = line_index;
        stack.pop_back();
      }
      continue;
    }

    auto indent = std::string { raw.substr(0, raw.find_first_not_of(" \t") == std::string_view::npos ? raw.size() : raw.find_first_not_of(" \t")) };

    if (line.back() == '{') {
      auto header = trim(line.substr(0, line.size() - 1));
      auto separator = header.find(':');
      auto name = trim(header.substr(0, separator));
      if (not is_identifier(name)) {
        continue;
      }
      auto node = std::make_shared<Node>();
      node->kind = Node::Kind::BLOCK;
      node->name = std::string(name);
      node->base = separator == std::string_view::npos ? std::string { } : std::string(trim(header.substr(separator + 1)));
      node->indent = std::move(indent);
      node->line = line_index;
      auto parent = stack.back();
      node->path = parent->path.empty() ? node->name : parent->path + "." + node->name;
      node->parent = parent;
      parent->children.push_back(node);
      stack.push_back(std::move(node));
      continue;
    }

    auto separator = line.find(':');
    if (separator == std::string_view::npos) {
      continue;
    }
    auto name = trim(line.substr(0, separator));
    if (not is_identifier(name)) {
      continue;
    }
    auto rest = trim(line.substr(separator + 1));
    auto comment_at = rest.find(" //");
    auto comment = std::string { };
    if (comment_at != std::string_view::npos) {
      comment = std::string { rest.substr(comment_at + 1) };
      rest = trim(rest.substr(0, comment_at));
    }
    if (rest.empty()) {
      continue;
    }

    auto node = std::make_shared<Node>();
    node->kind = Node::Kind::PROPERTY;
    node->name = std::string(name);
    node->value = std::string(rest);
    node->comment = std::move(comment);
    node->indent = std::move(indent);
    node->line = line_index;
    auto parent = stack.back();
    node->path = parent->path.empty() ? node->name : parent->path + "." + node->name;
    node->parent = parent;
    parent->children.push_back(std::move(node));
  }

  // A block without a closing brace ends at the file's end; add_property then
  // appends its line rather than losing it.
  auto finish = [&](NodePtr const &node, auto &self) -> void {
    if (node->kind == Node::Kind::BLOCK and node->end_line == Node::no_line) {
      node->end_line = this->lines.size();
    }
    for (auto const &child : node->children) {
      self(child, self);
    }
  };
  finish(this->root, finish);
}

std::string ThemeDocument::make_line(Node const &node) {
  if (node.kind == Node::Kind::PROPERTY) {
    auto result = node.indent + node.name + ": " + node.value;
    if (not node.comment.empty()) {
      result += " ";
      result += node.comment;
    }
    return result;
  }
  if (node.kind == Node::Kind::BLOCK) {
    auto result = node.indent + node.name;
    if (not node.base.empty()) {
      result += ": ";
      result += node.base;
    }
    result += " {";
    return result;
  }
  return { };
}

void ThemeDocument::mark_dirty(Node &node) {
  node.dirty = true;
  node.rendered = make_line(node);
}

std::string ThemeDocument::text() const {
  auto dirty = std::map<size_t, std::string> { };
  auto visit = [&dirty](NodePtr const &node, auto &self) -> void {
    if (node->is_dirty() and node->has_line()) {
      dirty[node->get_line()] = node->get_rendered_line();
    }
    for (auto index = size_t { 0 }; index != node->get_child_count(); ++index) {
      if (auto child = std::dynamic_pointer_cast<Node>(node->get_child(index))) {
        self(child, self);
      }
    }
  };
  visit(this->root, visit);

  auto text = std::string { };
  auto append = [&text, this](std::string_view line) {
    if (not text.empty()) {
      text += this->line_ending;
    }
    text += line;
  };
  for (auto index = size_t { 0 }; index <= this->lines.size(); ++index) {
    if (auto found = this->insertions.find(index); found != this->insertions.end()) {
      for (auto const &insertion : found->second) {
        if (not insertion.owner) {
          continue;
        }
        for (auto const &line : render_node(*insertion.owner)) {
          append(line);
        }
      }
    }
    if (index == this->lines.size()) {
      break;
    }
    if (this->deleted_lines.contains(index)) {
      continue;
    }
    if (auto found = dirty.find(index); found != dirty.end()) {
      append(found->second);
    } else {
      append(this->lines[index]);
    }
  }
  return text;
}

bool ThemeDocument::save(std::string_view path) const {
  auto file = std::ofstream { std::string(path), std::ios::binary | std::ios::trunc };
  if (not file) {
    return false;
  }
  auto out = text();
  file.write(out.data(), std::streamsize(out.size()));
  return bool(file);
}

std::string ThemeDocument::resolve_base(std::string_view path) const {
  auto node = find(path);
  if (not node or not node->is_block() or node->get_base().empty()) {
    return { };
  }
  return theme_syntax::resolve_base(node->get_path(), node->get_base(), [this](std::string_view candidate) {
    return bool(find(candidate));
  });
}

ThemeDocument::NodePtr ThemeDocument::find(std::string_view path) const {
  auto visit = [path](NodePtr const &node, auto &self) -> NodePtr {
    if (node->get_path() == path) {
      return node;
    }
    for (auto index = size_t { 0 }; index != node->get_child_count(); ++index) {
      if (auto child = std::dynamic_pointer_cast<Node>(node->get_child(index))) {
        if (auto found = self(child, self)) {
          return found;
        }
      }
    }
    return { };
  };
  return visit(this->root, visit);
}

void ThemeDocument::set_value(NodePtr const &node, std::string_view value) {
  if (not node or not node->is_property()) {
    return;
  }
  node->value = std::string(trim(value));
  if (node->has_line()) {
    mark_dirty(*node);
  }
}

void ThemeDocument::set_base(NodePtr const &node, std::string_view base) {
  if (not node or not node->is_block()) {
    return;
  }
  node->base = std::string(trim(base));
  if (node->has_line()) {
    mark_dirty(*node);
  }
}

bool ThemeDocument::rename_declaration(NodePtr const &node, std::string_view new_name) {
  if (not node or (not node->is_block() and not node->is_property()) or not is_identifier(new_name)) {
    return false;
  }
  auto parent = node->parent.lock();
  if (not parent or not parent->is_root()) {
    return false;
  }
  auto name = std::string(trim(new_name));
  auto old_name = node->name;
  if (name == old_name) {
    return true;
  }
  if (find(name)) {
    return false;
  }

  auto repath = [](Node &current, std::string const &path, auto &self) -> void {
    current.path = path;
    for (auto const &child : current.children) {
      if (auto child_node = std::dynamic_pointer_cast<Node>(child)) {
        self(*child_node, path + "." + child_node->name, self);
      }
    }
  };
  node->name = name;
  repath(*node, name, repath);
  if (node->has_line()) {
    mark_dirty(*node);
  }

  // References are bare names: a header that inherits the declaration
  // (`Alias: Thin`, `Border: Thin { ... }`) and a property value that names it
  // as a whole (`Border: Thin`, `BackgroundColor: Accent`).
  auto rewrite = [&](NodePtr const &current, auto &self) -> void {
    if (current != node) {
      if (current->is_block() and current->base == old_name) {
        current->base = name;
        if (current->has_line()) {
          mark_dirty(*current);
        }
      } else if (current->is_property() and current->value == old_name) {
        current->value = name;
        if (current->has_line()) {
          mark_dirty(*current);
        }
      }
    }
    for (auto const &child : current->children) {
      if (auto child_node = std::dynamic_pointer_cast<Node>(child)) {
        self(child_node, self);
      }
    }
  };
  rewrite(this->root, rewrite);
  return true;
}

ThemeDocument::NodePtr ThemeDocument::add_property(NodePtr const &block, std::string_view name, std::string_view value) {
  if (not block or not block->is_block() or not is_identifier(name)) {
    return { };
  }
  auto path = block->path.empty() ? std::string(name) : block->path + "." + std::string(name);
  if (auto existing = find(path)) {
    if (existing->is_property()) {
      set_value(existing, value);
      return existing;
    }
    return { };
  }

  auto node = std::make_shared<Node>();
  node->kind = Node::Kind::PROPERTY;
  node->name = std::string(name);
  node->path = std::move(path);
  node->value = std::string(trim(value));
  node->indent = block->indent + "    ";
  node->parent = block;
  block->children.push_back(node);

  if (not is_inserted(*block)) {
    auto at = block->end_line == Node::no_line ? this->lines.size() : block->end_line;
    this->insertions[at].push_back(Insertion { node.get() });
  }
  return node;
}

ThemeDocument::NodePtr ThemeDocument::add_block(NodePtr const &block, std::string_view name, std::string_view base) {
  if (not block) {
    return { };
  }
  return insert_block(block, block->get_child_count(), name, base);
}

ThemeDocument::NodePtr ThemeDocument::insert_block(NodePtr const &parent, size_t index, std::string_view name, std::string_view base) {
  if (not parent or (not parent->is_block() and not parent->is_root()) or not is_identifier(name)) {
    return { };
  }
  auto path = parent->path.empty() ? std::string(name) : parent->path + "." + std::string(name);
  if (auto existing = find(path)) {
    if (existing->is_block()) {
      return existing;
    }
    // `Name: none` is the explicit "no object"; adding the block replaces it.
    if (not existing->is_property() or existing->get_value() != "none" or not remove_property(existing)) {
      return { };
    }
  }

  auto node = std::make_shared<Node>();
  node->kind = Node::Kind::BLOCK;
  node->name = std::string(name);
  node->path = std::move(path);
  node->base = std::string(trim(base));
  node->indent = parent->is_root() ? std::string { } : parent->indent + "    ";
  node->parent = parent;
  index = std::min(index, parent->children.size());
  parent->children.insert(parent->children.begin() + std::ptrdiff_t(index), node);

  // A block added to a real block is an insertion of its own; one added to an
  // inserted block is rendered by that ancestor's insertion.
  if (not is_inserted(*parent)) {
    auto at = parent->end_line == Node::no_line ? this->lines.size() : parent->end_line;
    if (parent->is_root()) {
      // A declaration must be read before the components that use it: render
      // it before the sibling the index names, at the end when it names none.
      // Siblings inserted earlier have no line yet; the first real one after
      // the index carries the line they all render at.
      at = this->lines.size();
      for (auto next = index + 1; next < parent->children.size(); ++next) {
        if (parent->children[next]->has_line()) {
          at = parent->children[next]->get_line();
          break;
        }
      }
      // A file that ends with a newline has an empty last line: insert before
      // it, so the result still ends with one.
      if (at == this->lines.size() and not this->lines.empty() and this->lines.back().empty()) {
        --at;
      }
    }
    auto &inserted = this->insertions[at];
    auto position = inserted.end();
    for (auto it = inserted.begin(); it != inserted.end(); ++it) {
      auto sibling = std::find_if(parent->children.begin(), parent->children.end(), [owner = it->owner](NodePtr const &child) {
        return child.get() == owner;
      });
      if (sibling != parent->children.end() and size_t(sibling - parent->children.begin()) > index) {
        position = it;
        break;
      }
    }
    inserted.insert(position, Insertion { node.get() });
  }
  return node;
}

bool ThemeDocument::remove_property(NodePtr const &property) {
  if (not property or not property->is_property()) {
    return false;
  }
  auto parent = property->parent.lock();
  if (not parent) {
    return false;
  }
  auto found = std::ranges::find(parent->children, property);
  if (found == parent->children.end()) {
    return false;
  }

  if (property->has_line()) {
    this->deleted_lines.insert(property->get_line());
  }
  erase_insertions_for(*property);
  parent->children.erase(found);
  return true;
}

bool ThemeDocument::remove_block(NodePtr const &block) {
  if (not block or not block->is_block() or block->is_root()) {
    return false;
  }
  auto parent = block->parent.lock();
  if (not parent) {
    return false;
  }
  auto found = std::ranges::find(parent->children, block);
  if (found == parent->children.end()) {
    return false;
  }

  // A real block owns its whole line range, comments included. An inserted
  // block owns no lines: dropping the node from the tree or removing the
  // insertion that carries it removes it.
  if (block->has_line()) {
    auto last = block->end_line == Node::no_line ? block->get_line() : block->end_line;
    for (auto line = block->get_line(); line <= last; ++line) {
      this->deleted_lines.insert(line);
    }
  }
  auto erase_tree = [this](Node const &node, auto &self) -> void {
    erase_insertions_for(node);
    for (auto const &child : node.children) {
      if (child) {
        self(*child, self);
      }
    }
  };
  erase_tree(*block, erase_tree);
  parent->children.erase(found);
  return true;
}

bool ThemeDocument::set_block_none(NodePtr const &block) {
  if (not block or not block->is_block() or block->is_root()) {
    return false;
  }
  auto parent = block->parent.lock();
  if (not parent) {
    return false;
  }
  auto found = std::ranges::find(parent->children, block);
  if (found == parent->children.end()) {
    return false;
  }

  // A file block keeps its header line as the new `Name: none` line; the
  // fields and the closing brace after it are dropped. An added block's
  // insertion becomes a property insertion instead.
  if (block->has_line()) {
    auto last = block->end_line == Node::no_line ? block->get_line() : block->end_line;
    for (auto line = block->get_line() + 1; line <= last; ++line) {
      this->deleted_lines.insert(line);
    }
  } else {
    erase_insertions_for(*block);
    if (not is_inserted(*parent)) {
      auto at = parent->end_line == Node::no_line ? this->lines.size() : parent->end_line;
      this->insertions[at].push_back(Insertion { block.get() });
    }
  }

  // The block's fields disappear with it; an insertion that carried an added
  // field is dropped too.
  auto erase_children = [this](Node const &node, auto &self) -> void {
    for (auto const &child : node.children) {
      if (not child) {
        continue;
      }
      erase_insertions_for(*child);
      self(*child, self);
    }
  };
  erase_children(*block, erase_children);

  block->children.clear();
  block->kind = Node::Kind::PROPERTY;
  block->base.clear();
  block->value = "none";
  block->end_line = Node::no_line;
  if (block->has_line()) {
    mark_dirty(*block);
  }
  return true;
}

std::vector<std::string> ThemeDocument::render_node(Node const &node) const {
  auto lines = std::vector<std::string> { };
  auto header = node.indent + node.name;
  if (node.is_block()) {
    if (not node.base.empty()) {
      header += ": " + node.base;
    }
    header += " {";
    lines.push_back(std::move(header));
    for (auto const &child : node.children) {
      if (not child) {
        continue;
      }
      for (auto &line : render_node(*child)) {
        lines.push_back(std::move(line));
      }
    }
    lines.push_back(node.indent + "}");
  } else {
    header += ": " + node.value;
    if (not node.comment.empty()) {
      header += " " + node.comment;
    }
    lines.push_back(std::move(header));
  }
  return lines;
}

bool ThemeDocument::is_inserted(Node const &node) const {
  for (auto current = &node; current;) {
    for (auto const &[at, list] : this->insertions) {
      (void) at;
      for (auto const &insertion : list) {
        if (insertion.owner == current) {
          return true;
        }
      }
    }
    auto parent = current->parent.lock();
    current = parent ? parent.get() : nullptr;
  }
  return false;
}

void ThemeDocument::erase_insertions_for(Node const &node) {
  for (auto entry = this->insertions.begin(); entry != this->insertions.end();) {
    auto &lines = entry->second;
    std::erase_if(lines, [&node](Insertion const &insertion) {
      return insertion.owner == &node;
    });
    if (lines.empty()) {
      entry = this->insertions.erase(entry);
    } else {
      ++entry;
    }
  }
}

}
