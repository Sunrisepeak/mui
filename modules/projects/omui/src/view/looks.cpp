// What a person would see wrong, read from the layout and the values drawn, never pixels (D-486): a text cut short, a
// node past its parent or over its sibling, an ink hard to read on what is under it, a press target under the
// smallest size.
module omui.view;

import std;
import mlibs.geom;
import mlibs.layout;
import mlibs.math;
import mrender.vector;
import mlibs.text;
import omui.core;
import :impl;

namespace omui {

namespace {

constexpr float slack = 1;            // logical pixels a box may be past another before it is said
constexpr float smallest_press = 24;  // the smallest press target, each way (WCAG 2.2, 2.5.8)
constexpr float large_text = 24;      // from this size a text needs 3:1, under it 4.5:1 (WCAG 2.2, 1.4.3)

double luminance(const Color& color) { return mlibs::math::color::relative_luminance(color.r, color.g, color.b); }

Color over(const Color& above, const Color& under, float opacity) {
    const float a = std::clamp(above.a * opacity, 0.0f, 1.0f);
    return {above.r * a + under.r * (1 - a), above.g * a + under.g * (1 - a), above.b * a + under.b * (1 - a), 1};
}

Rect mapped(const Affine& transform, const Rect& r) {
    const std::array corners{transform.apply({r.x, r.y}), transform.apply({r.x + r.width, r.y}), transform.apply({r.x, r.y + r.height}),
                             transform.apply({r.x + r.width, r.y + r.height})};
    float left = corners[0].x, right = left, top = corners[0].y, bottom = top;
    for (const Point& p : corners) {
        left = std::min(left, p.x), right = std::max(right, p.x), top = std::min(top, p.y), bottom = std::max(bottom, p.y);
    }
    return {left, top, right - left, bottom - top};
}

// Something painted under what comes after it: an opaque or translucent colour, or what has no one colour (a gradient,
// a picture, an effect), under which nothing is judged.
struct Painted {
    Rect                 area;
    std::optional<Color> color;
    float                opacity = 1;
};

bool within(const Rect& area, const Point& p) { return p.x >= area.x && p.x < area.x + area.width && p.y >= area.y && p.y < area.y + area.height; }

bool word_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }

}  // namespace

