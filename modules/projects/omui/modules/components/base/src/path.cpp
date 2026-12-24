module omui.ui.base;

import std;
import omui.core;
import omui.view;

namespace omui {

namespace {

constexpr float default_side = 24;

}  // namespace

void Path::prop_changed(PathProp p) {
    if (!attached()) return;
    if (p == PathProp::label) services().invalidate_semantics(node());
    services().invalidate_paint(node());
    if (p == PathProp::view_box) services().invalidate_layout(node());
}

Rect Path::view_box() const noexcept { return parts::view_box(props.view_box).value_or(Rect{0, 0, 100, 100}); }

const mrender::Path* Path::shape() const {
    if (shape_of_ == props.d && shape_) return &*shape_;
    shape_of_ = props.d;
    shape_ = parts::shape_of(props.d);
    return shape_ ? &*shape_ : nullptr;
}

bool Path::drawable() const { return shape() != nullptr; }

Size Path::measure(MeasureContext&, std::optional<float> width, std::optional<float> height, mlibs::layout::Available, mlibs::layout::Available) {
    // Unsized, its view box's ratio at the default height; one side given, the other by the ratio.
    const Rect box = view_box();
    const float ratio = box.width / box.height;
    if (width && height) return {*width, *height};
    if (width) return {*width, *width / ratio};
    if (height) return {*height * ratio, *height};
    return {default_side * ratio, default_side};
}

void Path::paint(PaintContext& ctx) const {
    const mrender::Path* drawn = shape();
    if (!drawn || ctx.content.empty()) return;
    // The view box into the content box, its ratio kept, centred.
    const mlibs::geom::Affine into = parts::fitted(view_box(), ctx.content);
    const float scale = into.a;
    const mrender::Path placed = drawn->transformed(into);
    const Theme& th = ctx.theme;
    ctx.part({.role = "shape", .allocation = {0, 0, ctx.size.width, ctx.size.height}}, [&] {
        if (!props.fill.empty()) ctx.list.fill_path(placed, mrender::FillRule::nonzero, mrender::Paint::solid(th.color(props.fill)));
        const float trim = static_cast<float>(std::clamp(props.trim, 0.0, 1.0));
        if (!props.stroke.empty() && props.stroke_width > 0 && trim > 0)
            ctx.list.stroke_path(placed,
                                 {.width = static_cast<float>(props.stroke_width) * scale, .cap = mrender::LineCap::round,
                                  .join = mrender::LineJoin::round, .trim_end = trim},
                                 mrender::Paint::solid(th.color(props.stroke)));
    });
}

void Path::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
}

// ── icon ──

void Icon::mounted() { restyle(); }

void Icon::restyle() {
    if (attached()) (void)icon_.set(services().theme(), props.name);  // a style's icons are its own
}

void Icon::prop_changed(IconProp p) {
    if (!attached()) return;
    if (p == IconProp::name) restyle();
    if (p == IconProp::size) services().restyle(node());
    if (p == IconProp::label) services().invalidate_semantics(node());
    services().invalidate_paint(node());
}

void Icon::style(const Theme& theme, mlibs::layout::Style& s) const {
    s.width = s.height = mlibs::layout::pt(theme.scaled(static_cast<float>(std::max(0.0, props.size))));
    s.shrink = 0;
}

void Icon::paint(PaintContext& ctx) const {
    ctx.part({.role = "shape", .allocation = ctx.content}, [&] { icon_.paint(ctx, ctx.content, ctx.theme.color(props.color)); });
}

void Icon::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
}

}  // namespace omui
