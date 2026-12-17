#include "MermaidInternal.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <map>

namespace tui::mermaid::detail {

namespace {

// Days since 1970-01-01 for a proleptic Gregorian date (Howard Hinnant's
// civil-days algorithm), and back.
long long days_from_civil(int y, int m, int d) {
  y -= m <= 2 ? 1 : 0;
  auto const era = (y >= 0 ? y : y - 399) / 400;
  auto const yoe = std::size_t(y - era * 400);
  auto const doy = std::size_t((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
  auto const doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + static_cast<long long>(doe) - 719468;
}

void civil_from_days(long long z, int &y, int &m, int &d) {
  z += 719468;
  auto const era = (z >= 0 ? z : z - 146096) / 146097;
  auto const doe = std::size_t(z - era * 146097);
  auto const yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  auto const yy = static_cast<long long>(yoe) + era * 400;
  auto const doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  auto const mp = (5 * doy + 2) / 153;
  d = int(doy - (153 * mp + 2) / 5 + 1);
  m = int(mp < 10 ? mp + 3 : mp - 9);
  y = int(yy + (m <= 2 ? 1 : 0));
}

struct DateTime {
  long long day = 0;
  int minute = 0;

  friend bool operator<(DateTime const &, DateTime const &) = default;
  friend bool operator==(DateTime const &, DateTime const &) = default;

  long long minutes() const {
    return day * 1440 + minute;
  }
};

int read_number(std::string_view text, std::size_t &pos, int max_digits) {
  auto value = 0;
  auto digits = 0;
  while (pos < text.size() and digits < max_digits and std::isdigit(static_cast<unsigned char>(text[pos])) != 0) {
    value = value * 10 + (text[pos] - '0');
    ++pos;
    ++digits;
  }
  return digits > 0 ? value : -1;
}

int find_token(std::string_view format, std::string_view token) {
  auto const at = format.find(token);
  return at == std::string_view::npos ? -1 : int(at);
}

// Parses a date in `format`'s token layout: YYYY, MM, DD, HH, mm.
std::optional<DateTime> parse_date(std::string_view text, std::string_view format) {
  auto value = trim(text);
  if (value.empty()) {
    return std::nullopt;
  }
  auto y = 1970, m = 1, d = 1, hh = 0, mm = 0;
  auto pos = std::size_t { 0 };
  auto format_pos = std::size_t { 0 };
  while (format_pos < format.size()) {
    auto const rest = format.substr(format_pos);
    if (rest.starts_with("YYYY")) {
      y = read_number(value, pos, 4);
      format_pos += 4;
    } else if (rest.starts_with("YY")) {
      auto const short_year = read_number(value, pos, 2);
      y = short_year < 0 ? y : 2000 + short_year;
      format_pos += 2;
    } else if (rest.starts_with("MM")) {
      m = read_number(value, pos, 2);
      format_pos += 2;
    } else if (rest.starts_with("DD")) {
      d = read_number(value, pos, 2);
      format_pos += 2;
    } else if (rest.starts_with("HH")) {
      hh = read_number(value, pos, 2);
      format_pos += 2;
    } else if (rest.starts_with("mm")) {
      mm = read_number(value, pos, 2);
      format_pos += 2;
    } else {
      // A literal separator consumes one matching character when present.
      if (pos < value.size() and value[pos] == format[format_pos]) {
        ++pos;
      }
      ++format_pos;
    }
  }
  if (y < 0 or m < 1 or m > 12 or d < 1 or d > 31 or hh < 0 or mm < 0) {
    return std::nullopt;
  }
  return DateTime { days_from_civil(y, m, d), hh * 60 + mm };
}

// A duration token: `30d`, `2w`, `12h`, `90m`.
std::optional<long long> parse_duration(std::string_view text) {
  auto const value = trim(text);
  if (value.size() < 2) {
    return std::nullopt;
  }
  auto const unit = value.back();
  auto number = 0.0;
  auto pos = std::size_t { 0 };
  auto digits = 0;
  while (pos < value.size() - 1) {
    auto const c = value[pos];
    if (std::isdigit(static_cast<unsigned char>(c)) != 0) {
      number = number * 10 + (c - '0');
      ++digits;
      ++pos;
    } else if (c == '.' and digits > 0) {
      ++pos;
      auto scale = 0.1;
      while (pos < value.size() - 1 and std::isdigit(static_cast<unsigned char>(value[pos])) != 0) {
        number += (value[pos] - '0') * scale;
        scale *= 0.1;
        ++pos;
      }
    } else {
      return std::nullopt;
    }
  }
  if (digits == 0) {
    return std::nullopt;
  }
  switch (unit) {
  case 'd':
    return std::llround(number * 1440.0);
  case 'w':
    return std::llround(number * 10080.0);
  case 'h':
    return std::llround(number * 60.0);
  case 'm':
    return std::llround(number);
  case 's':
    return std::llround(number / 60.0);
  default:
    return std::nullopt;
  }
}

std::string format_date(long long day, std::string_view format) {
  int y = 1970, m = 1, d = 1;
  civil_from_days(day, y, m, d);
  auto const part = [](int value, int width) {
    auto text = std::to_string(value);
    while (int(text.size()) < width) {
      text.insert(text.begin(), '0');
    }
    return text;
  };
  auto result = std::string { };
  for (auto pos = std::size_t { 0 }; pos < format.size();) {
    if (format.substr(pos).starts_with("%Y")) {
      result += part(y, 4);
      pos += 2;
    } else if (format.substr(pos).starts_with("%m")) {
      result += part(m, 2);
      pos += 2;
    } else if (format.substr(pos).starts_with("%d")) {
      result += part(d, 2);
      pos += 2;
    } else {
      result += format[pos++];
    }
  }
  return result;
}

struct GanttTask {
  std::string section;
  std::string name;
  std::string id;
  long long start = 0;
  long long end = 0;
  bool done = false;
  bool active = false;
  bool crit = false;
  bool milestone = false;
};

} // namespace

std::optional<DiagramScene> parse_gantt(Source const &source) {
  if (source.lines.empty() or first_token_of(source.lines[0]) != "gantt") {
    return std::nullopt;
  }
  auto date_format = std::string("YYYY-MM-DD");
  auto axis_format = std::string("%Y-%m-%d");
  auto tasks = std::vector<GanttTask> { };
  auto task_ends = std::map<std::string, long long> { };
  auto section = std::string { };
  auto previous_end = std::optional<long long> { };
  auto pending = std::vector<GanttTask> { };

  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty()) {
      continue;
    }
    if (line.starts_with("dateFormat ")) {
      date_format = std::string(trim(line.substr(11)));
      continue;
    }
    if (line.starts_with("axisFormat ")) {
      axis_format = std::string(trim(line.substr(11)));
      continue;
    }
    if (line.starts_with("tickInterval ") or line.starts_with("excludes ") or line.starts_with("includes ") or
        line.starts_with("todayMarker ") or line.starts_with("weekday ") or line.starts_with("inclusiveEndDates") or
        line.starts_with("displayMode ") or line.starts_with("topAxis ") or line.starts_with("showData ")) {
      continue;
    }
    if (line.starts_with("section ")) {
      section = render_label(line.substr(8));
      continue;
    }
    auto const colon = line.find(':');
    if (colon == std::string_view::npos) {
      continue;
    }
    auto task = GanttTask { };
    task.section = section;
    task.name = render_label(line.substr(0, colon));
    auto metadata = split_commas(line.substr(colon + 1));
    auto start_date = std::optional<DateTime> { };
    auto end_date = std::optional<DateTime> { };
    auto duration = std::optional<long long> { };
    auto after_ids = std::vector<std::string> { };
    for (auto const &raw : metadata) {
      auto const token = trim(raw);
      if (token.empty()) {
        continue;
      }
      auto const lowered = lower(token);
      if (lowered == "done") {
        task.done = true;
        continue;
      }
      if (lowered == "active") {
        task.active = true;
        continue;
      }
      if (lowered == "crit") {
        task.crit = true;
        continue;
      }
      if (lowered == "milestone") {
        task.milestone = true;
        continue;
      }
      if (lowered.starts_with("after ")) {
        for (auto const &id : split_commas(token.substr(6))) {
          after_ids.push_back(std::string(trim(id)));
        }
        continue;
      }
      if (auto date = parse_date(token, date_format)) {
        if (not start_date) {
          start_date = date;
        } else if (not end_date) {
          end_date = date;
        }
        continue;
      }
      if (auto parsed = parse_duration(token)) {
        duration = parsed;
        continue;
      }
      if (task.id.empty()) {
        task.id = std::string(token);
      }
    }
    auto const base = previous_end.value_or(DateTime { days_from_civil(2024, 1, 1), 0 }.minutes());
    long long start_minutes = 0;
    if (start_date) {
      start_minutes = start_date->minutes();
    } else if (not after_ids.empty()) {
      auto latest = std::optional<long long> { };
      for (auto const &id : after_ids) {
        if (auto found = task_ends.find(id); found != task_ends.end()) {
          latest = latest ? std::max(*latest, found->second) : found->second;
        }
      }
      start_minutes = latest.value_or(base);
    } else {
      start_minutes = base;
    }
    auto end_minutes = 0LL;
    if (end_date) {
      end_minutes = end_date->minutes();
    } else if (duration) {
      end_minutes = start_minutes + *duration;
    } else {
      end_minutes = start_minutes + 1440;
    }
    if (end_minutes <= start_minutes) {
      end_minutes = start_minutes + 1440;
    }
    task.start = start_minutes;
    task.end = end_minutes;
    if (not task.id.empty()) {
      task_ends[task.id] = end_minutes;
    }
    previous_end = end_minutes;
    pending.push_back(std::move(task));
  }
  if (pending.empty()) {
    return std::nullopt;
  }

