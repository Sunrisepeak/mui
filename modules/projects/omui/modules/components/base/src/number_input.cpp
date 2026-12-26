module omui.ui.base;

import std;
import omui.core;
import omui.view;

namespace omui {

using parts::mix;

namespace {

constexpr float field_h = 36, button_w = 32, default_w = 148, narrow_w = 72, side_w = 8, before_gap = 6;

void sign(PaintContext& ctx, Point c, bool plus, Color color) {
    mrender::Path p;
    p.move_to({c.x - 5, c.y}).line_to({c.x + 5, c.y});
    if (plus) p.move_to({c.x, c.y - 5}).line_to({c.x, c.y + 5});
    mrender::StrokeStyle st;
    st.width = 1.75f;
    st.cap = mrender::LineCap::round;
    ctx.list.stroke_path(p, st, mrender::Paint::solid(color));
}

}  // namespace

void NumberInput::write() {
    text_.set_text(draft_ ? *draft_ : shown());
    plain_.set_text(draft_ ? *draft_ : shown(false));
    before_.set_text(props.prefix);
}

float NumberInput::before(Services& services) const {
    return props.prefix.empty() ? 0.0f : std::ceil(before_.measure(services, services.theme().color("text_muted")).width) + before_gap;
}

void NumberInput::mounted() {
    for (parts::Label* each : {&text_, &plain_, &before_}) each->set_style("label");
    write();
}

void NumberInput::prop_changed(NumberInputProp p) {
    write();
    if (!attached()) return;
    if (p == NumberInputProp::buttons) services().restyle(node());
    services().invalidate_layout(node());
    services().invalidate_semantics(node());
}

std::string NumberInput::shown(bool unit) const {
    const int digits = static_cast<int>(std::clamp<std::int64_t>(props.digits, 0, 12));
    std::string s = std::format("{:.{}f}", props.value, digits);
    if (!props.zeros && digits > 0) {
        s.erase(s.find_last_not_of('0') + 1);
        if (s.ends_with('.')) s.pop_back();
    }
    if (s == "-0" || (s.starts_with("-0.") && std::ranges::all_of(s.substr(3), [](char c) { return c == '0'; }))) s.erase(0, 1);
    return !unit || props.suffix.empty() ? s : s + " " + props.suffix;
}

double NumberInput::kept(double v) const noexcept {
    const double lo = std::min(props.min, props.max), hi = std::max(props.min, props.max);
    if (props.step > 0) {
        const double from = std::isfinite(lo) && lo > -1e299 ? lo : 0.0;
        v = from + std::round((v - from) / props.step) * props.step;
    }
    return std::clamp(v, lo, hi);
}

void NumberInput::style(const Theme& theme, mlibs::layout::Style& s) const {
    s.min_height = mlibs::layout::pt(theme.scaled(field_h));
    const float end = props.buttons ? button_w : side_w;
    s.padding = {0, end, 0, end};
}

Size NumberInput::measure(MeasureContext& m, std::optional<float> width, std::optional<float> height, mlibs::layout::Available aw, mlibs::layout::Available) {
    const Size t = text_.measure(m.services, m.services.theme().color("text"));
    const float usual = props.buttons ? default_w - 2 * button_w : narrow_w - 2 * side_w;
    const float w = width.value_or(aw.is_definite() ? std::min(aw.value, usual) : usual);
    return {std::max(w, before(m.services) + std::ceil(t.width) + (props.buttons ? 16 : 0)), height.value_or(std::max(m.services.theme().scaled(field_h), std::ceil(t.height)))};
}

float NumberInput::baseline(MeasureContext& m, Size content) {
    const Color c = m.services.theme().color("text");
    const Size t = text_.measure(m.services, c);
    return (content.height - t.height) / 2 + text_.baseline(m.services, c);
}

// Without the buttons there is nothing to press at the ends: the whole field scrubs.
Rect NumberInput::minus_box(Size size) const { return props.buttons ? Rect{0, 0, button_w, size.height} : Rect{}; }
Rect NumberInput::plus_box(Size size) const { return props.buttons ? Rect{size.width - button_w, 0, button_w, size.height} : Rect{}; }

void NumberInput::paint(PaintContext& ctx) const {
    const Theme& th = ctx.theme;
    const bool off = props.disabled || ctx.state.disabled;
    const Rect box{0, 0, ctx.size.width, ctx.size.height};
    const CornerRadii r = CornerRadii::all(th.corner("medium", 8)).fitted(ctx.size);
    if (off) ctx.list.push_layer(0.5f, mrender::BlendMode::normal, {}, {}, box);
    ctx.list.fill_round_rect(box, r, mrender::Paint::solid(th.color("surface")));
    const bool editing = ctx.state.focused;
    ctx.list.stroke_round_rect({0.5f, 0.5f, box.width - 1, box.height - 1}, r, editing ? 1.5f : 1,
                               mrender::Paint::solid(editing ? th.color("accent") : th.color("border")), mrender::PixelAlign::device);
    const double lo = std::min(props.min, props.max), hi = std::max(props.min, props.max);
    for (const bool plus : {false, true}) {
        if (!props.buttons) break;
        const Rect b = plus ? plus_box(ctx.size) : minus_box(ctx.size);
        const bool at_end = plus ? props.value >= hi : props.value <= lo;
        if (!off && !at_end && hover_ == (plus ? 1 : -1))
            ctx.list.fill_round_rect({b.x + 3, b.y + 3, b.width - 6, b.height - 6}, CornerRadii::all(6), mrender::Paint::solid(th.color("surface_variant")));
        sign(ctx, b.center(), plus, at_end ? th.color("text_disabled") : th.color("text_muted"));
    }
    const Color c = th.color(props.unset && !draft_ ? "text_muted" : "text");
    // Its name at the left, the number after it (in the middle where it has no name), its unit where there is room.
    const float name = before(ctx.services), room = ctx.content.width - name;
    const bool whole = text_.measure(ctx.services, c).width <= room + 0.5f;
    parts::Label& number = whole ? text_ : plain_;
    const Size t = number.measure(ctx.services, c);
    const Point at{ctx.content.x + name + (name > 0 ? 0.0f : std::max(0.0f, (room - t.width) / 2)), ctx.content.y + (ctx.content.height - t.height) / 2};
    if (name > 0) before_.paint(ctx, {ctx.content.x, at.y}, th.color("text_muted"));
    const bool cut = t.width > room + 0.5f;
    if (cut) ctx.list.push_clip({ctx.content.x + name, 0, std::max(0.0f, room), ctx.size.height});
    number.paint(ctx, at, c);
    if (cut) ctx.list.pop_clip();
    if (editing && !off) {
        // Typed digits go in at the end: a caret there, and the input method's candidates.
        const Rect caret{at.x + std::min(t.width, std::max(0.0f, room)) + 1, at.y + 2, 1.5f, std::max(0.0f, t.height - 4)};
        if (draft_) ctx.list.fill_rect(caret, th.color("accent"));
        ctx.services.text_input(ctx.node, caret);
    }
    if (off) ctx.list.pop_layer();
}

void NumberInput::paint_over(PaintContext& ctx) const {
    if (ctx.state.focused && ctx.state.focus_visible)
        parts::focus_ring(ctx, {0, 0, ctx.size.width, ctx.size.height}, CornerRadii::all(ctx.theme.corner("medium", 8)).fitted(ctx.size));
}

bool NumberInput::on_event(EventContext& ctx, const InputEvent& e) {
    if (const auto* f = std::get_if<FocusEvent>(&e)) {
        focused_ = f->gained;
        if (!focused_) {
            commit_draft();
            services().text_input(node(), std::nullopt);
        }
        ctx.repaint();
        return false;
    }
    if (props.disabled) return false;
    if (const auto* p = std::get_if<PointerEvent>(&e)) {
        const Size size = ctx.services.bounds(ctx.node).size();
        const int over = minus_box(size).contains(ctx.local) ? -1 : plus_box(size).contains(ctx.local) ? 1 : 0;
        if (p->kind == PointerKind::leave) hover_ = 0, ctx.repaint();
        else if (over != hover_) hover_ = over, ctx.repaint();
        // A drag across the field scrubs it: told as it changes, kept once as one change of the history.
        if (p->kind == PointerKind::down && p->button == MouseButton::left && over == 0) {
            press_x_ = p->position.x;
            pressed_from_ = props.value;
            pressing_ = true;
            scrubbing_ = false;
            return true;
        }
        if (pressing_ && p->kind == PointerKind::move) {
            const float moved = p->position.x - press_x_;
            if (!scrubbing_ && std::abs(moved) < 3) return true;
            scrubbing_ = true;
            const double v = kept(pressed_from_ + std::round(moved / 4.0) * (props.step > 0 ? props.step : 1));
            if (v != props.value) {
                write_value(v);
                prop_changed(NumberInputProp::value);
                emit_changed(v);
                ctx.repaint();
            }
            return true;
        }
        if (pressing_ && (p->kind == PointerKind::up || p->kind == PointerKind::cancel)) {
            pressing_ = false;
            if (!std::exchange(scrubbing_, false)) return false;  // a press without a drag: the field's focus
            const double v = props.value;
            write_value(pressed_from_);
            prop_changed(NumberInputProp::value);
            if (p->kind == PointerKind::up && v != pressed_from_) (void)services().perform(node(), "set_value", Value{}.set("value", v));
            else emit_committed(pressed_from_);  // cancelled, or back where it began: nothing kept, the gesture ended
            ctx.repaint();
            return true;
        }
        if (p->kind == PointerKind::up && over != 0) {
            // A step by the person's hand: an action of the history, as an agent's would be.
            (void)services().perform(node(), over > 0 ? "increment" : "decrement", Value{});
            return true;
        }
        return false;
    }
    if (const auto* t = std::get_if<TextEvent>(&e)) {
        std::string d = draft_.value_or(std::string());
        for (const char c : t->text)
            if ((c >= '0' && c <= '9') || (c == '.' && !d.contains('.')) || (c == '-' && d.empty())) d += c;
        draft_ = std::move(d);
        write();
        services().invalidate_layout(node());
        return true;
    }
    if (const auto* k = std::get_if<KeyEvent>(&e); k && k->kind == KeyKind::down) {
        if (k->key == Key::backspace && draft_) {
            if (!draft_->empty()) draft_->pop_back();
            write();
            services().invalidate_layout(node());
            return true;
        }
        if (k->key == Key::enter) {
            commit_draft();
            return true;
        }
        if (k->key == Key::escape && draft_) {
            draft_.reset();
            write();
            services().invalidate_layout(node());
            return true;
        }
    }
    return false;
}

void NumberInput::commit_draft() {
    if (!draft_) return;
    const std::string d = std::exchange(draft_, std::nullopt).value();
    double v = props.value;
    const bool read = !d.empty() && d != "-" && d != "." && std::from_chars(d.data(), d.data() + d.size(), v).ec == std::errc{};
    if (read && kept(v) != props.value) (void)services().perform(node(), "set_value", Value{}.set("value", v));
    write();
    services().invalidate_layout(node());
}

void NumberInput::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
    Value v = Value{}.set("value", props.value).set("step", props.step);
    if (props.min > -1e299) v.set("min", props.min);
    if (props.max < 1e299) v.set("max", props.max);
    node.value = std::move(v);
    node.states.set(State::disabled, props.disabled).set(State::editable, !props.disabled);
}

