#include "MermaidInternal.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>

namespace tui::mermaid::detail {

namespace {

struct Participant {
  std::string id;
  std::string label;
  bool actor = false;
  int box_left = 0;
  int box_width = 0;
  int x = 0; // lifeline column
};

struct Row {
  enum class Kind { MESSAGE, NOTE, FRAME_START, FRAME_ELSE, FRAME_END, ACTIVATE, DEACTIVATE, DESTROY };
  Kind kind = Kind::MESSAGE;
  std::size_t from = 0;
  std::size_t to = 0;
  std::vector<std::size_t> over;
  int note_placement = 0; // 0 over, 1 left of, 2 right of
  std::string label;
  GraphEdgeLine style = GraphEdgeLine::SOLID;
  GraphEdgeHead head = GraphEdgeHead::ARROW;
  bool activate_to = false;
  bool deactivate_from = false;
  std::optional<Color> fill;
  // Filled during parsing: the frame kind word (`alt`, `loop`, `rect`, ...).
  std::string kind_word;
};

struct SequenceModel {
  std::vector<Participant> participants;
  std::vector<Row> rows;
  bool autonumber = false;
  int number_start = 1;
};

// Finds or adds the participant with `id`.
std::size_t participant_index(SequenceModel &model, std::string_view id, std::string_view label = { }, bool actor = false) {
  auto const key = std::string(trim(id));
  for (auto i = std::size_t { 0 }; i < model.participants.size(); ++i) {
    if (model.participants[i].id == key) {
      if (not label.empty()) {
        model.participants[i].label = std::string(trim(label));
      }
      if (actor) {
        model.participants[i].actor = true;
      }
      return i;
    }
  }
  model.participants.push_back(Participant { key, label.empty() ? key : std::string(trim(label)), actor, 0, 0, 0 });
  return model.participants.size() - 1;
}

// The arrow spellings of a sequence message, longest first.
struct ArrowSpec {
  std::string_view token;
  GraphEdgeLine style;
  GraphEdgeHead head;
};

constexpr ArrowSpec arrow_specs[] = {
    { "-->>", GraphEdgeLine::DOTTED, GraphEdgeHead::ARROW },
    { "->>", GraphEdgeLine::SOLID, GraphEdgeHead::ARROW },
    { "--x", GraphEdgeLine::DOTTED, GraphEdgeHead::CROSS },
    { "-x", GraphEdgeLine::SOLID, GraphEdgeHead::CROSS },
    { "--)", GraphEdgeLine::DOTTED, GraphEdgeHead::ARROW },
    { "-)", GraphEdgeLine::SOLID, GraphEdgeHead::ARROW },
    { "-->", GraphEdgeLine::DOTTED, GraphEdgeHead::ARROW },
    { "->", GraphEdgeLine::SOLID, GraphEdgeHead::ARROW },
};

bool parse_message(SequenceModel &model, std::string_view line) {
  auto const colon = line.find(':');
  auto const head = trim(colon == std::string_view::npos ? line : line.substr(0, colon));
  auto const text = colon == std::string_view::npos ? std::string { } : render_label(line.substr(colon + 1));
  for (auto const &spec : arrow_specs) {
    auto const at = head.find(spec.token);
    if (at == std::string_view::npos) {
      continue;
    }
    auto const from = trim(head.substr(0, at));
    auto target = trim(head.substr(at + spec.token.size()));
    auto activate = false;
    auto deactivate = false;
    while (not target.empty() and (target.front() == '+' or target.front() == '-')) {
      activate = activate or target.front() == '+';
      deactivate = deactivate or target.front() == '-';
      target.remove_prefix(1);
      target = trim(target);
    }
    if (from.empty() or target.empty()) {
      return false;
    }
    auto row = Row { };
    row.kind = Row::Kind::MESSAGE;
    row.from = participant_index(model, from);
    row.to = participant_index(model, target);
    row.label = text;
    row.style = spec.style;
    row.head = spec.head;
    row.activate_to = activate;
    row.deactivate_from = deactivate;
    model.rows.push_back(std::move(row));
    return true;
  }
  return false;
}

// An adapter for ZenUML's message lines (`A->B: text`, `A-->B: text`).
bool parse_zenuml_message(SequenceModel &model, std::string_view line) {
  auto const colon = line.find(':');
  auto const head = trim(colon == std::string_view::npos ? line : line.substr(0, colon));
  auto const text = colon == std::string_view::npos ? std::string { } : render_label(line.substr(colon + 1));
  for (auto const token : { std::string_view("-->"), std::string_view("->") }) {
    auto const at = head.find(token);
    if (at == std::string_view::npos) {
      continue;
    }
    auto const from = trim(head.substr(0, at));
    auto const to = trim(head.substr(at + token.size()));
    if (from.empty() or to.empty()) {
      return false;
    }
    auto row = Row { };
    row.kind = Row::Kind::MESSAGE;
    row.from = participant_index(model, from);
    row.to = participant_index(model, to);
    row.label = text;
    row.style = token == "-->" ? GraphEdgeLine::DOTTED : GraphEdgeLine::SOLID;
    row.head = GraphEdgeHead::ARROW;
    model.rows.push_back(std::move(row));
    return true;
  }
  return false;
}

void parse_sequence_model(SequenceModel &model, Source const &source, bool zenuml) {
  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty()) {
      continue;
    }
    if (zenuml) {
      if (line.starts_with("@")) {
        auto const word = lower(line);
        auto const actor = word.find("@actor") != std::string_view::npos;
        auto const rest = trim(line.substr(line.find(' ') == std::string_view::npos ? line.size() : line.find(' ') + 1));
        if (not rest.empty()) {
          participant_index(model, rest, rest, actor);
        }
        continue;
      }
      if (line.starts_with("if") or line.starts_with("else") or line.starts_with("for") or line.starts_with("while") or
          line.starts_with("par") or line.starts_with("try") or line.starts_with("catch") or line.starts_with("finally")) {
        if (line.starts_with("if") or line.starts_with("for") or line.starts_with("while") or line.starts_with("par")) {
          auto row = Row { };
          row.kind = Row::Kind::FRAME_START;
          auto const open = line.find('(');
          row.kind_word = "loop";
          row.label = open != std::string_view::npos ? strip_quotes(trim(line.substr(open + 1))) : std::string { };
          model.rows.push_back(std::move(row));
        } else if (line.starts_with("else") or line.starts_with("catch") or line.starts_with("finally")) {
          auto row = Row { };
          row.kind = Row::Kind::FRAME_ELSE;
          row.label = std::string(line);
          model.rows.push_back(std::move(row));
        }
        continue;
      }
      if (line == "}") {
        auto row = Row { };
        row.kind = Row::Kind::FRAME_END;
        model.rows.push_back(std::move(row));
        continue;
      }
      if (line == "return" or line.starts_with("return ")) {
        if (line.size() > 6 and not model.participants.empty()) {
          auto row = Row { };
          row.kind = Row::Kind::NOTE;
          row.over = { 0 };
          row.label = render_label(line.substr(6));
          model.rows.push_back(std::move(row));
        }
        continue;
      }
      parse_zenuml_message(model, line);
      continue;
    }
    if (line == "autonumber" or line.starts_with("autonumber ")) {
      model.autonumber = true;
      auto const rest = trim(line.substr(10));
      if (not rest.empty()) {
        model.number_start = std::atoi(std::string(first_token_of(rest)).c_str());
      }
      continue;
    }
    if (line.starts_with("participant ") or line.starts_with("actor ") or line.starts_with("create participant ") or
        line.starts_with("create actor ")) {
      auto const actor = line.find("actor ") != std::string_view::npos;
      auto const keyword_end = line.rfind("actor ");
      auto rest = trim(line.substr(keyword_end != std::string_view::npos ? keyword_end + 6 : 12));
      auto label = std::string { };
      auto const as = rest.rfind(" as ");
      if (as != std::string_view::npos) {
        label = render_label(rest.substr(as + 4));
        rest = trim(rest.substr(0, as));
      }
      if (not rest.empty()) {
        participant_index(model, rest, label, actor);
      }
      continue;
    }
    if (line.starts_with("destroy ")) {
      auto const name = trim(line.substr(8));
      if (not name.empty()) {
        auto row = Row { };
        row.kind = Row::Kind::DESTROY;
        row.from = participant_index(model, first_token_of(name));
        model.rows.push_back(std::move(row));
      }
      continue;
    }
    if (line.starts_with("activate ")) {
      auto row = Row { };
      row.kind = Row::Kind::ACTIVATE;
      row.from = participant_index(model, first_token_of(trim(line.substr(9))));
      model.rows.push_back(std::move(row));
      continue;
    }
    if (line.starts_with("deactivate ")) {
      auto row = Row { };
      row.kind = Row::Kind::DEACTIVATE;
      row.from = participant_index(model, first_token_of(trim(line.substr(11))));
      model.rows.push_back(std::move(row));
      continue;
    }
    if (line.starts_with("note ") or line.starts_with("Note ")) {
      auto const rest = trim(line.substr(5));
      auto const colon = rest.find(':');
      auto const head = trim(colon == std::string_view::npos ? rest : rest.substr(0, colon));
      auto const lowered = lower(head);
      auto const text = colon == std::string_view::npos ? std::string { } : render_label(rest.substr(colon + 1));
      auto row = Row { };
      row.kind = Row::Kind::NOTE;
      row.label = text;
      if (lowered.starts_with("over ")) {
        row.note_placement = 0;
        for (auto const &part : split_commas(head.substr(5))) {
          row.over.push_back(participant_index(model, part));
        }
      } else if (lowered.starts_with("left of ")) {
        row.note_placement = 1;
        row.over.push_back(participant_index(model, head.substr(8)));
      } else if (lowered.starts_with("right of ")) {
        row.note_placement = 2;
        row.over.push_back(participant_index(model, head.substr(9)));
      } else {
        continue;
      }
      if (row.over.empty()) {
        continue;
      }
      model.rows.push_back(std::move(row));
      continue;
    }
    if (line == "end") {
      auto row = Row { };
      row.kind = Row::Kind::FRAME_END;
      model.rows.push_back(std::move(row));
      continue;
    }
    if (line.starts_with("else") or line.starts_with("and ") or line.starts_with("option ")) {
      auto row = Row { };
      row.kind = Row::Kind::FRAME_ELSE;
      auto const space = line.find(' ');
      row.label = space == std::string_view::npos ? std::string { } : render_label(line.substr(space + 1));
      model.rows.push_back(std::move(row));
      continue;
    }
    if (line.starts_with("loop") or line.starts_with("alt") or line.starts_with("opt") or line.starts_with("par") or
        line.starts_with("critical") or line.starts_with("break") or line.starts_with("rect") or line.starts_with("box")) {
      auto row = Row { };
      row.kind = Row::Kind::FRAME_START;
      auto const space = line.find_first_of(" \t");
      row.kind_word = std::string(space == std::string_view::npos ? line : line.substr(0, space));
      row.label = space == std::string_view::npos ? std::string { } : render_label(line.substr(space + 1));
      if (row.kind_word == "rect") {
        // `rect rgb(200, 150, 255)` or `rect #rgb(...)`: the frame fill.
        auto const open = row.label.find('(');
        auto const close = row.label.rfind(')');
        if (open != std::string::npos and close != std::string::npos and close > open) {
          row.fill = parse_color(row.label.substr(open, close - open + 1));
          row.label.clear();
        } else if (auto color = parse_color(row.label.substr(0, row.label.find(' ')))) {
          row.fill = color;
          row.label.clear();
        }
      }
      if (row.kind_word == "box") {
        row.label = strip_quotes(row.label);
      }
      model.rows.push_back(std::move(row));
      continue;
    }
    if (line.starts_with("link ") or line.starts_with("links ") or line.starts_with("properties ") or
        line.starts_with("details ") or line.starts_with("title ")) {
      continue;
    }
    parse_message(model, line);
  }
}

} // namespace