  auto min_start = pending.front().start;
  auto max_end = pending.front().end;
  for (auto const &task : pending) {
    min_start = std::min(min_start, task.start);
    max_end = std::max(max_end, task.end);
  }
  auto const total_minutes = std::max<long long>(1440, max_end - min_start);
  auto const total_days = double(total_minutes) / 1440.0;
  auto const max_columns = 64.0;
  auto const cells_per_day = std::clamp(max_columns / std::max(1.0, total_days), 0.05, 2.5);
  auto const to_column = [&](long long minutes) {
    return int(std::floor(double(minutes - min_start) / 1440.0 * cells_per_day + 0.5));
  };

  auto max_section_width = 0;
  for (auto const &task : pending) {
    max_section_width = std::max(max_section_width, graph_label_width(task.section, 0));
  }
  auto const chart_left = max_section_width > 0 ? 1 + max_section_width + 3 : 1;
  auto const chart_columns = std::max(1, to_column(max_end));
  auto const chart_right = chart_left + chart_columns + 4;

  struct SectionGroup {
    std::string name;
    std::vector<GanttTask const *> tasks;
  };
  auto sections = std::vector<SectionGroup> { };
  for (auto const &task : pending) {
    if (sections.empty() or sections.back().name != task.section) {
      sections.push_back(SectionGroup { task.section, { } });
    }
    sections.back().tasks.push_back(&task);
  }

