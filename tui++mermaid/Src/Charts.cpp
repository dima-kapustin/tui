#include "MermaidInternal.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <map>
#include <numbers>

namespace tui::mermaid::detail {

namespace {

std::string format_percent(double fraction) {
  return std::to_string(int(std::lround(fraction * 100.0))) + "%";
}

std::string format_number(double value) {
  if (std::abs(value - std::round(value)) < 1e-9) {
    return std::to_string(static_cast<long long>(std::llround(value)));
  }
  auto text = std::to_string(value);
  while (text.ends_with('0')) {
    text.pop_back();
  }
  if (text.ends_with('.')) {
    text.pop_back();
  }
  return text;
}

double parse_double(std::string_view text) {
  auto const value = trim(text);
  return std::atof(std::string(value).c_str());
}

} // namespace

// ---------------------------------------------------------------------------
// pie

std::optional<DiagramScene> parse_pie(Source const &source) {
  if (source.lines.empty()) {
    return std::nullopt;
  }
  auto const header = trim(source.lines[0]);
  if (not header.starts_with("pie")) {
    return std::nullopt;
  }
  auto title = source.title;
  auto const header_lower = lower(header);
  auto const show_data = header_lower.find("showdata") != std::string::npos;
  if (title.empty()) {
    if (auto const title_at = header_lower.find("title "); title_at != std::string::npos) {
      title = render_label(header.substr(title_at + 6));
    }
  }
  struct Slice {
    std::string label;
    double value = 0;
  };
  auto slices = std::vector<Slice> { };
  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty()) {
      continue;
    }
    auto const colon = line.rfind(':');
    if (colon == std::string_view::npos) {
      continue;
    }
    auto slice = Slice { };
    slice.label = render_label(line.substr(0, colon));
    slice.value = parse_double(line.substr(colon + 1));
    if (slice.value > 0) {
      slices.push_back(std::move(slice));
    }
  }
  if (slices.empty()) {
    return std::nullopt;
  }
  auto total = 0.0;
  for (auto const &slice : slices) {
    total += slice.value;
  }
  // The circle fills the left block and the legend sits to its right, centred
  // on the circle's row. The radii keep the disc round on the 1:2 sixel cell.
  constexpr int center_x = 18;
  constexpr int center_y = 10;
  constexpr double radius_x = 17.0;
  constexpr double radius_y = 8.5;
  auto scene = DiagramScene { };
  scene.palette = DiagramPalette::GRAPH;
  auto pie = DiagramPie { };
  pie.center = { center_x, center_y };
  pie.radius_x = radius_x;
  pie.radius_y = radius_y;
  auto heading = 0.0;
  for (auto i = std::size_t { 0 }; i < slices.size(); ++i) {
    auto const &slice = slices[i];
    auto const fraction = slice.value / total;
    pie.slices.push_back(DiagramSlice { fraction, int(i % 8) });
    auto const mid = (heading + fraction / 2.0) * 2.0 * std::numbers::pi;
    heading += fraction;
    // The percentage label is centred on the cell under the slice's mid-angle
    // at 75% of the radius.
    auto const px = double(center_x) + 0.5 + 0.75 * radius_x * std::sin(mid);
    auto const py = double(center_y) + 0.5 - 0.75 * radius_y * std::cos(mid);
    scene.labels.push_back(DiagramLabel { { int(std::floor(px)), int(std::floor(py)) }, format_percent(fraction), false, std::nullopt, 1.0, 1, 1 });
  }
  scene.pies.push_back(std::move(pie));
  if (not title.empty()) {
    auto const left = int(std::floor(double(center_x) + 0.5 - radius_x));
    auto const right = int(std::ceil(double(center_x) + 0.5 + radius_x));
    scene.labels.push_back(DiagramLabel { { left, 0 }, title, false, std::nullopt, 1.5, right - left, 2 });
  }
  auto const legend_x = center_x + int(std::ceil(radius_x)) + 4;
  auto legend_y = center_y + 1 - (int(slices.size()) + 1) / 2;
  auto legend_width = 0;
  for (auto i = std::size_t { 0 }; i < slices.size(); ++i) {
    auto const &slice = slices[i];
    auto swatch = DiagramFill { { legend_x, legend_y, 2, 1 }, int(i % 8), std::nullopt };
    swatch.swatch = true;
    scene.fills.push_back(std::move(swatch));
    auto text = slice.label;
    if (show_data) {
      text += " [" + format_number(slice.value) + "]";
    }
    legend_width = std::max(legend_width, graph_label_width(text, 0));
    scene.labels.push_back(DiagramLabel { { legend_x + 3, legend_y }, text, false, std::nullopt });
    ++legend_y;
  }
  auto const height = int(std::ceil(double(center_y) + 0.5 + radius_y)) + 1;
  scene.size = { legend_x + 3 + legend_width + 1, height };
  return scene;
}

