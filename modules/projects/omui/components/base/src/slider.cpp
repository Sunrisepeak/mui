module omui.ui.base;

import std;
import omui.core;
import omui.view;

namespace omui {

using parts::focus_ring;
using parts::mix;

namespace {

constexpr float track_h = 4;
constexpr float thumb_d = 18;
constexpr float default_w = 200, least_w = 60, height = 24;

}  // namespace

double Slider::snap(double v) const noexcept {
    const double lo = std::min(props.min, props.max), hi = std::max(props.min, props.max);
    v = std::clamp(v, lo, hi);
    if (props.step > 0) {
        v = lo + std::round((v - lo) / props.step) * props.step;
        v = std::clamp(v, lo, hi);
    }
    return v;
}

double Slider::fraction(double v) const noexcept {
    const double span = props.max - props.min;
    return span == 0 ? 0 : std::clamp((v - props.min) / span, 0.0, 1.0);
}

Rect Slider::track(Size size) const noexcept {
    return {thumb_d / 2, (size.height - track_h) / 2, std::max(0.0f, size.width - thumb_d), track_h};
}

void Slider::mounted() {
    thumb_ = fraction(props.value);
    hover_ = 0;
    halo_ = 0;
}

void Slider::prop_changed(SliderProp p) {
    if (!attached()) return;
    if (p == SliderProp::value || p == SliderProp::min || p == SliderProp::max) {
        // From outside: glide, unless the user is dragging it.
        if (!dragging_) thumb_ = fraction(props.value);
        services().invalidate_paint(node());
    }
}

// While dragged, the thumb is drawn where the pointer is, held to the value's step (magnetic) and, past an end,
// a little past it (a rubber band of at most a thumb's width); the value is the step's, inside the range.
void Slider::follow(float x, const Rect& t) {
    const double raw = (x - t.x) / std::max(1.0f, t.width);
    const double inside = std::clamp(raw, 0.0, 1.0);
    const double span = std::abs(props.max - props.min);
    thumb_ = props.step > 0 && span > 0 ? parts::magnetic(inside, fraction(props.value), props.step / span / 2) : inside;
    stretch_ = parts::rubber_band(static_cast<float>((raw - inside) * t.width), thumb_d);
}

Size Slider::measure(MeasureContext&, std::optional<float> width, std::optional<float> h, mlibs::layout::Available aw, mlibs::layout::Available) {
    float w = width.value_or(aw.is_definite() ? std::min(aw.value, default_w) : aw.kind == mlibs::layout::Available::Kind::min_content ? least_w : default_w);
    return {w, h.value_or(height)};
}

bool Slider::change(double v, bool commit, bool exact) {
    v = exact ? v : snap(v);
    const bool moved = v != props.value;
    if (moved) {
        write_value(v);
        emit_changed(v);
    }
    // How it moves is its update slot's (universal motion): it draws where it is.
    thumb_ = fraction(v);
    if (commit && moved) emit_committed(v);
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
    return moved;
}

// Its surfaces for an effect: the track and the thumb where it is now.
std::size_t Slider::effect_shapes(Size size, Rect, std::span<mrender::EffectShape> out) const {
    if (out.size() < 2) return 0;
    const Rect t = track(size);
    const float f = static_cast<float>(std::clamp(thumb_, 0.0, 1.0));
    const Point c{t.x + t.width * f + static_cast<float>(stretch_), size.height / 2};
    out[0] = {t, CornerRadii::all(track_h / 2)};
    out[1] = {{c.x - thumb_d / 2, c.y - thumb_d / 2, thumb_d, thumb_d}, CornerRadii::all(thumb_d / 2)};
    return 2;
}

void Slider::paint(PaintContext& ctx) const {
    const Theme& th = ctx.theme;
    size_ = ctx.size;
    const bool off = props.disabled || ctx.state.disabled;
    hover_ = !off && (ctx.state.hovered || dragging_) ? 1.0 : 0.0;
    halo_ = !off && (dragging_ || (ctx.state.focused && ctx.state.focus_visible)) ? 1.0 : 0.0;
    const Rect t = track(ctx.size);
    const float f = static_cast<float>(std::clamp(thumb_, 0.0, 1.0));
    if (off) ctx.list.push_layer(0.5f, mrender::BlendMode::normal, {}, {}, {0, 0, ctx.size.width, ctx.size.height});

    const CornerRadii round = CornerRadii::all(track_h / 2);
    ctx.list.fill_round_rect(t, round, mrender::Paint::solid(th.color("track")));
    ctx.list.fill_round_rect({t.x, t.y, t.width * f, t.height}, round, mrender::Paint::solid(th.color("accent")));
    const Point c{t.x + t.width * f + static_cast<float>(stretch_), ctx.size.height / 2};
    const float halo = static_cast<float>(halo_) * 0.5f + static_cast<float>(hover_) * 0.25f;
    const auto declared = [&](std::string_view state) {
        const auto it = th.shadows.find(state);
        return it != th.shadows.end() && it->second.color.a > 0;
    };
    if (declared("thumb_halo:hovered") || declared("thumb_halo:pressed")) {
        // The theme's halo by state (`thumb_halo:hovered` / `:pressed`, in the accent). Until a
        // theme declares one, the halo below.
        const Rect thumb{c.x - thumb_d / 2, c.y - thumb_d / 2, thumb_d, thumb_d};
        parts::depth(ctx, "thumb_halo", thumb, CornerRadii::all(thumb_d / 2), hover_ > 0, dragging_ && !off, std::nullopt, th.color("accent"));
        // The keyboard's focus is its own sign, not a halo: the theme's focus ring round the thumb.
        if (!off && !dragging_ && ctx.state.focused && ctx.state.focus_visible) focus_ring(ctx, thumb, CornerRadii::all(thumb_d / 2));
    } else if (halo > 0) {
        const float r = thumb_d / 2 + 6;
        ctx.list.fill_round_rect({c.x - r, c.y - r, 2 * r, 2 * r}, CornerRadii::all(r),
                                 mrender::Paint::solid(th.color("accent").with_alpha(0.18f * std::min(1.0f, halo))));
    }
    const Rect thumb{c.x - thumb_d / 2, c.y - thumb_d / 2, thumb_d, thumb_d};
    parts::depth(ctx, "thumb", thumb, CornerRadii::all(thumb_d / 2), hover_ > 0, dragging_ && !off, ShadowToken{{0, 1}, 3, 0, th.color("scrim").with_alpha(0.3f)});
    ctx.list.fill_round_rect(thumb, CornerRadii::all(thumb_d / 2), mrender::Paint::solid(th.color("thumb")));
    ctx.list.stroke_round_rect({thumb.x + 1, thumb.y + 1, thumb_d - 2, thumb_d - 2}, CornerRadii::all(thumb_d / 2 - 1), 2,
                               mrender::Paint::solid(th.color("accent")));
    if (off) ctx.list.pop_layer();
}

void Slider::paint_over(PaintContext&) const {}  // the halo shows keyboard focus

bool Slider::on_event(EventContext& ctx, const InputEvent& e) {
    const auto* p = std::get_if<PointerEvent>(&e);
    if (!p || props.disabled) return false;
    const Rect t = track(size_.width > 0 ? size_ : Size{default_w, height});
    auto value_at = [&](float x) { return props.min + (props.max - props.min) * std::clamp((x - t.x) / std::max(1.0f, t.width), 0.0f, 1.0f); };
    switch (p->kind) {
        case PointerKind::down:
            if (p->button != MouseButton::left && p->type == PointerType::mouse) return false;
            dragging_ = true;
            drag_from_ = props.value;
            services().capture_pointer(node());
            change(value_at(ctx.local.x), false);
            follow(ctx.local.x, t);
            return true;
        case PointerKind::move:
            if (!dragging_) return false;
            change(value_at(ctx.local.x), false);
            follow(ctx.local.x, t);
            return true;
        case PointerKind::up:
        case PointerKind::cancel:
            if (!dragging_) return false;
            dragging_ = false;
            services().release_pointer();
            // Let go: the thumb returns to its value (its update slot moves it).
            thumb_ = fraction(props.value);
            stretch_ = 0;
            // The drag as one action of the person's (S-12): into the history, so undo takes the whole drag back. Taken
            // away, the value goes back.
            parts::end_drag(
                *p, drag_from_, props.value, [&] { (void)change(drag_from_, false, true); },
                [&] { services().performed(node(), "set_value", Value{}.set("value", props.value), {{"set_value", Value{}.set("value", drag_from_)}}); });
            emit_committed(props.value);
            services().invalidate_paint(node());
            return true;  // handled: a drag is not an activation
        default:
            return false;
    }
}

void Slider::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
    node.value = Value{}.set("value", props.value).set("min", props.min).set("max", props.max).set("step", props.step);
}

