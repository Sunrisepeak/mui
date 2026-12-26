module omui.ui.manipulate;

import std;
import omui.core;
import omui.view;
import mrender.vector;

namespace omui {

namespace {

constexpr float dock_slop = 4;        // the travel after which a press on a head carries it (a finger's: the platform's)
constexpr float dock_middle = 0.25f;  // this far from every side, of the area's size: among its tabs

}  // namespace

void register_dock_area() { register_type(component_type<DockArea>()); }

void DockArea::style(const Theme&, mlibs::layout::Style& s) const {
    s.direction = mlibs::layout::Direction::column;
    s.align_items = mlibs::layout::Align::stretch;
}

// The five places' bounds, faint, and the one the pointer is in filled: half the area for a side, all of it for the
// middle — where what is carried would be.
void DockArea::paint_over(PaintContext& ctx) const {
    if (props.over.empty()) return;
    const float w = ctx.size.width, h = ctx.size.height;
    const Rect middle{w * dock_middle, h * dock_middle, w * (1 - 2 * dock_middle), h * (1 - 2 * dock_middle)};
    mrender::Path bounds;
    bounds.move_to({middle.x, middle.y}).line_to({middle.right(), middle.y}).line_to({middle.right(), middle.bottom()}).line_to({middle.x, middle.bottom()}).close();
    bounds.move_to({0, 0}).line_to({middle.x, middle.y});
    bounds.move_to({w, 0}).line_to({middle.right(), middle.y});
    bounds.move_to({w, h}).line_to({middle.right(), middle.bottom()});
    bounds.move_to({0, h}).line_to({middle.x, middle.bottom()});
    mrender::StrokeStyle thin;
    thin.width = 1;
    ctx.list.stroke_path(bounds, thin, mrender::Paint::solid(ctx.theme.color("border_strong")));
    Rect at{0, 0, w, h};
    if (props.over == "left") at = {0, 0, w / 2, h};
    else if (props.over == "right") at = {w / 2, 0, w / 2, h};
    else if (props.over == "top") at = {0, 0, w, h / 2};
    else if (props.over == "bottom") at = {0, h / 2, w, h / 2};
    const Rect held{at.x + 3, at.y + 3, std::max(0.0f, at.width - 6), std::max(0.0f, at.height - 6)};
    const Color accent = ctx.theme.color("accent");
    ctx.part({.role = "place", .id = "place", .allocation = held}, [&] {
        ctx.list.fill_round_rect(held, CornerRadii::all(6), mrender::Paint::solid(accent.with_alpha(0.16f)));
        ctx.list.stroke_round_rect(held, CornerRadii::all(6), 1.5f, mrender::Paint::solid(accent));
    });
}

bool DockArea::on_event(EventContext& ctx, const InputEvent& e) {
    if (const auto* k = std::get_if<KeyEvent>(&e)) return carry_key(*k);
    const auto* p = std::get_if<PointerEvent>(&e);
    if (!p) return false;
    if (p->kind == PointerKind::down) {
        let_go();
        if (!props.over.empty()) show(node(), {});  // left from a drag whose area went while it was carried
        if ((p->type == PointerType::mouse && p->button != MouseButton::left) || ctx.local.y < 0 || ctx.local.y >= static_cast<float>(props.handle)) return false;
        carried_ = Carried{.from = services().path(services().hit_test(p->position)), .at = p->position, .over = {}, .side = {}, .going = false};
        return true;  // its head is no text to select
    }
    if (!carried_) return false;
    if (p->kind == PointerKind::cancel) {
        let_go();
        return true;
    }
    if (p->kind == PointerKind::move) {
        if (carried_->left) return true;
        const float slop = p->type == PointerType::touch ? platform_conventions().touch_slop : dock_slop;
        if (!carried_->going) {
            if (std::hypot(p->position.x - carried_->at.x, p->position.y - carried_->at.y) <= slop) return false;
            carried_->going = true;
            services().capture_pointer(node());
            services().focus(node());  // Escape comes here
        }
        aim(p->position);
        return true;
    }
    if (p->kind != PointerKind::up) return false;
    const Carried was = *carried_;
    const std::string onto = was.over ? std::string(services().get(was.over, "dock_id").as_string()) : std::string();
    let_go();
    if (!was.going) return false;  // a press: what a press does
    if (!was.side.empty()) (void)services().perform(node(), "dock", Value{}.set("from", was.from).set("onto", onto).set("side", was.side));
    return true;
}

bool DockArea::carry_key(const KeyEvent& k) {
    if (k.kind != KeyKind::down) return false;
    if (carried_ && carried_->going && k.key == Key::escape) {
        // Given up: nothing is said; a pointer's release that follows is no press.
        if (carried_->over) show(carried_->over, {});
        carried_->over = {}, carried_->side.clear();
        carried_->left = true;
        if (carried_->keys) carried_.reset();
        return true;
    }
    const bool arrow = k.key == Key::left || k.key == Key::right || k.key == Key::up || k.key == Key::down;
    if (arrow && (k.mods == (Modifier::ctrl | Modifier::shift) || k.mods == (Modifier::meta | Modifier::shift))) {
        if (!carried_) {
            const std::string from = in_head();
            if (from.empty()) return false;
            carried_ = Carried{.from = from, .at = {}, .over = node(), .side = {}, .going = true, .keys = true};
        }
        if (carried_->keys) step(k.key);
        return true;
    }
    if (!carried_ || !carried_->keys) return false;
    if (k.key == Key::enter && k.mods.bits == 0) {
        const Carried was = *carried_;
        const std::string onto = was.over ? std::string(services().get(was.over, "dock_id").as_string()) : std::string();
        let_go();
        if (!was.side.empty()) (void)services().perform(node(), "dock", Value{}.set("from", was.from).set("onto", onto).set("side", was.side));
        return true;
    }
    if (k.key != Key::shift && k.key != Key::control && k.key != Key::meta) let_go();  // gone on to something else
    return false;
}

std::string DockArea::in_head() const {
    if (services().state(node()).focused) return services().path(node());
    const Rect area = services().bounds(node());
    std::vector<NodeId> within = services().children(node());
    while (!within.empty()) {
        const NodeId each = within.back();
        within.pop_back();
        if (services().state(each).focused)
            return services().bounds(each).y - area.y < static_cast<float>(props.handle) ? services().path(each) : std::string();
        std::ranges::copy(services().children(each), std::back_inserter(within));
    }
    return {};
}

void DockArea::step(Key way) {
    const std::string towards = way == Key::left ? "left" : way == Key::right ? "right" : way == Key::up ? "top" : "bottom";
    const std::string from_side = way == Key::left ? "right" : way == Key::right ? "left" : way == Key::up ? "bottom" : "top";
    // The places of one area along the way, in the order a pointer carried that way meets them: this one has only the
    // side that way, and only where it holds several (a tab to a side of its own group).
    const NodeId over = carried_->over;
    std::string side = carried_->side;
    NodeId next = over;
    if (over != node() && side == from_side) side = "tab";
    else if (over != node() && side != towards) side = towards;  // from its tabs, or across the way: that side of it
    else if (over == node() && props.several && side != towards) side = towards;
    else {
        // The nearest area that way (this one among them: back to where it is).
        NodeId top = node();
        while (services().parent(top)) top = services().parent(top);
        const Rect here = services().bounds(over);
        std::vector<NodeId> within{top};
        NodeId best;
        float nearest = std::numeric_limits<float>::infinity();
        while (!within.empty()) {
            const NodeId each = within.back();
            within.pop_back();
            std::ranges::copy(services().children(each), std::back_inserter(within));
            if (each == over || services().get(each, "dock_id").as_string().empty()) continue;
            const Rect there = services().bounds(each);
            const float x = there.center().x - here.center().x, y = there.center().y - here.center().y;
            const float ahead = way == Key::left ? -x : way == Key::right ? x : way == Key::up ? -y : y;
            const float aside = way == Key::left || way == Key::right ? std::abs(y) : std::abs(x);
            if (ahead > 1 && ahead + 2 * aside < nearest) nearest = ahead + 2 * aside, best = each;
        }
        if (!best) return;
        next = best;
        side = best == node() ? std::string() : from_side;
    }
    if (carried_->over && carried_->over != next) show(carried_->over, {});
    carried_->over = next, carried_->side = side;
    show(next, side);
}

void DockArea::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.description.empty()) node.description = "Ctrl+Shift+arrows carry it to a side of another area or among its tabs; Enter lets it go there, Escape gives up";
}