// ---------------------------------------------------------------------------
// quadrantChart

std::optional<DiagramScene> parse_quadrant(Source const &source) {
  if (source.lines.empty() or first_token_of(source.lines[0]) != "quadrantChart") {
    return std::nullopt;
  }
  auto quadrants = std::array<std::string, 4> { };
  auto x_left = std::string("Low"), x_right = std::string("High");
  auto y_bottom = std::string("Low"), y_top = std::string("High");
  struct PointEntry {
    std::string label;
    double x = 0.5;
    double y = 0.5;
  };
  auto points = std::vector<PointEntry> { };
  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty() or line.starts_with("title ")) {
      continue;
    }
    if (line.starts_with("x-axis ")) {
      auto const rest = trim(line.substr(7));
      if (auto const arrow = rest.find("-->"); arrow != std::string_view::npos) {
        x_left = render_label(rest.substr(0, arrow));
        x_right = render_label(rest.substr(arrow + 3));
      }
      continue;
    }
    if (line.starts_with("y-axis ")) {
      auto const rest = trim(line.substr(7));
      if (auto const arrow = rest.find("-->"); arrow != std::string_view::npos) {
        y_bottom = render_label(rest.substr(0, arrow));
        y_top = render_label(rest.substr(arrow + 3));
      }
      continue;
    }
    if (line.starts_with("quadrant-") and line.size() > 9) {
      auto const number = line[9] - '1';
      if (number >= 0 and number < 4) {
        quadrants[std::size_t(number)] = render_label(trim(line.substr(10)));
      }
      continue;
    }
    auto const colon = line.find(':');
    if (colon == std::string_view::npos) {
      continue;
    }
    auto const open = line.find('[', colon);
    auto const close = line.rfind(']');
    if (open == std::string_view::npos or close == std::string_view::npos or close < open) {
      continue;
    }
    auto const coords = split_commas(line.substr(open + 1, close - open - 1));
    if (coords.size() != 2) {
      continue;
    }
    auto entry = PointEntry { };
    entry.label = render_label(line.substr(0, colon));
    entry.x = std::clamp(parse_double(coords[0]), 0.0, 1.0);
    entry.y = std::clamp(parse_double(coords[1]), 0.0, 1.0);
    points.push_back(std::move(entry));
  }
  auto scene = DiagramScene { };
  auto y = 0;
  if (not source.title.empty()) {
    scene.labels.push_back(DiagramLabel { { 0, 0 }, source.title, true, std::nullopt });
    ++y;
  }
  constexpr int chart_width = 40;
  constexpr int chart_height = 12;
  auto const left = 1;
  auto const top = y + 1;
  auto axis = [&](std::vector<Point> pts) {
    auto line = DiagramLine { };
    line.points = std::move(pts);
    line.style = GraphEdgeLine::DOTTED;
    scene.lines.push_back(std::move(line));
  };
  axis({ { left, top }, { left + chart_width, top } });
  axis({ { left, top + chart_height }, { left + chart_width, top + chart_height } });
  axis({ { left, top }, { left, top + chart_height } });
  axis({ { left + chart_width, top }, { left + chart_width, top + chart_height } });
  axis({ { left + chart_width / 2, top }, { left + chart_width / 2, top + chart_height } });
  axis({ { left, top + chart_height / 2 }, { left + chart_width, top + chart_height / 2 } });
  scene.labels.push_back(DiagramLabel { { left, top + chart_height + 1 }, x_left, false, std::nullopt });
  scene.labels.push_back(DiagramLabel { { left + chart_width - graph_label_width(x_right, 0), top + chart_height + 1 }, x_right, false, std::nullopt });
  scene.labels.push_back(DiagramLabel { { left, top }, y_top, false, std::nullopt });
  scene.labels.push_back(DiagramLabel { { left, top + chart_height - 1 }, y_bottom, false, std::nullopt });
  scene.labels.push_back(DiagramLabel { { left + chart_width - graph_label_width(quadrants[0], 0) - 1, top + 1 }, quadrants[0], false, std::nullopt });
  scene.labels.push_back(DiagramLabel { { left + 1, top + 1 }, quadrants[1], false, std::nullopt });
  scene.labels.push_back(DiagramLabel { { left + 1, top + chart_height - 2 }, quadrants[2], false, std::nullopt });
  scene.labels.push_back(DiagramLabel { { left + chart_width - graph_label_width(quadrants[3], 0) - 1, top + chart_height - 2 }, quadrants[3], false, std::nullopt });
  for (auto i = std::size_t { 0 }; i < points.size(); ++i) {
    auto const &point = points[i];
    auto const px = left + int(std::lround(point.x * double(chart_width)));
    auto const py = top + chart_height - int(std::lround(point.y * double(chart_height)));
    scene.fills.push_back(DiagramFill { { px, py, 1, 1 }, int(i % 8), std::nullopt });
    scene.labels.push_back(DiagramLabel { { px + 2, py }, point.label, false, std::nullopt });
  }
  scene.size = { left + chart_width + 3, top + chart_height + 3 };
  return scene;
}

