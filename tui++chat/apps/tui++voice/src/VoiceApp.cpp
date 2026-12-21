#include "VoiceApp.h"

#include <tui++/BorderLayout.h>
#include <tui++/Char.h>
#include <tui++/CheckBox.h>
#include <tui++/ComboBox.h>
#include <tui++/Component.h>
#include <tui++/FlowLayout.h>
#include <tui++/Frame.h>
#include <tui++/KeyStroke.h>
#include <tui++/Menu.h>
#include <tui++/MenuBar.h>
#include <tui++/MenuItem.h>
#include <tui++/Panel.h>
#include <tui++/Screen.h>
#include <tui++/SignalWave.h>
#include <tui++/StatusBar.h>
#include <tui++/TextMetrics.h>
#include <tui++/TextField.h>
#include <tui++/Timer.h>
#include <tui++/ToggleButton.h>
#include <tui++/audio/AudioDevice.h>
#include <tui++/chat/VoiceSession.h>
#include <tui++/event/ActionEvent.h>
#include <tui++/event/ChangeEvent.h>
#include <tui++/event/FocusEvent.h>
#include <tui++/event/KeyEvent.h>
#include <tui++/event/WindowEvent.h>
#include <tui++/terminal/Terminal.h>

#include <array>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

using namespace tui;

