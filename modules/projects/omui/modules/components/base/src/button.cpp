module omui.ui.base;

import std;
import omui.core;
import omui.view;

namespace omui {

using parts::focus_ring;
using parts::mix;

namespace {

constexpr float height = 36;
constexpr float padding_x = 16;
constexpr float padding_y = 6;  // a label wrapped onto more lines keeps off the edge
constexpr float icon_beside = 16, icon_alone = 18, icon_gap = 6;
constexpr float tool_height = 28, tool_padding = 7, tool_gap = 6;
constexpr float least_target = 24;  // however small a theme's sizes, a pointer finds it (WCAG 2.5.8)

}  // namespace

Button::Colors Button::colors(const Theme& t, ButtonVariant v) {
    switch (v) {
        case ButtonVariant::primary:
            return {t.color("accent"), t.color("accent_hover"), t.color("accent_pressed"), t.color("on_accent"), std::nullopt};
        case ButtonVariant::danger: {
            const Color d = t.color("danger");
            return {d, mix(d, Color::black(), 0.12f), mix(d, Color::black(), 0.24f), t.color("on_danger"), std::nullopt};
        }
        case ButtonVariant::ghost:
            return {Color::transparent(), t.color("surface_variant"), t.color("surface_pressed"), t.color("ghost", t.color("accent")), std::nullopt};
        case ButtonVariant::secondary:
            break;
    }
    return {t.color("surface"), t.color("surface_variant"), t.color("surface_pressed"), t.color("text"), t.color("border")};
}

std::string Button::caption() const { return props.icon.empty() || icon_.drawn() ? props.text : std::format("{}  {}", props.icon, props.text); }

float Button::icon_side(const Theme& theme) const { return !icon_.drawn() ? 0 : theme.scaled(props.text.empty() ? icon_alone : icon_beside); }

void Button::name_icon() {
    if (attached()) (void)icon_.set(services().theme(), props.icon);
    label_.set_text(caption());
}

void Button::mounted() {
    hover_ = 0;
    press_ = 0;
    name_icon();
}

void Button::prop_changed(ButtonProp p) {
    if (p == ButtonProp::text || p == ButtonProp::icon) {
        name_icon();
        if (attached()) services().invalidate_layout(node());
    }
}

void Button::restyle() {
    label_.set_style("label");
    name_icon();  // a style's icons are its own
}

void Button::style(const Theme& theme, mlibs::layout::Style& s) const {
    // An icon alone stands in a square.
    const float beside = theme.scaled(icon_.drawn() && props.text.empty() ? (height - icon_alone) / 2 : padding_x);
    s.padding = {theme.scaled(padding_y), beside, theme.scaled(padding_y), beside};
    s.min_height = mlibs::layout::pt(theme.scaled(height));
    s.min_width = mlibs::layout::pt(theme.scaled(height));
}

Size Button::measure(MeasureContext& m, std::optional<float> width, std::optional<float>, mlibs::layout::Available aw, mlibs::layout::Available) {
    const Colors c = colors(m.services.theme(), props.variant);
    const float icon = icon_side(m.services.theme()), before = icon > 0 && !props.text.empty() ? icon + icon_gap : icon;
    if (icon > 0 && props.text.empty()) return {width.value_or(icon), icon};
    // Narrower than its label (a max_width, a narrow column): the label wraps.
    // Wrapped between words only: a word wider than the room stays whole.
    float room = (width ? *width : aw.is_definite() ? aw.value : std::numeric_limits<float>::infinity()) - before;
    if (std::isfinite(room)) room = std::max(room, std::ceil(label_.min_content(m.services, c.text)));
    Size s = label_.measure(m.services, c.text, room);
    return {width.value_or(before + std::ceil(s.width)), std::max(icon, std::ceil(s.height))};
}

float Button::baseline(MeasureContext& m, Size content) {
    const Colors c = colors(m.services.theme(), props.variant);
    const Size s = label_.measure(m.services, c.text);
    return (content.height - s.height) / 2 + label_.baseline(m.services, c.text);
}

void Button::paint(PaintContext& ctx) const {
    const Colors c = colors(ctx.theme, props.variant);
    const bool off = props.disabled || ctx.state.disabled;
    // The hover and press feedback move with the contract's motion tokens.
    hover_ = !off && (ctx.state.hovered || ctx.state.pressed) ? 1.0 : 0.0;
    press_ = !off && ctx.state.pressed ? 1.0 : 0.0;
    const float h = static_cast<float>(hover_);
    const float p = static_cast<float>(std::clamp(press_, -0.5, 1.5));

    const Rect box{0, 0, ctx.size.width, ctx.size.height};
    // A pack may round its buttons apart from other controls (`radius.button`; Material: a pill).
    corner_ = ctx.theme.corner("button", ctx.theme.corner("medium", 8));
    const CornerRadii radii = CornerRadii::all(corner_).fitted(ctx.size);
    const parts::Pressed pressed(ctx, box, p);
    if (off) ctx.list.push_layer(0.5f, mrender::BlendMode::normal, {}, {}, box);

    Color fill = mix(c.base, c.hover, h);
    fill = mix(fill, c.pressed, std::clamp(p, 0.0f, 1.0f));
    // Its depth, the theme's: resting, lifted under the pointer, tighter pressed.
    if (!off && c.base.a > 0)
        parts::depth(ctx, props.variant == ButtonVariant::secondary ? "control" : "control_accent", box, radii, h > 0, p > 0, std::nullopt, c.base);
    if (fill.a > 0) ctx.list.fill_round_rect(box, radii, mrender::Paint::solid(fill));
    if (c.border) {
        CornerRadii inner = radii;
        for (float* r : {&inner.top_left, &inner.top_right, &inner.bottom_right, &inner.bottom_left}) *r = std::max(0.0f, *r - 0.5f);
        ctx.list.stroke_round_rect({0.5f, 0.5f, box.width - 1, box.height - 1}, inner, 1, mrender::Paint::solid(*c.border), mrender::PixelAlign::device);
    }
    const Color text = off ? ctx.theme.color("text_disabled", c.text) : c.text;
    const float icon = icon_side(ctx.theme), before = icon > 0 && !props.text.empty() ? icon + icon_gap : icon;
    const Size t = props.text.empty() && icon > 0 ? Size{} : label_.measure(ctx.services, text, std::max(ctx.content.width - before + 0.5f, std::ceil(label_.min_content(ctx.services, text)) + 0.5f));
    const float left = ctx.content.x + (ctx.content.width - before - t.width) / 2;
    if (icon > 0) {
        const Rect square{std::round(left), std::round(ctx.content.y + (ctx.content.height - icon) / 2), icon, icon};
        ctx.part({.role = "icon", .allocation = square}, [&] { icon_.paint(ctx, square, text); });
    }
    if (t.width > 0) label_.paint(ctx, {left + before, ctx.content.y + (ctx.content.height - t.height) / 2}, text);

    if (off) ctx.list.pop_layer();
}

void Button::paint_over(PaintContext& ctx) const {
    if (ctx.state.focused && ctx.state.focus_visible)
        focus_ring(ctx, {0, 0, ctx.size.width, ctx.size.height}, CornerRadii::all(corner_).fitted(ctx.size));
}

void Button::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.text;  // the label is the name (S-6)
    if (props.disabled) node.states.set(State::disabled);
}