// ---------------------------------------------------------------------------
// xychart-beta

std::optional<DiagramScene> parse_xychart(Source const &source) {
  if (source.lines.empty() or first_token_of(source.lines[0]) != "xychart-beta") {
    return std::nullopt;
  }
  auto x_labels = std::vector<std::string> { };
  auto y_title = std::string { };
  auto y_min = std::optional<double> { };
  auto y_max = std::optional<double> { };
  auto bars = std::vector<std::vector<double>> { };
  auto lines = std::vector<std::vector<double>> { };
  auto read_values = [](std::string_view text) {
    auto const open = text.find('[');
    auto const close = text.rfind(']');
    auto values = std::vector<double> { };
    if (open == std::string_view::npos or close == std::string_view::npos or close < open) {
      return values;
    }
    for (auto const &part : split_commas(text.substr(open + 1, close - open - 1))) {
      if (not trim(part).empty()) {
        values.push_back(parse_double(part));
      }
    }
    return values;
  };
  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty()) {
      continue;
    }
    if (line.starts_with("title ")) {
      continue;
    }
    if (line.starts_with("x-axis ")) {
      auto const rest = trim(line.substr(7));
      if (auto const open = rest.find('['); open != std::string_view::npos) {
        for (auto const &part : split_commas(rest.substr(open + 1, rest.rfind(']') == std::string_view::npos ? std::string_view::npos : rest.rfind(']') - open - 1))) {
          if (not trim(part).empty()) {
            x_labels.push_back(strip_quotes(part));
          }
        }
      }
      continue;
    }
    if (line.starts_with("y-axis ")) {
      auto rest = trim(line.substr(7));
      if (not rest.empty() and rest.front() == '"') {
        auto const close = rest.find('"', 1);
        if (close != std::string_view::npos) {
          y_title = std::string(rest.substr(1, close - 1));
          rest = trim(rest.substr(close + 1));
        }
      }
      auto const arrow = rest.find("-->");
      if (arrow != std::string_view::npos) {
        y_min = parse_double(rest.substr(0, arrow));
        y_max = parse_double(rest.substr(arrow + 3));
      } else {
        auto const parts = split_commas(rest);
        if (parts.size() == 2) {
          y_min = parse_double(parts[0]);
          y_max = parse_double(parts[1]);
        }
      }
      continue;
    }
    if (line.starts_with("bar ")) {
      bars.push_back(read_values(line));
      continue;
    }
    if (line.starts_with("line ")) {
      lines.push_back(read_values(line));
      continue;
    }
  }
  if (bars.empty() and lines.empty()) {
    return std::nullopt;
  }
  auto const minimum = y_min.value_or(0.0);
  auto const maximum = y_max.value_or([&]() {
    auto top = 1.0;
    for (auto const &series : bars) for (auto value : series) top = std::max(top, value);
    for (auto const &series : lines) for (auto value : series) top = std::max(top, value);
    return top;
  }());
  auto count = std::size_t { 1 };
  for (auto const &series : bars) count = std::max(count, series.size());
  for (auto const &series : lines) count = std::max(count, series.size());
  count = std::max(count, x_labels.size());
  auto scene = DiagramScene { };
  auto y = 0;
  if (not source.title.empty()) {
    scene.labels.push_back(DiagramLabel { { 0, 0 }, source.title, true, std::nullopt });
    ++y;
  }
  constexpr int chart_width = 44;
  constexpr int chart_height = 12;
  auto const left = 6;
  auto const top = y + 1;
  auto const column_width = std::max(1, chart_width / int(count));
  auto value_row = [&](double value) {
    auto const clamped = std::clamp((value - minimum) / std::max(1e-9, maximum - minimum), 0.0, 1.0);
    return top + chart_height - 1 - int(std::lround(clamped * double(chart_height - 1)));
  };
  auto palette = 0;
  for (auto const &series : bars) {
    for (auto i = std::size_t { 0 }; i < series.size(); ++i) {
      auto const row = value_row(series[i]);
      auto const column_left = left + int(i) * column_width;
      scene.fills.push_back(DiagramFill { { column_left, row, std::max(1, column_width - 1), top + chart_height - row }, palette, std::nullopt });
    }
    ++palette;
  }
  for (auto const &series : lines) {
    auto line = DiagramLine { };
    line.color = std::nullopt;
    for (auto i = std::size_t { 0 }; i < series.size(); ++i) {
      auto const px = left + int(i) * column_width + std::max(0, column_width / 2);
      auto const py = value_row(series[i]);
      scene.fills.push_back(DiagramFill { { px, py, 1, 1 }, palette, std::nullopt });
      if (i > 0) {
        auto const previous_x = left + int(i - 1) * column_width + std::max(0, column_width / 2);
        auto const previous_y = value_row(series[i - 1]);
        auto const elbow_y = (previous_y + py) / 2;
        scene.lines.push_back(DiagramLine { { { previous_x, previous_y }, { previous_x, elbow_y }, { px, elbow_y }, { px, py } }, GraphEdgeHead::NONE, GraphEdgeHead::NONE, GraphEdgeLine::SOLID, std::nullopt, { }, { } });
      }
    }
    ++palette;
  }
  scene.labels.push_back(DiagramLabel { { 0, top }, std::to_string(int(std::lround(maximum))), false, std::nullopt });
  scene.labels.push_back(DiagramLabel { { 0, top + chart_height - 1 }, std::to_string(int(std::lround(minimum))), false, std::nullopt });
  for (auto i = std::size_t { 0 }; i < x_labels.size(); ++i) {
    scene.labels.push_back(DiagramLabel { { left + int(i) * column_width, top + chart_height }, x_labels[i], false, std::nullopt });
  }
  if (not y_title.empty()) {
    scene.labels.push_back(DiagramLabel { { 0, top - 1 }, y_title, false, std::nullopt });
  }
  scene.size = { left + int(count) * column_width + 2, top + chart_height + 3 };
  return scene;
}

