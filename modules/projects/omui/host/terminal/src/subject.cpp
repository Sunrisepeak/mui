// The terminal's picture as a subject of the agent kernel: `terminal.frame` and `terminal.at` over the frame shown.
// A unit of its own, so a terminal's program that serves no agent links none of it, its catalog's words included.
module omui.host.terminal;

import std;
import openas;
import meng.agent;
import meng.agent.control;
import mlibs.hash;
import :catalog;

namespace omui::terminal {

namespace {

std::string hex(Color c) {
    const auto channel = [](float v) { return static_cast<int>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255)); };
    return std::format("#{:02x}{:02x}{:02x}", channel(c.r), channel(c.g), channel(c.b));
}

std::string style_names(std::uint8_t bits) {
    std::string out = "[";
    const auto add = [&](std::uint8_t bit, std::string_view name) {
        if (!(bits & bit)) return;
        if (out.size() > 1) out += ",";
        out += std::format("\"{}\"", name);
    };
    add(mrender::cells::style::bold, "bold");
    add(mrender::cells::style::italic, "italic");
    add(mrender::cells::style::underline, "underline");
    add(mrender::cells::style::strikethrough, "strikethrough");
    return out + "]";
}

}  // namespace

std::span<const meng::agent::control::CatalogEntry> Subject::operations() const noexcept { return catalog; }
std::string_view Subject::listing() const noexcept { return terminal::listing; }
meng::agent::control::Guide Subject::guide() const noexcept { return terminal::guide; }

std::uint64_t Subject::state_hash() const {
    const mrender::cells::Frame& frame = host_.frame();
    mlibs::hash::Fnv1a hash;
    hash.u64(static_cast<std::uint64_t>(frame.columns())).u64(static_cast<std::uint64_t>(frame.rows()));
    for (int row = 0; row < frame.rows(); ++row)
        for (int column = 0; column < frame.columns(); ++column) {
            const mrender::cells::Cell& cell = frame.at(column, row);
            hash.str(cell.text).str(hex(cell.foreground)).str(hex(cell.background)).byte(cell.style);
        }
    return hash.value();
}

void Subject::operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) {
    const mrender::cells::Frame& frame = host_.frame();
    const mrender::cells::Grid& grid = host_.options().grid;
    if (operation == "terminal.frame") {
        std::string out = std::format("{{\"size\":[{},{}],\"grid\":[{},{},{}],\"text\":{}", frame.columns(), frame.rows(), grid.column, grid.row,
                                      grid.baseline, meng::agent::json_text(frame.text()));
        if (request["cells"].boolean().value_or(false)) {
            out += ",\"cells\":[";
            for (int row = 0; row < frame.rows(); ++row) {
                out += row ? ",[" : "[";
                for (int column = 0; column < frame.columns(); ++column) {
                    const mrender::cells::Cell& cell = frame.at(column, row);
                    out += std::format("{}[{},\"{}\",\"{}\",{},{}]", column ? "," : "", meng::agent::json_text(cell.text), hex(cell.foreground),
                                       hex(cell.background), style_names(cell.style), cell.node);
                }
                out += "]";
            }
            out += "]";
        }
        return answer.data(out + "}");
    }
    if (operation == "terminal.at") {
        const auto parts = request["at"].items();
        const auto column = parts.size() == 2 ? parts[0].integer() : std::nullopt;
        const auto row = parts.size() == 2 ? parts[1].integer() : std::nullopt;
        if (!column || !row) return answer.fail(openas::error_code::invalid_argument, "`at` is [column, row], whole cells from 0");
        if (*column < 0 || *row < 0 || *column >= frame.columns() || *row >= frame.rows())
            return answer.fail(openas::error_code::invalid_argument,
                               std::format("[{}, {}] is not within the frame ({} × {} cells)", *column, *row, frame.columns(), frame.rows()));
        const int c = static_cast<int>(*column), r = static_cast<int>(*row);
        const mrender::cells::Cell& cell = frame.at(c, r);
        const Point point = host_.point_of(c, r);
        std::string out = std::format("{{\"at\":[{},{}],\"text\":{},\"foreground\":\"{}\",\"background\":\"{}\",\"style\":{},\"point\":[{},{}]", c, r,
                                      meng::agent::json_text(cell.text), hex(cell.foreground), hex(cell.background), style_names(cell.style),
                                      point.x, point.y);
        Runtime& runtime = host_.runtime();
        if (const NodeId node = cell.node ? runtime.node_at_index(cell.node) : NodeId{}; runtime.valid(node))
            out += std::format(",\"node\":{{\"path\":{}}}", meng::agent::json_text(runtime.path(node)));
        return answer.data(out + "}");
    }
    answer.fail(openas::error_code::not_found, std::format("{} is not a terminal operation (terminal.frame, terminal.at)", operation));
}

}  // namespace omui::terminal