std::vector<LookProblem> Runtime::look_problems() const {
    const Impl& d = *impl_;
    std::vector<LookProblem> out;
    const auto address = [&](NodeId id) { return path(id); };
    const auto named = [&](NodeId id) { return id == d.root ? std::string("the window") : std::format("`{}`", path(id)); };

    // The nodes drawn, parents before children.
    std::vector<NodeId> shown;
    std::unordered_map<std::uint32_t, NodeId> marked;  // a display list's node marker to its node
    const auto walk = [&](this const auto& self, NodeId id) -> void {
        if (!d.alive(id)) return;
        const Node& n = d.at(id);
        if (n.state.removing || !n.visual.visible || !d.displayed(id)) return;
        shown.push_back(id);
        if (n.index) marked.emplace(n.index, id);
        for (const NodeId child : n.children) self(child);
    };
    walk(d.root);

    const auto absolute = [&](NodeId id) {
        const Node& n = d.at(id);
        return n.type->overlay || d.layout.style(n.layout).position == mlibs::layout::Position::absolute;
    };

    // ── past its parent, or over its sibling ──
    std::unordered_set<std::uint32_t> said_outside;  // markers of those reported, and of what is in them
    for (const NodeId id : shown) {
        const Node& n = d.at(id);
        const bool inside_reported = id != d.root && said_outside.contains(n.parent.index);
        if (inside_reported) {
            said_outside.insert(id.index);
            continue;
        }
        if (id == d.root || absolute(id)) continue;
        const Node& parent = d.at(n.parent);
        const mlibs::layout::Style& held = d.layout.style(parent.layout);
        const Rect box = drawn_bounds(id), around = drawn_bounds(n.parent);
        if (box.width <= 0 || box.height <= 0) continue;
        // What scrolls or folds reaches what is past it.
        const auto reaches = [](mlibs::layout::Overflow overflow) {
            return overflow == mlibs::layout::Overflow::scroll || overflow == mlibs::layout::Overflow::fold;
        };
        const float past_right = reaches(held.overflow_x) ? 0 : box.x + box.width - (around.x + around.width);
        const float past_bottom = reaches(held.overflow_y) ? 0 : box.y + box.height - (around.y + around.height);
        const float past_left = reaches(held.overflow_x) ? 0 : around.x - box.x;
        const float past_top = reaches(held.overflow_y) ? 0 : around.y - box.y;
        const std::array<std::pair<float, std::string_view>, 4> sides{
            std::pair{past_right, "right"}, {past_bottom, "bottom"}, {past_left, "left"}, {past_top, "top"}};
        const auto worst = std::ranges::max_element(sides, {}, &std::pair<float, std::string_view>::first);
        if (worst->first <= slack) continue;
        out.push_back({address(id), "outside", std::format("{:.0f} px past {} on the {}", worst->first, named(n.parent), worst->second),
                       static_cast<double>(worst->first)});
        said_outside.insert(id.index);
    }
    for (const NodeId id : shown) {
        const Node& n = d.at(id);
        if (d.layout.style(n.layout).display == mlibs::layout::Display::stack) continue;  // its children lie over each other
        for (std::size_t i = 0; i < n.children.size(); ++i) {
            const NodeId one = n.children[i];
            if (!marked.contains(d.at(one).index) || absolute(one)) continue;
            for (std::size_t j = i + 1; j < n.children.size(); ++j) {
                const NodeId other = n.children[j];
                if (!marked.contains(d.at(other).index) || absolute(other)) continue;
                const Rect shared = drawn_bounds(one).intersection(drawn_bounds(other));
                if (shared.width <= slack || shared.height <= slack) continue;
                out.push_back({address(other), "covered", std::format("lies over `{}` by {:.0f}x{:.0f} px", path(one), shared.width, shared.height),
                               static_cast<double>(std::min(shared.width, shared.height))});
            }
        }
    }

    // ── a text cut short ──
    for (const NodeId id : shown) {
        const std::vector<TextLineBox> lines = text_lines(id);
        if (lines.empty()) continue;
        const std::string text = semantic_node(id).name;
        if (text.empty()) continue;
        if (lines.back().end < text.size() && lines.back().end > 0) {
            out.push_back({address(id), "cut", std::format("the text stops after {} of its {} bytes", lines.back().end, text.size()),
                           static_cast<double>(text.size() - lines.back().end)});
            continue;
        }
        for (std::size_t i = 0; i + 1 < lines.size(); ++i) {
            const std::size_t at = lines[i].end;
            if (at == 0 || at >= text.size() || !word_letter(text[at - 1]) || !word_letter(text[at])) continue;
            std::size_t begin = at, end = at;
            while (begin > 0 && word_letter(text[begin - 1])) --begin;
            while (end < text.size() && word_letter(text[end])) ++end;
            out.push_back({address(id), "cut", std::format("the word \"{}\" is broken across lines", text.substr(begin, end - begin)),
                           static_cast<double>(end - begin)});
            break;
        }
    }

    // ── an ink hard to read on what is under it ──
    {
        const Color ground = d.theme.color("background", Color::white());
        std::vector<Painted> painted;
        std::vector<Affine>  transforms{Affine{}};
        std::vector<Rect>    clips;
        std::vector<std::pair<float, bool>> layers;  // the opacity a layer gives, and whether it has an effect
        std::vector<NodeId>  open;
        std::unordered_set<std::uint32_t> said;
        const auto opacity = [&] {
            float all = 1;
            for (const auto& [one, effect] : layers) all *= one;
            return all;
        };
        const auto under_effect = [&] { return std::ranges::any_of(layers, [](const auto& layer) { return layer.second; }); };
        const auto paint = [&](Rect area, const mrender::Paint& with) {
            area = mapped(transforms.back(), area);
            if (!clips.empty()) area = area.intersection(clips.back());
            if (area.width <= 0 || area.height <= 0) return;
            const bool solid = with.kind == mrender::Paint::Kind::solid && !under_effect();
            painted.push_back({area, solid ? std::optional(with.color) : std::nullopt, opacity()});
        };
        for (const mrender::Command& command : d.live_list().commands()) {
            if (const auto* begin = std::get_if<mrender::BeginNode>(&command)) {
                const auto found = marked.find(begin->node);
                open.push_back(found == marked.end() ? NodeId{} : found->second);
            } else if (std::holds_alternative<mrender::EndNode>(command)) {
                if (!open.empty()) open.pop_back();
            } else if (const auto* push = std::get_if<mrender::PushTransform>(&command)) {
                transforms.push_back(transforms.back() * push->transform);
            } else if (std::holds_alternative<mrender::PopTransform>(command)) {
                if (transforms.size() > 1) transforms.pop_back();
            } else if (const auto* clip = std::get_if<mrender::PushClipRect>(&command)) {
                const Rect area = mapped(transforms.back(), clip->rect);
                clips.push_back(clips.empty() ? area : clips.back().intersection(area));
            } else if (std::holds_alternative<mrender::PushClipPath>(command)) {
                clips.push_back(clips.empty() ? Rect{-1e6f, -1e6f, 2e6f, 2e6f} : clips.back());
            } else if (std::holds_alternative<mrender::PopClip>(command)) {
                if (!clips.empty()) clips.pop_back();
            } else if (const auto* layer = std::get_if<mrender::PushLayer>(&command)) {
                layers.emplace_back(layer->opacity, layer->effect.id != 0);
            } else if (std::holds_alternative<mrender::PopLayer>(command)) {
                if (!layers.empty()) layers.pop_back();
            } else if (const auto* fill = std::get_if<mrender::FillRect>(&command)) {
                paint(fill->rect, fill->paint);
            } else if (const auto* round = std::get_if<mrender::FillRoundRect>(&command)) {
                paint(round->rect, round->paint);
            } else if (const auto* shape = std::get_if<mrender::FillPath>(&command)) {
                if (shape->path.points.empty()) continue;
                float left = shape->path.points[0].x, right = left, top = shape->path.points[0].y, bottom = top;
                for (const Point& p : shape->path.points) {
                    left = std::min(left, p.x), right = std::max(right, p.x), top = std::min(top, p.y), bottom = std::max(bottom, p.y);
                }
                paint({left, top, right - left, bottom - top}, shape->paint);
            } else if (const auto* image = std::get_if<mrender::DrawImage>(&command)) {
                painted.push_back({mapped(transforms.back(), image->dest), std::nullopt, 1});
            } else if (const auto* run = std::get_if<mrender::DrawGlyphs>(&command)) {
                const NodeId node = open.empty() ? NodeId{} : open.back();
                if (run->glyphs.empty() || !d.alive(node) || run->paint.kind != mrender::Paint::Kind::solid || under_effect()) continue;
                if (d.at(node).state.disabled || said.contains(node.index)) continue;  // a disabled text need not be read
                const float middle = (run->glyphs.front().position.x + run->glyphs.back().position.x) / 2 + run->size * 0.25f;
                const Point at = transforms.back().apply(
                    {run->origin.x + middle, run->origin.y + run->glyphs.front().position.y - run->size * 0.3f});
                if (!clips.empty() && !within(clips.back(), at)) continue;
                Color under = ground;
                bool  known = true;
                for (const Painted& one : painted) {
                    if (!within(one.area, at)) continue;
                    if (!one.color) known = false;
                    else {
                        under = over(*one.color, under, one.opacity);
                        if (one.color->a * one.opacity >= 1) known = true;
                    }
                }
                const float shade = opacity();
                if (!known || shade < 0.5f || run->paint.color.a <= 0) continue;  // fading out: not read now
                const Color ink = over(run->paint.color, under, shade);
                const double ratio = mlibs::math::color::contrast_ratio(luminance(ink), luminance(under));
                const double needed = run->size >= large_text ? 3.0 : 4.5;
                if (ratio >= needed - 0.005) continue;
                said.insert(node.index);
                out.push_back({address(node), "contrast",
                               std::format("contrast {:.1f}:1, needs {}:1 ({} on {})", ratio, needed == 3.0 ? "3" : "4.5", mlibs::geom::hex_text(ink), mlibs::geom::hex_text(under)),
                               needed - ratio});
            }
        }
    }

    // ── a press target under the smallest size ──
    std::vector<NodeId> targets;
    for (const NodeId id : shown)
        if (id != d.root && d.pressable(id) && !d.at(id).state.disabled && drawn_bounds(id).width > 0 && drawn_bounds(id).height > 0)
            targets.push_back(id);
    for (const NodeId id : targets) {
        const Rect box = drawn_bounds(id);
        if (box.width >= smallest_press && box.height >= smallest_press) continue;
        // Spaced well enough (the same clause): a circle of that size about its middle meets no other target.
        const Point centre = box.center();
        const bool crowded = std::ranges::any_of(targets, [&](NodeId other) {
            if (other == id) return false;
            for (NodeId up = d.at(id).parent; d.alive(up); up = d.at(up).parent)
                if (up == other) return false;  // inside it: a miss still lands on something of it
            const Rect near = drawn_bounds(other);
            const float dx = std::max({near.x - centre.x, 0.0f, centre.x - (near.x + near.width)});
            const float dy = std::max({near.y - centre.y, 0.0f, centre.y - (near.y + near.height)});
            return dx * dx + dy * dy < smallest_press * smallest_press / 4;
        });
        if (!crowded) continue;
        out.push_back({address(id), "small",
                       std::format("{:.0f}x{:.0f} px to press, under {:.0f}x{:.0f} beside another target", box.width, box.height, smallest_press,
                                   smallest_press),
                       static_cast<double>(smallest_press - std::min(box.width, box.height))});
    }
    return out;
}

}  // namespace omui
