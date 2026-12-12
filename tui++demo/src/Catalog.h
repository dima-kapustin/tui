#pragma once

#include <tui++/tree/DefaultMutableTreeNode.h>

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace tui {
class TreeNode;
}

namespace demo {

class DemoPage;

struct PageEntry {
  std::string id;
  std::string title;
  std::function<std::shared_ptr<DemoPage>()> make;
  std::shared_ptr<tui::DefaultMutableTreeNode> node;
};

struct Catalog {
  std::vector<PageEntry> pages;
  std::shared_ptr<tui::DefaultMutableTreeNode> root;
  std::unordered_map<tui::TreeNode const *, size_t> node_page;
  std::string default_page;
};

Catalog make_catalog();

}