  auto scene = DiagramScene { };
  auto y = 0;
  if (not source.title.empty()) {
    auto title = DiagramLabel { };
    title.position = { chart_left, 0 };
    title.text = source.title;
    title.font_scale = 1.15;
    title.width = chart_columns;
    title.height = 2;
    scene.labels.push_back(std::move(title));
    y += 2;
  }

  auto const bands_top = y;
  for (auto s = std::size_t { 0 }; s < sections.size(); ++s) {
    auto const &group = sections[s];
    auto const palette = s % 2 == 0 ? 1 : 0;
    auto const band_y = y;
    auto const rows = int(group.tasks.size());
    auto band = DiagramFill { };
    band.bounds = { 0, band_y, chart_right, rows };
    band.palette = palette;
    band.overlay = true;
    band.opacity = 0.20;
    scene.fills.push_back(std::move(band));
    if (not group.name.empty()) {
      auto label = DiagramLabel { };
      label.position = { 1, band_y };
      label.text = group.name;
      label.font_scale = 0.75;
      label.height = rows;
      scene.labels.push_back(std::move(label));
    }
    auto row = band_y;
    for (auto const *task : group.tasks) {
      auto const bar_left = chart_left + to_column(task->start);
      auto const bar_right = std::max(bar_left + 1, chart_left + to_column(task->end));
      if (task->milestone) {
        auto const diamond_left = std::max(chart_left, bar_left - 1);
        auto box = DiagramBox { };
        box.shape = DiagramBoxShape::DIAMOND;
        box.bounds = { diamond_left, row, 2, 1 };
        box.palette = palette;
        box.border_stroke = Stroke::HEAVY;
        scene.boxes.push_back(std::move(box));
        auto label = DiagramLabel { };
        // One cell of clearance after the diamond's two-cell box.
        label.position = { diamond_left + 3, row };
        label.text = task->name;
        label.font_scale = 0.75;
        label.height = 1;
        scene.labels.push_back(std::move(label));
      } else {
        auto box = DiagramBox { };
        box.shape = DiagramBoxShape::ROUNDED;
        box.bounds = { bar_left, row, bar_right - bar_left, 1 };
        box.text = task->name;
        box.palette = palette;
        box.border_stroke = Stroke::HEAVY;
        box.font_scale = 0.75;
        if (task->crit) {
          box.palette = 2;
          box.solid = true;
        } else if (task->active) {
          box.solid = true;
        }
        scene.boxes.push_back(std::move(box));
      }
      ++row;
    }
    y = band_y + rows;
  }
  auto const bands_bottom = y;

