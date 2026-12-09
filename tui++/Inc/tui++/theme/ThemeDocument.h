#pragma once

#include <tui++/tree/TreeNode.h>

#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace tui {

// The editable form of a theme file: the block/property tree as written, with
// comments, blank lines and unknown lines kept aside. The original lines are
// retained, and an edited node rewrites only its own line, so a save changes
// exactly what was edited and leaves the rest of the file byte-for-byte.
//
// The nodes are the file's tree, not the resolved theme: inheritance headers
// (`DropDownButton: Button`) and typed declarations (`MyFont: Font`) keep their
// `: Name` suffix, and inherited properties are never copied into a derived
// block. Theme::load_text resolves all of that when the text is applied.
class ThemeDocument {
public:
  class Node;

  using NodePtr = std::shared_ptr<Node>;

  ThemeDocument();

  // Reads a file into this document; false when the file cannot be opened.
  bool load_file(std::string_view path);
  // Replaces the document with the parsed `text`.
  void load_text(std::string_view text);

  // The file text: original lines with each edited node's line replaced.
  std::string text() const;

  bool save(std::string_view path) const;

  NodePtr get_root() const {
    return this->root;
  }

  // The node whose path is `path` (dotted, as in the theme's property keys),
  // or null when the file has no such block or property.
  NodePtr find(std::string_view path) const;

  // The block whose path is `path` inherits, resolved as Theme does: a
  // sibling block of the same name in the parent scope first, else the root
  // path. Returns an empty string for a block with no `: Name` suffix.
  std::string resolve_base(std::string_view path) const;

  // Replaces a property's value and rewrites only that property's line.
  void set_value(NodePtr const &node, std::string_view value);

  // Adds a property line inside `block` (before its closing brace) and
  // returns the new node. An existing property at the same path is updated
  // instead.
  NodePtr add_property(NodePtr const &block, std::string_view name, std::string_view value);

  // Adds a block inside `block` and returns the new node; its closing brace is
  // rendered with the block. An existing block at the same path is returned.
  NodePtr add_block(NodePtr const &block, std::string_view name, std::string_view base = { });

  // Inserts a block as the `index`-th child of `parent` and returns the new
  // node. An insertion under the root renders before the child the index names,
  // so a declaration can be placed ahead of the components that use it; an
  // existing block at the same path is returned.
  NodePtr insert_block(NodePtr const &parent, size_t index, std::string_view name, std::string_view base = { });

  // Removes a property line (or the line an add_property created).
  bool remove_property(NodePtr const &property);

  // Removes a block, its closing brace and every line under it (or the
  // insertion that carries an added block).
  bool remove_block(NodePtr const &block);

  // Turns a block into a `Name: none` property, dropping its fields: the
  // theme instantiates no object for it, and the property stays in the
  // parent's subtree.
  bool set_block_none(NodePtr const &block);

  // Sets a block's `: Base` suffix; an empty base removes the suffix. Only the
  // block's header line is rewritten.
  void set_base(NodePtr const &node, std::string_view base);

  // Renames a root declaration -- a named block or a one-line Color property --
  // and every reference the document makes to it: block headers whose base
  // names it and whole property values equal to it. A block's descendant paths
  // follow its new name. False when `node` is not a root child, `new_name` is
  // not an identifier, or the name is already taken.
  bool rename_declaration(NodePtr const &node, std::string_view new_name);

  class Node: public TreeNode, public std::enable_shared_from_this<Node> {
  public:
    enum class Kind {
      ROOT,
      BLOCK,
      PROPERTY
    };

    Kind get_kind() const {
      return this->kind;
    }

    bool is_root() const {
      return this->kind == Kind::ROOT;
    }

    bool is_block() const {
      return this->kind == Kind::BLOCK;
    }

    bool is_property() const {
      return this->kind == Kind::PROPERTY;
    }

    std::string const &get_name() const {
      return this->name;
    }

    std::string const &get_path() const {
      return this->path;
    }

    std::string const &get_indent() const {
      return this->indent;
    }

    // The `: Name` suffix of a block header, or an empty string.
    std::string const &get_base() const {
      return this->base;
    }

    // A property's value with a trailing `//` comment removed.
    std::string const &get_value() const {
      return this->value;
    }

    // The trailing comment, including its leading `//`; empty when none.
    std::string const &get_comment() const {
      return this->comment;
    }

    // The line this node was parsed from; `no_line` for the root.
    size_t get_line() const {
      return this->line;
    }

    bool has_line() const {
      return this->line != no_line;
    }

    bool is_dirty() const {
      return this->dirty;
    }

    std::string const &get_rendered_line() const {
      return this->rendered;
    }

    // The generic value type this block declares (`Border`, `Font`, ...), or
    // empty when it declares no value. An alias follows the declaration it
    // names: `MyBorder2: MyBorder { ... }` declares a border when MyBorder
    // does. A concrete border class (`MyBorder: BevelBorder`) declares a
    // Border.
    std::string declaration_type() const;

    // A top-level block declaring a value a name may be used for.
    bool is_declaration() const {
      return not declaration_type().empty();
    }

    std::shared_ptr<TreeNode> get_parent() const override;
    size_t get_child_count() const override;
    std::shared_ptr<TreeNode> get_child(size_t index) const override;

    static constexpr size_t no_line = size_t(-1);

  private:
    friend class ThemeDocument;

    Kind kind = Kind::ROOT;
    std::string name;
    std::string path;
    std::string indent;
    std::string base;
    std::string value;
    std::string comment;
    size_t line = no_line;
    size_t end_line = no_line;
    bool dirty = false;
    std::string rendered;
    std::weak_ptr<Node> parent;
    std::vector<NodePtr> children;

    static bool theme_value_type(std::string_view text);
  };

private:
  struct Insertion {
    Node *owner = nullptr;
  };

  std::vector<std::string> lines;
  std::string line_ending;
  std::map<size_t, std::vector<Insertion>> insertions;
  std::unordered_set<size_t> deleted_lines;
  NodePtr root;

  static std::string make_line(Node const &node);
  std::vector<std::string> render_node(Node const &node) const;
  bool is_inserted(Node const &node) const;
  void erase_insertions_for(Node const &node);
  void mark_dirty(Node &node);
};

}