std::size_t Button::effect_shapes(Size size, Rect, std::span<mrender::EffectShape> out) const {
    if (out.empty()) return 0;
    out[0] = {{0, 0, size.width, size.height}, CornerRadii::all(corner_).fitted(size)};
    return 1;
}

ActResult Button::activate(ActContext&) {
    emit_activated();
    return ActResult::done();
}

// ── tool button ──

void ToolButton::prop_changed(ToolButtonProp) {
    if (!attached()) return;
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

void ToolButton::style(const Theme& theme, mlibs::layout::Style& s) const {
    const float beside = theme.scaled(tool_padding);
    s.align_items = mlibs::layout::Align::center;
    s.padding = {0, beside, 0, beside};
    s.column_gap = theme.scaled(tool_gap);
    s.height = mlibs::layout::pt(std::max(least_target, theme.scaled(tool_height)));
    s.shrink = 0;
    s.overflow_x = mlibs::layout::Overflow::fold;
}

void ToolButton::paint(PaintContext& ctx) const {
    if (props.disabled || !(props.selected || ctx.state.hovered || ctx.state.pressed)) return;
    ctx.list.fill_round_rect({0, 0, ctx.size.width, ctx.size.height}, CornerRadii::all(ctx.theme.corner("medium", 8)).fitted(ctx.size),
                             mrender::Paint::solid(ctx.theme.color(props.selected ? "accent_subtle" : "surface_pressed")));
}

void ToolButton::paint_over(PaintContext& ctx) const {
    if (ctx.state.focused && ctx.state.focus_visible)
        focus_ring(ctx, {0, 0, ctx.size.width, ctx.size.height}, CornerRadii::all(ctx.theme.corner("medium", 8)).fitted(ctx.size));
}

void ToolButton::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
    if (props.disabled) node.states.set(State::disabled);
    if (props.selected) node.states.set(State::selected);
}

ActResult ToolButton::activate(ActContext&) {
    emit_activated();
    return ActResult::done();
}

}  // namespace omui
