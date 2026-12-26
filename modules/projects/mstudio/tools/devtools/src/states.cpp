// What `check states` reads and how it judges pictures: no window, no endpoint.
module mstudio.devtools.states;

import std;
import mcpplibs.os;
import mlibs.image;
import mlibs.json;

namespace mstudio::devtools::states {

namespace {

using Node = mlibs::json::Node;

std::string text_of(const Node& at) { return at.text().value_or(""); }

std::optional<Point> point_of(const Node& at) {
    if (!at || !at.is_object()) return std::nullopt;
    Point point{.of = text_of(at["of"])};
    if (const Node place = at["at"]; place) {
        point.across = place[0].number().value_or(0.5);
        point.down = place[1].number().value_or(0.5);
    }
    return point;
}

std::expected<Target, std::string> target_of(const Node& at, const std::string& where) {
    Target out{.name = text_of(at["name"]), .node = text_of(at["node"])};
    if (out.name.empty() || out.node.empty()) return std::unexpected(std::format("{}: a target has a `name` and a `node`", where));
    out.hover = point_of(at["hover"]);
    out.press = point_of(at["press"]);
    out.drag = point_of(at["drag"]);
    if (const Node by = at["by"]; by) out.by = {by[0].number().value_or(0), by[1].number().value_or(0)};
    if (const Node focus = at["focus"]; focus) out.focus = focus.boolean().value_or(true);
    for (const auto& [state, why] : at["none"].members()) out.none.emplace(std::string(state), text_of(why));
    const std::array<std::pair<std::string_view, bool>, 4> given{{{"hover", out.hover.has_value()}, {"press", out.press.has_value()},
                                                                   {"drag", out.drag.has_value()}, {"focus", out.focus}}};
    for (const auto& [state, has] : given)
        if (!has && !out.none.contains(std::string(state)))
            return std::unexpected(std::format("{}: `{}` has no `{}` and says no reason (`none`)", where, out.name, state));
    if (out.drag && out.by == std::array<double, 2>{}) return std::unexpected(std::format("{}: `{}` drags nowhere (`by`)", where, out.name));
    return out;
}

std::filesystem::path program_path;

}  // namespace

void started_as(std::string_view program) {
    const std::filesystem::path named = mcpplibs::os::fs::from_utf8(program);
    if (named.has_parent_path()) program_path = std::filesystem::absolute(named);
    else if (const auto found = mcpplibs::os::env::find_executable(program)) program_path = *found;
}

std::filesystem::path own_program() { return program_path; }

std::expected<std::vector<Scene>, std::string> read(std::string_view text) {
    auto document = mlibs::json::Document::parse(text, "states");
    if (!document) return std::unexpected(document.error().text());
    const Node root = document->root();
    if (text_of(root["$format"]) != "states@1") return std::unexpected(std::string("/$format: states@1"));
    std::vector<Scene> out;
    std::set<std::string> seen;
    for (const Node& at : root["scenes"].items()) {
        Scene scene{.id = text_of(at["id"]), .title = text_of(at["title"]), .widget = text_of(at["widget"]), .sheet = text_of(at["sheet"])};
        const std::string where = std::format("/scenes/{}", out.size());
        if (scene.id.empty() || !seen.insert(scene.id).second) return std::unexpected(std::format("{}: a scene's `id` is its own", where));
        if (const Node bench = at["workbench"]; bench) {
            for (const Node& file : bench["files"].items()) scene.files.push_back(text_of(file));
            scene.editor = text_of(bench["editor"]);
            scene.of = text_of(bench["of"]);
            if (const Node state = bench["state"]; state) scene.state = state.dump();
        }
        if (scene.widget.empty() == scene.editor.empty())
            return std::unexpected(std::format("{}: a scene is a `widget`'s own window or the `workbench` with an `editor`", where));
        for (const Node& step : at["setup"].items()) {
            if (const Node request = step["ask"]; request) scene.setup.push_back({.press = {}, .ask = request.dump()});
            else if (auto point = point_of(step)) scene.setup.push_back({.press = std::move(*point), .ask = {}});
            else return std::unexpected(std::format("{}: a step of `setup` is a press (`of`, `at`) or an `ask`", where));
        }
        std::set<std::string> targets;
        for (const Node& one : at["targets"].items()) {
            auto target = target_of(one, where);
            if (!target) return std::unexpected(target.error());
            if (!targets.insert(target->name).second) return std::unexpected(std::format("{}: two targets named `{}`", where, target->name));
            scene.targets.push_back(std::move(*target));
        }
        if (scene.targets.empty()) return std::unexpected(std::format("{}: a scene checks a target at least", where));
        out.push_back(std::move(scene));
    }
    if (out.empty()) return std::unexpected(std::string("/scenes: none"));
    return out;
}

Difference compare(const mlibs::image::Image& rest, const mlibs::image::Image& state, std::array<std::uint8_t, 3> focus) {
    Difference out;
    if (rest.width != state.width || rest.height != state.height) return {.changed = 0, .ring = 0, .same_size = false};
    for (std::size_t at = 0; at + 3 < rest.rgba.size(); at += 4) {
        std::array<int, 3> before{}, after{};
        int moved = 0;
        for (std::size_t channel = 0; channel < 3; ++channel) {
            before[channel] = rest.rgba[at + channel];
            after[channel] = state.rgba[at + channel];
            moved = std::max(moved, std::abs(after[channel] - before[channel]));
        }
        if (moved <= 2) continue;  // a rounding's difference is no change anyone sees
        ++out.changed;
        if (moved <= 16) continue;
        // On the way from what was there to the focus colour: after = before + share × (focus − before), one share
        // for the three channels.
        double along = 0, length = 0;
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const double way = focus[channel] - before[channel];
            along += way * (after[channel] - before[channel]);
            length += way * way;
        }
        if (length < 1) continue;
        const double share = along / length;
        if (share < 0.25 || share > 1.15) continue;
        bool on = true;
        for (std::size_t channel = 0; channel < 3; ++channel)
            on = on && std::abs(before[channel] + share * (focus[channel] - before[channel]) - after[channel]) <= 28;
        if (on) ++out.ring;
    }
    return out;
}