// ---------------------------------------------------------------------------
// radar-beta

std::optional<DiagramScene> parse_radar(Source const &source) {
  if (source.lines.empty() or first_token_of(source.lines[0]) != "radar-beta") {
    return std::nullopt;
  }
  auto axes = std::vector<std::string> { };
  struct Curve {
    std::string label;
    std::vector<double> values;
  };
  auto curves = std::vector<Curve> { };
  auto minimum = 0.0;
  auto maximum = 10.0;
  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty() or line.starts_with("title ")) {
      continue;
    }
    if (line.starts_with("axis ")) {
      for (auto const &part : split_commas(line.substr(5))) {
        if (not trim(part).empty()) {
          axes.push_back(render_label(part));
        }
      }
      continue;
    }
    if (line.starts_with("curve ")) {
      auto const rest = trim(line.substr(6));
      auto const brace = rest.find('{');
      auto const close = rest.rfind('}');
      if (brace == std::string_view::npos or close == std::string_view::npos or close < brace) {
        continue;
      }
      auto curve = Curve { };
      curve.label = render_label(rest.substr(0, brace));
      for (auto const &part : split_commas(rest.substr(brace + 1, close - brace - 1))) {
        curve.values.push_back(parse_double(part));
      }
      curves.push_back(std::move(curve));
      continue;
    }
    if (line.starts_with("min ")) {
      minimum = parse_double(line.substr(4));
    } else if (line.starts_with("max ")) {
      maximum = parse_double(line.substr(4));
    }
  }
  if (axes.empty() or curves.empty()) {
    return std::nullopt;
  }
  auto const count = axes.size();
  auto const range = std::max(1e-9, maximum - minimum);
  constexpr int radius_x = 12;
  constexpr int radius_y = 6;
  auto scene = DiagramScene { };
  auto const top = source.title.empty() ? 0 : 1;
  if (not source.title.empty()) {
    scene.labels.push_back(DiagramLabel { { 0, 0 }, source.title, true, std::nullopt });
  }
  auto const center_x = radius_x + 6;
  auto const center_y = top + radius_y + 1;
  for (auto i = std::size_t { 0 }; i < count; ++i) {
    auto const angle = 2.0 * std::numbers::pi * double(i) / double(count);
    auto const vx = center_x + int(std::lround(double(radius_x) * std::sin(angle)));
    auto const vy = center_y - int(std::lround(double(radius_y) * std::cos(angle)));
    scene.lines.push_back(DiagramLine { { { center_x, center_y }, { vx, vy } }, GraphEdgeHead::NONE, GraphEdgeHead::NONE, GraphEdgeLine::DOTTED, std::nullopt, { }, { } });
    auto const lx = center_x + int(std::lround(double(radius_x + 2) * std::sin(angle)));
    auto const ly = center_y - int(std::lround(double(radius_y + 1) * std::cos(angle)));
    scene.labels.push_back(DiagramLabel { { std::max(0, lx), ly }, axes[i], false, std::nullopt });
  }
  auto polygon = [&](Curve const &curve) {
    auto points = std::vector<std::pair<double, double>> { };
    for (auto i = std::size_t { 0 }; i < count; ++i) {
      auto const value = i < curve.values.size() ? curve.values[i] : minimum;
      auto const r = std::clamp((value - minimum) / range, 0.0, 1.0);
      auto const angle = 2.0 * std::numbers::pi * double(i) / double(count);
      points.emplace_back(std::sin(angle) * r, -std::cos(angle) * r);
    }
    return points;
  };
  auto inside = [](std::vector<std::pair<double, double>> const &points, double x, double y) {
    auto result = false;
    auto const n = points.size();
    for (auto i = std::size_t { 0 }, j = n - 1; i < n; j = i++) {
      auto const [xi, yi] = points[i];
      auto const [xj, yj] = points[j];
      if (((yi > y) != (yj > y)) and (x < (xj - xi) * (y - yi) / (yj - yi) + xi)) {
        result = not result;
      }
    }
    return result;
  };
  for (auto c = std::size_t { 0 }; c < curves.size(); ++c) {
    auto const points = polygon(curves[c]);
    for (auto dy = -radius_y; dy <= radius_y; ++dy) {
      for (auto dx = -radius_x; dx <= radius_x; ++dx) {
        auto const nx = double(dx) / double(radius_x);
        auto const ny = double(dy) / double(radius_y);
        if (nx * nx + ny * ny > 1.0) {
          continue;
        }
        if (inside(points, nx, ny)) {
          scene.fills.push_back(DiagramFill { { center_x + dx, center_y + dy, 1, 1 }, int(c % 8), std::nullopt });
        }
      }
    }
    scene.labels.push_back(DiagramLabel { { center_x + radius_x + 4, top + int(c) }, curves[c].label, false, std::nullopt });
  }
  scene.size = { center_x + radius_x + 6 + 16, center_y + radius_y + 2 };
  return scene;
}

