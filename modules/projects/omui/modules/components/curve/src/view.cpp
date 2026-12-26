module omui.ui.curve;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;
import hanim.core;

namespace omui {

namespace {

using curve::Curve;
using curve::Vec;

constexpr float key_radius = 5, handle_half = 3.5f, hit_key = 9, hit_handle = 8, hit_line = 6;
// What is under the pointer has a soft disc of its curve's colour about it.
constexpr float halo_reach = 5, halo_alpha = 0.24f;
// The curves' colours in turn, where a curve names none: the theme's.
constexpr std::array<std::string_view, 6> palette{"accent", "warning", "success", "danger", "accent_pressed", "text_muted"};

Color ink_of(const Theme& theme, const Curve& curve, std::size_t order) {
    return theme.color(curve.color.empty() ? palette[order % palette.size()] : std::string_view(curve.color));
}

// A number at the precision its grid step needs: 0.25, 1.5, 20.
std::string number_text(double value, double step) {
    const int decimals = std::clamp(static_cast<int>(std::ceil(-std::log10(std::max(step, 1e-9)) - 1e-9)), 0, 8);
    std::string text = std::format("{:.{}f}", value, decimals);
    if (text == "-0" || text.starts_with("-0.") && text.find_first_not_of("-0.") == std::string::npos) text.erase(0, 1);
    return text;
}

[[nodiscard]] Rect rect_at(Point centre, float half) { return {centre.x - half, centre.y - half, 2 * half, 2 * half}; }
[[nodiscard]] float distance(Point a, Point b) { return std::hypot(a.x - b.x, a.y - b.y); }

}  // namespace

void CurveEditor::mounted() { read(); }

void CurveEditor::prop_changed(CurveEditorProp p) {
    if (p == CurveEditorProp::curves) read();
    changed();
}

void CurveEditor::read() {
    problem_.clear();
    drag_ = {};
    if (auto curves = curve::read(props.curves)) curves_ = std::move(*curves);
    else curves_.clear(), problem_ = std::move(curves.error());
}

void CurveEditor::changed() {
    if (!attached()) return;
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

Size CurveEditor::measure(MeasureContext&, std::optional<float> width, std::optional<float> height, mlibs::layout::Available, mlibs::layout::Available) {
    drawn_ = {width.value_or(480), height.value_or(320)};
    return drawn_;
}

const Curve* CurveEditor::curve_named(const std::vector<Curve>& in, std::string_view id) const noexcept {
    const auto at = std::ranges::find(in, id, &Curve::id);
    return at == in.end() ? nullptr : &*at;
}

// ── The view: units and pixels ──

CurveEditor::View CurveEditor::view() const noexcept {
    // Whatever was given, a range a grid can be drawn over: finite, and wide enough that a grid's step moves along it.
    const auto range = [](double& low, double& high) {
        constexpr double most = 1e12;
        low = std::isfinite(low) ? std::clamp(low, -most, most) : 0.0;
        high = std::isfinite(high) ? std::clamp(high, -most, most) : low + 1;
        if (!(high - low > std::max({std::abs(low), std::abs(high), 1.0}) * 1e-9)) high = low + std::max(1.0, std::abs(low) * 1e-6);
    };
    View v{props.x_min, props.x_max, props.y_min, props.y_max};
    range(v.x_min, v.x_max), range(v.y_min, v.y_max);
    return v;
}

Rect CurveEditor::plot(Size size) const noexcept {
    return {margin_left, margin_top, std::max(1.0f, size.width - margin_left - margin_right), std::max(1.0f, size.height - margin_top - margin_bottom)};
}

Point CurveEditor::point_of(Vec units, Size size) const noexcept {
    const Rect p = plot(size);
    const View v = view();
    return {static_cast<float>(p.x + (units.x - v.x_min) / (v.x_max - v.x_min) * p.width), static_cast<float>(p.bottom() - (units.y - v.y_min) / (v.y_max - v.y_min) * p.height)};
}

Vec CurveEditor::units_at(Point point, Size size) const noexcept {
    const Rect p = plot(size);
    const View v = view();
    return {v.x_min + (point.x - p.x) / p.width * (v.x_max - v.x_min), v.y_min + (p.bottom() - point.y) / p.height * (v.y_max - v.y_min)};
}

double CurveEditor::step_x() const noexcept { return props.snap_x > 0 ? props.snap_x : (view().x_max - view().x_min) / 100; }
double CurveEditor::step_y() const noexcept { return props.snap_y > 0 ? props.snap_y : (view().y_max - view().y_min) / 100; }

void CurveEditor::write_view(double x_min, double x_max, double y_min, double y_max) {
    write_x_min(x_min), write_x_max(x_max), write_y_min(y_min), write_y_max(y_max);
    changed();
}

void CurveEditor::zoom_about(double factor_x, double factor_y, Vec about) {
    const View v = view();
    // The point stays where it is on the screen: its distance to each edge shrinks by the factor.
    write_view(about.x + (v.x_min - about.x) / factor_x, about.x + (v.x_max - about.x) / factor_x, about.y + (v.y_min - about.y) / factor_y,
               about.y + (v.y_max - about.y) / factor_y);
}

// ── Items ──

std::vector<std::string> CurveEditor::items_of(const Curve& curve) const {
    std::vector<std::string> out;
    for (std::size_t at = 0; at < curve.keys.size(); ++at) {
        out.push_back(curve::key_address(curve.id, at));
        if (at + 1 == curve.keys.size()) break;
        const curve::Key& from = curve.keys[at];
        const curve::Key& to = curve.keys[at + 1];
        if (!curve::bezier_of(from.ease) || !curve::handle_square(from, to, {from.at, from.value})) continue;  // a stretch with no time or no change has none to drag
        out.push_back(curve::handle_address(curve.id, at, 1));
        out.push_back(curve::handle_address(curve.id, at, 2));
    }
    return out;
}

std::optional<Point> CurveEditor::position_of(std::string_view address) const {
    const auto parsed = curve::parse_address(address);
    if (!parsed) return std::nullopt;
    const Curve* curve = curve_named(shown(), parsed->curve);
    if (!curve) return std::nullopt;
    const Size size = drawn_;
    switch (parsed->kind) {
        case curve::Address::Kind::curve: return std::nullopt;
        case curve::Address::Kind::key:
            if (parsed->key >= curve->keys.size()) return std::nullopt;
            return point_of({curve->keys[parsed->key].at, curve->keys[parsed->key].value}, size);
        case curve::Address::Kind::handle: {
            if (parsed->key + 1 >= curve->keys.size()) return std::nullopt;
            const auto at = curve::handle_position(curve->keys[parsed->key], curve->keys[parsed->key + 1], parsed->handle);
            if (!at) return std::nullopt;
            return point_of(*at, size);
        }
    }
    return std::nullopt;
}

std::string CurveEditor::hit(Point at, Size size, bool& on_line) const {
    on_line = false;
    const auto& curves = shown();
    // The chosen curve's handles, then every curve's keys (the chosen one's first), then a line.
    const auto chosen = curve::parse_address(props.selected);
    std::string best;
    float best_distance = std::numeric_limits<float>::infinity();
    if (chosen)
        if (const Curve* curve = curve_named(curves, chosen->curve))
            for (const std::string& item : items_of(*curve)) {
                if (curve::parse_address(item)->kind != curve::Address::Kind::handle) continue;
                if (const auto where = position_of(item)) {
                    const float away = distance(*where, at);
                    if (away <= hit_handle && away < best_distance) best = item, best_distance = away;
                }
            }
    if (!best.empty()) return best;
    for (std::size_t order = 0; order < curves.size(); ++order) {
        for (std::size_t key = 0; key < curves[order].keys.size(); ++key) {
            const Point where = point_of({curves[order].keys[key].at, curves[order].keys[key].value}, size);
            const float away = distance(where, at) - (chosen && chosen->curve == curves[order].id ? 1.0f : 0.0f);
            if (away <= hit_key && away < best_distance) best = curve::key_address(curves[order].id, key), best_distance = away;
        }
    }
    if (!best.empty()) return best;
    // A line: the curve's value near the pointer's time, at a few places about it.
    for (const Curve& curve : curves) {
        for (float dx = -hit_line; dx <= hit_line; dx += 2) {
            const Vec units = units_at({at.x + dx, at.y}, size);
            if (units.x < curve.keys.front().at || units.x > curve.keys.back().at) continue;
            const Point on = point_of({units.x, curve::value_at(curve, units.x)}, size);
            const float away = distance(on, at);
            if (away <= hit_line && away < best_distance) best = curve.id, best_distance = away;
        }
    }
    on_line = !best.empty();
    return best;
}

// Where a gesture puts the dragged item: a key's time and value, or a control's place in its stretch's own square.
std::optional<std::pair<Vec, Vec>> CurveEditor::aim(Point pointer, Size size, bool snapped) const {
    const auto address = curve::parse_address(drag_.address);
    const Curve* curve = address ? curve_named(curves_, address->curve) : nullptr;
    if (!curve) return std::nullopt;
    Vec units = units_at({pointer.x - drag_.grab.x, pointer.y - drag_.grab.y}, size);
    if (snapped) units = {curve::snap(units.x, props.snap_x), curve::snap(units.y, props.snap_y)};
    if (address->kind == curve::Address::Kind::key) return std::pair{units, units};
    if (address->kind != curve::Address::Kind::handle || address->key + 1 >= curve->keys.size()) return std::nullopt;
    const auto square = curve::handle_square(curve->keys[address->key], curve->keys[address->key + 1], units);
    if (!square) return std::nullopt;
    return std::pair{units, *square};
}

// ── The picture ─────────────────────────────────────────────────────────

void CurveEditor::paint(PaintContext& ctx) const {
    drawn_ = ctx.size;
    const Theme& theme = ctx.theme;
    auto& out = ctx.list;
    const Rect p = plot(ctx.size);
    const View v = view();
    const Color text = theme.color("text_muted"), line = theme.color("border"), strong = theme.color("border_strong");
    out.fill_round_rect({0, 0, ctx.size.width, ctx.size.height}, CornerRadii::all(6), mrender::Paint::solid(theme.color("surface")));
    // The grid: lines at round numbers, each with its number.
    std::size_t label = 0;
    auto say = [&](std::string words, Point at, bool right_aligned) {
        if (label >= labels_.size()) labels_.emplace_back(), labels_.back().set_style("caption");
        labels_[label].set_text(std::move(words));
        const Size size = labels_[label].measure(ctx.services, text);
        labels_[label].paint(ctx, {right_aligned ? at.x - size.width : at.x - size.width / 2, at.y}, text);
        ++label;
    };
    ctx.part({.role = "grid", .reference = "grid", .allocation = p}, [&] {
        if (props.grid) {
            const double gx = curve::grid_step(v.x_max - v.x_min, std::max(2, static_cast<int>(p.width / 80))), gy = curve::grid_step(v.y_max - v.y_min, std::max(2, static_cast<int>(p.height / 48)));
            for (double x = std::ceil(v.x_min / gx) * gx; x <= v.x_max + gx * 1e-9; x += gx) {
                const float px = point_of({x, 0}, ctx.size).x;
                out.fill_rect({std::round(px), p.y, 1, p.height}, std::abs(x) < gx * 1e-6 ? strong : line.with_alpha(0.6f), mrender::PixelAlign::device);
                say(number_text(x, gx), {px, p.bottom() + 5}, false);
            }
            for (double y = std::ceil(v.y_min / gy) * gy; y <= v.y_max + gy * 1e-9; y += gy) {
                const float py = point_of({0, y}, ctx.size).y;
                out.fill_rect({p.x, std::round(py), p.width, 1}, std::abs(y) < gy * 1e-6 ? strong : line.with_alpha(0.6f), mrender::PixelAlign::device);
                say(number_text(y, gy), {p.x - 6, py - 7}, true);
            }
        }
    });
    out.push_clip(p);
    const auto chosen = curve::parse_address(props.selected);
    const auto& curves = shown();
    const auto draw_curve = [&](std::size_t order, bool is_chosen) {
        const Curve& curve = curves[order];
        const Color ink = ink_of(theme, curve, order);
        const bool under = hovered_ == curve.id;
        const float alpha = (is_chosen || under || !chosen ? 1.0f : 0.45f) * (props.disabled || curve.locked ? 0.6f : 1.0f);
        ctx.part({.role = "curve", .reference = curve.id, .allocation = p}, [&] {
            mrender::Path path;
            for (std::size_t at = 0; at + 1 < curve.keys.size(); ++at) {
                const curve::Key& from = curve.keys[at];
                const curve::Key& to = curve.keys[at + 1];
                const Point a = point_of({from.at, from.value}, ctx.size), b = point_of({to.at, to.value}, ctx.size);
                if (at == 0) path.move_to(a);
                if (!(to.at > from.at)) {  // a jump: the value changes at once
                    path.line_to(b);
                    continue;
                }
                if (const auto one = curve::handle_position(from, to, 1)) {
                    path.cubic_to(point_of(*one, ctx.size), point_of(*curve::handle_position(from, to, 2), ctx.size), b);
                    continue;
                }
                const int steps = std::clamp(static_cast<int>(std::abs(b.x - a.x) / 3), 8, 160);
                for (int step = 1; step <= steps; ++step) {
                    const double along = static_cast<double>(step) / steps;
                    path.line_to(point_of({from.at + (to.at - from.at) * along, from.value + (to.value - from.value) * from.ease(along)}, ctx.size));
                }
            }
            out.stroke_path(path, {.width = is_chosen || under ? 2.5f : 1.75f, .cap = mrender::LineCap::round, .join = mrender::LineJoin::round}, mrender::Paint::solid(ink.with_alpha(alpha)));
        });
    };
    for (std::size_t order = 0; order < curves.size(); ++order)
        if (!chosen || curves[order].id != chosen->curve) draw_curve(order, false);
    std::size_t chosen_order = curves.size();
    for (std::size_t order = 0; order < curves.size(); ++order)
        if (chosen && curves[order].id == chosen->curve) chosen_order = order;
    if (chosen_order < curves.size()) draw_curve(chosen_order, true);
    // The chosen curve's stems and controls, then every curve's keys.
    const Color surface = theme.color("surface");
    const auto focus_on = [&](std::string_view address) { return props.selected == address; };
    if (chosen_order < curves.size()) {
        const Curve& curve = curves[chosen_order];
        const Color ink = ink_of(theme, curve, chosen_order);
        for (std::size_t at = 0; at + 1 < curve.keys.size(); ++at)
            for (const int which : {1, 2}) {
                const auto place = curve::handle_position(curve.keys[at], curve.keys[at + 1], which);
                if (!place || !curve::handle_square(curve.keys[at], curve.keys[at + 1], {curve.keys[at].at, curve.keys[at].value})) continue;
                const curve::Key& anchor = which == 1 ? curve.keys[at] : curve.keys[at + 1];
                const Point head = point_of(*place, ctx.size), foot = point_of({anchor.at, anchor.value}, ctx.size);
                ctx.part({.role = "stem", .reference = curve.id, .allocation = p}, [&] {
                    mrender::Path stem;
                    stem.move_to(foot).line_to(head);
                    out.stroke_path(stem, {.width = 1}, mrender::Paint::solid(ink.with_alpha(curve.locked ? 0.3f : 0.6f)));
                });
                ctx.part({.role = "handle", .id = curve::handle_address(curve.id, at, which), .reference = curve.id, .allocation = p}, [&] {
                    const Rect box = rect_at(head, handle_half);
                    if (hovered_ == curve::handle_address(curve.id, at, which)) {
                        mrender::Path halo;
                        halo.add_circle(head, handle_half + halo_reach);
                        out.fill_path(halo, mrender::FillRule::nonzero, mrender::Paint::solid(ink.with_alpha(halo_alpha)));
                    }
                    out.fill_rect(box, focus_on(curve::handle_address(curve.id, at, which)) ? ink : surface);
                    out.stroke_round_rect(box, CornerRadii::all(1), 1.5f, mrender::Paint::solid(ink.with_alpha(curve.locked ? 0.5f : 1.0f)));
                });
            }
    }
    for (std::size_t order = 0; order < curves.size(); ++order) {
        const Curve& curve = curves[order];
        const Color ink = ink_of(theme, curve, order);
        const bool is_chosen = chosen && chosen->curve == curve.id;
        for (std::size_t at = 0; at < curve.keys.size(); ++at) {
            const std::string address = curve::key_address(curve.id, at);
            const Point where = point_of({curve.keys[at].at, curve.keys[at].value}, ctx.size);
            const bool on = focus_on(address);
            ctx.part({.role = "key", .id = address, .reference = curve.id, .allocation = p}, [&] {
                if (hovered_ == address) {
                    mrender::Path halo;
                    halo.add_circle(where, key_radius + halo_reach);
                    out.fill_path(halo, mrender::FillRule::nonzero, mrender::Paint::solid(ink.with_alpha(halo_alpha)));
                }
                mrender::Path dot;
                dot.add_circle(where, on ? key_radius + 1 : key_radius);
                out.fill_path(dot, mrender::FillRule::nonzero, mrender::Paint::solid(on || !is_chosen ? ink : surface));
                out.stroke_path(dot, {.width = 2}, mrender::Paint::solid(ink));
            });
        }
    }
    out.pop_clip();
    // The chosen item has the ring when the keyboard is on it.
    if (ctx.state.focus_visible && chosen)
        if (const auto where = position_of(props.selected))
            parts::focus_ring(ctx, rect_at(*where, chosen->kind == curve::Address::Kind::key ? key_radius + 4 : handle_half + 4), CornerRadii::all(chosen->kind == curve::Address::Kind::key ? key_radius + 4 : 3));
    if (!problem_.empty()) parts::caption(ctx, problem_, {p.x + 8, p.y + 8}, theme.color("danger"));
}

// ── Pointer and keys ────────────────────────────────────────────────────

bool CurveEditor::on_event(EventContext& ctx, const InputEvent& e) {
    const Size size = drawn_;
    if (const KeyEvent* key = parts::key_down(e)) {
        const bool shift = key->mods.has(Modifier::shift);
        if (const auto by = parts::tab_step(*key)) {
            if (!step(*by).ok) return false;  // past the end: the page's order goes on
            ctx.handled = true;
            return true;
        }
        if (!parts::plain(*key)) return false;
        const double amount = shift ? 10.0 : 1.0;
        double dx = 0, dy = 0;
        // A curve's values rise upwards.
        if (const auto way = parts::arrow_direction(key->key)) dx = way->x * step_x() * amount, dy = 0.0 - way->y * step_y() * amount;
        else switch (key->key) {
            case omui::Key::equal: zoom_about(1.25, 1.25, {(view().x_min + view().x_max) / 2, (view().y_min + view().y_max) / 2}), ctx.handled = true; return true;
            case omui::Key::minus: zoom_about(0.8, 0.8, {(view().x_min + view().x_max) / 2, (view().y_min + view().y_max) / 2}), ctx.handled = true; return true;
            default: return false;
        }
        const auto chosen = curve::parse_address(props.selected);
        if (!chosen || chosen->kind == curve::Address::Kind::curve) return false;
        (void)services().perform(node(), "nudge", Value{}.set("dx", dx).set("dy", dy));  // as the person: into the history
        ctx.handled = true;
        return true;
    }
    if (const auto* wheel = std::get_if<WheelEvent>(&e)) {
        const double factor = std::pow(1.0015, static_cast<double>(wheel->delta.y));
        const bool only_x = wheel->mods.has(Modifier::shift), only_y = wheel->mods.has(Modifier::alt);
        zoom_about(only_y ? 1.0 : factor, only_x ? 1.0 : factor, units_at(ctx.local, size));
        ctx.handled = true;
        return true;
    }
    const auto* pointer = std::get_if<PointerEvent>(&e);
    if (!pointer) return false;
    const Point at = ctx.local;
    if (pointer->kind == PointerKind::leave || (pointer->kind == PointerKind::move && !drag_.active && !drag_.panning)) {
        bool on_line = false;
        std::string under = pointer->kind == PointerKind::leave || props.disabled ? std::string() : hit(at, size, on_line);
        if (under != hovered_) {
            hovered_ = std::move(under);
            ctx.repaint();
        }
        return false;
    }
    if (pointer->kind == PointerKind::down && pointer->button == MouseButton::left) {
        services().focus(node());
        bool on_line = false;
        const std::string found = hit(at, size, on_line);
        drag_ = {};
        drag_.from = at;
        drag_.at_press = view();
        if (found.empty()) {  // the background: nothing chosen, and a drag pans
            choose("");
            drag_.panning = true;
            services().capture_pointer(node());
        } else if (on_line) {
            choose(found);
            if (pointer->clicks >= 2 && !props.disabled) {  // a double click adds a key where the line is
                const Vec units = units_at(at, size);
                const bool free = pointer->mods.has(primary_modifier());
                (void)services().perform(node(), "add_key", Value{}.set("curve", found).set("at", free ? units.x : curve::snap(units.x, props.snap_x)));
            }
        } else {
            choose(found);
            const Curve* curve = curve_named(curves_, curve::parse_address(found)->curve);
            if (curve && !curve->locked && !props.disabled) {
                const Point where = *position_of(found);
                drag_.address = found;
                drag_.grab = {at.x - where.x, at.y - where.y};
                preview_ = curves_;
                drag_.active = true;
                services().capture_pointer(node());
            }
        }
        changed();
        ctx.handled = true;
        return true;
    }
    if (pointer->kind == PointerKind::move && (drag_.active || drag_.panning)) {
        if (drag_.panning) {
            const Rect p = plot(size);
            const View& v = drag_.at_press;
            const double dx = (at.x - drag_.from.x) / p.width * (v.x_max - v.x_min), dy = (at.y - drag_.from.y) / p.height * (v.y_max - v.y_min);
            write_view(v.x_min - dx, v.x_max - dx, v.y_min + dy, v.y_max + dy);
        } else if (const auto aimed = aim(at, size, !pointer->mods.has(primary_modifier()))) {
            drag_.moved = true;
            const auto address = *curve::parse_address(drag_.address);
            preview_ = curves_;
            auto& curve = *std::ranges::find(preview_, address.curve, &Curve::id);
            if (address.kind == curve::Address::Kind::key) {
                const double lowest = address.key > 0 ? curve.keys[address.key - 1].at : -std::numeric_limits<double>::infinity();
                const double highest = address.key + 1 < curve.keys.size() ? curve.keys[address.key + 1].at : std::numeric_limits<double>::infinity();
                curve.keys[address.key].at = std::clamp(aimed->first.x, lowest, highest);
                curve.keys[address.key].value = aimed->first.y;
            } else {
                curve.keys[address.key].ease = curve::with_handle(curve.keys[address.key].ease, address.handle, aimed->second.x, aimed->second.y);
            }
            if (attached()) emit_changing(address.curve, drag_.address, address.kind == curve::Address::Kind::key ? "move_key" : "set_handle");  // its arguments by name: curve, item, what
        }
        changed();
        ctx.handled = true;
        return true;
    }
    if ((pointer->kind == PointerKind::up || pointer->kind == PointerKind::cancel) && (drag_.active || drag_.panning)) {
        const Drag done = std::exchange(drag_, {});
        services().release_pointer();
        if (pointer->kind == PointerKind::up && done.active && done.moved) {
            const auto address = *curve::parse_address(done.address);
            const Curve* curve = curve_named(preview_, address.curve);
            // The gesture's edit made as the person's action: one entry of the history, as a key's or an agent's is.
            if (address.kind == curve::Address::Kind::key) {
                (void)services().perform(node(), "move_key",
                                         Value{}.set("curve", address.curve).set("key", static_cast<std::int64_t>(address.key)).set("at", curve->keys[address.key].at).set("value", curve->keys[address.key].value));
            } else {
                const auto bezier = *curve::bezier_of(curve->keys[address.key].ease);
                const std::size_t base = address.handle == 2 ? 2 : 0;
                (void)services().perform(node(), "set_handle",
                                         Value{}.set("curve", address.curve).set("key", static_cast<std::int64_t>(address.key)).set("handle", address.handle).set("x", bezier[base]).set("y", bezier[base + 1]));
            }
        }
        preview_.clear();
        changed();
        ctx.handled = true;
        return true;
    }
    return false;
}

// ── What a reader is told ───────────────────────────────────────────────

spec::SemanticNode CurveEditor::item_node(std::string_view path, const Curve& curve, const curve::Address& address) const {
    spec::SemanticNode node;
    const std::string label = curve.name.empty() ? curve.id : curve.name;
    const std::string where = curve::address_of(address);
    node.id = std::format("{}/{}", path, where);
    node.states.set(State::selected, props.selected == where);
    if (props.disabled || curve.locked) node.states.set(State::disabled, true);
    const Rect box = attached() ? services().bounds(this->node()) : Rect{};
    auto act = [&](std::string name, std::vector<std::pair<std::string, std::string>> args = {}) { node.actions.push_back({std::move(name), Effect::reversible, {}, {}, std::move(args)}); };
    if (address.kind == curve::Address::Kind::curve) {
        node.role = Role::group;
        node.name = label;
        node.description = std::format("{} keys, from {} to {}", curve.keys.size(), curve.keys.front().at, curve.keys.back().at);
        node.value = curve::write(std::span(&curve, 1)).list()->front();
        act("select");
        return node;
    }
    node.role = Role::slider;
    const bool editable = !props.disabled && !curve.locked;
    if (address.kind == curve::Address::Kind::key) {
        const curve::Key& key = curve.keys[address.key];
        node.name = std::format("{}, key {}", label, address.key + 1);
        node.description = std::format("at {}, value {}; the easing after it is {}", key.at, key.value, address.key + 1 < curve.keys.size() ? hanim::to_string(key.ease) : "none");
        node.value = Value{}.set("value", key.value).set("min", view().y_min).set("max", view().y_max).set("step", step_y());
        if (const auto where_is = position_of(where)) node.bounds = parts::in_window(box, rect_at(*where_is, hit_key));
        act("select");
        if (editable) {
            act("increment"), act("decrement");
            act("set_value", {{"value", "f64"}});
            act("nudge", {{"dx", "f64"}, {"dy", "f64"}});
            act("move_to", {{"at", "f64"}, {"value", "f64"}});
        }
    } else {
        const curve::Key& from = curve.keys[address.key];
        const curve::Key& to = curve.keys[address.key + 1];
        const auto bezier = curve::bezier_of(from.ease).value_or(std::array<double, 4>{});
        const std::size_t base = address.handle == 2 ? 2 : 0;
        node.name = std::format("{}, easing after key {}, control {}", label, address.key + 1, address.handle);
        node.description = std::format("x {} of the way along the time, y {} of the way along the change, from {} to {}", bezier[base], bezier[base + 1], from.value, to.value);
        node.value = Value{}.set("value", bezier[base + 1]).set("step", 0.01);
        if (const auto where_is = position_of(where)) node.bounds = parts::in_window(box, rect_at(*where_is, hit_handle));
        act("select");
        if (editable) {
            act("increment"), act("decrement");
            act("set_value", {{"value", "f64"}});
            act("nudge", {{"dx", "f64"}, {"dy", "f64"}});
            act("move_to", {{"x", "f64"}, {"y", "f64"}});
            act("set_ease", {{"ease", "string"}});
        }
    }
    return node;
}

void CurveEditor::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
    std::size_t keys = 0;
    for (const Curve& curve : curves_) keys += curve.keys.size();
    node.description = !problem_.empty() ? problem_
                                         : std::format("{} {}, {} keys; the view runs {} to {} across and {} to {} up", curves_.size(), curves_.size() == 1 ? "curve" : "curves", keys, props.x_min, props.x_max, props.y_min, props.y_max);
    node.value = curve::write(curves_);
    if (props.disabled) node.states.set(State::disabled, true);
}

std::vector<spec::SemanticNode> CurveEditor::virtual_items(std::string_view path) const {
    std::vector<spec::SemanticNode> out;
    for (const Curve& curve : curves_) {
        out.push_back(item_node(path, curve, {curve::Address::Kind::curve, curve.id, 0, 0}));
        for (const std::string& item : items_of(curve)) out.push_back(item_node(path, curve, *curve::parse_address(item)));
    }
    return out;
}

std::optional<spec::SemanticNode> CurveEditor::virtual_item(std::string_view path, std::string_view key) const {
    const auto address = curve::parse_address(key);
    if (!address) return std::nullopt;
    const Curve* curve = curve_named(curves_, address->curve);
    if (!curve) return std::nullopt;
    if (address->kind != curve::Address::Kind::curve) {
        const auto items = items_of(*curve);
        if (std::ranges::find(items, std::string(key)) == items.end()) return std::nullopt;
    }
    return item_node(path, *curve, *address);
}

ActResult CurveEditor::act_item(ActContext& ctx, std::string_view key, std::string_view action) {
    const auto address = curve::parse_address(key);
    if (!address || !virtual_item({}, key)) return ActResult::fail(std::format("there is no item `{}`", key));
    if (action == "select") return select(ctx, Value(std::string(key)));
    if (address->kind == curve::Address::Kind::curve) return ActResult::fail(std::format("a curve takes `select`, not `{}`", action));
    const auto number = [&](std::string_view name, double fallback) {
        const Value* value = ctx.args.get(name);
        return value && value->is_number() ? value->as_double() : fallback;
    };
    const bool is_key = address->kind == curve::Address::Kind::key;
    // The inverse an item action gives is an action of the same item (S-12), so what the node-level edits say in their own words is said in the item's.
    const auto as_item = [&](ActResult made) {
        for (Inverse& inverse : made.undo) {
            if (inverse.action == "move_key") inverse = {"move_to", Value{}.set("at", *inverse.args.get("at")).set("value", *inverse.args.get("value"))};
            else if (inverse.action == "set_handle") inverse = {"move_to", Value{}.set("x", *inverse.args.get("x")).set("y", *inverse.args.get("y"))};
            else if (inverse.action == "set_ease") inverse = {"set_ease", Value{}.set("ease", *inverse.args.get("ease"))};
        }
        return made;
    };
    if (action == "increment" || action == "decrement") return as_item(nudge_item(*address, 0, (action == "increment" ? 1.0 : -1.0) * step_y()));
    if (action == "nudge") return as_item(nudge_item(*address, number("dx", 0), number("dy", 0)));
    if (action == "set_value") {
        const Value* value = ctx.args.get("value");
        if (!value || !value->is_number()) return ActResult::fail("`set_value` takes a number: {\"value\": 0.5}");
        return as_item(is_key ? put_key(address->curve, address->key, std::nullopt, value->as_double(), false) : put_handle(address->curve, address->key, address->handle, std::nullopt, value->as_double()));
    }
    if (action == "move_to") {
        if (is_key) return as_item(put_key(address->curve, address->key, number("at", 0), number("value", 0), false));
        return as_item(put_handle(address->curve, address->key, address->handle, number("x", 0), number("y", 0)));
    }
    if (action == "set_ease" && !is_key) {
        const std::string_view text = ctx.args.get("ease") ? ctx.args.get("ease")->as_string() : std::string_view{};
        return as_item(set_ease(ctx, {Value(address->curve), Value(std::string(text)), Value(static_cast<std::int64_t>(address->key))}));
    }
    return ActResult::fail(std::format("`{}` is no action of a {} (select, increment, decrement, nudge, set_value, move_to{})", action, is_key ? "key" : "control", is_key ? "" : ", set_ease"));
}

std::vector<std::string> CurveEditor::held_items() const {
    const auto address = drag_.active ? curve::parse_address(drag_.address) : std::nullopt;
    if (!address) return {};
    // A handle's drag holds its key too: moving the key would move the handle from under the hand.
    std::vector<std::string> out{drag_.address};
    if (address->kind == curve::Address::Kind::handle) out.push_back(curve::key_address(address->curve, address->key));
    return out;
}

void register_curve_editor() { register_type(component_type<CurveEditor>()); }

}  // namespace omui
