module omui.ui.manipulate;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;

namespace omui {

namespace mp = manipulate;

namespace {

[[nodiscard]] std::optional<double> finite(const Value* value) {
    if (!value || !value->is_number() || !std::isfinite(value->as_double())) return std::nullopt;
    return value->as_double();
}

[[nodiscard]] const Value* item(const Value& list, std::size_t index) {
    const Value::List* items = list.list();
    return items && index < items->size() ? &(*items)[index] : nullptr;
}

[[nodiscard]] std::optional<mp::Vec> place(const Value* value) {
    if (!value) return std::nullopt;
    const auto x = finite(item(*value, 0)), y = finite(item(*value, 1));
    if (!x || !y) return std::nullopt;
    return mp::Vec{*x, *y};
}

// A triangle's corners' values between them: a value that is even along one way across it and changes evenly along the
// other, which is what a linear gradient is.
template <typename Ink>
[[nodiscard]] mrender::Paint shaded(const std::array<Point, 3>& at, const std::array<double, 3>& values, const Ink& ink, std::array<mrender::GradientStop, 2>& stops) {
    const double ux = at[1].x - at[0].x, uy = at[1].y - at[0].y, vx = at[2].x - at[0].x, vy = at[2].y - at[0].y;
    const double area = ux * vy - uy * vx, u = values[1] - values[0], v = values[2] - values[0];
    const auto [low, high] = std::ranges::minmax(values);
    if (std::abs(area) < 1e-6 || high - low < 1e-6) return mrender::Paint::solid(ink((values[0] + values[1] + values[2]) / 3));
    // How the value changes across and down, and from its least to its greatest along that way.
    const double across = (u * vy - v * uy) / area, down = (v * ux - u * vx) / area, steep = across * across + down * down;
    const Point least = at[static_cast<std::size_t>(std::ranges::min_element(values) - values.begin())];
    stops = {{{0, ink(low)}, {1, ink(high)}}};
    mrender::Paint paint;
    paint.kind = mrender::Paint::Kind::gradient;
    paint.gradient = {.start = least, .end = {static_cast<float>(least.x + across * (high - low) / steep), static_cast<float>(least.y + down * (high - low) / steep)}, .stops = stops};
    return paint;
}

// A place as a stroke hands it out: a thousandth of a unit is finer than any hand, and reads as a person would write it.
[[nodiscard]] double rounded(double value) { return std::round(value * 1000) / 1000; }

}  // namespace

// ── Reading ─────────────────────────────────────────────────────────────

void PointBrush::mounted() { read(); }

void PointBrush::prop_changed(PointBrushProp p) {
    if (p == PointBrushProp::points || p == PointBrushProp::triangles || p == PointBrushProp::lines) read();
    changed();
}

void PointBrush::read() {
    problem_.clear();
    points_.clear(), triangles_.clear(), lines_.clear();
    const auto wrong = [&](std::string text) {
        points_.clear(), triangles_.clear(), lines_.clear();
        problem_ = std::move(text);
    };
    if (const Value::List* list = props.points.list())
        for (std::size_t index = 0; index < list->size(); ++index) {
            const auto at = place(&(*list)[index]);
            const auto value = finite(item((*list)[index], 2));
            if (!at || !value || *value < 0 || *value > 1) return wrong(std::format("points[{}]: a point is [x, y, value], its value from 0 to 1", index));
            points_.push_back({*at, *value});
        }
    else if (!props.points.is_null()) return wrong("points: a list of [x, y, value] is wanted");
    if (const Value::List* list = props.triangles.list()) {
        if (list->size() % 3 != 0) return wrong(std::format("triangles: {} places are no whole number of triangles", list->size()));
        for (std::size_t index = 0; index < list->size(); ++index) {
            const auto corner = finite(&(*list)[index]);
            if (!corner || *corner < 0 || *corner >= static_cast<double>(points_.size()) || *corner != std::floor(*corner))
                return wrong(std::format("triangles[{}]: a corner is the place of one of the {} points", index, points_.size()));
            triangles_.push_back(static_cast<std::uint32_t>(*corner));
        }
    }
    if (const Value::List* list = props.lines.list())
        for (std::size_t index = 0; index < list->size(); ++index) {
            const auto from = place((*list)[index].get("from")), to = place((*list)[index].get("to"));
            if (!from || !to) return wrong(std::format("lines[{}]: a line is {{ from: [x, y], to: [x, y] }}", index));
            const Value* strong = (*list)[index].get("strong");
            lines_.push_back({*from, *to, strong && strong->as_bool(false)});
        }
    // What everything takes, and the brush in its middle until it is moved.
    double left = std::numeric_limits<double>::infinity(), top = left, right = -left, bottom = -left;
    const auto grow = [&](mp::Vec at) { left = std::min(left, at.x), top = std::min(top, at.y), right = std::max(right, at.x), bottom = std::max(bottom, at.y); };
    for (const mp::ValuePoint& point : points_) grow(point.at);
    for (const Line& line : lines_) grow(line.from), grow(line.to);
    all_ = left <= right ? mp::Box{left, top, right - left, bottom - top} : mp::Box{};
    if (!placed_ && left <= right) at_ = {all_.centre_x(), all_.centre_y()};
}

void PointBrush::changed() {
    if (!attached()) return;
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

Size PointBrush::measure(MeasureContext&, std::optional<float> width, std::optional<float> height, mlibs::layout::Available, mlibs::layout::Available) {
    drawn_ = {width.value_or(480), height.value_or(240)};
    return drawn_;
}

mp::Brush PointBrush::brush() const noexcept {
    return {std::isfinite(props.radius) && props.radius > 0 ? props.radius : 1, std::clamp(props.strength, 0.0, 1.0), props.erase != turned_};
}

PointBrush::Mapping PointBrush::mapping() const noexcept {
    const double about = brush().radius;
    mp::Box view{all_.x - about, all_.y - about, all_.width + 2 * about, all_.height + 2 * about};
    const auto x = finite(props.view.get("x")), y = finite(props.view.get("y")), width = finite(props.view.get("width")), height = finite(props.view.get("height"));
    if (x && y && width && height && *width > 0 && *height > 0) view = {*x, *y, *width, *height};
    if (drawn_.width <= 0 || drawn_.height <= 0) return {};
    const double scale = std::min(drawn_.width / view.width, drawn_.height / view.height);
    return {scale, (drawn_.width - view.width * scale) / 2 - view.x * scale, (drawn_.height - view.height * scale) / 2 - view.y * scale};
}

Point PointBrush::drawn(mp::Vec at) const noexcept {
    const Mapping m = mapping();
    return {static_cast<float>(at.x * m.scale + m.x), static_cast<float>(at.y * m.scale + m.y)};
}

mp::Vec PointBrush::units_of(Point point) const noexcept {
    const Mapping m = mapping();
    return {(point.x - m.x) / m.scale, (point.y - m.y) / m.scale};
}

double PointBrush::shown(std::size_t point) const noexcept {
    const mp::ValuePoint& one = points_[point];
    return stroke_.empty() ? one.value : mp::stroked(one.value, brush(), mp::distance_to(stroke_, one.at));
}

// ── The picture ─────────────────────────────────────────────────────────

void PointBrush::paint(PaintContext& ctx) const {
    drawn_ = ctx.size;
    const Theme& theme = ctx.theme;
    auto& out = ctx.list;
    const Color accent = theme.color("accent"), edge = theme.color("border_strong"), ink = theme.color("text_muted"), surface = theme.color("surface");
    const Rect whole{0, 0, ctx.size.width, ctx.size.height};
    const Mapping m = mapping();
    std::vector<double> values(points_.size());
    for (std::size_t index = 0; index < points_.size(); ++index) values[index] = shown(index);
    // Each triangle shaded by its corners' values, its edges faint.
    if (!triangles_.empty())
        ctx.part({.role = "triangle", .allocation = whole}, [&] {
            mrender::Path edges;
            for (std::size_t index = 0; index < triangles_.size(); index += 3) {
                const std::array<std::uint32_t, 3> corner{triangles_[index], triangles_[index + 1], triangles_[index + 2]};
                const std::array<Point, 3> at{drawn(points_[corner[0]].at), drawn(points_[corner[1]].at), drawn(points_[corner[2]].at)};
                mrender::Path shape;
                shape.move_to(at[0]).line_to(at[1]).line_to(at[2]).close();
                edges.move_to(at[0]).line_to(at[1]).line_to(at[2]).close();
                const auto ink_of = [&](double value) { return accent.with_alpha(static_cast<float>(0.05 + 0.5 * value)); };
                std::array<mrender::GradientStop, 2> stops;
                out.fill_path(shape, mrender::FillRule::nonzero, shaded(at, {values[corner[0]], values[corner[1]], values[corner[2]]}, ink_of, stops));
            }
            out.stroke_path(edges, {.width = 1}, mrender::Paint::solid(edge.with_alpha(0.6f)));
        });
    for (const Line& line : lines_)
        ctx.part({.role = "line", .allocation = whole}, [&] {
            mrender::Path path;
            path.move_to(drawn(line.from)).line_to(drawn(line.to));
            out.stroke_path(path, {.width = line.strong ? 4.0f : 2.0f, .cap = mrender::LineCap::round}, mrender::Paint::solid(line.strong ? accent : ink.with_alpha(0.7f)));
        });
    // A point says its value twice: by its colour and by how much of it is filled.
    for (std::size_t index = 0; index < points_.size(); ++index) {
        constexpr float outer = 5;
        const Point at = drawn(points_[index].at);
        const Rect ring{at.x - outer, at.y - outer, 2 * outer, 2 * outer};
        ctx.part({.role = "point", .id = std::to_string(index), .allocation = ring}, [&] {
            out.fill_round_rect(ring, CornerRadii::all(outer), mrender::Paint::solid(surface));
            out.stroke_round_rect(ring, CornerRadii::all(outer), 1.5f, mrender::Paint::solid(values[index] > 0 ? accent : edge));
            if (const float inner = static_cast<float>((outer - 1.5) * std::sqrt(values[index])); inner > 0.3f)
                out.fill_round_rect({at.x - inner, at.y - inner, 2 * inner, 2 * inner}, CornerRadii::all(inner), mrender::Paint::solid(accent));
        });
    }
    if (!stroke_.empty())
        ctx.part({.role = "stroke", .allocation = whole}, [&] {
            mrender::Path path;
            path.move_to(drawn(stroke_.front()));
            for (const mp::Vec& at : stroke_) path.line_to(drawn(at));
            out.stroke_path(path, {.width = static_cast<float>(2 * brush().radius * m.scale), .cap = mrender::LineCap::round, .join = mrender::LineJoin::round}, mrender::Paint::solid((brush().erase ? ink : accent).with_alpha(0.12f)));
        });
    // The brush: its reach, and in its middle whether it adds or takes.
    if (!props.disabled && (over_ || ctx.state.focused || !stroke_.empty())) {
        const Point at = drawn(at_);
        const auto reach = static_cast<float>(brush().radius * m.scale);
        const Rect ring{at.x - reach, at.y - reach, 2 * reach, 2 * reach};
        ctx.part({.role = "brush", .allocation = ring}, [&] {
            constexpr float arm = 4;
            mrender::Path sign;
            sign.move_to({at.x - arm, at.y}).line_to({at.x + arm, at.y});
            if (!brush().erase) sign.move_to({at.x, at.y - arm}).line_to({at.x, at.y + arm});
            const Color colour = brush().erase ? ink : accent;
            out.stroke_round_rect(ring, CornerRadii::all(reach), 1.5f, mrender::Paint::solid(colour));
            out.stroke_path(sign, {.width = 1.5f}, mrender::Paint::solid(colour));
        });
    }
    if (!problem_.empty()) {
        parts::Label words;
        words.set_style("caption");
        words.set_text(problem_);
        words.paint(ctx, {8, 8}, theme.color("danger"));
    }
}

// ── Pointer and keys ────────────────────────────────────────────────────

void PointBrush::finish(bool commit) {
    const std::vector<mp::Vec> heard = std::exchange(stroke_, {});
    const bool erase = props.erase != std::exchange(turned_, false);
    services().release_pointer();
    if (commit) {
        // A fiftieth of the radius moves no value by more than a fiftieth of the strength.
        Value::List through;
        for (const mp::Vec& at : mp::simplified(heard, brush().radius / 50)) through.push_back(Value::List{Value(rounded(at.x)), Value(rounded(at.y))});
        commit = services().perform(node(), "stroke", Value{}.set("through", Value(std::move(through))).set("radius", Value{}).set("strength", Value{}).set("erase", erase));
    }
    if (attached()) emit_released(!commit);
    changed();
}

bool PointBrush::on_event(EventContext& ctx, const InputEvent& e) {
    if (props.disabled) return false;
    if (const auto* key = std::get_if<KeyEvent>(&e); key && key->kind == KeyKind::down) {
        if (key->key == omui::Key::escape && !stroke_.empty()) {
            finish(false);
            ctx.handled = true;
            return true;
        }
        if (key->mods.has(Modifier::ctrl) || key->mods.has(Modifier::alt) || key->mods.has(Modifier::meta)) return false;
        const auto resize = [&](double by) { (void)services().perform(node(), "set_brush", Value{}.set("radius", rounded(brush().radius * by)).set("strength", Value{}).set("erase", Value{})); };
        // The brush goes by a quarter of its radius, by all of it with Shift.
        const double amount = brush().radius * (key->mods.has(Modifier::shift) ? 1 : 0.25);
        const auto go = [&](double dx, double dy) { (void)services().perform(node(), "move_brush", Value{}.set("x", rounded(at_.x + dx)).set("y", rounded(at_.y + dy))); };
        switch (key->key) {
            case omui::Key::left_bracket: resize(0.8); break;
            case omui::Key::right_bracket: resize(1.25); break;
            case omui::Key::left: go(-amount, 0); break;
            case omui::Key::right: go(amount, 0); break;
            case omui::Key::up: go(0, -amount); break;
            case omui::Key::down: go(0, amount); break;
            default: return false;
        }
        ctx.handled = true;
        return true;
    }
    const auto* pointer = std::get_if<PointerEvent>(&e);
    if (!pointer) return false;
    if (pointer->kind == PointerKind::down && pointer->button == MouseButton::left) {
        services().focus(node());
        turned_ = pointer->mods.has(Modifier::alt);
        at_ = units_of(ctx.local), placed_ = true;
        stroke_ = {at_};
        services().capture_pointer(node());
        if (attached()) emit_grab();
        changed();
        ctx.handled = true;
        return true;
    }
    if (pointer->kind == PointerKind::move) {
        at_ = units_of(ctx.local), placed_ = over_ = true;
        if (!stroke_.empty()) stroke_.push_back(at_), ctx.handled = true;
        ctx.repaint();
        return !stroke_.empty();
    }
    if (pointer->kind == PointerKind::leave) {
        over_ = false;
        ctx.repaint();
        return false;
    }
    if ((pointer->kind == PointerKind::up || pointer->kind == PointerKind::cancel) && !stroke_.empty()) {
        finish(pointer->kind == PointerKind::up);
        ctx.handled = true;
        return true;
    }
    return false;
}

// ── What a reader is told ───────────────────────────────────────────────

void PointBrush::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
    const auto held = std::ranges::count_if(points_, [](const mp::ValuePoint& point) { return point.value > 0; });
    node.description = !problem_.empty() ? problem_
                                         : std::format("{} {}, {} above 0; a brush of {} at {}, {}, {} {}", points_.size(), points_.size() == 1 ? "point" : "points", held, rounded(brush().radius), rounded(at_.x), rounded(at_.y),
                                                       props.erase ? "taking" : "adding", rounded(props.strength));
    node.value = Value{}.set("points", static_cast<std::int64_t>(points_.size())).set("held", static_cast<std::int64_t>(held)).set("brush", Value(Value::List{Value(rounded(at_.x)), Value(rounded(at_.y))}));
    if (props.disabled) node.states.set(State::disabled, true);
}

// ── The strokes ─────────────────────────────────────────────────────────

ActResult PointBrush::stroke(ActContext&, const StrokeArgs& args) {
    if (props.disabled) return ActResult::fail("the points are shown, not painted: the node is disabled");
    if (!problem_.empty()) return ActResult::fail(problem_);
    const Value::List* list = args.through.list();
    if (!list || list->empty()) return ActResult::fail("`stroke` goes through places: {\"through\": [[10, 20], [30, 20]]}; one place is a dab");
    for (std::size_t index = 0; index < list->size(); ++index)
        if (!place(&(*list)[index])) return ActResult::fail(std::format("through[{}]: a place is [x, y], two finite numbers", index));
    const double radius = finite(&args.radius).value_or(props.radius), strength = finite(&args.strength).value_or(props.strength);
    if (!(radius > 0)) return ActResult::fail("a brush's radius is above 0");
    if (!(strength >= 0 && strength <= 1)) return ActResult::fail("a brush's strength is from 0 to 1");
    const bool erase = args.erase.is_null() ? props.erase : args.erase.as_bool(false);
    at_ = *place(&list->back()), placed_ = true;
    if (attached()) emit_painted(erase, radius, strength, args.through);
    changed();
    return ActResult::done(Value{}.set("places", static_cast<std::int64_t>(list->size())));
}

ActResult PointBrush::set_brush(ActContext&, const SetBrushArgs& args) {
    const double radius = finite(&args.radius).value_or(props.radius), strength = finite(&args.strength).value_or(props.strength);
    if (!(radius > 0)) return ActResult::fail("a brush's radius is above 0");
    if (!(strength >= 0 && strength <= 1)) return ActResult::fail("a brush's strength is from 0 to 1");
    Value before = Value{}.set("radius", props.radius).set("strength", props.strength).set("erase", props.erase);
    write_radius(radius), write_strength(strength);
    if (!args.erase.is_null()) write_erase(args.erase.as_bool(false));
    changed();
    return ActResult::done().undo_by("set_brush", std::move(before));
}

ActResult PointBrush::move_brush(ActContext&, const MoveBrushArgs& args) {
    const auto x = finite(&args.x), y = finite(&args.y);
    if (!x || !y) return ActResult::fail("`move_brush` takes a place: {\"x\": 10, \"y\": 20}");
    at_ = {*x, *y}, placed_ = true;
    changed();
    return ActResult::done();
}

ActResult PointBrush::dab(ActContext& ctx) {
    return stroke(ctx, {.through = Value(Value::List{Value(Value::List{Value(rounded(at_.x)), Value(rounded(at_.y))})})});
}

void register_point_brush() { register_type(component_type<PointBrush>()); }

}  // namespace omui
