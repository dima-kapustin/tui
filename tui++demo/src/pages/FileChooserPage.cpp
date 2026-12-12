// The file-chooser page: the modal chooser over the real filesystem. "Open
// file..." shows the list or table view; "Choose folder..." opens it in
// directories-only mode. The path field completes real paths.

#include "../DemoPage.h"
#include "../TextLine.h"
#include "Pages.h"

#include <tui++/BorderLayout.h>
#include <tui++/BoxLayout.h>
#include <tui++/Button.h>
#include <tui++/CheckBox.h>
#include <tui++/FileChooser.h>
#include <tui++/FlowLayout.h>
#include <tui++/Panel.h>
#include <tui++/TextField.h>

#include <tui++/event/ActionEvent.h>

#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

using namespace tui;

namespace demo {

namespace {

namespace fs = std::filesystem;

fs::path home_directory() {
  if (auto const *home = std::getenv("HOME"); home and *home) {
    return home;
  }
  if (auto const *profile = std::getenv("USERPROFILE"); profile and *profile) {
    return profile;
  }
  return fs::current_path();
}

std::shared_ptr<Panel> make_row(int gap = 2) {
  auto row = make_component<Panel>();
  row->set_layout(std::make_shared<FlowLayout>(FlowLayout::LEFT, gap, 0));
  return row;
}

struct State {
  FileChooser::Mode mode = FileChooser::Mode::LIST;
  bool only_text = false;
  fs::path directory = fs::current_path();
};

class FileChooserPage final: public DemoPage {
public:
  std::string get_title() const override {
    return "File chooser";
  }

  std::vector<std::string> description() const override {
    return {
      "FileChooser: the modal chooser over the real filesystem, in list or",
      "table mode, for a file or a directory, with path completion.",
    };
  }

  std::vector<std::shared_ptr<Menu>> create_menus() override {
    return { };
  }

protected:
  void build() override {
    set_layout(std::make_shared<BorderLayout>());

    auto intro = make_component<TextLine>(std::vector<std::string> {
        "FileChooser demo",
        "The dialog reads the real filesystem: type in its path field to complete a",
        "path, pick a directory, or select a file and press OK.",
    });

    auto controls = make_component<Panel>();
    controls->set_layout(std::make_shared<BoxLayout>(controls.get(), BoxLayout::Y));

    auto actions = make_row();
    auto open_file = make_component<Button>("Open file...");
    auto open_folder = make_component<Button>("Choose folder...");
    actions->add(open_file);
    actions->add(open_folder);

    auto options_row = make_row();
    auto table_view = make_component<CheckBox>("Table view");
    auto text_only = make_component<CheckBox>("Only .txt and .md");
    table_view->set_selected(this->state->mode == FileChooser::Mode::TABLE);
    text_only->set_selected(this->state->only_text);
    options_row->add(table_view);
    options_row->add(text_only);

    auto result_row = make_row(1);
    auto result_label = make_component<TextLine>(std::vector<std::string> { "Last choice:" });
    auto result = make_component<TextField>("No file picked yet.", 48);
    result->set_editable(false);
    result_row->add(result_label);
    result_row->add(result);

    controls->add(intro);
    controls->add(actions);
    controls->add(options_row);
    controls->add(result_row);
    add(controls, BorderLayout::NORTH);

    auto weak_frame = std::weak_ptr<Frame> { get_frame() };
    auto state = this->state;
    auto choose = [weak_frame, result, state](bool folders) {
      auto frame = weak_frame.lock();
      if (not frame) {
        return;
      }
      auto options = FileChooser::Options { };
      options.mode = state->mode;
      options.directories_only = folders;
      if (state->only_text and not folders) {
        options.extensions = { "txt", "md" };
      }
      options.recent = { state->directory };
      options.favourites = { home_directory() };
      auto picked = FileChooser::show_dialog(frame, folders ? "Choose folder" : "Open file", state->directory, options);
      if (not picked) {
        result->set_text("Cancelled.");
        return;
      }
      result->set_text(picked->string());
      auto error = std::error_code { };
      auto directory = fs::is_directory(*picked, error) ? *picked : picked->parent_path();
      if (not directory.empty()) {
        state->directory = directory;
      }
    };
    open_file->add_listener([choose](ActionEvent &) {
      choose(false);
    });
    open_folder->add_listener([choose](ActionEvent &) {
      choose(true);
    });

    table_view->add_listener([state, table_view = table_view.get()](ActionEvent &) {
      state->mode = table_view->is_selected() ? FileChooser::Mode::TABLE : FileChooser::Mode::LIST;
    });
    text_only->add_listener([state, text_only = text_only.get()](ActionEvent &) {
      state->only_text = text_only->is_selected();
    });
  }

private:
  std::shared_ptr<State> state = std::make_shared<State>();
};

}

std::shared_ptr<DemoPage> make_file_chooser_page() {
  return make_component<FileChooserPage>();
}

}
