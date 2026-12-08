#include <tui++/theme/ThemeDocument.h>

#include "ThemeSyntax.h"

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
  auto result = this->lines;
  auto visit = [&result](NodePtr const &node, auto &self) -> void {
    if (node->is_dirty() and node->has_line() and node->get_line() < result.size()) {
      result[node->get_line()] = node->get_rendered_line();
    }
    for (auto index = size_t { 0 }; index != node->get_child_count(); ++index) {
      if (auto child = std::dynamic_pointer_cast<Node>(node->get_child(index))) {
        self(child, self);
      }
    }
  };
  visit(this->root, visit);

  auto text = std::string { };
  for (auto index = size_t { 0 }; index != result.size(); ++index) {
    if (index != 0) {
      text += this->line_ending;
    }
    text += result[index];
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

}