void DockArea::aim(Point at) {
    NodeId found;
    for (NodeId each = services().hit_test(at); each; each = services().parent(each))
        if (!services().get(each, "dock_id").as_string().empty()) {
            found = each;
            break;
        }
    std::string side;
    if (found) {
        const Rect r = services().bounds(found);
        const float head = static_cast<float>(services().get(found, "handle").as_double());
        const float x = (at.x - r.x) / std::max(1.0f, r.width), y = (at.y - r.y) / std::max(1.0f, r.height);
        const float nearest = std::min({x, 1 - x, y, 1 - y});
        side = at.y - r.y < head || nearest > dock_middle ? "tab" : nearest == x ? "left" : nearest == 1 - x ? "right" : nearest == y ? "top" : "bottom";
        if (found == node() && (!props.several || side == "tab")) side.clear();  // it is there already
    }
    if (carried_->over && carried_->over != found) show(carried_->over, {});
    carried_->over = found, carried_->side = side;
    if (found) show(found, side);
}

void DockArea::show(NodeId area, const std::string& side) {
    services().set(area, "over", Value(side));
    services().invalidate_paint(area);
}

void DockArea::let_go() {
    if (!carried_) return;
    if (carried_->over) show(carried_->over, {});
    if (carried_->going && !carried_->keys) services().release_pointer();
    carried_.reset();
}

ActResult DockArea::dock(ActContext&, const DockArgs& args) {
    const std::string from(args.from.as_string()), onto(args.onto.as_string()), side(args.side.as_string());
    if (onto.empty()) return ActResult::fail("`onto` names no area");
    if (side != "tab" && side != "left" && side != "right" && side != "top" && side != "bottom") return ActResult::fail("`side` is tab, left, right, top or bottom");
    emit_docked(from, onto, side);
    return ActResult::done();
}

}  // namespace omui