  auto const day_span = std::max(1, int(std::ceil(total_days)));
  auto const tick_days = std::max(2, int(std::ceil(day_span / 12.0)));
  auto add_tick = [&](int day) {
    auto const minutes = min_start + static_cast<long long>(day) * 1440;
    auto const column = chart_left + to_column(minutes);
    auto line = DiagramLine { };
    line.points = { { column, bands_top }, { column, std::max(bands_top, bands_bottom - 1) } };
    line.grid = true;
    scene.lines.push_back(std::move(line));
    auto label = DiagramLabel { };
    label.position = { column, y };
    label.text = format_date(static_cast<long long>(std::floor(double(minutes) / 1440.0)), axis_format);
    label.font_scale = 0.5;
    label.width = 1;
    label.height = 1;
    label.axis = true;
    scene.labels.push_back(std::move(label));
  };
  for (auto day = 0; day <= day_span; day += tick_days) {
    add_tick(day);
  }
  if (day_span % tick_days != 0) {
    add_tick(day_span);
  }
  ++y;
  scene.size = { chart_right + 2, y + 1 };
  return scene;
}

std::optional<DiagramScene> parse_timeline(Source const &source) {
  if (source.lines.empty() or first_token_of(source.lines[0]) != "timeline") {
    return std::nullopt;
  }
  struct Period {
    std::string section;
    std::string title;
    std::vector<std::string> events;
  };
  auto periods = std::vector<Period> { };
  auto section = std::string { };
  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty()) {
      continue;
    }
    if (line.starts_with("section ")) {
      section = render_label(line.substr(8));
      continue;
    }
    auto parts = std::vector<std::string> { };
    auto current = std::string { };
    for (auto c : line) {
      if (c == ':') {
        parts.push_back(std::string(trim(current)));
        current.clear();
      } else {
        current += c;
      }
    }
    parts.push_back(std::string(trim(current)));
    auto period = Period { };
    period.section = section;
    period.title = parts.empty() ? std::string { } : render_label(parts[0]);
    for (auto i = std::size_t { 1 }; i < parts.size(); ++i) {
      if (not trim(parts[i]).empty()) {
        period.events.push_back(render_label(parts[i]));
      }
    }
    if (not period.title.empty() or not period.events.empty()) {
      periods.push_back(std::move(period));
    }
  }
  if (periods.empty()) {
    return std::nullopt;
  }
  auto title_width = 4;
  for (auto const &period : periods) {
    title_width = std::max(title_width, std::min(20, graph_label_width(period.title, 0)));
  }
  auto event_width = 4;
  for (auto const &period : periods) {
    for (auto const &event : period.events) {
      event_width = std::max(event_width, std::min(32, graph_label_width(event, 0)));
    }
  }
  auto scene = DiagramScene { };
  auto y = 0;
  if (not source.title.empty()) {
    scene.labels.push_back(DiagramLabel { { 0, y }, source.title, true, std::nullopt });
    ++y;
  }
  auto current_section = std::optional<std::string> { };
  for (auto const &period : periods) {
    if (period.section != current_section) {
      current_section = period.section;
      if (not period.section.empty()) {
        scene.labels.push_back(DiagramLabel { { 0, y }, period.section, true, std::nullopt });
        ++y;
      }
    }
    auto const rows = std::max<int>(1, int(period.events.size()));
    auto period_box = DiagramBox { };
    period_box.bounds = { 0, y, title_width + 2, rows + 2 };
    period_box.shape = DiagramBoxShape::ROUNDED;
    period_box.text = period.title;
    scene.boxes.push_back(std::move(period_box));
    for (auto i = 0; i < rows; ++i) {
      auto const event = i < int(period.events.size()) ? period.events[std::size_t(i)] : std::string { };
      if (event.empty()) {
        continue;
      }
      auto line = DiagramLine { };
      line.points = { { title_width + 3, y + 1 + i }, { title_width + 6, y + 1 + i } };
      line.head = GraphEdgeHead::CIRCLE;
      scene.lines.push_back(std::move(line));
      auto event_box = DiagramBox { };
      event_box.bounds = { title_width + 8, y + i, event_width + 2, 1 };
      event_box.shape = DiagramBoxShape::RECT;
      event_box.text = event;
      // A one-row box cannot hold border plus text; draw a filled band as
      // marker via fill under the label instead.
      auto fill = DiagramFill { { title_width + 7, y + i, event_width + 4, 1 }, 0, std::nullopt };
      scene.fills.push_back(std::move(fill));
      scene.labels.push_back(DiagramLabel { { title_width + 9, y + i }, event, false, std::nullopt });
    }
    y += rows + 2;
  }
  scene.size = { title_width + 8 + event_width + 4 + 2, y + 1 };
  return scene;
}