std::optional<DiagramScene> parse_sequence(Source const &source) {
  if (source.lines.empty()) {
    return std::nullopt;
  }
  auto const keyword = first_token_of(trim(source.lines[0]));
  auto const zenuml = keyword == "zenuml";
  if (keyword != "sequenceDiagram" and not zenuml) {
    return std::nullopt;
  }
  auto model = SequenceModel { };
  parse_sequence_model(model, source, zenuml);
  if (model.participants.empty()) {
    return std::nullopt;
  }

  // Column placement: participant boxes in a row, then relax the gaps so every
  // message label fits between its lifelines.
  for (auto &participant : model.participants) {
    participant.box_width = std::max(7, graph_label_width(participant.label, 0) + 4);
    if (participant.box_width % 2 == 0) {
      ++participant.box_width;
    }
  }
  auto const spacing = 4;
  auto const left_margin = 4;
  auto place_boxes = [&]() {
    auto cursor = left_margin;
    for (auto &participant : model.participants) {
      participant.box_left = cursor;
      participant.x = cursor + participant.box_width / 2;
      cursor += participant.box_width + spacing;
    }
  };
  place_boxes();
  auto number = model.number_start;
  for (auto &row : model.rows) {
    if (row.kind == Row::Kind::MESSAGE and model.autonumber) {
      row.label = std::to_string(number++) + ". " + row.label;
    }
  }
  for (auto pass = 0; pass < 4; ++pass) {
    for (auto const &row : model.rows) {
      if (row.kind != Row::Kind::MESSAGE or row.from == row.to or row.label.empty()) {
        continue;
      }
      auto const needed = graph_label_width(row.label, 0) + 4;
      auto const distance = std::abs(model.participants[row.to].x - model.participants[row.from].x);
      if (distance >= needed) {
        continue;
      }
      auto const deficit = needed - distance;
      auto const threshold = std::min(row.from, row.to);
      for (auto i = threshold + 1; i < model.participants.size(); ++i) {
        model.participants[i].box_left += deficit;
      }
      for (auto &participant : model.participants) {
        participant.x = participant.box_left + participant.box_width / 2;
      }
    }
  }

  auto const participant_count = model.participants.size();
  auto lifeline_end = std::vector<int> { };
  lifeline_end.assign(participant_count, 0);
  auto activation_depth = std::vector<std::vector<int>>(participant_count);
  auto activation_rects = std::vector<DiagramBox> { };
  auto scene = DiagramScene { };

  auto activate = [&](std::size_t participant, int y) {
    activation_depth[participant].push_back(y);
  };
  auto deactivate = [&](std::size_t participant, int y) {
    if (activation_depth[participant].empty()) {
      return;
    }
    auto const start = activation_depth[participant].back();
    activation_depth[participant].pop_back();
    if (y > start) {
      auto &bar = activation_rects.emplace_back();
      bar.bounds = { model.participants[participant].x, start, 1, y - start + 1 };
      bar.shape = DiagramBoxShape::ACTIVATION;
    }
  };

  struct OpenFrame {
    int start_y = 0;
    std::string kind;
    std::string label;
    std::optional<Color> fill;
  };
  auto frames = std::vector<OpenFrame> { };
  auto max_right = 0;
  for (auto const &participant : model.participants) {
    max_right = std::max(max_right, participant.box_left + participant.box_width);
  }
  auto const top = source.title.empty() ? 0 : 1;
  if (not source.title.empty()) {
    scene.labels.push_back(DiagramLabel { { 1, 0 }, source.title, true, std::nullopt });
  }
  auto y = top + 4; // below the participant boxes (three rows, one row of air)

  for (auto const &row : model.rows) {
    switch (row.kind) {
    case Row::Kind::MESSAGE: {
      auto const row_y = y;
      auto const from_x = model.participants[row.from].x;
      auto const to_x = model.participants[row.to].x;
      auto const source_active = row.deactivate_from or not activation_depth[row.from].empty();
      if (row.deactivate_from) {
        deactivate(row.from, row_y);
      }
      if (row.from == row.to) {
        auto const loop_width = 3;
        auto line = DiagramLine { };
        line.points = { { from_x + 1, row_y + 1 }, { from_x + 1 + loop_width, row_y + 1 }, { from_x + 1 + loop_width, row_y + 2 }, { from_x + 1, row_y + 2 } };
        line.head = row.head;
        line.style = row.style;
        line.label = row.label;
        line.label_position = { from_x + 2, row_y };
        line.over_boxes = true;
        scene.lines.push_back(std::move(line));
        max_right = std::max(max_right, graph_label_width(row.label, 0) + from_x + 4);
        y = row_y + 3;
      } else {
        auto const target_active = row.activate_to or not activation_depth[row.to].empty();
        auto const end_x = target_active ? to_x + (from_x < to_x ? -1 : 1) : to_x;
        auto line = DiagramLine { };
        line.points = { { from_x, row_y }, { end_x, row_y } };
        line.head = row.head;
        line.style = row.style;
        line.label = row.label;
        auto const label_width = graph_label_width(row.label, 0);
        line.label_position = { std::min(from_x, to_x) + std::abs(to_x - from_x) / 2 - label_width / 2, row_y - 1 };
        line.over_boxes = true;
        line.head_at_edge = target_active;
        line.tail_at_edge = source_active;
        scene.lines.push_back(std::move(line));
        y = row_y + 2;
      }
      if (row.activate_to) {
        activate(row.to, row_y);
      }
      continue;
    }
    case Row::Kind::NOTE: {
      auto const lines = wrap_label(row.label, 28);
      auto width = 8;
      for (auto const &line : lines) {
        width = std::max(width, graph_label_width(line, 0) + 4);
      }
      auto const height = std::max(3, int(lines.size()) + 2);
      auto min_x = model.participants[row.over.front()].x;
      auto max_x = min_x;
      for (auto participant : row.over) {
        min_x = std::min(min_x, model.participants[participant].x);
        max_x = std::max(max_x, model.participants[participant].x);
      }
      // A note over several participants spans their columns, as mermaid does.
      auto const spans = row.note_placement == 0 and max_x > min_x;
      if (spans) {
        width = std::max(width, max_x - min_x + 3);
      }
      auto left = spans ? min_x - 1 : (min_x + max_x + 1) / 2 - width / 2;
      if (row.note_placement == 1) {
        left = model.participants[row.over.front()].x - 2 - width;
      } else if (row.note_placement == 2) {
        left = model.participants[row.over.front()].x + 2;
      }
      left = std::max(0, left);
      auto box = DiagramBox { };
      box.bounds = { left, y, width, height };
      box.shape = DiagramBoxShape::NOTE;
      auto text = std::string { };
      for (auto i = std::size_t { 0 }; i < lines.size(); ++i) {
        if (i > 0) {
          text += '\n';
        }
        text += lines[i];
      }
      box.text = std::move(text);
      scene.boxes.push_back(std::move(box));
      max_right = std::max(max_right, left + width);
      y += height + 1;
      continue;
    }
    case Row::Kind::FRAME_START: {
      frames.push_back(OpenFrame { y, row.kind_word, row.label, row.fill });
      // The kind chip and condition share the border row; the first message's
      // label sits right below it.
      y += 2;
      continue;
    }
    case Row::Kind::FRAME_ELSE: {
      if (not frames.empty()) {
        auto line = DiagramLine { };
        line.points = { { 2, y }, { std::max(2, max_right), y } };
        line.style = GraphEdgeLine::DOTTED;
        line.label = row.label.empty() ? row.label : "[" + row.label + "]";
        auto const width = graph_label_width(line.label, 0);
        auto const centre = participant_count > 0
                                ? (model.participants.front().x + model.participants.back().x + 1) / 2
                                : 0;
        // The separator condition sits under the dotted line, not on it.
        line.label_position = { std::max(2, centre - width / 2), y + 1 };
        scene.lines.push_back(std::move(line));
        y += 3;
      }
      continue;
    }
    case Row::Kind::FRAME_END: {
      if (not frames.empty()) {
        auto const frame = frames.back();
        frames.pop_back();
        auto box = DiagramBox { };
        box.bounds = { 1, frame.start_y, std::max(2, max_right), std::max(2, y - frame.start_y - 1) };
        box.shape = DiagramBoxShape::FRAME;
        box.title = frame.kind;
        box.title_left = true;
        box.fill_color = frame.fill;
        if (not frame.label.empty()) {
          auto const condition = "[" + frame.label + "]";
          auto const width = graph_label_width(condition, 0);
          auto const centre = participant_count > 0
                                  ? (model.participants.front().x + model.participants.back().x + 1) / 2
                                  : box.bounds.x + box.bounds.width / 2;
          auto const x = std::max(box.bounds.x + 2, centre - width / 2);
          scene.labels.push_back(DiagramLabel { { x, box.bounds.y }, condition, false, std::nullopt });
        }
        scene.boxes.push_back(std::move(box));
        y += 1;
      }
      continue;
    }
    case Row::Kind::ACTIVATE:
      activate(row.from, y);
      continue;
    case Row::Kind::DEACTIVATE:
      deactivate(row.from, y);
      continue;
    case Row::Kind::DESTROY:
      lifeline_end[row.from] = y;
      continue;
    }
  }
  auto const bottom = y;
  auto const footer_y = bottom + 1;
  for (auto participant = std::size_t { 0 }; participant < participant_count; ++participant) {
    while (not activation_depth[participant].empty()) {
      deactivate(participant, bottom - 1);
    }
  }
  for (auto participant = std::size_t { 0 }; participant < participant_count; ++participant) {
    auto const destroyed = lifeline_end[participant] > 0;
    auto const end = destroyed ? lifeline_end[participant] : footer_y;
    auto line = DiagramLine { };
    // Start inside the box's last row and end inside the footer box: the
    // boxes painted over the line leave it meeting their borders flush.
    line.points = { { model.participants[participant].x, top + 2 }, { model.participants[participant].x, end } };
    line.style = GraphEdgeLine::SOLID;
    line.lifeline = true;
    scene.lines.push_back(std::move(line));
  }
  for (auto &bar : activation_rects) {
    scene.boxes.push_back(std::move(bar));
  }
  for (auto index = std::size_t { 0 }; index < participant_count; ++index) {
    auto const &participant = model.participants[index];
    auto top_box = DiagramBox { };
    top_box.bounds = { participant.box_left, top, participant.box_width, 3 };
    top_box.shape = DiagramBoxShape::ROUNDED;
    top_box.text = participant.label;
    top_box.palette = int(index);
    scene.boxes.push_back(std::move(top_box));
  }
  // Participants repeat at the bottom, as mermaid draws them; a destroyed
  // participant has no footer box.
  for (auto participant = std::size_t { 0 }; participant < participant_count; ++participant) {
    if (lifeline_end[participant] > 0) {
      continue;
    }
    auto const &model_participant = model.participants[participant];
    auto footer_box = DiagramBox { };
    footer_box.bounds = { model_participant.box_left, footer_y, model_participant.box_width, 3 };
    footer_box.shape = DiagramBoxShape::ROUNDED;
    footer_box.text = model_participant.label;
    footer_box.palette = int(participant);
    scene.boxes.push_back(std::move(footer_box));
  }
  scene.size = { max_right + 2, footer_y + 4 };
  return scene;
}

}