std::optional<std::string> fault(std::string_view state, const Difference& difference) {
    if (!difference.same_size) return std::format("`{}` changed the widget's size", state);
    if (difference.changed < seen_pixels) return std::format("`{}` looks as it does at rest ({} pixels differ)", state, difference.changed);
    if (state == "focus" && difference.ring < ring_pixels)
        return std::format("no focus ring came with the keyboard's focus ({} pixels of its colour)", difference.ring);
    return std::nullopt;
}

mlibs::image::Image sheet(std::span<const std::vector<mlibs::image::Image>> rows, int gap, int widest) {
    int width = 0, height = gap;
    for (const auto& row : rows) {
        int across = gap, tall = 0;
        for (const mlibs::image::Image& picture : row) across += picture.width + gap, tall = std::max(tall, picture.height);
        width = std::max(width, across);
        height += tall + gap;
    }
    mlibs::image::Image whole{.width = width, .height = height, .alpha = mlibs::image::Alpha::straight, .rgba = {}};
    // A neutral grey between the pictures, told apart from a light theme's and a dark one's ground.
    whole.rgba.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4, 128);
    for (std::size_t at = 3; at < whole.rgba.size(); at += 4) whole.rgba[at] = 255;
    int top = gap;
    for (const auto& row : rows) {
        int left = gap, tall = 0;
        for (const mlibs::image::Image& picture : row) {
            for (int y = 0; y < picture.height; ++y)
                std::copy_n(picture.rgba.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(picture.width) * 4, static_cast<std::size_t>(picture.width) * 4,
                            whole.rgba.data() + (static_cast<std::size_t>(top + y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(left)) * 4);
            left += picture.width + gap;
            tall = std::max(tall, picture.height);
        }
        top += tall + gap;
    }
    if (whole.width <= widest) return whole;
    // Narrowed: each pixel of the result the mean of the box of the whole it covers.
    const double scale = static_cast<double>(whole.width) / widest;
    mlibs::image::Image narrow{.width = widest, .height = std::max(1, static_cast<int>(whole.height / scale)), .alpha = mlibs::image::Alpha::straight, .rgba = {}};
    narrow.rgba.resize(static_cast<std::size_t>(narrow.width) * static_cast<std::size_t>(narrow.height) * 4);
    for (int y = 0; y < narrow.height; ++y)
        for (int x = 0; x < narrow.width; ++x) {
            const int x0 = static_cast<int>(x * scale), x1 = std::max(x0 + 1, std::min(whole.width, static_cast<int>((x + 1) * scale)));
            const int y0 = static_cast<int>(y * scale), y1 = std::max(y0 + 1, std::min(whole.height, static_cast<int>((y + 1) * scale)));
            std::array<std::uint32_t, 4> sum{};
            for (int v = y0; v < y1; ++v)
                for (int u = x0; u < x1; ++u)
                    for (std::size_t channel = 0; channel < 4; ++channel)
                        sum[channel] += whole.rgba[(static_cast<std::size_t>(v) * static_cast<std::size_t>(whole.width) + static_cast<std::size_t>(u)) * 4 + channel];
            const auto count = static_cast<std::uint32_t>((x1 - x0) * (y1 - y0));
            for (std::size_t channel = 0; channel < 4; ++channel)
                narrow.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(narrow.width) + static_cast<std::size_t>(x)) * 4 + channel] =
                    static_cast<std::uint8_t>((sum[channel] + count / 2) / count);
        }
    return narrow;
}

}  // namespace mstudio::devtools::states