std::optional<DiagramScene> parse_journey(Source const &source) {
  if (source.lines.empty() or first_token_of(source.lines[0]) != "journey") {
    return std::nullopt;
  }
  struct Task {
    std::string section;
    std::string name;
    int score = 0;
    std::string actors;
  };
  auto tasks = std::vector<Task> { };
  auto section = std::string { };
  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty()) {
      continue;
    }
    if (line.starts_with("section ")) {
      section = render_label(line.substr(8));
      continue;
    }
    if (line.starts_with("title ")) {
      continue;
    }
    auto parts = std::vector<std::string> { };
    auto current = std::string { };
    for (auto c : line) {
      if (c == ':') {
        parts.push_back(std::string(trim(current)));
        current.clear();
      } else {
        current += c;
      }
    }
    parts.push_back(std::string(trim(current)));
    if (parts.size() < 2) {
      continue;
    }
    auto task = Task { };
    task.section = section;
    task.name = render_label(parts[0]);
    task.score = std::clamp(std::atoi(parts[1].c_str()), 0, 5);
    if (parts.size() > 2) {
      task.actors = render_label(parts[2]);
    }
    tasks.push_back(std::move(task));
  }
  if (tasks.empty()) {
    return std::nullopt;
  }
  auto label_width = 4;
  for (auto const &task : tasks) {
    label_width = std::max(label_width, std::min(24, graph_label_width(task.name, 0)));
  }
  auto actor_width = 0;
  for (auto const &task : tasks) {
    actor_width = std::max(actor_width, graph_label_width(task.actors, 0));
  }
  auto scene = DiagramScene { };
  auto y = 0;
  if (not source.title.empty()) {
    scene.labels.push_back(DiagramLabel { { 0, y }, source.title, true, std::nullopt });
    ++y;
  }
  auto current_section = std::optional<std::string> { };
  auto const bar_left = label_width + 2;
  for (auto const &task : tasks) {
    if (task.section != current_section) {
      current_section = task.section;
      if (not task.section.empty()) {
        scene.labels.push_back(DiagramLabel { { 0, y }, task.section, true, std::nullopt });
        ++y;
      }
    }
    scene.labels.push_back(DiagramLabel { { 0, y }, task.name, false, std::nullopt });
    for (auto cell = 0; cell < 5; ++cell) {
      if (cell < task.score) {
        scene.fills.push_back(DiagramFill { { bar_left + cell * 2, y, 1, 1 }, 0, std::nullopt });
      } else {
        scene.labels.push_back(DiagramLabel { { bar_left + cell * 2, y }, "·", false, std::nullopt });
      }
    }
    if (not task.actors.empty()) {
      scene.labels.push_back(DiagramLabel { { bar_left + 12, y }, task.actors, false, std::nullopt });
    }
    ++y;
  }
  scene.size = { bar_left + 12 + actor_width + 2, y + 1 };
  return scene;
}

}
