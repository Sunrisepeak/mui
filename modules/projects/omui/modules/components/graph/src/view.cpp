module omui.ui.graph;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;
import omui.ui.canvas;

namespace omui {

namespace {

using graph::Address;
using graph::Vec;

constexpr float port_radius = 4.5f, hit_port = 9, hit_edge = 6, arrow = 8;

[[nodiscard]] float distance(Point a, Point b) { return std::hypot(a.x - b.x, a.y - b.y); }

}  // namespace

void GraphEditor::mounted() { read(); }

void GraphEditor::prop_changed(GraphEditorProp p) {
    if (p == GraphEditorProp::graph || p == GraphEditorProp::flow) read();  // (a layout runs along the flow)
    changed();
}

graph::Direction GraphEditor::direction() const noexcept { return props.flow == "right" ? graph::Direction::right : graph::Direction::down; }

void GraphEditor::read() {
    extent_.reset();
    ++revision_;
    problem_.clear();
    drag_ = {};
    auto read_graph = graph::read(props.graph);
    if (!read_graph) {
        graph_ = {};
        problem_ = std::move(read_graph.error());
        return;
    }
    graph_ = std::move(*read_graph);
    // Nodes without a place: laid out with the others where they are (the placed ones keep theirs).
    if (std::ranges::any_of(graph_.nodes, [](const graph::Node& node) { return !node.placed; })) {
        // Across the page an edge's label lies in the gap between two layers: the gap is as wide as the longest.
        graph::LayoutOptions options{.direction = direction()};
        if (direction() == graph::Direction::right)
            for (const graph::Edge& edge : graph_.edges) options.layer_gap = std::clamp(7.0 * static_cast<double>(edge.label.size()) + 24, options.layer_gap, 200.0);
        const auto places = graph::layered(graph_, options);
        const bool none_placed = std::ranges::none_of(graph_.nodes, &graph::Node::placed);
        const graph::Bounds placed = graph::bounds_of(graph_);
        for (std::size_t index = 0; index < graph_.nodes.size(); ++index) {
            graph::Node& node = graph_.nodes[index];
            if (node.placed) continue;
            node.at = none_placed || placed.empty() ? places[index] : Vec{places[index].x, places[index].y + placed.high.y + 64};
            node.placed = true;
        }
        if (!laid_out_ && attached()) laid_out_ = true;
    }
}

void GraphEditor::changed() {
    extent_.reset();
    ++revision_;  // an edit changes the graph in place: its routes are found again
    if (!attached()) return;
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

Size GraphEditor::measure(MeasureContext&, std::optional<float> width, std::optional<float> height, mlibs::layout::Available, mlibs::layout::Available) {
    drawn_ = {width.value_or(640), height.value_or(400)};
    return drawn_;
}

// ── The view ──

// While the application gives no view and nobody has taken hold of it, every node is shown, no larger than life; the
// first press, wheel, key or move of the view leaves it in `x`, `y` and `zoom` from then on.
world::Camera GraphEditor::camera() const noexcept {
    // Whatever was given (or a graph's far places fit to), a view a frame can be drawn of.
    const auto in_range = [](world::Camera camera) {
        constexpr double far = 1e9, closest = 1e3, farthest = 1e-3;
        camera.x = std::isfinite(camera.x) ? std::clamp(camera.x, -far, far) : 0.0;
        camera.y = std::isfinite(camera.y) ? std::clamp(camera.y, -far, far) : 0.0;
        camera.zoom = camera.zoom > 1e-6 && std::isfinite(camera.zoom) ? std::clamp(camera.zoom, farthest, closest) : 1.0;
        return camera;
    };
    const world::Camera given{.x = props.x, .y = props.y, .zoom = props.zoom};
    if (held_ || props.x != 0 || props.y != 0 || props.zoom != 1) return in_range(given);
    const graph::Bounds bounds = extent();
    if (bounds.empty() || drawn_.empty()) return in_range(given);
    return in_range(world::Camera::fit({bounds.low.x, bounds.low.y, bounds.high.x - bounds.low.x, bounds.high.y - bounds.low.y}, drawn_, Insets::all(32), 0.05, 1));
}
Point GraphEditor::screen_of(Vec at) const noexcept { return camera().to_screen(at.x, at.y, drawn_); }
Vec GraphEditor::graph_at(Point screen) const noexcept {
    const auto at = camera().to_world(screen, drawn_);
    return {at[0], at[1]};
}

void GraphEditor::write_camera(const world::Camera& next) {
    held_ = true;
    write_x(next.x), write_y(next.y), write_zoom(next.zoom);
    changed();
}

graph::Bounds GraphEditor::extent() const noexcept {
    if (!extent_) extent_ = graph::extent_of(graph_, direction());
    return *extent_;
}

void GraphEditor::fit_view() {
    const graph::Bounds bounds = extent();
    if (bounds.empty()) return;
    const world::WorldRect area{bounds.low.x, bounds.low.y, bounds.high.x - bounds.low.x, bounds.high.y - bounds.low.y};
    write_camera(world::Camera::fit(area, drawn_, Insets::all(32), 0.05, 4));
}

std::optional<Point> GraphEditor::port_on_screen(std::string_view id, std::string_view port, bool output) const {
    const graph::Node* node = shown().node(id);
    if (!node) return std::nullopt;
    return screen_of(graph::port_position(*node, port, output, direction()));
}

std::optional<Point> GraphEditor::position_of(std::string_view address) const {
    const auto parsed = graph::parse_address(address);
    if (!parsed) return std::nullopt;
    const graph::Graph& g = shown();
    if (parsed->kind == Address::Kind::node) {
        const graph::Node* node = g.node(parsed->id);
        if (!node) return std::nullopt;
        return screen_of({node->at.x + node->size.x / 2, node->at.y + node->size.y / 2});
    }
    const graph::Edge* edge = g.edge(parsed->id);
    if (!edge) return std::nullopt;
    return screen_of(routes()[static_cast<std::size_t>(edge - g.edges.data())].middle());
}

const std::vector<graph::Route>& GraphEditor::routes() const {
    const graph::Graph& g = shown();
    if (routes_.of != &g || routes_.revision != revision_ || routes_.direction != direction()) {
        routes_ = {.of = &g, .revision = revision_, .direction = direction(), .by_edge = {}};
        routes_.by_edge.reserve(g.edges.size());
        for (const graph::Edge& edge : g.edges) routes_.by_edge.push_back(graph::route_of(g, edge, direction()));
    }
    return routes_.by_edge;
}

GraphEditor::Hit GraphEditor::hit(Point at) const {
    const graph::Graph& g = shown();
    // Ports first (an output starts an edge), the topmost node first; then nodes; then edges.
    for (auto node = g.nodes.rbegin(); node != g.nodes.rend(); ++node) {
        for (const bool output : {true, false}) {
            const auto& ports = output ? node->outputs : node->inputs;
            const auto check = [&](std::string_view port) -> std::optional<Hit> {
                if (distance(screen_of(graph::port_position(*node, port, output, direction())), at) <= hit_port) return Hit{Hit::Kind::port, node->id, std::string(port), output};
                return std::nullopt;
            };
            if (ports.empty()) {
                if (const auto found = check({})) return *found;
            }
            for (const graph::Port& port : ports)
                if (const auto found = check(port.id)) return *found;
        }
        const Point low = screen_of(node->at), high = screen_of({node->at.x + node->size.x, node->at.y + node->size.y});
        if (at.x >= low.x && at.x <= high.x && at.y >= low.y && at.y <= high.y) return {Hit::Kind::node, node->id, {}, false};
    }
    const Vec point = graph_at(at);
    const double reach = hit_edge / camera().zoom;
    std::optional<Hit> best;
    double nearest = reach;
    const std::vector<graph::Route>& route = routes();
    for (std::size_t index = 0; index < g.edges.size(); ++index)
        if (const double away = graph::distance_to(route[index], point); away <= nearest) nearest = away, best = Hit{Hit::Kind::edge, g.edges[index].id, {}, false};
    return best.value_or(Hit{});
}

// ── The picture ──

void GraphEditor::paint(PaintContext& ctx) const {
    drawn_ = ctx.size;
    const Theme& theme = ctx.theme;
    auto& out = ctx.list;
    const graph::Graph& g = shown();
    const world::Camera cam = camera();
    const Color surface = theme.color("surface_variant"), raised = theme.color("surface"), border = theme.color("border_strong"), ink = theme.color("text"),
                muted = theme.color("text_muted"), accent = theme.color("accent");
    const Rect whole{0, 0, ctx.size.width, ctx.size.height};
    out.fill_round_rect(whole, CornerRadii::all(6), mrender::Paint::solid(surface));
    out.push_clip(whole);
    // The grid: dots at the snap's spacing, doubled until they are 12 pixels apart at least.
    ctx.part({.role = "grid", .reference = "grid", .allocation = whole}, [&] {
        if (!props.grid) return;
        double step = props.snap > 0 ? props.snap : 16;
        while (step * cam.zoom < 12) step *= 2;
        const Vec low = graph_at({0, 0}), high = graph_at({ctx.size.width, ctx.size.height});
        const Color dot = border.with_alpha(0.8f);
        for (double y = std::floor(low.y / step) * step; y <= high.y; y += step)
            for (double x = std::floor(low.x / step) * step; x <= high.x; x += step) {
                const Point p = screen_of({x, y});
                out.fill_rect({std::round(p.x), std::round(p.y), 1, 1}, dot, mrender::PixelAlign::device);
            }
    });
    std::size_t label = 0;
    // Words centred at a point; `aside` moves them further that way by their own width (a label beside a line).
    const auto say = [&](std::string words, std::string_view style, Point centre, Color colour, float width, float aside = 0) {
        if (label >= labels_.size()) labels_.emplace_back();
        parts::Label& one = labels_[label++];
        one.set_style(std::string(style));
        one.set_max_lines(1);
        one.set_text(std::move(words));
        const Size size = one.measure(ctx.services, colour, width);
        one.paint(ctx, {centre.x - size.width / 2 + aside * size.width / 2, centre.y - size.height / 2}, colour);
    };
    const auto chosen = graph::parse_address(props.selected);
    const auto is_chosen = [&](Address::Kind kind, std::string_view id) { return chosen && chosen->kind == kind && chosen->id == id; };
    // What is marked as under the pointer: while an edge is drawn, where it would end.
    const Hit& under = drag_.connecting ? drag_.over : hovered_;
    const auto is_under = [&](Hit::Kind kind, std::string_view id) { return under.kind == kind && under.id == id; };
    // Edges under the nodes: each along its path, an arrowhead at its end, its label beside its middle, no longer than
    // there is room for between what it joins; whole over the nodes for the one chosen or pointed at.
    const graph::Edge* read = nullptr;
    Point read_at{};
    const std::vector<graph::Route>& found = routes();
    for (std::size_t index = 0; index < g.edges.size(); ++index) {
        const graph::Edge& edge = g.edges[index];
        const graph::Route& route = found[index];
        if (!route.count) continue;
        const bool on = is_chosen(Address::Kind::edge, edge.id), over = is_under(Hit::Kind::edge, edge.id);
        const Color colour = on ? accent : over ? ink : muted;
        ctx.part({.role = "edge", .id = graph::address_of({Address::Kind::edge, edge.id}), .reference = edge.id, .allocation = whole}, [&] {
            mrender::Path path;
            path.move_to(screen_of(route.pieces[0][0]));
            for (const auto& curve : route.cubics()) path.cubic_to(screen_of(curve[1]), screen_of(curve[2]), screen_of(curve[3]));
            out.stroke_path(path, {.width = on || over ? 2.5f : 1.75f, .cap = mrender::LineCap::round, .join = mrender::LineJoin::round}, mrender::Paint::solid(colour));
            // The arrowhead along the last stretch.
            const auto& last = route.pieces[route.count - 1];
            const Point tip = screen_of(last[3]), back = screen_of(graph::cubic_point(last, 0.95));
            const float length = std::max(distance(tip, back), 1e-3f);
            const Point along{(tip.x - back.x) / length, (tip.y - back.y) / length}, side{-along.y, along.x};
            mrender::Path head;
            head.move_to(tip)
                .line_to({tip.x - along.x * arrow + side.x * arrow * 0.5f, tip.y - along.y * arrow + side.y * arrow * 0.5f})
                .line_to({tip.x - along.x * arrow - side.x * arrow * 0.5f, tip.y - along.y * arrow - side.y * arrow * 0.5f})
                .close();
            out.fill_path(head, mrender::FillRule::nonzero, mrender::Paint::solid(colour));
        });
        if (!edge.label.empty()) {
            const Point by = screen_of(route.label);
            const float x = static_cast<float>(route.side.x), y = static_cast<float>(route.side.y);
            const Point centre{by.x + 9 * x, by.y + 9 * y};
            if (on || over) read = &edge, read_at = centre;
            const float across = std::abs(screen_of(route.pieces[route.count - 1][3]).x - screen_of(route.pieces[0][0]).x);
            const float room = std::abs(y) > std::abs(x) ? std::min(160.0f, across - 2 * port_radius) : 160.0f;
            if (!on && !over && room >= 16) ctx.part({.role = "label", .reference = edge.id, .allocation = whole}, [&] { say(edge.label, "caption", centre, muted, room, x); });
        }
    }
    // The edge being drawn: from its output to the pointer, or to the input it would end at.
    if (drag_.connecting)
        if (const auto start = port_on_screen(drag_.node, drag_.port, true)) {
            Point end = drag_.at;
            if (drag_.over.kind == Hit::Kind::node || (drag_.over.kind == Hit::Kind::port && !drag_.over.output))
                if (const auto into = port_on_screen(drag_.over.id, drag_.over.kind == Hit::Kind::port ? drag_.over.port : std::string(), false)) end = *into;
            mrender::Path path;
            path.move_to(*start).line_to(end);
            out.stroke_path(path, {.width = 2, .cap = mrender::LineCap::round}, mrender::Paint::solid(accent));
        }
    // Nodes: a raised box, its label, a stripe for its kind, its ports.
    for (const graph::Node& node : g.nodes) {
        const Point low = screen_of(node.at), high = screen_of({node.at.x + node.size.x, node.at.y + node.size.y});
        const Rect box{low.x, low.y, high.x - low.x, high.y - low.y};
        const bool on = is_chosen(Address::Kind::node, node.id);
        const float radius = static_cast<float>(std::min(8.0, 8 * cam.zoom));
        ctx.part({.role = "node", .id = graph::address_of({Address::Kind::node, node.id}), .reference = node.id, .allocation = box}, [&] {
            out.fill_round_rect(box, CornerRadii::all(radius), mrender::Paint::solid(raised));
            if (!node.kind.empty()) out.fill_rect({box.x, box.y + radius, 3, std::max(0.0f, box.height - 2 * radius)}, accent.with_alpha(0.8f));
            const bool over = is_under(Hit::Kind::node, node.id);
            out.stroke_round_rect(box, CornerRadii::all(radius), on ? 2.0f : over ? 1.5f : 1.0f, mrender::Paint::solid(on ? accent : over ? accent.with_alpha(0.7f) : border));
            if (box.height >= 14 && box.width >= 24)
                say(node.label.empty() ? node.id : node.label, "label", box.center(), props.disabled || node.locked ? muted : ink, std::max(8.0f, box.width - 16));
        });
        for (const bool output : {false, true}) {
            const auto& ports = output ? node.outputs : node.inputs;
            const auto dot = [&](std::string_view port) {
                const Point at = screen_of(graph::port_position(node, port, output, direction()));
                ctx.part({.role = "port", .reference = node.id, .allocation = {at.x - port_radius, at.y - port_radius, 2 * port_radius, 2 * port_radius}}, [&] {
                    if (under.kind == Hit::Kind::port && under.id == node.id && under.port == port && under.output == output) {
                        mrender::Path halo;
                        halo.add_circle(at, port_radius + 4);
                        out.fill_path(halo, mrender::FillRule::nonzero, mrender::Paint::solid(accent.with_alpha(0.24f)));
                    }
                    mrender::Path circle;
                    circle.add_circle(at, port_radius);
                    out.fill_path(circle, mrender::FillRule::nonzero, mrender::Paint::solid(output ? accent : surface));
                    out.stroke_path(circle, {.width = 1.5f}, mrender::Paint::solid(output ? accent : border));
                });
            };
            if (ports.empty()) dot({});
            for (const graph::Port& port : ports) dot(port.id);
        }
    }
    if (read)
        ctx.part({.role = "label", .reference = read->id, .allocation = whole}, [&] {
            parts::Label words;
            words.set_style("caption");
            words.set_max_lines(1);
            words.set_text(read->label);
            const Color colour = is_chosen(Address::Kind::edge, read->id) ? accent : ink;
            const Size size = words.measure(ctx.services, colour, std::max(80.0f, whole.width - 24));
            const Rect box{std::clamp(read_at.x - size.width / 2, whole.x + 8, std::max(whole.x + 8, whole.right() - size.width - 8)), read_at.y - size.height / 2, size.width, size.height};
            out.fill_round_rect({box.x - 6, box.y - 3, box.width + 12, box.height + 6}, CornerRadii::all(5), mrender::Paint::solid(raised));
            out.stroke_round_rect({box.x - 6, box.y - 3, box.width + 12, box.height + 6}, CornerRadii::all(5), 1, mrender::Paint::solid(border));
            words.paint(ctx, {box.x, box.y}, colour);
        });
    out.pop_clip();
    // The chosen item has the ring when the keyboard is on it.
    if (ctx.state.focus_visible && chosen && chosen->kind == Address::Kind::node)
        if (const graph::Node* node = g.node(chosen->id)) {
            const Point low = screen_of(node->at), high = screen_of({node->at.x + node->size.x, node->at.y + node->size.y});
            parts::focus_ring(ctx, {low.x - 3, low.y - 3, high.x - low.x + 6, high.y - low.y + 6}, CornerRadii::all(10));
        }
    if (!problem_.empty()) parts::caption(ctx, problem_, {12, 12}, theme.color("danger"));
}

// ── Pointer and keys ──

bool GraphEditor::on_event(EventContext& ctx, const InputEvent& e) {
    // A hand on the editor: the view stays where it is now, whatever the graph becomes under it.
    if (const auto* press = std::get_if<PointerEvent>(&e); !held_ && ((press && press->kind == PointerKind::down) || std::holds_alternative<KeyEvent>(e)))
        write_camera(camera());
    if (const KeyEvent* key = parts::key_down(e)) {
        const bool shift = key->mods.has(Modifier::shift);
        if (const auto by = parts::tab_step(*key)) {
            if (!step(*by).ok) return false;  // past the end: the page's order goes on
            ctx.handled = true;
            return true;
        }
        if (!parts::plain(*key) && !shift) return false;
        const double amount = (props.snap > 0 ? props.snap : 8) * (shift ? 4 : 1);
        double dx = 0, dy = 0;
        if (const auto way = parts::arrow_direction(key->key)) dx = way->x * amount, dy = way->y * amount;
        else switch (key->key) {
            case omui::Key::enter: {
                const auto chosen = graph::parse_address(props.selected);
                if (!chosen || chosen->kind != Address::Kind::node) return false;
                emit_opened(props.selected);
                ctx.handled = true;
                return true;
            }
            case omui::Key::equal: {
                world::Camera next = camera();
                next.zoom_at({drawn_.width / 2, drawn_.height / 2}, 1.25, drawn_, 0.05, 4);
                write_camera(next);
                ctx.handled = true;
                return true;
            }
            case omui::Key::minus: {
                world::Camera next = camera();
                next.zoom_at({drawn_.width / 2, drawn_.height / 2}, 0.8, drawn_, 0.05, 4);
                write_camera(next);
                ctx.handled = true;
                return true;
            }
            default: return false;
        }
        const auto chosen = graph::parse_address(props.selected);
        if (!chosen || chosen->kind != Address::Kind::node) return false;
        (void)services().perform(node(), "nudge", Value{}.set("dx", dx).set("dy", dy));  // as the person: into the history
        ctx.handled = true;
        return true;
    }
    if (const auto* wheel = std::get_if<WheelEvent>(&e)) {
        world::Camera next = camera();
        next.wheel(*wheel, ctx.local, drawn_, 0.05, 4);
        write_camera(next);
        ctx.handled = true;
        return true;
    }
    const auto* pointer = std::get_if<PointerEvent>(&e);
    if (!pointer) return false;
    const Point at = ctx.local;
    if (pointer->kind == PointerKind::leave || (pointer->kind == PointerKind::move && !drag_.moving && !drag_.connecting && !drag_.panning)) {
        Hit found = pointer->kind == PointerKind::leave || props.disabled ? Hit{} : hit(at);
        if (found != hovered_) {
            hovered_ = std::move(found);
            ctx.repaint();
        }
        return false;
    }
    if (pointer->kind == PointerKind::down && pointer->button == MouseButton::left) {
        services().focus(node());
        const Hit found = hit(at);
        drag_ = {};
        drag_.from = drag_.at = at;
        drag_.at_press = camera();
        const bool editable = !props.disabled;
        if (found.kind == Hit::Kind::none) {
            choose("");
            drag_.panning = true;
            services().capture_pointer(node());
        } else if (found.kind == Hit::Kind::edge) {
            choose(graph::address_of({Address::Kind::edge, found.id}));
        } else if (found.kind == Hit::Kind::port && found.output && editable) {
            choose(graph::address_of({Address::Kind::node, found.id}));
            drag_.connecting = true;
            drag_.node = found.id;
            drag_.port = found.port;
            services().capture_pointer(node());
        } else {
            choose(graph::address_of({Address::Kind::node, found.id}));
            const graph::Node* node_found = graph_.node(found.id);
            if (pointer->clicks >= 2) emit_opened(props.selected);
            else if (node_found && editable && !node_found->locked) {
                const Vec pressed = graph_at(at);
                drag_.moving = true;
                drag_.node = found.id;
                drag_.grab = {pressed.x - node_found->at.x, pressed.y - node_found->at.y};
                preview_ = graph_, ++revision_;
                services().capture_pointer(node());
            }
        }
        changed();
        ctx.handled = true;
        return true;
    }
    if (pointer->kind == PointerKind::move && (drag_.moving || drag_.connecting || drag_.panning)) {
        drag_.at = at;
        if (drag_.panning) {
            world::Camera next = drag_.at_press;
            next.pan({at.x - drag_.from.x, at.y - drag_.from.y});
            write_camera(next);
        } else if (drag_.moving) {
            const Vec pointed = graph_at(at);
            const bool snapped = !pointer->mods.has(primary_modifier());
            preview_ = graph_, ++revision_;
            graph::Node& moving = *preview_.node(drag_.node);
            moving.at = {pointed.x - drag_.grab.x, pointed.y - drag_.grab.y};
            if (snapped) moving.at = {graph::snap(moving.at.x, props.snap), graph::snap(moving.at.y, props.snap)};
            drag_.moved = drag_.moved || distance(at, drag_.from) >= 3;
            if (attached()) emit_changing(graph::address_of({Address::Kind::node, drag_.node}), "move_node");
        } else {
            drag_.over = hit(at);
            if (attached()) emit_changing(graph::address_of({Address::Kind::node, drag_.node}), "connect");
        }
        changed();
        ctx.handled = true;
        return true;
    }
    if ((pointer->kind == PointerKind::up || pointer->kind == PointerKind::cancel) && (drag_.moving || drag_.connecting || drag_.panning)) {
        const Drag done = std::exchange(drag_, {});
        services().release_pointer();
        if (pointer->kind == PointerKind::up && done.moving && done.moved) {
            const graph::Node* moved = preview_.node(done.node);
            // The gesture's edit made as the person's action: one entry of the history, as a key's or an agent's is.
            if (moved) (void)services().perform(node(), "move_node", Value{}.set("node", done.node).set("x", moved->at.x).set("y", moved->at.y));
        }
        if (pointer->kind == PointerKind::up && done.connecting) {
            const Hit over = hit(at);
            if (over.kind == Hit::Kind::node || (over.kind == Hit::Kind::port && !over.output)) {
                const graph::End from{done.node, done.port}, to{over.id, over.kind == Hit::Kind::port ? over.port : std::string()};
                (void)services().perform(node(), "connect", Value{}.set("from", graph::end_text(from)).set("to", graph::end_text(to)).set("label", ""));
            }
        }
        preview_ = {}, ++revision_;
        changed();
        ctx.handled = true;
        return true;
    }
    return false;
}

// ── What a reader is told ──

std::vector<std::string> GraphEditor::reading_order() const {
    // Rows top to bottom, each left to right, by the nodes' middles.
    std::vector<const graph::Node*> nodes;
    for (const graph::Node& node : graph_.nodes) nodes.push_back(&node);
    std::ranges::stable_sort(nodes, [](const graph::Node* a, const graph::Node* b) {
        const double ay = a->at.y + a->size.y / 2, by = b->at.y + b->size.y / 2;
        if (std::abs(ay - by) > std::min(a->size.y, b->size.y) / 2) return ay < by;
        return a->at.x < b->at.x;
    });
    std::vector<std::string> out;
    for (const graph::Node* node : nodes) out.push_back(graph::address_of({Address::Kind::node, node->id}));
    return out;
}

spec::SemanticNode GraphEditor::item_node(std::string_view path, const Address& address) const {
    spec::SemanticNode item;
    const std::string where = graph::address_of(address);
    item.id = std::format("{}/{}", path, where);
    item.states.set(State::selected, props.selected == where);
    const Rect box = attached() ? services().bounds(this->node()) : Rect{};
    auto act = [&](std::string name, std::vector<std::pair<std::string, std::string>> args = {}) { item.actions.push_back({std::move(name), Effect::reversible, {}, {}, std::move(args)}); };
    if (address.kind == Address::Kind::node) {
        const graph::Node& node = *graph_.node(address.id);
        item.role = Role::group;
        item.name = node.label.empty() ? node.id : node.label;
        std::size_t in = 0, out = 0;
        for (const graph::Edge& edge : graph_.edges) in += edge.to.node == node.id, out += edge.from.node == node.id;
        item.description = std::format("{}{} edges in, {} out; at {}, {}", node.kind.empty() ? "" : node.kind + "; ", in, out, node.at.x, node.at.y);
        const Point low = screen_of(node.at), high = screen_of({node.at.x + node.size.x, node.at.y + node.size.y});
        item.bounds = parts::in_window(box, {low.x, low.y, high.x - low.x, high.y - low.y});
        if (props.disabled) item.states.set(State::disabled, true);
        act("select");
        act("activate");
        if (!props.disabled && !node.locked) {
            act("move_to", {{"x", "f64"}, {"y", "f64"}});
            act("nudge", {{"dx", "f64"}, {"dy", "f64"}});
            act("connect", {{"to", "string"}});
            act("rename", {{"label", "string"}});
            act("remove");
        }
        return item;
    }
    const graph::Edge& edge = *graph_.edge(address.id);
    item.role = Role::link;
    item.name = edge.label.empty() ? std::format("{} to {}", graph::end_text(edge.from), graph::end_text(edge.to)) : edge.label;
    item.description = std::format("from {} to {}", graph::end_text(edge.from), graph::end_text(edge.to));
    if (const auto middle = position_of(where)) item.bounds = parts::in_window(box, {middle->x - hit_edge, middle->y - hit_edge, 2 * hit_edge, 2 * hit_edge});
    act("select");
    if (!props.disabled) {
        act("rename", {{"label", "string"}});
        act("remove");
    }
    return item;
}

void GraphEditor::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
    node.description = !problem_.empty() ? problem_ : std::format("{} nodes, {} edges, flowing {}", graph_.nodes.size(), graph_.edges.size(), props.flow == "right" ? "right" : "down");
    node.value = graph::write(graph_);
    if (props.disabled) node.states.set(State::disabled, true);
}

std::vector<spec::SemanticNode> GraphEditor::virtual_items(std::string_view path) const {
    std::vector<spec::SemanticNode> out;
    for (const std::string& node : reading_order()) out.push_back(item_node(path, *graph::parse_address(node)));
    for (const graph::Edge& edge : graph_.edges) out.push_back(item_node(path, {Address::Kind::edge, edge.id}));
    return out;
}

std::optional<spec::SemanticNode> GraphEditor::virtual_item(std::string_view path, std::string_view key) const {
    const auto address = graph::parse_address(key);
    if (!address) return std::nullopt;
    if (address->kind == Address::Kind::node ? !graph_.node(address->id) : !graph_.edge(address->id)) return std::nullopt;
    return item_node(path, *address);
}

std::vector<std::string> GraphEditor::held_items() const {
    if (!drag_.moving && !drag_.connecting) return {};  // a pan moves the camera, no item
    return {graph::address_of({graph::Address::Kind::node, drag_.node})};
}

ActResult GraphEditor::act_item(ActContext& ctx, std::string_view key, std::string_view action) {
    const auto address = graph::parse_address(key);
    if (!address || !virtual_item({}, key)) return ActResult::fail(std::format("there is no item `{}`", key));
    const auto text = [&](std::string_view name) {
        const Value* value = ctx.args.get(name);
        return value ? std::string(value->as_string()) : std::string();
    };
    const auto number = [&](std::string_view name, double fallback) {
        const Value* value = ctx.args.get(name);
        return value && value->is_number() ? value->as_double() : fallback;
    };
    if (action == "select") return select(ctx, Value(std::string(key)));
    if (action == "rename") return put_label(key, text("label"));
    if (action == "remove") return address->kind == Address::Kind::node ? take_node(address->id) : take_edge(address->id);
    if (address->kind == Address::Kind::edge) return ActResult::fail(std::format("an edge takes select, rename and remove, not `{}`", action));
    const graph::Node& node = *graph_.node(address->id);
    if (action == "activate") {
        if (attached()) emit_opened(std::string(key));
        return ActResult::done(Value(std::string(key)));
    }
    if (action == "move_to") return put_node(address->id, number("x", node.at.x), number("y", node.at.y), false);
    if (action == "nudge") return put_node(address->id, node.at.x + number("dx", 0), node.at.y + number("dy", 0), false);
    if (action == "connect") return put_edge(address->id, text("to"), "");
    return ActResult::fail(std::format("`{}` is no action of a node (select, activate, move_to, nudge, connect, rename, remove)", action));
}

void register_graph_editor() { register_type(component_type<GraphEditor>()); }

}  // namespace omui
