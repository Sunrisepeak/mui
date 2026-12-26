module omui.ui.base;

import std;
import omui.core;
import omui.view;
import hanim.core;

namespace omui {

namespace {

constexpr float split_handle = 8, split_grip = 28;  // the room between two panes where the theme has no `split`
constexpr float split_rubber = 24;  // how far past its limit a dragged handle may be drawn, at most (rubber band)
constexpr float drawer_pad = 20, drawer_head = 60, drawer_close = 32;
constexpr float drawer_rubber = 24;  // dragged past open, at most this far (rubber band)
constexpr float drawer_slop = 4;     // less than this is a press, not a drag
constexpr double split_step = 0.05;

}  // namespace

// ── split view ──

SplitView::~SplitView() {
    if (attached() && timer_) services().cancel(timer_);
}

void SplitView::mounted() {
    apply();
    // Its panes may be mounted after it: given their shares once the tree around it is complete.
    timer_ = services().after(seconds(0), [this] {
        timer_ = 0;
        apply();
    });
}

std::vector<NodeId> SplitView::panes() const {
    std::vector<NodeId> out;
    for (const NodeId c : services().children(node()))
        if (out.size() < 2) out.push_back(c);
    return out;
}

std::array<float, 2> SplitView::least() const {
    std::array<float, 2> out{static_cast<float>(std::max(0.0, props.first_least)), static_cast<float>(std::max(0.0, props.last_least))};
    const Rect me = services().bounds(node());
    const float both = (props.vertical ? me.height : me.width) - room(), asked = out[0] + out[1];
    if (both > 0 && asked > both)
        for (float& one : out) one *= both / asked;
    return out;
}

double SplitView::kept(double ratio) const noexcept {
    double lo = std::clamp(props.min, 0.0, 0.5), hi = 1 - lo;
    const Rect me = services().bounds(node());
    if (const double both = (props.vertical ? me.height : me.width) - room(); both > 0) {
        const auto [first, last] = least();
        lo = std::max(lo, first / both), hi = std::min(hi, 1 - last / both);
        if (lo > hi) lo = hi = first + last > 0 ? first / static_cast<double>(first + last) : 0.5;
    }
    return std::clamp(ratio, lo, hi);
}

void SplitView::apply() {
    if (!attached()) return;
    const auto p = panes();
    const double r = kept(props.ratio);
    for (std::size_t i = 0; i < p.size(); ++i) {
        // Their shares of what is left after the handle: grown from nothing, in proportion.
        services().set(p[i], "grow", Value(i == 0 ? r : 1 - r));
        services().set(p[i], "shrink", Value(1.0));
        services().set(p[i], "basis", Value(0.0));
        services().set(p[i], props.vertical ? "min_height" : "min_width", Value(static_cast<double>(least()[i])));
    }
    services().invalidate_layout(node());
}

void SplitView::laid_out() {
    // Another pane in the place of one (what is shown made again) has the share it was made with, not the place's.
    const auto p = panes();
    const double r = kept(props.ratio);
    // … and the least room of each is less in a window that has not enough for both.
    const auto kept_room = least();
    for (std::size_t i = 0; i < p.size(); ++i) {
        const Value grown = services().get(p[i], "grow"), room = services().get(p[i], props.vertical ? "min_height" : "min_width");
        if (!grown.is_number() || std::abs(grown.as_double() - (i == 0 ? r : 1 - r)) > 1e-6 || std::abs(room.as_double() - kept_room[i]) > 0.01) return apply();
    }
}

void SplitView::prop_changed(SplitViewProp p) {
    if (!attached()) return;
    if (p == SplitViewProp::vertical) services().restyle(node());
    apply();
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

void SplitView::style(const Theme& theme, mlibs::layout::Style& s) const {
    s.direction = props.vertical ? mlibs::layout::Direction::column : mlibs::layout::Direction::row;
    s.row_gap = s.column_gap = theme.scaled(theme.space("split", split_handle));
}

float SplitView::room() const { return services().theme().scaled(services().theme().space("split", split_handle)); }

Rect SplitView::handle() const {
    const auto p = panes();
    const Rect me = services().bounds(node());
    if (p.empty()) return {};
    const Rect first = services().bounds(p[0]);
    if (props.vertical) return {0, first.bottom() - me.y, me.width, room()};
    return {first.right() - me.x, 0, room(), me.height};
}

void SplitView::paint(PaintContext&) const {}  // the handle is drawn over its panes' edges (paint_over)

void SplitView::paint_over(PaintContext& ctx) const {
    const Theme& th = ctx.theme;
    // Dragged past a pane's least size, the handle follows the hand a damped way and comes back when let go (B5).
    Rect h = handle();
    if (props.vertical) h.y += past_;
    else h.x += past_;
    if (h.width <= 0 && h.height <= 0) return;
    const bool lit = hover_ || dragging_;
    const Color line = lit ? th.color("accent") : th.color("border");
    // Too narrow for a grip (a tool's theme): a seam as wide as it is, wider while the hand is on it.
    if (std::min(h.width, h.height) < 6) {
        const float wide = lit ? 3.0f : std::min(h.width, h.height);
        ctx.list.fill_rect(props.vertical ? Rect{h.x, h.center().y - wide / 2, h.width, wide} : Rect{h.center().x - wide / 2, h.y, wide, h.height}, line);
        if (ctx.state.focused && ctx.state.focus_visible) parts::focus_ring(ctx, h, CornerRadii::all(3));
        return;
    }
    // A line down its middle, and a grip on it.
    if (props.vertical) {
        ctx.list.fill_rect({h.x, h.center().y - (lit ? 1.0f : 0.5f), h.width, lit ? 2.0f : 1.0f}, line);
        const Rect grip{h.center().x - split_grip / 2, h.center().y - 3, split_grip, 6};
        ctx.list.fill_round_rect(grip, CornerRadii::all(3), mrender::Paint::solid(lit ? th.color("accent") : th.color("border_strong")));
    } else {
        ctx.list.fill_rect({h.center().x - (lit ? 1.0f : 0.5f), h.y, lit ? 2.0f : 1.0f, h.height}, line);
        const Rect grip{h.center().x - 3, h.center().y - split_grip / 2, 6, split_grip};
        ctx.list.fill_round_rect(grip, CornerRadii::all(3), mrender::Paint::solid(lit ? th.color("accent") : th.color("border_strong")));
    }
    if (ctx.state.focused && ctx.state.focus_visible) parts::focus_ring(ctx, h, CornerRadii::all(3));
}

void SplitView::change(double ratio) {
    ratio = kept(ratio);
    if (ratio != props.ratio) {
        write_ratio(ratio);
        emit_changed(ratio);
        apply();
        services().invalidate_semantics(node());
    }
}

bool SplitView::hits_first(Point local, Size) const {
    constexpr float aside = 4;  // over each pane: a seam one point wide is taken as a wider handle is
    const Rect h = handle();
    const Rect grab = props.vertical ? Rect{h.x, h.y - aside, h.width, h.height + 2 * aside} : Rect{h.x - aside, h.y, h.width + 2 * aside, h.height};
    return panes().size() == 2 && grab.contains(local);
}

bool SplitView::on_event(EventContext& ctx, const InputEvent& e) {
    const auto* p = std::get_if<PointerEvent>(&e);
    if (!p) return false;
    const Rect me = services().bounds(node());
    const bool over = p->kind != PointerKind::leave && hits_first(ctx.local, me.size());
    if (!dragging_ && over != hover_) {
        hover_ = over;
        services().set(node(), "cursor", over ? Value(props.vertical ? "row-resize" : "col-resize") : Value{});
        services().invalidate_paint(node());
    }
    auto ratio_at = [&](Point at) {
        const float both = (props.vertical ? me.height : me.width) - room();
        return both <= 0 ? props.ratio : static_cast<double>(((props.vertical ? at.y : at.x) - room() / 2) / both);
    };
    switch (p->kind) {
        case PointerKind::down:
            if (!over || (p->type == PointerType::mouse && p->button != MouseButton::left)) return false;
            dragging_ = true;
            from_ = props.ratio;
            services().capture_pointer(node());
            services().focus(node());
            return true;
        case PointerKind::move: {
            if (!dragging_) return false;
            const double asked = ratio_at(ctx.local);
            change(asked);
            const float past = parts::rubber_band(static_cast<float>((asked - props.ratio) * ((props.vertical ? me.height : me.width) - room())), split_rubber);
            if (past != past_) {
                past_ = past;
                services().invalidate_paint(node());
            }
            return true;
        }
        case PointerKind::up:
        case PointerKind::cancel:
            if (!dragging_) return false;
            dragging_ = false;
            past_ = 0;
            services().release_pointer();
            // The drag as one action of the person's (S-12); taken away, the split goes back.
            parts::end_drag(
                *p, from_, props.ratio, [&] { change(from_); },
                [&] {
                    services().performed(node(), "set_value", Value{}.set("value", props.ratio), {{"set_value", Value{}.set("value", from_)}});
                    emit_committed(props.ratio);
                });
            services().invalidate_paint(node());
            return true;
        default:
            return false;
    }
}

ActResult SplitView::to(double ratio, bool exact) {
    const double old = props.ratio;
    if (exact) {
        write_ratio(ratio);
        emit_changed(ratio);
        apply();
        services().invalidate_semantics(node());
    } else {
        change(ratio);
    }
    if (props.ratio != old) emit_committed(props.ratio);
    services().invalidate_paint(node());
    return ActResult::done(Value(props.ratio)).undo_by("set_value", Value{}.set("value", old));
}

ActResult SplitView::set_value(ActContext& ctx, const Value& value) {
    if (!value.is_number()) return ActResult::fail(std::format("set_value takes the first pane's share, 0–1, not {}", value.json()));
    return to(value.as_double(), ctx.restoring);
}

ActResult SplitView::increment(ActContext&) { return to(props.ratio + split_step); }
ActResult SplitView::decrement(ActContext&) { return to(props.ratio - split_step); }

void SplitView::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
    node.value = Value{}.set("ratio", props.ratio);
}

std::vector<spec::SemanticNode> SplitView::virtual_items(std::string_view path) const { return {*virtual_item(path, "handle")}; }

std::optional<spec::SemanticNode> SplitView::virtual_item(std::string_view path, std::string_view key) const {
    if (key != "handle") return std::nullopt;
    spec::SemanticNode n;
    n.id = std::format("{}/handle", path);
    n.role = Role::splitter;
    n.name = props.label.empty() ? std::string("Resize") : std::format("Resize {}", props.label);
    const double lo = std::clamp(props.min, 0.0, 0.5);
    n.value = Value{}.set("value", std::round(props.ratio * 100)).set("min", std::round(lo * 100)).set("max", std::round((1 - lo) * 100));
    if (attached()) {
        const Rect me = services().bounds(node()), h = handle();
        n.bounds = spec::Rect{me.x + h.x, me.y + h.y, h.width, h.height};
    }
    for (const char* a : {"increment", "decrement"}) n.actions.push_back({a, Effect::reversible, {}, {}, {}});
    n.actions.push_back({"set_value", Effect::reversible, {}, {}, {{"value", "f64"}}});
    return n;
}

ActResult SplitView::act_item(ActContext& ctx, std::string_view key, std::string_view action) {
    if (key != "handle") return ActResult::fail(std::format("no item '{}' (handle)", key));
    // The handle's value is a percentage. Taken back (S-12), it is the view's own share, 0–1: its set_value.
    if (action == "set_value" && !ctx.restoring) {
        const Value* v = ctx.args.get("value");
        if (!v || !v->is_number()) return ActResult::fail("set_value takes the first pane's percentage");
        return to(v->as_double() / 100);
    }
    return act(ctx, action);
}

// ── drawer ──

Placement Drawer::placement() const {
    return {props.side == DrawerSide::start ? Placement::Side::left : Placement::Side::right, Placement::Anchor::parent, 0, props.modal, props.modal, true, false};
}

void Drawer::mounted() {
    title_.set_style("heading");
    title_.set_text(props.title);
    was_open_ = props.open;
}

void Drawer::prop_changed(DrawerProp p) {
    if (p == DrawerProp::title) title_.set_text(props.title);
    if (!attached()) return;
    if (p == DrawerProp::open && props.open != was_open_) {
        was_open_ = props.open;
        if (!props.open) emit_closed();
    }
    services().restyle(node());
    services().invalidate_layout(node());
    services().invalidate_semantics(node());
}

void Drawer::style(const Theme&, mlibs::layout::Style& s) const {
    s.display = props.open ? mlibs::layout::Display::flex : mlibs::layout::Display::none;
    s.direction = mlibs::layout::Direction::column;
    s.width = mlibs::layout::pt(static_cast<float>(props.size));
    s.padding = {drawer_head, drawer_pad, drawer_pad, drawer_pad};
    s.row_gap = s.column_gap = 12;
}

Rect Drawer::close_box(Size size) const { return {size.width - drawer_pad + 6 - drawer_close, (drawer_head - drawer_close) / 2, drawer_close, drawer_close}; }

void Drawer::paint(PaintContext& ctx) const {
    const Theme& th = ctx.theme;
    const Rect box{0, 0, ctx.size.width, ctx.size.height};
    parts::shadow(ctx, "lg", box, {});
    ctx.list.fill_rect(box, th.color("surface"));
    // The edge it rises from: a line on its inner side.
    const float edge = props.side == DrawerSide::start ? box.width - 1 : 0;
    ctx.list.fill_rect({edge, 0, 1, box.height}, th.color("border"));
    const Size t = title_.measure(ctx.services, th.color("text"), box.width - 2 * drawer_pad - drawer_close);
    title_.paint(ctx, {drawer_pad, (drawer_head - t.height) / 2 + 4}, th.color("text"));
    parts::cross(ctx, close_box(ctx.size).center() + Point{0, 4}, 11, th.color("text_muted"));
}

// Taken by the hand (B5): it follows toward its edge, past open only a damped way; let go, it closes when a fling
// from there would come to rest past half its width (hanim's glide), else it goes back by its own motion.
bool Drawer::on_event(EventContext& ctx, const InputEvent& e) {
    const auto* p = std::get_if<PointerEvent>(&e);
    if (!p) return false;
    const float toward = props.side == DrawerSide::start ? -1.0f : 1.0f;  // the way it closes
    switch (p->kind) {
        case PointerKind::down:
            // Noted, not taken: a control inside keeps its press until the hand has clearly moved.
            if (!props.open || (p->type == PointerType::mouse && p->button != MouseButton::left)) return false;
            drag_ = Drag{.from = p->position.x, .last = p->position.x, .at = services().now().count()};
            return false;
        case PointerKind::move: {
            if (!drag_) return false;
            if (p->buttons == 0 && p->type == PointerType::mouse) {
                drag_.reset();
                return false;
            }
            const float along = (p->position.x - drag_->from) * toward;
            if (!dragging_) {
                if (std::abs(along) < drawer_slop) return false;
                dragging_ = true;
                services().capture_pointer(node());
            }
            const double now = services().now().count();
            if (now > drag_->at) drag_->velocity = (p->position.x - drag_->last) * toward / (now - drag_->at);
            drag_->last = p->position.x;
            drag_->at = now;
            drag_->along = along >= 0 ? along : -parts::rubber_band(-along, drawer_rubber);
            services().set(node(), "translate_x", Value(static_cast<double>(drag_->along * toward)));
            return true;
        }
        case PointerKind::up:
        case PointerKind::cancel: {
            const std::optional<Drag> drag = std::exchange(drag_, std::nullopt);
            if (!std::exchange(dragging_, false) || !drag) {
                // A press, not a drag: its × closes it.
                const Rect x = close_box(services().bounds(node()).size());
                if (p->kind == PointerKind::up && Rect{x.x - 4, x.y, x.width + 8, x.height + 8}.contains(ctx.local)) {
                    (void)services().perform(node(), "dismiss", {});
                    return true;
                }
                return false;
            }
            services().release_pointer();
            services().set(node(), "translate_x", Value(0.0));
            const double rest = hanim::Glide(drag->along, drag->velocity, {}).destination();
            // Let go past half, it goes; taken away, it comes back (parts::end_drag's rule).
            if (p->kind == PointerKind::up && rest > services().bounds(node()).width / 2) (void)services().perform(node(), "dismiss", {});
            return true;
        }
        default:
            return false;
    }
}

void Drawer::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.title;
}

ActResult Drawer::dismiss(ActContext&) {
    if (!props.open) return ActResult::done();
    write_open(false);
    prop_changed(DrawerProp::open);
    return ActResult::done();
}

}  // namespace omui
