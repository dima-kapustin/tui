#include <tui++/theme/ThemeDocument.h>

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
        append(insertion.text);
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
  if (not node or not node->is_property() or not node->has_line()) {
    return;
  }
  node->value = std::string(trim(value));
  mark_dirty(*node);
}

void ThemeDocument::set_base(NodePtr const &node, std::string_view base) {
  if (not node or not node->is_block() or not node->has_line()) {
    return;
  }
  node->base = std::string(trim(base));
  mark_dirty(*node);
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

  auto line = node->indent + node->name + ": " + node->value;
  auto at = block->end_line == Node::no_line ? this->lines.size() : block->end_line;
  this->insertions[at].push_back(Insertion { node.get(), std::move(line) });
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

  auto removed = false;
  if (property->has_line()) {
    this->deleted_lines.insert(property->get_line());
    removed = true;
  } else {
    for (auto entry = this->insertions.begin(); entry != this->insertions.end();) {
      auto &lines = entry->second;
      auto before = lines.size();
      std::erase_if(lines, [&property](Insertion const &insertion) {
        return insertion.owner == property.get();
      });
      removed = removed or lines.size() != before;
      if (lines.empty()) {
        entry = this->insertions.erase(entry);
      } else {
        ++entry;
      }
    }
  }
  if (not removed) {
    return false;
  }
  parent->children.erase(found);
  return true;
}

}
