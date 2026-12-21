#pragma once

// Embed blocks for MarkdownView: a fenced code block whose first info word is
// `embed` renders a nested MarkdownView inside a fixed-size, vertically
// scrollable box with a caption row holding an optional title and a
// maximize/restore glyph.
//
//   ```embed guide.md height=12 title="Guide"
//   ```
//
// - The first token after `embed` names the content and is passed to the
//   EmbedLoader when the block enters the view's render window; with no source
//   token the fence body is the document and the loader is not called.
// - `height=N` is the content height in text rows (default 10), `width=N`
//   caps the box width in columns (default: the document column) and
//   `title="..."` is the optional caption text.
// - The caption's maximize glyph fills the hosting MarkdownView's viewport
//   and locks the host's scrolling until the restore glyph is clicked.

#include <tui++/markdown/BlockPlugin.h>

#include <functional>
#include <memory>
#include <string_view>

namespace tui {

class MarkdownView;

namespace markdown {

// Supplies the document for an embed block's source on the event-dispatch
// thread. `complete` takes the Markdown text and may be called synchronously
// or later; an empty text ends the load with an empty document. The loaded
// text is cached by the block's content, so re-entering the render window
// does not call the loader again.
using EmbedLoader = std::function<void(std::string_view source, std::function<void(std::string_view)> complete)>;

struct EmbedOptions {
  // Required for a block that names a source.
  EmbedLoader loader;
  // Optional: configures the nested view before its document is set (base
  // path, link handler, block plugins).
  std::function<void(MarkdownView &)> configure;
};

std::shared_ptr<BlockPlugin> create_embed_plugin(EmbedOptions options);

}

}