namespace {

// What an action asks the value to become (before snapping), or why not.
std::expected<double, std::string> slider_target(const SliderProps& p, std::string_view action, const Value& args) {
    const double step = p.step > 0 ? p.step : (p.max - p.min) / 100;
    if (action == "increment") return p.value + step;
    if (action == "decrement") return p.value - step;
    if (action == "set_value") {
        const Value* given = args.get("value");
        const Value value = given ? *given : Value{};
        if (value.is_number()) return value.as_double();
        if (value.as_string() == "min") return p.min;
        if (value.as_string() == "max") return p.max;
        return std::unexpected(std::format("set_value takes a number (or min, max), not {}", value.json()));
    }
    return p.value;
}

}  // namespace

// Each step is taken back by setting the value it replaced (S-12).
ActResult Slider::increment(ActContext&) {
    const double old = props.value;
    change(props.value + (props.step > 0 ? props.step : (props.max - props.min) / 100), true);
    return ActResult::done(Value(props.value)).undo_by("set_value", Value{}.set("value", old));
}

ActResult Slider::decrement(ActContext&) {
    const double old = props.value;
    change(props.value - (props.step > 0 ? props.step : (props.max - props.min) / 100), true);
    return ActResult::done(Value(props.value)).undo_by("set_value", Value{}.set("value", old));
}

ActResult Slider::set_value(ActContext& ctx, const Value& value) {
    const double old = props.value;
    double v = props.value;
    if (value.is_number()) v = value.as_double();
    else if (value.as_string() == "min") v = props.min;
    else if (value.as_string() == "max") v = props.max;
    else return ActResult::fail(std::format("set_value takes a number (or min, max), not {}", value.json()));
    // Taken back: the value it had, off its steps or not (a value set from outside need not be on them).
    change(v, true, ctx.restoring && value.is_number());
    return ActResult::done(Value(props.value)).undo_by("set_value", Value{}.set("value", old));
}

ActResult Slider::preview(ActContext& ctx, std::string_view action) const {
    auto to = slider_target(props, action, ctx.args);
    if (!to) return ActResult::fail(to.error());
    return ActResult::done(Value(snap(*to))).undo_by("set_value", Value{}.set("value", props.value));
}

}  // namespace omui