namespace tui::app {

namespace {

constexpr auto CALL_TICK = std::chrono::milliseconds(10);

}

VoiceApp::VoiceApp() = default;

VoiceApp::~VoiceApp() {
  if (this->timer) {
    this->timer->stop();
  }
  this->session.reset();
  this->socket.close();
  this->duplex.stop();
  this->duplex.close();
}

std::shared_ptr<VoiceApp> VoiceApp::build() {
  auto app = std::shared_ptr<VoiceApp>(new VoiceApp());
  app->build_ui();
  return app;
}

void VoiceApp::build_ui() {
  this->frame = make_component<Frame>();
  this->frame->add_listener([](WindowEvent &event) {
    if (event.id == WindowEvent::WINDOW_CLOSED) {
      terminal.shutdown();
    }
  });
  this->frame->set_title("tui++voice");
  this->frame->set_name("voice frame");
  this->frame->set_size(screen.get_size());

  auto content = this->frame->get_content_pane();
  content->set_layout(std::make_shared<BorderLayout>());

  auto const gap = screen.get_text_metrics()->get_char_width(' ');

  auto top = make_component<Panel>();
  top->set_layout(std::make_shared<FlowLayout>(FlowLayout::LEFT, gap, 0));

  this->peer = make_component<TextField>("", 24);
  this->peer->set_placeholder("host:port");
  this->peer->set_tool_tip_text("The peer address, for example 192.168.1.20:5001");

  this->call_button = make_component<ToggleButton>("Call");
  this->call_button->set_tool_tip_text("Start or hang up the call");

  this->mute_box = make_component<CheckBox>("Mute");
  this->mute_box->set_tool_tip_text("Mute the microphone");

  // The lists are a snapshot: a device plugged in after the window opens needs
  // a restart. An empty selection opens the system default.
  auto input_names = std::vector<std::string> {};
  for (auto const &device : get_input_devices()) {
    input_names.push_back(device.name);
  }
  this->input_device = make_component<ComboBox>(input_names);
  this->input_device->set_tool_tip_text(
      "Input device; no selection opens the system default");

  auto output_names = std::vector<std::string> {};
  for (auto const &device : get_output_devices()) {
    output_names.push_back(device.name);
  }
  this->output_device = make_component<ComboBox>(output_names);
  this->output_device->set_tool_tip_text(
      "Output device; no selection opens the system default");

  top->add(this->peer);
  top->add(this->input_device);
  top->add(this->output_device);
  top->add(this->call_button);
  top->add(this->mute_box);
  content->add(top, BorderLayout::NORTH);

  this->signal = make_component<SignalWave>();

  auto center = make_component<Panel>();
  center->set_layout(std::make_shared<BorderLayout>());
  center->add(this->signal, BorderLayout::NORTH);
  content->add(center, BorderLayout::CENTER);

  this->status = make_component<StatusBar>();
  this->status->set_text(StatusBar::Slot::START, "Idle");
  this->status->set_text(StatusBar::Slot::CENTER,
                         "Enter host:port, then Call");
  this->status->set_text(StatusBar::Slot::END, "local ephemeral");
  content->add(this->status, BorderLayout::SOUTH);

  this->call_button->add_listener([this](ChangeEvent &) {
    this->toggle_call();
  });
  this->mute_box->add_listener([this](ActionEvent &) {
    if (this->duplex.is_open()) {
      this->duplex.set_input_gain(this->mute_box->is_selected() ? 0.0 : 1.0);
      this->signal->set_state(this->mute_box->is_selected()
                                  ? SignalWave::State::MUTED
                                  : SignalWave::State::LIVE);
    }
  });
  this->peer->add_listener([this](ActionEvent &) {
    if (not this->in_call) {
      this->start_call();
    }
  });

  this->timer = std::make_unique<Timer>(CALL_TICK, [this] {
    this->tick();
  });

  auto bar = make_component<MenuBar>();
  auto file_menu = make_component<Menu>("File");
  file_menu->set_mnemonic('F');
  auto exit_item = make_component<MenuItem>("Exit", Char {'x'});
  exit_item->set_accelerator(
      KeyStroke {KeyEvent::VK_Q, InputEvent::CTRL_DOWN});
  exit_item->add_listener([](ActionEvent &) {
    terminal.shutdown();
  });
  file_menu->add(exit_item);
  bar->add(file_menu);
  this->frame->set_menu_bar(bar);

  this->frame->set_visible(true);
  this->peer->request_focus(FocusEvent::Cause::ACTIVATION);
}

void VoiceApp::set_peer_text(std::string const &text) {
  if (this->peer) {
    this->peer->set_text(text);
  }
}

void VoiceApp::set_local_port(std::uint16_t port) {
  this->bind_port = port;
  if (this->status and not this->in_call) {
    auto const text = port ? "local " + std::to_string(port) : "local ephemeral";
    this->status->set_text(StatusBar::Slot::END, text);
  }
}

void VoiceApp::toggle_call() {
  if (this->syncing_call_button) {
    return;
  }
  if (this->call_button->is_selected()) {
    this->start_call();
  } else {
    this->end_call();
  }
}

void VoiceApp::start_call() {
  auto host = std::string{};
  auto port = std::uint16_t{0};
  if (not this->parse_peer(host, port)) {
    this->show_error("Enter the peer as host:port");
    this->set_call_state(false);
    return;
  }

  if (not this->duplex.open(this->input_device->get_selected_item(),
                            this->output_device->get_selected_item())) {
    this->show_error("duplex: " + this->duplex.get_error());
    this->set_call_state(false);
    return;
  }
  if (not this->socket.open(this->bind_port)) {
    this->show_error("udp: " + this->socket.get_error());
    this->duplex.close();
    this->set_call_state(false);
    return;
  }
  if (not this->socket.set_peer(host, port)) {
    this->show_error("udp: " + this->socket.get_error());
    this->socket.close();
    this->duplex.close();
    this->set_call_state(false);
    return;
  }

  this->session =
      std::make_unique<chat::VoiceSession>(this->duplex, this->socket);
  if (not this->session->is_valid()) {
    this->show_error("session: " + this->session->get_error());
    this->session.reset();
    this->socket.close();
    this->duplex.close();
    this->set_call_state(false);
    return;
  }
  if (not this->duplex.start()) {
    this->show_error("duplex: " + this->duplex.get_error());
    this->session.reset();
    this->socket.close();
    this->duplex.close();
    this->set_call_state(false);
    return;
  }

  this->duplex.set_input_gain(this->mute_box->is_selected() ? 0.0 : 1.0);
  this->signal->set_state(this->mute_box->is_selected()
                              ? SignalWave::State::MUTED
                              : SignalWave::State::LIVE);
  this->signal->set_level(0, 0);
  this->last_wave_time = -1;
  this->set_call_state(true);
  this->status->set_text(StatusBar::Slot::START, "In call");
  this->status->set_text(
      StatusBar::Slot::END,
      host + ":" + std::to_string(port) + "  local " +
          std::to_string(this->socket.get_local_port()));
  this->timer->start();
}

void VoiceApp::end_call() {
  if (this->timer) {
    this->timer->stop();
  }
  this->session.reset();
  this->socket.close();
  this->duplex.stop();
  this->duplex.close();
  if (this->signal) {
    this->signal->set_state(SignalWave::State::IDLE);
    this->signal->set_level(0, 0);
  }
  this->last_wave_time = -1;
  this->set_call_state(false);
  if (this->status) {
    this->status->set_text(StatusBar::Slot::END, "");
  }
}

void VoiceApp::set_call_state(bool in_call) {
  this->in_call = in_call;
  if (this->call_button) {
    this->call_button->set_text(in_call ? "Hang up" : "Call");
    if (this->call_button->is_selected() != in_call) {
      this->syncing_call_button = true;
      this->call_button->set_selected(in_call);
      this->syncing_call_button = false;
    }
  }
  if (not in_call and this->status) {
    this->status->set_text(StatusBar::Slot::START, "Idle");
    this->status->set_text(StatusBar::Slot::CENTER, "");
  }
}

void VoiceApp::tick() {
  if (not this->in_call or not this->session) {
    return;
  }
  auto const now = this->duplex.get_position();
  this->session->tick(now);
  if (now - this->last_wave_time >= 0.05 or now < this->last_wave_time) {
    this->signal->set_level(this->duplex.get_input_level(), now);
    this->last_wave_time = now;
  }

  auto text = std::array<char, 96> {};
  std::snprintf(
      text.data(), text.size(), "sent %llu  recv %llu  lost %llu",
      static_cast<unsigned long long>(this->session->get_packets_sent()),
      static_cast<unsigned long long>(this->session->get_packets_received()),
      static_cast<unsigned long long>(this->session->get_frames_lost()));
  this->status->set_text(StatusBar::Slot::CENTER, text.data());

  auto const error = this->session->get_error();
  if (not error.empty()) {
    this->show_error(error);
  }
}

bool VoiceApp::parse_peer(std::string &host, std::uint16_t &port) const {
  auto const text = this->peer->get_text();
  auto const colon = text.rfind(':');
  if (colon == std::string::npos or colon == 0 or colon + 1 >= text.size()) {
    return false;
  }
  auto const port_text = std::string_view(text).substr(colon + 1);
  auto value = std::uint32_t {0};
  auto const result =
      std::from_chars(port_text.data(), port_text.data() + port_text.size(),
                      value);
  if (result.ec != std::errc {} or
      result.ptr != port_text.data() + port_text.size() or value == 0 or
      value > 65535) {
    return false;
  }
  host = text.substr(0, colon);
  port = std::uint16_t(value);
  return true;
}

void VoiceApp::show_error(std::string const &text) {
  if (this->status) {
    this->status->set_message(text, StatusBar::Severity::ERROR);
  }
}

}
