#pragma once

#include <tui++/Dimension.h>
#include <tui++/markdown/Markdown.h>

#include <memory>

namespace tui {

class Component;

namespace markdown {

// The renderable result of parsing one fenced block with a BlockPlugin. The
// parsed document is immutable and shared while its block stays in the
// document; a view creates a child component from it when the block enters the
// render window.
class BlockContent {
public:
  virtual ~BlockContent() = default;

  // The block's size in the view's units (cells on text, pixels on sixel) for
  // a column `available_width` units wide. The view reserves that height in
  // the document layout and places the child at that size.
  virtual Dimension get_preferred_size(int available_width) const = 0;

  // Creates the component that paints the content; the view adds it as a
  // child and sizes it through set_bounds. Never null: a plugin that cannot
  // render a block returns null from BlockPlugin::parse instead.
  virtual std::shared_ptr<Component> create_view() const = 0;
};

// A plugin for fenced blocks, selected by the block's type: its fence info
// string. A document without a matching fence never calls the plugin; a block
// the plugin declines or cannot parse stays a highlighted code fence.
class BlockPlugin {
public:
  virtual ~BlockPlugin() = default;

  // Whether this plugin claims `block`; the fence info word and the block kind
  // decide.
  virtual bool handles(Block const &block) const = 0;

  // Parses the block; null leaves it as a plain code fence.
  virtual std::shared_ptr<BlockContent const> parse(Block const &block) const = 0;
};

}
}