// ---------------------------------------------------------------------------
// sankey-beta

std::optional<DiagramScene> parse_sankey(Source const &source) {
  if (source.lines.empty() or first_token_of(source.lines[0]) != "sankey-beta") {
    return std::nullopt;
  }
  struct Flow {
    std::string from;
    std::string to;
    double value = 0;
  };
  auto flows = std::vector<Flow> { };
  auto node_ids = std::vector<std::string> { };
  auto ensure = [&](std::string const &id) {
    if (std::find(node_ids.begin(), node_ids.end(), id) == node_ids.end()) {
      node_ids.push_back(id);
    }
  };
  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty()) {
      continue;
    }
    auto parts = split_commas(line);
    if (parts.size() < 3) {
      continue;
    }
    auto flow = Flow { };
    flow.from = strip_quotes(parts[0]);
    flow.to = strip_quotes(parts[1]);
    flow.value = parse_double(parts[2]);
    if (flow.from.empty() or flow.to.empty() or flow.value <= 0) {
      continue;
    }
    ensure(flow.from);
    ensure(flow.to);
    flows.push_back(std::move(flow));
  }
  if (flows.empty()) {
    return std::nullopt;
  }
  // Rank each node by the longest incoming path.
  auto rank = std::map<std::string, int> { };
  for (auto const &id : node_ids) {
    rank[id] = 0;
  }
  for (auto pass = 0; pass < int(node_ids.size()); ++pass) {
    for (auto const &flow : flows) {
      rank[flow.to] = std::max(rank[flow.to], rank[flow.from] + 1);
    }
  }
  auto max_rank = 0;
  for (auto const &[id, value] : rank) {
    max_rank = std::max(max_rank, value);
  }
  auto column_nodes = std::vector<std::vector<std::string>>(std::size_t(max_rank + 1));
  for (auto const &id : node_ids) {
    column_nodes[std::size_t(rank[id])].push_back(id);
  }
  auto scene = DiagramScene { };
  auto const top = source.title.empty() ? 0 : 1;
  if (not source.title.empty()) {
    scene.labels.push_back(DiagramLabel { { 0, 0 }, source.title, true, std::nullopt });
  }
  auto node_width = 8;
  for (auto const &id : node_ids) {
    node_width = std::max(node_width, std::min(20, graph_label_width(id, 0) + 2));
  }
  constexpr int gap = 12;
  auto positions = std::map<std::string, Point> { };
  auto right = 0;
  for (auto column = 0; column <= max_rank; ++column) {
    auto y = top;
    auto const x = column * (node_width + gap);
    for (auto const &id : column_nodes[std::size_t(column)]) {
      scene.boxes.push_back(DiagramBox { { x, y, node_width, 3 }, DiagramBoxShape::RECT, id, { }, true, std::nullopt, std::nullopt, std::nullopt });
      positions[id] = { x, y + 1 };
      y += 4;
      right = std::max(right, x + node_width);
    }
  }
  for (auto const &flow : flows) {
    auto const from = positions[flow.from];
    auto const to = positions[flow.to];
    auto line = DiagramLine { };
    line.points = { { from.x + node_width, from.y }, { to.x - 1, to.y } };
    line.head = GraphEdgeHead::ARROW;
    line.label = std::to_string(int(std::lround(flow.value)));
    line.label_position = { (from.x + node_width + to.x) / 2, from.y };
    scene.lines.push_back(std::move(line));
  }
  auto max_y = top;
  for (auto const &[id, position] : positions) {
    max_y = std::max(max_y, position.y + 2);
  }
  scene.size = { right + 2, max_y + 1 };
  return scene;
}

