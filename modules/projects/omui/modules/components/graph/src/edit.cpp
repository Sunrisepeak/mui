module omui.ui.graph;

import std;
import omui.core;
import omui.view;
import omui.ui.base;
import omui.ui.canvas;

namespace omui {

namespace {

using graph::Address;
using graph::Vec;

[[nodiscard]] std::optional<double> number_of(const Value& value) {
    if (!value.is_number()) return std::nullopt;
    const double number = value.as_double();
    if (!std::isfinite(number)) return std::nullopt;
    return number;
}

}  // namespace

std::string GraphEditor::why_not(const graph::Node* node) const {
    if (props.disabled) return "the editor is disabled: it shows the graph and takes no edit";
    if (node && node->locked) return std::format("node `{}` is locked: unlock it (`locked`: false in `graph`) to edit it", node->id);
    return {};
}

ActResult GraphEditor::edited(std::string what, std::string item, graph::Graph after, std::string undo_action, Value undo_args) {
    graph_ = std::move(after), ++revision_;  // another graph: before anyone is told
    problem_.clear();
    write_graph(graph::write(graph_));
    if (attached()) emit_edited(props.graph, item, what);  // its arguments by name: graph, item, what
    changed();
    return ActResult::done(Value(item)).undo_by(std::move(undo_action), std::move(undo_args));
}

ActResult GraphEditor::restore_by(std::string what, std::string item, graph::Graph after) {
    Value before = graph::write(graph_);
    return edited(std::move(what), std::move(item), std::move(after), "set_graph", Value{}.set("graph", std::move(before)));
}

void GraphEditor::choose(std::string item) {
    if (props.selected == item) return;
    write_selected(item);
    if (attached()) emit_chosen(std::move(item));
    changed();
}

// ── The edits ──

ActResult GraphEditor::put_node(std::string_view id, double x, double y, bool snapped) {
    const graph::Node* found = graph_.node(id);
    if (!found) return ActResult::fail(std::format("there is no node `{}`", id));
    if (const std::string why = why_not(found); !why.empty()) return ActResult::fail(why);
    if (!std::isfinite(x) || !std::isfinite(y)) return ActResult::fail("a node's place is two finite numbers");
    graph::Graph after = graph_;
    graph::Node& node = *after.node(id);
    const Vec before = node.at;
    node.at = snapped ? Vec{graph::snap(x, props.snap), graph::snap(y, props.snap)} : Vec{x, y};
    return edited("move_node", graph::address_of({Address::Kind::node, std::string(id)}), std::move(after), "move_node",
                  Value{}.set("node", std::string(id)).set("x", before.x).set("y", before.y));
}

ActResult GraphEditor::take_node(std::string_view id) {
    const graph::Node* found = graph_.node(id);
    if (!found) return ActResult::fail(std::format("there is no node `{}`", id));
    if (const std::string why = why_not(found); !why.empty()) return ActResult::fail(why);
    graph::Graph after = graph_;
    std::erase_if(after.nodes, [&](const graph::Node& node) { return node.id == id; });
    std::erase_if(after.edges, [&](const graph::Edge& edge) { return edge.from.node == id || edge.to.node == id; });
    const std::string item = graph::address_of({Address::Kind::node, std::string(id)});
    if (props.selected == item) choose("");
    return restore_by("remove_node", item, std::move(after));
}

ActResult GraphEditor::take_edge(std::string_view id) {
    if (!graph_.edge(id)) return ActResult::fail(std::format("there is no edge `{}`", id));
    if (const std::string why = why_not(nullptr); !why.empty()) return ActResult::fail(why);
    graph::Graph after = graph_;
    std::erase_if(after.edges, [&](const graph::Edge& edge) { return edge.id == id; });
    const std::string item = graph::address_of({Address::Kind::edge, std::string(id)});
    if (props.selected == item) choose("");
    return restore_by("disconnect", item, std::move(after));
}

ActResult GraphEditor::put_edge(std::string_view from_text, std::string_view to_text, std::string_view label) {
    if (const std::string why = why_not(nullptr); !why.empty()) return ActResult::fail(why);
    const auto from = graph::parse_end(from_text), to = graph::parse_end(to_text);
    if (!from || !to) return ActResult::fail("`connect` takes the ends as a node's id or `node.port`: {\"from\": \"a\", \"to\": \"b.in\", \"label\": \"\"}");
    for (const auto& [end, output] : {std::pair{&*from, true}, std::pair{&*to, false}}) {
        const graph::Node* node = graph_.node(end->node);
        if (!node) return ActResult::fail(std::format("there is no node `{}`", end->node));
        const auto& ports = output ? node->outputs : node->inputs;
        if (!end->port.empty() && !std::ranges::contains(ports, end->port, &graph::Port::id))
            return ActResult::fail(std::format("node `{}` has no {} `{}`", end->node, output ? "output" : "input", end->port));
    }
    graph::Graph after = graph_;
    graph::Edge edge{.id = after.free_edge_id(), .from = *from, .to = *to, .label = std::string(label)};
    const std::string item = graph::address_of({Address::Kind::edge, edge.id});
    after.edges.push_back(std::move(edge));
    return restore_by("connect", item, std::move(after));
}

ActResult GraphEditor::put_label(std::string_view key, std::string_view label) {
    const auto address = graph::parse_address(key);
    if (!address) return ActResult::fail(std::format("`{}` is no node or edge (`node.<id>`, `edge.<id>`)", key));
    graph::Graph after = graph_;
    std::string before;
    if (address->kind == Address::Kind::node) {
        graph::Node* node = after.node(address->id);
        if (!node) return ActResult::fail(std::format("there is no node `{}`", address->id));
        if (const std::string why = why_not(node); !why.empty()) return ActResult::fail(why);
        before = std::exchange(node->label, std::string(label));
    } else {
        const auto found = std::ranges::find(after.edges, address->id, &graph::Edge::id);
        if (found == after.edges.end()) return ActResult::fail(std::format("there is no edge `{}`", address->id));
        if (const std::string why = why_not(nullptr); !why.empty()) return ActResult::fail(why);
        before = std::exchange(found->label, std::string(label));
    }
    return edited("relabel", std::string(key), std::move(after), "relabel", Value{}.set("item", std::string(key)).set("label", before));
}

// ── The actions ──

ActResult GraphEditor::select(ActContext&, const Value& item) {
    const std::string chosen(item.as_string());
    if (!chosen.empty()) {
        const auto address = graph::parse_address(chosen);
        if (!address || (address->kind == Address::Kind::node ? !graph_.node(address->id) : !graph_.edge(address->id)))
            return ActResult::fail(std::format("`{}` is no node or edge of the graph (`node.<id>`, `edge.<id>`)", chosen));
    }
    const std::string before = props.selected;
    choose(chosen);
    return ActResult::done(Value(chosen)).undo_by("select", Value{}.set("item", before));
}

ActResult GraphEditor::deselect(ActContext& ctx) { return select(ctx, Value(std::string())); }

ActResult GraphEditor::move_node(ActContext&, const MoveNodeArgs& args) {
    const auto x = number_of(args.x), y = number_of(args.y);
    if (args.node.as_string().empty() || !x || !y) return ActResult::fail("`move_node` takes the node and its place: {\"node\": \"idle\", \"x\": 40, \"y\": 120}");
    return put_node(args.node.as_string(), *x, *y, false);
}

ActResult GraphEditor::add_node(ActContext&, const Value& given) {
    if (const std::string why = why_not(nullptr); !why.empty()) return ActResult::fail(why);
    // Read as a graph of one node, so it is checked as the graph's nodes are.
    Value one = given;
    const std::string wanted = one.get("id") ? std::string(one.get("id")->as_string()) : std::string("node");
    const std::string id = graph_.free_node_id(wanted);
    one.set("id", id);
    auto read_one = graph::read(Value{}.set("nodes", Value(Value::List{one})));
    if (!read_one) return ActResult::fail(read_one.error());
    graph::Node node = std::move(read_one->nodes.front());
    if (!node.placed) {
        // Below the others, at the left.
        const graph::Bounds bounds = graph::bounds_of(graph_);
        node.at = bounds.empty() ? Vec{0, 0} : Vec{bounds.low.x, bounds.high.y + 48};
        node.placed = true;
    }
    graph::Graph after = graph_;
    after.nodes.push_back(std::move(node));
    return restore_by("add_node", graph::address_of({Address::Kind::node, id}), std::move(after));
}

ActResult GraphEditor::remove_node(ActContext&, const Value& node) { return take_node(node.as_string()); }

ActResult GraphEditor::connect(ActContext&, const ConnectArgs& args) { return put_edge(args.from.as_string(), args.to.as_string(), args.label.as_string()); }

ActResult GraphEditor::disconnect(ActContext&, const Value& edge) { return take_edge(edge.as_string()); }

ActResult GraphEditor::relabel(ActContext&, const RelabelArgs& args) { return put_label(args.item.as_string(), args.label.as_string()); }

ActResult GraphEditor::set_graph(ActContext&, const Value& given) {
    if (const std::string why = why_not(nullptr); !why.empty()) return ActResult::fail(why);
    auto read_graph = graph::read(given);
    if (!read_graph) return ActResult::fail(read_graph.error());
    // Unplaced nodes are laid out where the editor would.
    if (std::ranges::any_of(read_graph->nodes, [](const graph::Node& node) { return !node.placed; })) {
        const auto places = graph::layered(*read_graph, {.direction = direction()});
        for (std::size_t index = 0; index < read_graph->nodes.size(); ++index)
            if (!read_graph->nodes[index].placed) read_graph->nodes[index].at = places[index], read_graph->nodes[index].placed = true;
    }
    if (const auto chosen = graph::parse_address(props.selected); chosen && (chosen->kind == Address::Kind::node ? !read_graph->node(chosen->id) : !read_graph->edge(chosen->id)))
        write_selected("");
    return restore_by("set_graph", "", std::move(*read_graph));
}

ActResult GraphEditor::layout(ActContext&) {
    if (const std::string why = why_not(nullptr); !why.empty()) return ActResult::fail(why);
    const auto places = graph::layered(graph_, {.direction = direction()});
    graph::Graph after = graph_;
    for (std::size_t index = 0; index < after.nodes.size(); ++index)
        if (!after.nodes[index].locked) after.nodes[index].at = places[index];
    ActResult made = restore_by("layout", "", std::move(after));
    fit_view();
    return made;
}

ActResult GraphEditor::delete_selected(ActContext&) {
    const auto chosen = graph::parse_address(props.selected);
    if (!chosen) return ActResult::fail("nothing is chosen: `select` a node or an edge first");
    return chosen->kind == Address::Kind::node ? take_node(chosen->id) : take_edge(chosen->id);
}

ActResult GraphEditor::step(int direction) {
    const auto order = reading_order();
    if (order.empty()) return ActResult::fail("the graph has no nodes");
    const auto at = std::ranges::find(order, props.selected);
    std::ptrdiff_t next = at == order.end() ? (direction > 0 ? 0 : static_cast<std::ptrdiff_t>(order.size()) - 1) : (at - order.begin()) + direction;
    if (next < 0 || next >= static_cast<std::ptrdiff_t>(order.size())) return ActResult::fail("past the last node");
    const std::string before = props.selected;
    choose(order[static_cast<std::size_t>(next)]);
    return ActResult::done(Value(props.selected)).undo_by("select", Value{}.set("item", before));
}

ActResult GraphEditor::next_item(ActContext&) { return step(1); }
ActResult GraphEditor::previous_item(ActContext&) { return step(-1); }

ActResult GraphEditor::nudge(ActContext&, const NudgeArgs& args) {
    const auto chosen = graph::parse_address(props.selected);
    if (!chosen || chosen->kind != Address::Kind::node) return ActResult::fail("`select` a node to nudge it");
    const graph::Node* node = graph_.node(chosen->id);
    if (!node) return ActResult::fail(std::format("there is no node `{}`", chosen->id));
    return put_node(chosen->id, node->at.x + number_of(args.dx).value_or(0), node->at.y + number_of(args.dy).value_or(0), false);
}

ActResult GraphEditor::zoom_by(ActContext&, const ZoomByArgs& args) {
    const auto factor = number_of(args.factor);
    if (!factor || *factor <= 0) return ActResult::fail("`zoom_by` takes a factor above 0 and the graph point to keep: {\"factor\": 2, \"x\": 0, \"y\": 0}");
    const world::Camera before = camera();
    world::Camera next = before;
    next.zoom_at(screen_of({number_of(args.x).value_or(before.x), number_of(args.y).value_or(before.y)}), *factor, drawn_, 0.05, 4);
    write_camera(next);
    return ActResult::done().undo_by("zoom_by", Value{}.set("factor", before.zoom / next.zoom).set("x", number_of(args.x).value_or(before.x)).set("y", number_of(args.y).value_or(before.y)));
}

ActResult GraphEditor::pan(ActContext&, const PanArgs& args) {
    const double dx = number_of(args.dx).value_or(0), dy = number_of(args.dy).value_or(0);
    world::Camera next = camera();
    next.x += dx, next.y += dy;
    write_camera(next);
    return ActResult::done().undo_by("pan", Value{}.set("dx", -dx).set("dy", -dy));
}

ActResult GraphEditor::fit(ActContext&) {
    fit_view();
    return ActResult::done();
}

}  // namespace omui
