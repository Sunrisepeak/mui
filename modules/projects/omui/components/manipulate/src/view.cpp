module omui.ui.manipulate;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;

namespace omui {

namespace mp = manipulate;

namespace {

[[nodiscard]] Rect rect_of(const mp::Box& box) { return {static_cast<float>(box.x), static_cast<float>(box.y), static_cast<float>(box.width), static_cast<float>(box.height)}; }

[[nodiscard]] std::optional<double> number_of(const Value* value) {
    if (!value || !value->is_number() || !std::isfinite(value->as_double())) return std::nullopt;
    return value->as_double();
}

// The ids a list of strings holds.
[[nodiscard]] std::vector<std::string> ids_of(const Value& value) {
    std::vector<std::string> out;
    if (const Value::List* list = value.list())
        for (const Value& one : *list) out.emplace_back(one.as_string());
    return out;
}

[[nodiscard]] Value ids_value(std::span<const std::string> ids) {
    Value::List list;
    for (const std::string& id : ids) list.emplace_back(id);
    return Value(std::move(list));
}

constexpr std::array<float, 2> dashes{4, 3};

}  // namespace

// ── Reading and what is drawn ───────────────────────────────────────────

void Manipulator::mounted() { read(); }

void Manipulator::prop_changed(ManipulatorProp p) {
    if (p == ManipulatorProp::items) read();
    changed();
}

void Manipulator::read() {
    problem_.clear();
    gesture_ = {};
    if (auto items = mp::read_items(props.items)) items_ = std::move(*items);
    else items_.clear(), problem_ = std::move(items.error());
}

void Manipulator::changed() {
    if (!attached()) return;
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

Size Manipulator::measure(MeasureContext&, std::optional<float> width, std::optional<float> height, mlibs::layout::Available across, mlibs::layout::Available along) {
    // It lies over what it edits and holds nothing open: as small as it is let, some size where nothing says one.
    const auto sized = [](std::optional<float> given, mlibs::layout::Available room, float usual) {
        return given.value_or(room.is_definite() ? std::min(room.value, usual) : room.kind == mlibs::layout::Available::Kind::min_content ? 0.0f : usual);
    };
    drawn_ = {sized(width, across, 480), sized(height, along, 320)};
    return drawn_;
}

Manipulator::Mapping Manipulator::mapping() const noexcept {
    const auto width = number_of(props.fit.get("width")), height = number_of(props.fit.get("height"));
    if (!width || !height || *width <= 0 || *height <= 0 || drawn_.width <= 0 || drawn_.height <= 0) return {};
    // Looked at nearer or from further: a point of it at the node's middle.
    const auto nearer = number_of(props.fit.get("scale")), x = number_of(props.fit.get("x")), y = number_of(props.fit.get("y"));
    if (nearer && x && y && *nearer > 0) return {*nearer, drawn_.width / 2 - *x * *nearer, drawn_.height / 2 - *y * *nearer};
    const double margin = number_of(props.fit.get("margin")).value_or(0);
    const double scale = std::min(std::max(1.0, drawn_.width - 2 * margin) / *width, std::max(1.0, drawn_.height - 2 * margin) / *height);
    return {scale, (drawn_.width - *width * scale) / 2, (drawn_.height - *height * scale) / 2};
}

Rect Manipulator::drawn_rect(const mp::Box& box) const noexcept {
    const Mapping m = mapping();
    return rect_of({box.x * m.scale + m.x, box.y * m.scale + m.y, box.width * m.scale, box.height * m.scale});
}

mp::Vec Manipulator::units_of(Point point) const noexcept {
    const Mapping m = mapping();
    return {(point.x - m.x) / m.scale, (point.y - m.y) / m.scale};
}

const mp::Item* Manipulator::find(std::string_view id) const noexcept {
    const auto at = std::ranges::find(items_, id, &mp::Item::id);
    return at == items_.end() ? nullptr : &*at;
}

std::optional<mp::Box> Manipulator::frame() const {
    const Value& value = props.frame;
    const auto x = number_of(value.get("x")), y = number_of(value.get("y")), width = number_of(value.get("width")), height = number_of(value.get("height"));
    if (!x || !y || !width || !height) return std::nullopt;
    return mp::Box{*x, *y, *width, *height};
}

std::vector<mp::Line> Manipulator::user_guides() const {
    std::vector<mp::Line> out;
    if (const Value::List* list = props.guides.list())
        for (const Value& one : *list) {
            const auto at = number_of(one.get("at"));
            const std::string_view axis = one.get("axis") ? one.get("axis")->as_string() : std::string_view{};
            if (at && (axis == "x" || axis == "y")) out.push_back({axis == "x" ? mp::Axis::x : mp::Axis::y, *at, 0, 0, "guide"});
        }
    return out;
}

std::vector<std::string> Manipulator::chosen() const {
    std::vector<std::string> out;
    for (const mp::Item& item : items_)
        if (std::ranges::contains(props.selected, item.id)) out.push_back(item.id);
    return out;
}

std::vector<mp::Item> Manipulator::chosen_items() const {
    std::vector<mp::Item> out;
    for (const mp::Item& item : shown())
        if (std::ranges::contains(props.selected, item.id)) out.push_back(item);
    return out;
}

std::optional<Point> Manipulator::handle_at(mp::Handle handle) const {
    const auto picked = chosen_items();
    if (picked.empty()) return std::nullopt;
    if (handle != mp::Handle::move && (picked.size() != 1 || picked.front().locked || !props.handles)) return std::nullopt;
    const mp::Vec at = mp::handle_point(mp::union_of(picked), handle);
    const Mapping m = mapping();
    return Point{static_cast<float>(at.x * m.scale + m.x), static_cast<float>(at.y * m.scale + m.y)};
}

void Manipulator::choose(std::vector<std::string> ids) {
    // Only boxes there are, once, in their order.
    std::vector<std::string> kept;
    for (const mp::Item& item : items_)
        if (std::ranges::contains(ids, item.id)) kept.push_back(item.id);
    if (kept == props.selected) return;
    write_selected(std::move(kept));
    changed();
}

mp::Targets Manipulator::targets_without(std::span<const std::string> moving) const {
    std::vector<mp::Item> others;
    for (const mp::Item& item : items_)
        if (!std::ranges::contains(moving, item.id)) others.push_back(item);
    const auto box = frame();
    const std::vector<mp::Line> guides = user_guides();
    return mp::Targets::of(others, box ? &*box : nullptr, guides, props.grid_x, props.grid_y);
}

// ── The picture ─────────────────────────────────────────────────────────

void Manipulator::paint(PaintContext& ctx) const {
    drawn_ = ctx.size;
    const Theme& theme = ctx.theme;
    auto& out = ctx.list;
    const Color accent = theme.color("accent"), faint = theme.color("border_strong").with_alpha(0.55f), muted = theme.color("text_muted"), guide_ink = theme.color("danger");
    const mrender::StrokeStyle thin{.width = 1}, dashed{.width = 1, .dashes = dashes};
    const Rect whole{0, 0, ctx.size.width, ctx.size.height};
    const auto& boxes = shown();
    const bool unlocked = !props.disabled;
    const Mapping m = mapping();
    // The frame, where outlines are shown or a hand is at work and it is met.
    if (const auto box = frame(); box && (props.outlines || gesture_.active))
        ctx.part({.role = "frame", .allocation = drawn_rect(*box)}, [&] {
            mrender::Path path;
            const Rect r = drawn_rect(*box);
            path.move_to({r.x, r.y}).line_to({r.right(), r.y}).line_to({r.right(), r.bottom()}).line_to({r.x, r.bottom()}).close();
            out.stroke_path(path, dashed, mrender::Paint::solid(muted.with_alpha(0.8f)));
        });
    // The outlines: a faint one on each box, a strong one on the chosen, a locked one dashed.
    for (const mp::Item& item : boxes) {
        const bool picked = std::ranges::contains(props.selected, item.id), pointed = hovered_ && *hovered_ == item.id;
        if (!props.outlines && !picked && !pointed) continue;
        const Rect r = drawn_rect(item.box);
        ctx.part({.role = "outline", .id = item.id, .allocation = r}, [&] {
            mrender::Path path;
            path.move_to({r.x, r.y}).line_to({r.right(), r.y}).line_to({r.right(), r.bottom()}).line_to({r.x, r.bottom()}).close();
            const Color ink = picked ? accent : pointed ? accent.with_alpha(0.7f) : faint;
            mrender::StrokeStyle style = item.locked ? dashed : thin;
            style.width = picked ? 1.5f : 1.0f;
            out.stroke_path(path, style, mrender::Paint::solid(ink.with_alpha(props.disabled ? 0.5f : ink.a)));
        });
    }
    // The choice: its union when several, the handles when one.
    const auto picked = chosen_items();
    if (!picked.empty() && !(gesture_.active && gesture_.what == What::marquee)) {
        const Rect r = drawn_rect(mp::union_of(picked));
        if (picked.size() > 1)
            ctx.part({.role = "selection", .allocation = r}, [&] {
                mrender::Path path;
                path.move_to({r.x, r.y}).line_to({r.right(), r.y}).line_to({r.right(), r.bottom()}).line_to({r.x, r.bottom()}).close();
                out.stroke_path(path, thin, mrender::Paint::solid(accent));
            });
        if (unlocked && props.handles && picked.size() == 1 && !picked.front().locked)
            for (const mp::Handle handle : mp::edge_handles) {
                const mp::Vec at = mp::handle_point(picked.front().box, handle);
                const Rect square{static_cast<float>(at.x * m.scale + m.x) - handle_size / 2, static_cast<float>(at.y * m.scale + m.y) - handle_size / 2, handle_size, handle_size};
                ctx.part({.role = "handle", .id = std::string(mp::name(handle)), .allocation = square}, [&] {
                    out.fill_rect(square, theme.color("surface"));
                    out.stroke_round_rect(square, CornerRadii::all(1), 1.5f, mrender::Paint::solid(accent));
                });
            }
    }
    // Guides: the ones given, across the node; the ones a snap meets, between the boxes.
    for (const mp::Line& line : user_guides())
        ctx.part({.role = "guide", .allocation = whole}, [&] {
            const float at = static_cast<float>(line.at * m.scale + (line.axis == mp::Axis::x ? m.x : m.y));
            out.fill_rect(line.axis == mp::Axis::x ? Rect{at, 0, 1, whole.height} : Rect{0, at, whole.width, 1}, guide_ink.with_alpha(0.5f));
        });
    for (const mp::Guide& guide : gesture_.guides)
        ctx.part({.role = "guide", .allocation = whole}, [&] {
            const auto clamp = [](double value, double low, double high) { return static_cast<float>(std::clamp(value, low, high)); };
            const bool across = guide.axis == mp::Axis::x;
            const float at = static_cast<float>(guide.at * m.scale + (across ? m.x : m.y));
            const double along = across ? m.y : m.x;
            if (across) {
                const float from = clamp(guide.from * m.scale + along, 0, whole.height), to = clamp(guide.to * m.scale + along, 0, whole.height);
                out.fill_rect({at, from, 1, to - from}, guide_ink);
            } else {
                const float from = clamp(guide.from * m.scale + along, 0, whole.width), to = clamp(guide.to * m.scale + along, 0, whole.width);
                out.fill_rect({from, at, to - from, 1}, guide_ink);
            }
        });
    if (gesture_.active && gesture_.what == What::marquee) {
        const Rect r = drawn_rect(gesture_.marquee);
        ctx.part({.role = "marquee", .allocation = r}, [&] {
            out.fill_rect(r, accent.with_alpha(0.12f));
            out.stroke_round_rect(r, CornerRadii::all(0), 1, mrender::Paint::solid(accent));
        });
    }
    if (!problem_.empty()) parts::caption(ctx, problem_, {8, 8}, theme.color("danger"));
}

// ── Pointer and keys ────────────────────────────────────────────────────

std::optional<mp::Handle> Manipulator::handle_hit(Point at) const {
    for (const mp::Handle handle : mp::edge_handles)
        if (const auto where = handle_at(handle); where && std::abs(where->x - at.x) <= handle_size / 2 + hit_slack && std::abs(where->y - at.y) <= handle_size / 2 + hit_slack) return handle;
    return std::nullopt;
}

const mp::Item* Manipulator::body_hit(Point at) const {
    for (auto item = items_.rbegin(); item != items_.rend(); ++item) {  // the last is on top
        const Rect r = drawn_rect(item->box);
        if (at.x >= r.x - hit_slack && at.x <= r.right() + hit_slack && at.y >= r.y - hit_slack && at.y <= r.bottom() + hit_slack) return &*item;
    }
    return nullptr;
}

void Manipulator::begin(mp::Handle handle, Point at, std::vector<std::string> ids, std::string what) {
    gesture_ = {};
    gesture_.active = true;
    gesture_.handle = handle;
    gesture_.from = at;
    gesture_.what = what == "resize" ? What::resize : what == "marquee" ? What::marquee : What::move;
    gesture_.original = gesture_.preview = items_;
    gesture_.moving = ids;
    if (gesture_.what != What::marquee) {
        std::vector<mp::Box> boxes;
        for (const mp::Item& item : items_)
            if (std::ranges::contains(ids, item.id)) boxes.push_back(item.box);
        gesture_.start = mp::union_of(boxes);
        gesture_.targets = targets_without(ids);
    }
    services().capture_pointer(node());
    if (attached()) emit_grab(ids, what);
}

void Manipulator::drag_to(Point at, Modifiers mods) {
    gesture_.moved = gesture_.moved || std::hypot(at.x - gesture_.from.x, at.y - gesture_.from.y) >= 1;
    // In the boxes' units: the pointer's travel, and how near a line comes before a box meets it.
    const double scale = mapping().scale, near = props.snap_distance / scale;
    const mp::Vec delta{(at.x - gesture_.from.x) / scale, (at.y - gesture_.from.y) / scale};
    const bool free = !props.snap || mods.has(primary_modifier());
    if (gesture_.what == What::marquee) {
        gesture_.marquee = mp::between(units_of(gesture_.from), units_of(at));
        std::vector<mp::Item> pickable;
        for (const mp::Item& item : items_)
            if (!item.locked) pickable.push_back(item);
        std::vector<std::string> taken = gesture_.kept;
        for (const std::string& id : mp::inside(pickable, gesture_.marquee, props.marquee == ManipulatorMarquee::contain ? mp::Marquee::contain : mp::Marquee::touch))
            if (!std::ranges::contains(taken, id)) taken.push_back(id);
        gesture_.taken = taken;
        choose(std::move(taken));
        changed();
        return;
    }
    mp::Snapped snapped;
    if (gesture_.what == What::move) {
        mp::Vec moved = delta;
        if (mods.has(Modifier::shift)) (std::abs(moved.x) >= std::abs(moved.y) ? moved.y : moved.x) = 0;  // along one axis
        const mp::Box proposed{gesture_.start.x + moved.x, gesture_.start.y + moved.y, gesture_.start.width, gesture_.start.height};
        snapped = free ? mp::Snapped{proposed, {}, false, false} : mp::snap_move(proposed, gesture_.targets, near);
        const mp::Vec by{snapped.box.x - gesture_.start.x, snapped.box.y - gesture_.start.y};
        for (mp::Item& item : gesture_.preview)
            if (std::ranges::contains(gesture_.moving, item.id))
                if (const mp::Item* was = &*std::ranges::find(gesture_.original, item.id, &mp::Item::id); !was->locked) item.box = {was->box.x + by.x, was->box.y + by.y, was->box.width, was->box.height};
    } else {
        const mp::ResizeOptions options{.keep_ratio = mods.has(Modifier::shift), .from_centre = mods.has(Modifier::alt), .min_width = props.min_size, .min_height = props.min_size};
        const mp::Box raw = mp::resize(gesture_.start, gesture_.handle, delta, options);
        snapped = free || options.keep_ratio || options.from_centre ? mp::Snapped{raw, {}, false, false} : mp::snap_resize(raw, gesture_.handle, gesture_.targets, near);
        for (mp::Item& item : gesture_.preview)
            if (std::ranges::contains(gesture_.moving, item.id)) item.box = snapped.box;
    }
    gesture_.guides = std::move(snapped.guides);
    if (attached()) {
        std::vector<mp::Change> changes;
        for (std::size_t index = 0; index < gesture_.preview.size(); ++index)
            if (!(gesture_.preview[index].box == gesture_.original[index].box)) changes.push_back({gesture_.preview[index].id, gesture_.preview[index].box});
        emit_changing(mp::write_changes(changes), gesture_.what == What::move ? "move" : "resize");
    }
    changed();
}

void Manipulator::finish(bool commit) {
    Gesture done = std::exchange(gesture_, {});
    services().release_pointer();
    std::string what = done.what == What::move ? "move" : done.what == What::resize ? "resize" : "marquee";
    bool cancelled = !commit;
    if (done.what == What::marquee) {
        if (!commit) choose(done.kept);  // Escape puts the choice back
    } else if (commit && done.moved) {
        std::vector<mp::Change> changes;
        for (std::size_t index = 0; index < done.preview.size(); ++index)
            if (!(done.preview[index].box == done.original[index].box)) changes.push_back({done.preview[index].id, done.preview[index].box});
        // The gesture's edit made as the person's action: one entry of the history, as a key's or an agent's is.
        if (!changes.empty()) cancelled = !services().perform(node(), "transform", Value{}.set("items", mp::write_changes(changes)).set("what", what));
    }
    if (attached()) emit_released(cancelled, what);
    changed();
}

bool Manipulator::on_event(EventContext& ctx, const InputEvent& e) {
    if (props.disabled) return false;
    if (const auto* key = std::get_if<KeyEvent>(&e); key && key->kind == KeyKind::down) {
        if (key->key == omui::Key::escape && gesture_.active) {
            finish(false);
            ctx.handled = true;
            return true;
        }
        const bool plain = parts::plain(*key);
        if (key->key == omui::Key::tab && plain) {
            if (!step(key->mods.has(Modifier::shift) ? -1 : 1).ok) return false;  // past the end: the page's order goes on
            chosen_by(ctx.actor);
            ctx.handled = true;
            return true;
        }
        if (!plain) return false;
        const double amount = key->mods.has(Modifier::shift) ? 10 : 1;
        double dx = 0, dy = 0;
        const auto way = parts::arrow_direction(key->key);
        if (!way) return false;
        dx = way->x * (props.grid_x > 0 ? props.grid_x : 1) * amount;
        dy = way->y * (props.grid_y > 0 ? props.grid_y : 1) * amount;
        if (chosen().empty()) return false;
        (void)services().perform(node(), "move_by", Value{}.set("dx", dx).set("dy", dy).set("ids", Value(Value::List{})));  // as the person: into the history
        ctx.handled = true;
        return true;
    }
    const auto* pointer = std::get_if<PointerEvent>(&e);
    if (!pointer) return false;
    const Point at = ctx.local;
    if (pointer->kind == PointerKind::down && pointer->button == MouseButton::left) {
        services().focus(node());
        if (pointer->clicks == 2 && !gesture_.active) {
            const mp::Item* const there = body_hit(at);
            emit_opened(there ? there->id : std::string());
            ctx.handled = true;
            return true;
        }
        const bool add = pointer->mods.has(Modifier::shift);
        if (const auto handle = handle_hit(at)) {
            begin(*handle, at, chosen(), "resize");
        } else if (const mp::Item* hit = body_hit(at)) {
            std::vector<std::string> now = chosen();
            const bool inside = std::ranges::contains(now, hit->id);
            if (add && inside) {
                std::erase(now, hit->id);  // shift on a chosen box takes it out
                choose(now);
                emit_grab(chosen(), "choose");
            } else {
                if (add) now.push_back(hit->id);
                else if (!inside) now = {hit->id};
                choose(now);
                std::vector<std::string> moving = chosen();
                std::erase_if(moving, [&](const std::string& id) { return find(id)->locked; });
                if (!moving.empty()) begin(mp::Handle::move, at, std::move(moving), "move");
                else {
                    emit_grab(chosen(), "choose");
                    if (props.marquee == ManipulatorMarquee::none) return changed(), false;
                }
            }
        } else if (props.marquee == ManipulatorMarquee::none) {
            choose({});
            emit_grab({}, "choose");
            return changed(), false;
        } else {
            std::vector<std::string> kept = add ? chosen() : std::vector<std::string>{};
            if (!add) choose({});
            begin(mp::Handle::move, at, {}, "marquee");
            gesture_.kept = std::move(kept);
            gesture_.marquee = mp::between(units_of(at), units_of(at));
        }
        changed();
        ctx.handled = true;
        return true;
    }
    if (pointer->kind == PointerKind::move) {
        if (gesture_.active) {
            drag_to(at, pointer->mods);
            ctx.handled = true;
            return true;
        }
        const mp::Item* over = body_hit(at);
        const std::optional<std::string> now = over ? std::optional<std::string>(over->id) : std::nullopt;
        if (now != hovered_) hovered_ = now, ctx.repaint();
        return false;
    }
    if ((pointer->kind == PointerKind::up || pointer->kind == PointerKind::cancel) && gesture_.active) {
        finish(pointer->kind == PointerKind::up);
        ctx.handled = true;
        return true;
    }
    return false;
}

// ── What a reader is told ───────────────────────────────────────────────

void Manipulator::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
    const std::vector<std::string> picked = chosen();
    node.description = !problem_.empty() ? problem_ : std::format("{} {}, {} chosen", items_.size(), items_.size() == 1 ? "box" : "boxes", picked.size());
    node.value = Value{}.set("items", mp::write_items(items_)).set("selected", ids_value(picked));
    if (props.disabled) node.states.set(State::disabled, true);
}

std::vector<std::string> Manipulator::held_items() const {
    return gesture_.active && gesture_.what != What::marquee ? gesture_.moving : std::vector<std::string>{};
}

std::optional<spec::SemanticNode> Manipulator::virtual_item(std::string_view path, std::string_view key) const {
    const mp::Item* item = find(key);
    if (!item) return std::nullopt;
    spec::SemanticNode node;
    node.id = std::format("{}/{}", path, key);
    node.role = Role::group;
    node.name = item->name.empty() ? item->id : item->name;
    node.description = std::format("x {}, y {}, {} by {}{}", item->box.x, item->box.y, item->box.width, item->box.height, item->locked ? ", locked" : "");
    node.value = Value{}.set("x", item->box.x).set("y", item->box.y).set("width", item->box.width).set("height", item->box.height);
    node.states.set(State::selected, std::ranges::contains(props.selected, item->id));
    if (item->locked || props.disabled) node.states.set(State::disabled, true);
    if (attached()) node.bounds = parts::in_window(services().bounds(this->node()), drawn_rect(item->box));
    node.actions.push_back({"select", Effect::reversible, {}, {}, {}});
    if (!item->locked && !props.disabled) {
        node.actions.push_back({"nudge", Effect::reversible, {}, {}, {{"dx", "f64"}, {"dy", "f64"}}});
        node.actions.push_back({"move_to", Effect::reversible, {}, {}, {{"x", "f64"}, {"y", "f64"}}});
        node.actions.push_back({"set_bounds", Effect::reversible, {}, {}, {{"x", "f64"}, {"y", "f64"}, {"width", "f64"}, {"height", "f64"}}});
    }
    return node;
}

std::vector<spec::SemanticNode> Manipulator::virtual_items(std::string_view path) const {
    std::vector<spec::SemanticNode> out;
    for (const mp::Item& item : items_) out.push_back(*virtual_item(path, item.id));
    return out;
}

ActResult Manipulator::act_item(ActContext& ctx, std::string_view key, std::string_view action) {
    const mp::Item* item = find(key);
    if (!item) return ActResult::fail(std::format("there is no box `{}`", key));
    if (action == "select") return select(ctx, {.add = Value(false), .ids = Value(Value::List{Value(std::string(key))})});
    const auto number = [&](std::string_view name, double fallback) { return number_of(ctx.args.get(name)).value_or(fallback); };
    mp::Box to = item->box;
    if (action == "nudge") to.x += number("dx", 0), to.y += number("dy", 0);
    else if (action == "move_to") to.x = number("x", to.x), to.y = number("y", to.y);
    else if (action == "set_bounds") to = {number("x", to.x), number("y", to.y), number("width", to.width), number("height", to.height)};
    else return ActResult::fail(std::format("`{}` is no action of a box (select, nudge, move_to, set_bounds)", action));
    const mp::Box before = item->box;
    ActResult made = apply(action == "set_bounds" ? "set_bounds" : "move", {{std::string(key), to}});
    // The inverse of an item's action is an action of the same item (S-12).
    if (made.ok)
        for (Inverse& inverse : made.undo)
            inverse = {"set_bounds", Value{}.set("x", before.x).set("y", before.y).set("width", before.width).set("height", before.height)};
    return made;
}

// ── The edits ───────────────────────────────────────────────────────────

ActResult Manipulator::apply(std::string what, std::vector<mp::Change> changes) {
    if (props.disabled) return ActResult::fail("the manipulator is disabled: it shows boxes and takes no edit");
    std::vector<mp::Item> after = items_;
    std::vector<mp::Change> made, undo;
    for (const mp::Change& change : changes) {
        const auto at = std::ranges::find(after, change.id, &mp::Item::id);
        if (at == after.end()) return ActResult::fail(std::format("there is no box `{}`", change.id));
        if (at->locked) return ActResult::fail(std::format("box `{}` is locked: unlock it (`locked`: false in `items`) to edit it", change.id));
        if (!std::isfinite(change.box.x) || !std::isfinite(change.box.y) || !(change.box.width >= 0) || !(change.box.height >= 0) || !std::isfinite(change.box.width) || !std::isfinite(change.box.height))
            return ActResult::fail(std::format("box `{}` takes finite numbers and a size that is not negative", change.id));
        if (at->box == change.box) continue;
        undo.push_back({at->id, at->box});
        at->box = change.box;
        made.push_back({at->id, at->box});
    }
    if (made.empty()) return ActResult::done(Value(Value::List{}));
    items_ = std::move(after);
    problem_.clear();
    write_items(mp::write_items(items_));
    if (attached()) emit_edited(mp::write_changes(made), props.items, what);
    changed();
    Value ids;
    Value::List list;
    for (const mp::Change& change : made) list.emplace_back(change.id);
    return ActResult::done(Value(std::move(list))).undo_by("transform", Value{}.set("items", mp::write_changes(undo)).set("what", "revert"));
}

ActResult Manipulator::transform(ActContext&, const TransformArgs& args) {
    const Value::List* list = args.items.list();
    if (!list) return ActResult::fail("`transform` takes the boxes' new places: {\"items\": [{\"id\": \"a\", \"x\": 10, \"y\": 20}], \"what\": \"move\"}");
    std::vector<mp::Change> changes;
    for (const Value& one : *list) {
        const std::string id(one.get("id") ? one.get("id")->as_string() : std::string_view{});
        const mp::Item* item = find(id);
        if (!item) return ActResult::fail(std::format("there is no box `{}`: the boxes are {}", id, [&] {
            std::string names;
            for (const mp::Item& known : items_) names += (names.empty() ? "" : ", ") + known.id;
            return names.empty() ? std::string("none") : names;
        }()));
        mp::Box box = item->box;
        box.x = number_of(one.get("x")).value_or(box.x), box.y = number_of(one.get("y")).value_or(box.y);
        box.width = number_of(one.get("width")).value_or(box.width), box.height = number_of(one.get("height")).value_or(box.height);
        changes.push_back({id, box});
    }
    return apply(args.what.as_string().empty() ? "transform" : std::string(args.what.as_string()), std::move(changes));
}

ActResult Manipulator::move_by(ActContext&, const MoveByArgs& args) {
    std::vector<std::string> ids = ids_of(args.ids);
    if (ids.empty()) ids = chosen();
    if (ids.empty()) return ActResult::fail("nothing is chosen to move: `select` boxes, or name them in `ids`");
    std::vector<mp::Change> changes;
    const double dx = number_of(&args.dx).value_or(0), dy = number_of(&args.dy).value_or(0);
    for (const std::string& id : ids) {
        const mp::Item* item = find(id);
        if (!item) return ActResult::fail(std::format("there is no box `{}`", id));
        if (item->locked) continue;
        changes.push_back({id, {item->box.x + dx, item->box.y + dy, item->box.width, item->box.height}});
    }
    if (changes.empty()) return ActResult::fail("every box named is locked: unlock one to move it");
    return apply("move", std::move(changes));
}

ActResult Manipulator::set_bounds(ActContext&, const SetBoundsArgs& args) {
    const mp::Item* item = find(args.id.as_string());
    if (!item) return ActResult::fail(std::format("there is no box `{}`", args.id.as_string()));
    return apply("set_bounds", {{item->id, {number_of(&args.x).value_or(item->box.x), number_of(&args.y).value_or(item->box.y), number_of(&args.width).value_or(item->box.width),
                                            number_of(&args.height).value_or(item->box.height)}}});
}

ActResult Manipulator::resize(ActContext&, const ResizeArgs& args) {
    const std::vector<std::string> picked = chosen();
    if (picked.size() != 1) return ActResult::fail(std::format("`resize` takes one chosen box ({} are chosen): `select` one", picked.size()));
    const auto handle = mp::parse_handle(args.handle.as_string());
    if (!handle || *handle == mp::Handle::move) return ActResult::fail(std::format("`{}` is no handle: top_left, top, top_right, right, bottom_right, bottom, bottom_left, left", args.handle.as_string()));
    const mp::Item* item = find(picked.front());
    const mp::ResizeOptions options{.keep_ratio = args.keep_ratio.as_bool(false), .from_centre = args.from_centre.as_bool(false), .min_width = props.min_size, .min_height = props.min_size};
    return apply("resize", {{item->id, mp::resize(item->box, *handle, {number_of(&args.dx).value_or(0), number_of(&args.dy).value_or(0)}, options)}});
}

ActResult Manipulator::align(ActContext&, const AlignArgs& args) {
    const auto edge = mp::parse_align(args.edge.as_string());
    if (!edge) return ActResult::fail(std::format("`{}` is no edge: left, centre_x, right, top, centre_y, bottom", args.edge.as_string()));
    const std::vector<mp::Item> picked = chosen_items();
    if (picked.empty()) return ActResult::fail("nothing is chosen to align: `select` boxes first");
    std::string to(args.to.as_string());
    if (to == "auto" || to.empty()) to = picked.size() >= 2 ? "selection" : "frame";
    if (to != "selection" && to != "frame") return ActResult::fail(std::format("`{}` is not what to align to: \"selection\", \"frame\" or \"auto\"", to));
    std::optional<mp::Box> target;
    if (to == "frame") {
        target = frame();
        if (!target) return ActResult::fail("there is no frame to align to: set `frame` ({ x, y, width, height }), or align to the \"selection\"");
    } else if (picked.size() < 2) {
        return ActResult::fail("aligning to the selection takes two boxes at least (one has nothing to meet): choose another, or align to the \"frame\"");
    }
    return apply("align", mp::align(picked, *edge, target ? &*target : nullptr));
}

ActResult Manipulator::distribute(ActContext&, const DistributeArgs& args) {
    const std::string_view axis = args.axis.as_string(), spread = args.spread.as_string();
    if (axis != "x" && axis != "y") return ActResult::fail(std::format("`{}` is no axis: \"x\" or \"y\"", axis));
    if (spread != "gaps" && spread != "centres") return ActResult::fail(std::format("`{}` is no spacing: \"gaps\" or \"centres\"", spread));
    auto changes = mp::distribute(chosen_items(), axis == "x" ? mp::Axis::x : mp::Axis::y, spread == "gaps" ? mp::Spread::gaps : mp::Spread::centres);
    if (!changes) return ActResult::fail(std::move(changes.error()));
    return apply("distribute", std::move(*changes));
}

// ── Choosing ────────────────────────────────────────────────────────────

ActResult Manipulator::select(ActContext&, const SelectArgs& args) {
    std::vector<std::string> ids = ids_of(args.ids);
    for (const std::string& id : ids)
        if (!find(id)) return ActResult::fail(std::format("there is no box `{}`: the boxes are {}", id, [&] {
            std::string names;
            for (const mp::Item& known : items_) names += (names.empty() ? "" : ", ") + known.id;
            return names.empty() ? std::string("none") : names;
        }()));
    if (args.add.as_bool(false))
        for (const std::string& id : props.selected)
            if (!std::ranges::contains(ids, id)) ids.push_back(id);
    choose(std::move(ids));
    return ActResult::done(ids_value(props.selected));
}

ActResult Manipulator::select_all(ActContext& ctx) {
    std::vector<std::string> ids;
    for (const mp::Item& item : items_)
        if (!item.locked) ids.push_back(item.id);
    choose(std::move(ids));
    chosen_by(ctx.actor);
    return ActResult::done(ids_value(props.selected));
}

ActResult Manipulator::select_in(ActContext&, const SelectInArgs& args) {
    const mp::Box box{number_of(&args.x).value_or(0), number_of(&args.y).value_or(0), number_of(&args.width).value_or(0), number_of(&args.height).value_or(0)};
    std::vector<mp::Item> pickable;
    for (const mp::Item& item : items_)
        if (!item.locked) pickable.push_back(item);
    std::vector<std::string> ids = mp::inside(pickable, box, props.marquee == ManipulatorMarquee::contain ? mp::Marquee::contain : mp::Marquee::touch);
    if (args.add.as_bool(false))
        for (const std::string& id : props.selected)
            if (!std::ranges::contains(ids, id)) ids.push_back(id);
    choose(std::move(ids));
    return ActResult::done(ids_value(props.selected));
}

ActResult Manipulator::step(int direction) {
    if (items_.empty()) return ActResult::fail("there are no boxes");
    const std::vector<std::string> picked = chosen();
    std::int64_t at = -1;
    if (picked.size() == 1)
        at = std::ranges::find(items_, picked.front(), &mp::Item::id) - items_.begin();
    else if (direction < 0)
        at = static_cast<std::int64_t>(items_.size());
    at += direction;
    if (at < 0 || at >= static_cast<std::int64_t>(items_.size())) return ActResult::fail(direction > 0 ? "that is the last box" : "that is the first box");
    choose({items_[static_cast<std::size_t>(at)].id});
    return ActResult::done(ids_value(props.selected));
}

ActResult Manipulator::next_item(ActContext&) { return step(1); }
ActResult Manipulator::previous_item(ActContext&) { return step(-1); }

// Chosen by a person's key: told as a press that chooses is, so that what follows their choice follows it.
void Manipulator::chosen_by(const Actor* who) {
    if (attached() && who && who->kind == "person") emit_grab(props.selected, "choose");
}

ActResult Manipulator::deselect(ActContext& ctx) {
    choose({});
    chosen_by(ctx.actor);
    return ActResult::done();
}

void register_manipulator() { register_type(component_type<Manipulator>()); }

}  // namespace omui