// ---------------------------------------------------------------------------
// treemap-beta

std::optional<DiagramScene> parse_treemap(Source const &source) {
  if (source.lines.empty() or first_token_of(source.lines[0]) != "treemap-beta") {
    return std::nullopt;
  }
  struct Item {
    std::string label;
    double value = 0;
  };
  struct Section {
    std::string label;
    std::vector<Item> items;
    double total = 0;
  };
  auto sections = std::vector<Section> { };
  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const raw = std::string_view(source.lines[line_index]);
    if (trim(raw).empty()) {
      continue;
    }
    auto indent = 0;
    auto pos = std::size_t { 0 };
    while (pos < raw.size() and (raw[pos] == ' ' or raw[pos] == '\t')) {
      indent += raw[pos] == '\t' ? 4 : 1;
      ++pos;
    }
    auto text = std::string { };
    auto value = 0.0;
    if (auto const colon = raw.find(':', pos); colon != std::string_view::npos) {
      text = render_label(raw.substr(pos, colon - pos));
      value = parse_double(raw.substr(colon + 1));
    } else {
      text = render_label(raw.substr(pos));
    }
    if (text.empty()) {
      continue;
    }
    if (indent == 0) {
      sections.push_back(Section { text, { }, 0 });
    } else if (not sections.empty()) {
      sections.back().items.push_back(Item { text, std::max(0.0, value) });
      sections.back().total += std::max(0.0, value);
    }
  }
  if (sections.empty()) {
    return std::nullopt;
  }
  auto total = 0.0;
  for (auto &section : sections) {
    if (section.total <= 0) {
      section.total = double(std::max<std::size_t>(1, section.items.size()));
    }
    total += section.total;
  }
  auto scene = DiagramScene { };
  auto const top = source.title.empty() ? 0 : 1;
  if (not source.title.empty()) {
    scene.labels.push_back(DiagramLabel { { 0, 0 }, source.title, true, std::nullopt });
  }
  constexpr int width = 60;
  constexpr int height = 16;
  auto cursor_x = 0;
  for (auto const &section : sections) {
    auto const section_width = std::max(4, int(std::lround(section.total / total * width)));
    auto box = DiagramBox { };
    box.bounds = { cursor_x, top, section_width, height + 2 };
    box.shape = DiagramBoxShape::FRAME;
    box.title = section.label;
    box.title_left = true;
    scene.boxes.push_back(std::move(box));
    auto item_y = top + 1;
    auto const item_height = std::max(1, (height - 1) / int(std::max<std::size_t>(1, section.items.size())));
    for (auto const &item : section.items) {
      auto const rows = std::max(1, section.items.size() <= 1 ? height - 1 : item_height);
      auto const text = item.label + " (" + std::to_string(int(std::lround(item.value))) + ")";
      scene.labels.push_back(DiagramLabel { { cursor_x + 2, item_y }, text, false, std::nullopt });
      item_y += rows;
      if (item_y >= top + height) {
        break;
      }
    }
    cursor_x += section_width + 1;
  }
  scene.size = { width + 2, top + height + 3 };
  return scene;
}