std::size_t NumberInput::effect_shapes(Size size, Rect, std::span<mrender::EffectShape> out) const {
    if (out.empty()) return 0;
    out[0] = {{0, 0, size.width, size.height}, CornerRadii::all(8).fitted(size)};
    return 1;
}

ActResult NumberInput::change(double v, bool exact) {
    if (props.disabled) return ActResult::fail("the field is disabled");
    const double old = props.value;
    v = exact ? v : kept(v);
    if (v == old) return ActResult::done(Value(old));
    write_value(v);
    draft_.reset();
    prop_changed(NumberInputProp::value);
    emit_changed(v);
    emit_committed(v);
    return ActResult::done(Value(v)).undo_by("set_value", Value{}.set("value", old));
}

ActResult NumberInput::increment(ActContext&) { return change(props.value + (props.step > 0 ? props.step : 1)); }
ActResult NumberInput::decrement(ActContext&) { return change(props.value - (props.step > 0 ? props.step : 1)); }

ActResult NumberInput::set_value(ActContext& ctx, const Value& value) {
    if (value.as_string() == "min") return change(std::min(props.min, props.max));
    if (value.as_string() == "max") return change(std::max(props.min, props.max));
    if (!value.is_number()) return ActResult::fail(std::format("set_value takes a number (or min, max), not {}", value.json()));
    // Taken back: the value it had, exactly (S-12).
    return change(value.as_double(), ctx.restoring);
}

}  // namespace omui
