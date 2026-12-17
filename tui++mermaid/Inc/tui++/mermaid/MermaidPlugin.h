#pragma once

#include <tui++/markdown/BlockPlugin.h>

#include <memory>

namespace tui::mermaid {

// The mermaid block plugin for MarkdownView: it claims fenced blocks whose
// info word is `mermaid` (case-insensitive) and parses the whole mermaid
// diagram vocabulary the project supports. Register it on a view with
// MarkdownView::add_block_plugin; a block that is not a diagram or does not
// parse stays a highlighted code fence.
std::shared_ptr<markdown::BlockPlugin> create_mermaid_plugin();

}