// ---------------------------------------------------------------------------
// kanban

std::optional<DiagramScene> parse_kanban(Source const &source) {
  if (source.lines.empty() or first_token_of(source.lines[0]) != "kanban") {
    return std::nullopt;
  }
  struct Card {
    std::string title;
    std::vector<std::string> details;
  };
  struct Column {
    std::string title;
    std::vector<Card> cards;
  };
  auto columns = std::vector<Column> { };
  auto column_indent = -1;
  auto card_indent = -1;
  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const raw = std::string_view(source.lines[line_index]);
    if (trim(raw).empty()) {
      continue;
    }
    auto indent = 0;
    auto pos = std::size_t { 0 };
    while (pos < raw.size() and (raw[pos] == ' ' or raw[pos] == '\t')) {
      indent += raw[pos] == '\t' ? 4 : 1;
      ++pos;
    }
    auto const line = trim(raw.substr(pos));
    if (line.starts_with("class ") or line.starts_with("style ")) {
      continue;
    }
    // A metadata row (`assigned:`, `ticket:`, ...) belongs to the card above.
    auto const colon = line.find(':');
    auto const bracket = line.find('[');
    auto const metadata = colon != std::string_view::npos and (bracket == std::string_view::npos or colon < bracket);
    if (metadata and not columns.empty() and not columns.back().cards.empty()) {
      columns.back().cards.back().details.push_back(render_label(line));
      continue;
    }
    auto title = std::string { };
    if (bracket != std::string_view::npos) {
      auto const close = line.rfind(']');
      auto body = close != std::string_view::npos and close > bracket ? line.substr(bracket + 1, close - bracket - 1) : line.substr(bracket + 1);
      title = render_label(body);
      if (title.empty()) {
        title = std::string(trim(line.substr(0, bracket)));
      }
    } else {
      title = render_label(line);
    }
    if (title.empty()) {
      continue;
    }
    if (columns.empty() or column_indent < 0 or indent <= column_indent) {
      columns.push_back(Column { title, { } });
      column_indent = indent;
      card_indent = -1;
      continue;
    }
    if (card_indent < 0 or indent <= card_indent) {
      columns.back().cards.push_back(Card { title, { } });
      card_indent = indent;
      continue;
    }
    columns.back().cards.back().details.push_back(title);
  }
  if (columns.empty()) {
    return std::nullopt;
  }
  auto scene = DiagramScene { };
  auto const top = source.title.empty() ? 0 : 1;
  if (not source.title.empty()) {
    scene.labels.push_back(DiagramLabel { { 0, 0 }, source.title, true, std::nullopt });
  }
  auto cursor_x = 0;
  auto max_bottom = top;
  for (auto const &column : columns) {
    auto column_width = std::max(12, graph_label_width(column.title, 0) + 4);
    for (auto const &card : column.cards) {
      column_width = std::max(column_width, std::min(28, graph_label_width(card.title, 0) + 4));
    }
    auto y = top;
    auto box = DiagramBox { };
    box.title = column.title;
    box.shape = DiagramBoxShape::FRAME;
    box.title_left = true;
    auto const frame_top = y;
    y += 1;
    for (auto const &card : column.cards) {
      auto height = 3 + int(card.details.size());
      auto card_box = DiagramBox { };
      card_box.bounds = { cursor_x + 1, y, column_width - 2, height };
      card_box.shape = DiagramBoxShape::ROUNDED;
      card_box.text = card.title;
      for (auto const &detail : card.details) {
        card_box.text += '\n' + detail;
      }
      scene.boxes.push_back(std::move(card_box));
      y += height + 1;
    }
    box.bounds = { cursor_x, frame_top, column_width, std::max(2, y - frame_top) };
    scene.boxes.push_back(std::move(box));
    max_bottom = std::max(max_bottom, y);
    cursor_x += column_width + 1;
  }
  scene.size = { cursor_x + 1, max_bottom + 1 };
  return scene;
}

// ---------------------------------------------------------------------------
// packet-beta

std::optional<DiagramScene> parse_packet(Source const &source) {
  if (source.lines.empty() or first_token_of(source.lines[0]) != "packet-beta") {
    return std::nullopt;
  }
  struct Field {
    int start = 0;
    int end = 0;
    std::string label;
  };
  auto fields = std::vector<Field> { };
  for (auto line_index = std::size_t { 1 }; line_index < source.lines.size(); ++line_index) {
    auto const line = trim(source.lines[line_index]);
    if (line.empty() or line.starts_with("title ")) {
      continue;
    }
    auto const colon = line.find(':');
    if (colon == std::string_view::npos) {
      continue;
    }
    auto const range = trim(line.substr(0, colon));
    auto field = Field { };
    auto const dash = range.find('-');
    if (dash == std::string_view::npos) {
      field.start = std::atoi(std::string(range).c_str());
      field.end = field.start;
    } else {
      field.start = std::atoi(std::string(trim(range.substr(0, dash))).c_str());
      field.end = std::atoi(std::string(trim(range.substr(dash + 1))).c_str());
    }
    if (field.end < field.start) {
      std::swap(field.start, field.end);
    }
    field.label = render_label(line.substr(colon + 1));
    fields.push_back(std::move(field));
  }
  if (fields.empty()) {
    return std::nullopt;
  }
  auto max_bit = 0;
  for (auto const &field : fields) {
    max_bit = std::max(max_bit, field.end + 1);
  }
  auto scene = DiagramScene { };
  auto const top = source.title.empty() ? 0 : 1;
  if (not source.title.empty()) {
    scene.labels.push_back(DiagramLabel { { 0, 0 }, source.title, true, std::nullopt });
  }
  auto const bit_width = std::max(1, 64 / std::max(1, max_bit));
  auto const width = max_bit * bit_width;
  auto y = top;
  for (auto const &field : fields) {
    auto const left = field.start * bit_width;
    auto const field_width = std::max(bit_width, (field.end - field.start + 1) * bit_width);
    auto box = DiagramBox { };
    box.bounds = { left, y, field_width, 3 };
    box.shape = DiagramBoxShape::RECT;
    box.text = field.label;
    scene.boxes.push_back(std::move(box));
    box.title_left = true;
    y += 4;
  }
  // A bit ruler row above the fields.
  for (auto bit = 0; bit < max_bit; bit += 8) {
    scene.labels.push_back(DiagramLabel { { bit * bit_width, y }, std::to_string(bit), false, std::nullopt });
  }
  scene.size = { width + 2, y + 2 };
  return scene;
}

}
