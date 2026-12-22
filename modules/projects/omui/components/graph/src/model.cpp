module omui.ui.graph;

import std;
import omui.core;

namespace omui::graph {

bool operator==(const Port&, const Port&) noexcept = default;
bool operator==(const Node&, const Node&) noexcept = default;
bool operator==(const End&, const End&) noexcept = default;
bool operator==(const Edge&, const Edge&) noexcept = default;
bool operator==(const Graph&, const Graph&) noexcept = default;

namespace {

[[nodiscard]] std::optional<double> number_of(const Value* value) {
    if (!value || !value->is_number()) return std::nullopt;
    const double number = value->as_double();
    if (!std::isfinite(number)) return std::nullopt;
    return number;
}

[[nodiscard]] std::optional<Vec> pair_of(const Value* value) {
    const Value::List* list = value ? value->list() : nullptr;
    if (!list || list->size() != 2) return std::nullopt;
    const auto x = number_of(&(*list)[0]), y = number_of(&(*list)[1]);
    if (!x || !y) return std::nullopt;
    return Vec{*x, *y};
}

[[nodiscard]] bool good_id(std::string_view id) { return !id.empty() && !id.contains('.') && !id.contains('/'); }

std::expected<std::vector<Port>, std::string> ports_of(const Value* value, std::string_view where) {
    std::vector<Port> out;
    if (!value || value->is_null()) return out;
    const Value::List* list = value->list();
    if (!list) return std::unexpected(std::format("{}: a list of ports (ids, or {{ id, label }})", where));
    for (std::size_t index = 0; index < list->size(); ++index) {
        const Value& one = (*list)[index];
        Port port;
        if (one.type() == Value::Type::text) port.id = std::string(one.as_string());
        else if (const Value* id = one.get("id")) {
            port.id = std::string(id->as_string());
            if (const Value* label = one.get("label")) port.label = std::string(label->as_string());
        }
        if (!good_id(port.id)) return std::unexpected(std::format("{}[{}]: a port's id is a word without `.` or `/`", where, index));
        if (std::ranges::contains(out, port.id, &Port::id)) return std::unexpected(std::format("{}[{}]: the port `{}` is named twice", where, index, port.id));
        out.push_back(std::move(port));
    }
    return out;
}

Value ports_value(const std::vector<Port>& ports) {
    Value::List list;
    for (const Port& port : ports) {
        if (port.label.empty()) list.emplace_back(port.id);
        else list.push_back(Value{}.set("id", port.id).set("label", port.label));
    }
    return Value(std::move(list));
}

}  // namespace

const Node* Graph::node(std::string_view id) const noexcept {
    const auto at = std::ranges::find(nodes, id, &Node::id);
    return at == nodes.end() ? nullptr : &*at;
}
Node* Graph::node(std::string_view id) noexcept {
    const auto at = std::ranges::find(nodes, id, &Node::id);
    return at == nodes.end() ? nullptr : &*at;
}
const Edge* Graph::edge(std::string_view id) const noexcept {
    const auto at = std::ranges::find(edges, id, &Edge::id);
    return at == edges.end() ? nullptr : &*at;
}
std::string Graph::free_node_id(std::string_view base) const {
    std::string wanted = good_id(base) ? std::string(base) : std::string("node");
    std::string id = wanted;
    for (int counter = 2; node(id); ++counter) id = std::format("{}-{}", wanted, counter);
    return id;
}
std::string Graph::free_edge_id() const {
    for (std::size_t counter = 1;; ++counter)
        if (const std::string id = std::format("e{}", counter); !edge(id)) return id;
}

std::optional<End> parse_end(std::string_view text) {
    const auto dot = text.find('.');
    End end{std::string(text.substr(0, dot)), dot == std::string_view::npos ? std::string() : std::string(text.substr(dot + 1))};
    if (!good_id(end.node) || (dot != std::string_view::npos && !good_id(end.port))) return std::nullopt;
    return end;
}
std::string end_text(const End& end) { return end.port.empty() ? end.node : std::format("{}.{}", end.node, end.port); }

std::optional<Address> parse_address(std::string_view text) {
    for (const auto& [prefix, kind] : {std::pair{std::string_view("node."), Address::Kind::node}, std::pair{std::string_view("edge."), Address::Kind::edge}})
        if (text.starts_with(prefix) && good_id(text.substr(prefix.size()))) return Address{kind, std::string(text.substr(prefix.size()))};
    return std::nullopt;
}
std::string address_of(const Address& address) { return std::format("{}.{}", address.kind == Address::Kind::node ? "node" : "edge", address.id); }

std::expected<Graph, std::string> read(const Value& value) {
    Graph out;
    if (value.is_null()) return out;
    const Value::List* nodes = value.get("nodes") ? value.get("nodes")->list() : nullptr;
    if (!value.get("nodes") && !value.get("edges")) return std::unexpected(std::string("a graph is { nodes: [ … ], edges: [ … ] }"));
    if (value.get("nodes") && !nodes) return std::unexpected(std::string("nodes: a list of nodes"));
    for (std::size_t index = 0; nodes && index < nodes->size(); ++index) {
        const Value& one = (*nodes)[index];
        const std::string where = std::format("nodes[{}]", index);
        Node node;
        if (const Value* id = one.get("id")) node.id = std::string(id->as_string());
        if (!good_id(node.id)) return std::unexpected(std::format("{}.id: a node has an id, a word without `.` or `/`", where));
        if (out.node(node.id)) return std::unexpected(std::format("{}.id: the node `{}` is named twice", where, node.id));
        if (const Value* label = one.get("label")) node.label = std::string(label->as_string());
        if (const Value* kind = one.get("kind")) node.kind = std::string(kind->as_string());
        if (const Value* at = one.get("at"); at && !at->is_null()) {
            const auto place = pair_of(at);
            if (!place) return std::unexpected(std::format("{}.at: [x, y], two numbers", where));
            node.at = *place;
        } else {
            node.placed = false;
        }
        if (const Value* size = one.get("size"); size && !size->is_null()) {
            const auto extent = pair_of(size);
            if (!extent || extent->x <= 0 || extent->y <= 0) return std::unexpected(std::format("{}.size: [width, height], both above 0", where));
            node.size = *extent;
        }
        auto inputs = ports_of(one.get("inputs"), where + ".inputs");
        if (!inputs) return std::unexpected(inputs.error());
        auto outputs = ports_of(one.get("outputs"), where + ".outputs");
        if (!outputs) return std::unexpected(outputs.error());
        node.inputs = std::move(*inputs);
        node.outputs = std::move(*outputs);
        if (const Value* locked = one.get("locked")) node.locked = locked->as_bool(false);
        out.nodes.push_back(std::move(node));
    }
    const Value::List* edges = value.get("edges") ? value.get("edges")->list() : nullptr;
    if (value.get("edges") && !value.get("edges")->is_null() && !edges) return std::unexpected(std::string("edges: a list of edges"));
    for (std::size_t index = 0; edges && index < edges->size(); ++index) {
        const Value& one = (*edges)[index];
        const std::string where = std::format("edges[{}]", index);
        Edge edge;
        if (const Value* id = one.get("id"); id && !id->as_string().empty()) {
            edge.id = std::string(id->as_string());
            if (!good_id(edge.id)) return std::unexpected(std::format("{}.id: a word without `.` or `/`", where));
            if (out.edge(edge.id)) return std::unexpected(std::format("{}.id: the edge `{}` is named twice", where, edge.id));
        }
        for (const auto& [key, end, output] : {std::tuple{"from", &edge.from, true}, std::tuple{"to", &edge.to, false}}) {
            const Value* text = one.get(key);
            const auto parsed = text ? parse_end(text->as_string()) : std::nullopt;
            if (!parsed) return std::unexpected(std::format("{}.{}: a node's id, or `node.port`", where, key));
            const Node* node = out.node(parsed->node);
            if (!node) return std::unexpected(std::format("{}.{}: there is no node `{}`", where, key, parsed->node));
            const auto& ports = output ? node->outputs : node->inputs;
            if (!parsed->port.empty() && !std::ranges::contains(ports, parsed->port, &Port::id))
                return std::unexpected(std::format("{}.{}: the node `{}` has no {} `{}`", where, key, parsed->node, output ? "output" : "input", parsed->port));
            *end = *parsed;
        }
        if (const Value* label = one.get("label")) edge.label = std::string(label->as_string());
        out.edges.push_back(std::move(edge));
    }
    // Edges without an id are given one now, none already used.
    for (Edge& edge : out.edges)
        if (edge.id.empty()) edge.id = out.free_edge_id();
    return out;
}

Value write(const Graph& graph) {
    Value::List nodes;
    for (const Node& node : graph.nodes) {
        Value one;
        one.set("id", node.id);
        if (!node.label.empty()) one.set("label", node.label);
        if (!node.kind.empty()) one.set("kind", node.kind);
        if (node.placed) one.set("at", Value(Value::List{Value(node.at.x), Value(node.at.y)}));
        if (!(node.size == Vec{160, 48})) one.set("size", Value(Value::List{Value(node.size.x), Value(node.size.y)}));
        if (!node.inputs.empty()) one.set("inputs", ports_value(node.inputs));
        if (!node.outputs.empty()) one.set("outputs", ports_value(node.outputs));
        if (node.locked) one.set("locked", true);
        nodes.push_back(std::move(one));
    }
    Value::List edges;
    for (const Edge& edge : graph.edges) {
        Value one;
        one.set("id", edge.id).set("from", end_text(edge.from)).set("to", end_text(edge.to));
        if (!edge.label.empty()) one.set("label", edge.label);
        edges.push_back(std::move(one));
    }
    return Value{}.set("nodes", Value(std::move(nodes))).set("edges", Value(std::move(edges)));
}

double snap(double value, double step) noexcept { return step > 0 ? std::round(value / step) * step : value; }

// ── Geometry ──

Vec port_position(const Node& node, std::string_view port, bool output, Direction direction) noexcept {
    const auto& ports = output ? node.outputs : node.inputs;
    const auto found = std::ranges::find(ports, port, &Port::id);
    const double count = ports.empty() ? 1.0 : static_cast<double>(ports.size());
    const double slot = found == ports.end() ? 0.5 * count - 0.5 : static_cast<double>(found - ports.begin());
    const double along = (slot + 0.5) / count;
    if (direction == Direction::down) return {node.at.x + node.size.x * along, output ? node.at.y + node.size.y : node.at.y};
    return {output ? node.at.x + node.size.x : node.at.x, node.at.y + node.size.y * along};
}

namespace {

// How far a way round reaches out of a port, how far beyond the nodes it runs and how far one runs beyond another; how
// far edges side by side stand from the straight way and from each other (room for a label between).
constexpr double reach = 36, lane_room = 28, lane_step = 22, beside_first = 8, beside_step = 18;

[[nodiscard]] bool holds(const Node& node, Vec point, double margin) noexcept {
    return point.x > node.at.x - margin && point.x < node.at.x + node.size.x + margin && point.y > node.at.y - margin && point.y < node.at.y + node.size.y + margin;
}

// The one cubic between two different nodes' sides that face each other; none where the ports keep their sides (a way
// back) or it would pass through a third node.
[[nodiscard]] std::optional<std::array<Vec, 4>> straight(const Graph& graph, const Node& from, const Node& to, const Edge& edge, Direction direction) noexcept {
    const bool down = direction == Direction::down;
    const bool behind = down ? to.at.y + to.size.y <= from.at.y : to.at.x + to.size.x <= from.at.x;
    const bool bare = from.inputs.empty() && from.outputs.empty() && to.inputs.empty() && to.outputs.empty();
    if (behind && !bare) return std::nullopt;
    // Back between nodes without ports: against the flow, from the input side to the output side.
    const Vec start = port_position(from, behind ? std::string_view() : std::string_view(edge.from.port), !behind, direction);
    const Vec end = port_position(to, behind ? std::string_view() : std::string_view(edge.to.port), behind, direction);
    const double sign = behind ? -1 : 1;
    const double gap = sign * (down ? end.y - start.y : end.x - start.x);
    const double pull = sign * std::max(40.0, gap > 0 ? gap / 2 : -gap / 2 + 60);
    const std::array<Vec, 4> curve = down ? std::array<Vec, 4>{start, {start.x, start.y + pull}, {end.x, end.y - pull}, end}
                                          : std::array<Vec, 4>{start, {start.x + pull, start.y}, {end.x - pull, end.y}, end};
    for (int step = 1; step < 32; ++step) {
        const Vec point = cubic_point(curve, step / 32.0);
        for (const Node& other : graph.nodes)
            if (&other != &from && &other != &to && holds(other, point, 4)) return std::nullopt;
    }
    return curve;
}

}  // namespace

Route route_of(const Graph& graph, const Edge& edge, Direction direction) noexcept {
    const Node* from = graph.node(edge.from.node);
    const Node* to = graph.node(edge.to.node);
    if (!from || !to) return {};
    const bool down = direction == Direction::down;
    Route out;
    if (from == to) {
        // A loop: out of the output side, round the node's far edge, back into the input side.
        const Vec start = port_position(*from, edge.from.port, true, direction), end = port_position(*to, edge.to.port, false, direction);
        const double round = (down ? from->size.x : from->size.y) * 0.75 + 24;
        out.pieces[0] = down ? std::array<Vec, 4>{start, {start.x + round, start.y + 48}, {end.x + round, end.y - 48}, end}
                             : std::array<Vec, 4>{start, {start.x + 48, start.y + round}, {end.x - 48, end.y + round}, end};
        out.count = 1, out.label = out.middle(), out.side = down ? Vec{1, 0} : Vec{0, 1};
        return out;
    }
    if (auto curve = straight(graph, *from, *to, edge, direction)) {
        // The others that run straight between the same two: this one stands after those before it going its way.
        std::size_t all = 0, before = 0;
        bool past = false;
        for (const Edge& other : graph.edges) {
            const bool along = other.from.node == edge.from.node && other.to.node == edge.to.node;
            if (!along && !(other.from.node == edge.to.node && other.to.node == edge.from.node)) continue;
            if (other.id == edge.id) past = true, ++all;
            else if (along ? straight(graph, *from, *to, other, direction).has_value() : straight(graph, *to, *from, other, direction).has_value()) {
                ++all;
                if (along && !past) ++before;
            }
        }
        out.count = 1;
        const Vec chord{(*curve)[3].x - (*curve)[0].x, (*curve)[3].y - (*curve)[0].y};
        const double length = std::hypot(chord.x, chord.y);
        if (all > 1 && length > 0) {
            const Vec right{-chord.y / length, chord.x / length};
            const double off = beside_first + beside_step * static_cast<double>(before);
            for (Vec& point : *curve) point = {point.x + right.x * off, point.y + right.y * off};
            out.side = right;
        }
        out.pieces[0] = *curve;
        out.label = out.middle();
        return out;
    }
    // Round: out along the flow, along a lane beyond every node on the way, and in from before the target.
    const Vec start = port_position(*from, edge.from.port, true, direction), end = port_position(*to, edge.to.port, false, direction);
    std::size_t earlier = 0;
    for (const Edge& other : graph.edges) {
        if (other.id == edge.id) break;
        const Node* a = graph.node(other.from.node);
        const Node* b = graph.node(other.to.node);
        if (a && b && a != b && !straight(graph, *a, *b, other, direction)) ++earlier;
    }
    const auto along = [down](Vec v) { return down ? v.y : v.x; };
    const auto across = [down](Vec v) { return down ? v.x : v.y; };
    const auto at = [down](double flow, double side) { return down ? Vec{side, flow} : Vec{flow, side}; };
    const double low = std::min(along(start), along(end)) - reach, high = std::max(along(start), along(end)) + reach;
    double lane = std::max(across(start), across(end));
    for (const Node& node : graph.nodes) {
        const Vec far{node.at.x + node.size.x, node.at.y + node.size.y};
        if (along(far) >= low && along(node.at) <= high) lane = std::max(lane, across(far));
    }
    lane += lane_room + lane_step * static_cast<double>(earlier);
    const bool back = along(end) < along(start);
    const double first = back ? along(start) : along(start) + 2 * reach, last = back ? along(end) : along(end) - 2 * reach;
    out.pieces = {{{start, at(along(start) + reach, across(start)), at(along(start) + reach, lane), at(first, lane)},
                   {at(first, lane), at(first + (last - first) / 3, lane), at(first + 2 * (last - first) / 3, lane), at(last, lane)},
                   {at(last, lane), at(along(end) - reach, lane), at(along(end) - reach, across(end)), end}}};
    out.count = 3, out.label = out.middle(), out.side = down ? Vec{1, 0} : Vec{0, 1};
    return out;
}

Vec cubic_point(const std::array<Vec, 4>& c, double t) noexcept {
    const double u = 1 - t;
    const double a = u * u * u, b = 3 * u * u * t, d = 3 * u * t * t, e = t * t * t;
    return {a * c[0].x + b * c[1].x + d * c[2].x + e * c[3].x, a * c[0].y + b * c[1].y + d * c[2].y + e * c[3].y};
}

double distance_to(const Route& route, Vec point) noexcept {
    constexpr int steps = 32;
    double best = std::numeric_limits<double>::infinity();
    for (const std::array<Vec, 4>& curve : route.cubics()) {
        Vec previous = curve[0];
        for (int step = 1; step <= steps; ++step) {
            const Vec next = cubic_point(curve, static_cast<double>(step) / steps);
            // The distance to the segment previous–next.
            const double dx = next.x - previous.x, dy = next.y - previous.y, length = dx * dx + dy * dy;
            const double t = length > 0 ? std::clamp(((point.x - previous.x) * dx + (point.y - previous.y) * dy) / length, 0.0, 1.0) : 0.0;
            best = std::min(best, std::hypot(previous.x + dx * t - point.x, previous.y + dy * t - point.y));
            previous = next;
        }
    }
    return best;
}

Bounds bounds_of(const Graph& graph) noexcept {
    Bounds out;
    for (const Node& node : graph.nodes) {
        out.low = {std::min(out.low.x, node.at.x), std::min(out.low.y, node.at.y)};
        out.high = {std::max(out.high.x, node.at.x + node.size.x), std::max(out.high.y, node.at.y + node.size.y)};
    }
    return out;
}

Bounds extent_of(const Graph& graph, Direction direction) noexcept {
    Bounds out = bounds_of(graph);
    if (out.empty()) return out;
    const auto hold = [&out](Vec point) {
        out.low = {std::min(out.low.x, point.x), std::min(out.low.y, point.y)};
        out.high = {std::max(out.high.x, point.x), std::max(out.high.y, point.y)};
    };
    for (const Edge& edge : graph.edges) {
        const Route route = route_of(graph, edge, direction);
        for (const std::array<Vec, 4>& curve : route.cubics())
            for (int step = 0; step <= 16; ++step) hold(cubic_point(curve, step / 16.0));
        if (edge.label.empty() || !route.count) continue;
        // A caption: about 7 units a letter, 18 high, up to the width it is cut at.
        const double half_wide = std::min(80.0, 3.5 * static_cast<double>(edge.label.size())), half_high = 9;
        const double off = 9 + std::abs(route.side.x) * half_wide;
        const Vec centre{route.label.x + route.side.x * off, route.label.y + route.side.y * off};
        hold({centre.x - half_wide, centre.y - half_high}), hold({centre.x + half_wide, centre.y + half_high});
    }
    return out;
}

// ── The layered layout ──

namespace {

// The layout's working graph: the nodes and the points edges pass through on the layers between their ends, each
// edge a run of segments from one layer to the next.
struct Working {
    std::size_t                           real = 0;       // nodes [0, real) are the graph's; the rest are points
    std::vector<int>                      layer;          // by node
    std::vector<double>                   breadth, depth; // across a layer, along the flow
    std::vector<std::vector<std::size_t>> up, down;       // neighbours in the layer before and after
    std::vector<std::vector<std::size_t>> layers;         // each layer's nodes in order
};

std::size_t pair_crossings(const Working& w, const std::vector<std::size_t>& upper, const std::vector<std::size_t>& lower) {
    // Each segment by its two places; two cross when their order differs at the two ends.
    std::vector<std::size_t> place(w.layer.size(), 0);
    for (std::size_t index = 0; index < upper.size(); ++index) place[upper[index]] = index;
    for (std::size_t index = 0; index < lower.size(); ++index) place[lower[index]] = index;
    std::vector<std::pair<std::size_t, std::size_t>> segments;
    for (const std::size_t node : upper)
        for (const std::size_t next : w.down[node]) segments.emplace_back(place[node], place[next]);
    std::size_t count = 0;
    for (std::size_t one = 0; one < segments.size(); ++one)
        for (std::size_t other = one + 1; other < segments.size(); ++other) {
            const auto [a0, a1] = segments[one];
            const auto [b0, b1] = segments[other];
            if ((a0 < b0 && a1 > b1) || (a0 > b0 && a1 < b1)) ++count;
        }
    return count;
}

std::size_t all_crossings(const Working& w) {
    std::size_t count = 0;
    for (std::size_t layer = 0; layer + 1 < w.layers.size(); ++layer) count += pair_crossings(w, w.layers[layer], w.layers[layer + 1]);
    return count;
}

Working working(const Graph& graph, const LayoutOptions& options) {
    Working w;
    const std::size_t count = graph.nodes.size();
    w.real = count;
    std::map<std::string, std::size_t, std::less<>> index;
    for (std::size_t at = 0; at < count; ++at) index.emplace(graph.nodes[at].id, at);
    // Each edge as a pair of indices, self-loops and repeats left out of the layering.
    std::vector<std::pair<std::size_t, std::size_t>> pairs;
    for (const Edge& edge : graph.edges) {
        const auto from = index.find(edge.from.node), to = index.find(edge.to.node);
        if (from == index.end() || to == index.end() || from->second == to->second) continue;
        if (std::ranges::contains(pairs, std::pair{from->second, to->second})) continue;
        pairs.emplace_back(from->second, to->second);
    }
    // Cycles broken: a depth-first order from each node in turn; an edge to a node still on the path is reversed.
    std::vector<std::vector<std::size_t>> out(count);
    for (const auto& [from, to] : pairs) out[from].push_back(to);
    std::vector<int> state(count, 0);  // 0 not seen, 1 on the path, 2 done
    std::set<std::pair<std::size_t, std::size_t>> reversed;
    for (std::size_t start = 0; start < count; ++start) {
        if (state[start]) continue;
        std::vector<std::pair<std::size_t, std::size_t>> stack{{start, 0}};
        state[start] = 1;
        while (!stack.empty()) {
            auto& [node, next] = stack.back();
            if (next < out[node].size()) {
                const std::size_t to = out[node][next++];
                if (state[to] == 1) reversed.emplace(node, to);
                else if (state[to] == 0) state[to] = 1, stack.emplace_back(to, 0);
            } else {
                state[node] = 2;
                stack.pop_back();
            }
        }
    }
    std::vector<std::pair<std::size_t, std::size_t>> forward;
    for (const auto& [from, to] : pairs) forward.push_back(reversed.contains({from, to}) ? std::pair{to, from} : std::pair{from, to});
    // Layers: the longest path from a source (a topological order, the lowest index first among the ready).
    std::vector<std::vector<std::size_t>> after(count);
    std::vector<std::size_t> waiting(count, 0);
    for (const auto& [from, to] : forward) after[from].push_back(to), ++waiting[to];
    w.layer.assign(count, 0);
    std::set<std::size_t> ready;
    for (std::size_t at = 0; at < count; ++at)
        if (!waiting[at]) ready.insert(at);
    while (!ready.empty()) {
        const std::size_t node = *ready.begin();
        ready.erase(ready.begin());
        for (const std::size_t to : after[node]) {
            w.layer[to] = std::max(w.layer[to], w.layer[node] + 1);
            if (--waiting[to] == 0) ready.insert(to);
        }
    }
    const bool down = options.direction == Direction::down;
    for (const Node& node : graph.nodes) {
        w.breadth.push_back(down ? node.size.x : node.size.y);
        w.depth.push_back(down ? node.size.y : node.size.x);
    }
    w.up.assign(count, {});
    w.down.assign(count, {});
    // Edges across layers pass through a point on each layer between.
    for (const auto& [from, to] : forward) {
        std::size_t previous = from;
        for (int layer = w.layer[from] + 1; layer < w.layer[to]; ++layer) {
            const std::size_t point = w.layer.size();
            w.layer.push_back(layer);
            w.breadth.push_back(8);
            w.depth.push_back(0);
            w.up.emplace_back();
            w.down.emplace_back();
            w.down[previous].push_back(point);
            w.up[point].push_back(previous);
            previous = point;
        }
        w.down[previous].push_back(to);
        w.up[to].push_back(previous);
    }
    int deepest = 0;
    for (const int layer : w.layer) deepest = std::max(deepest, layer);
    w.layers.assign(static_cast<std::size_t>(deepest) + 1, {});
    // The first order: each node as a depth-first walk from the sources meets it (neighbours stay near).
    std::vector<char> placed(w.layer.size(), 0);
    const auto visit = [&](std::size_t start) {
        std::vector<std::size_t> stack{start};
        while (!stack.empty()) {
            const std::size_t node = stack.back();
            stack.pop_back();
            if (placed[node]) continue;
            placed[node] = 1;
            w.layers[static_cast<std::size_t>(w.layer[node])].push_back(node);
            for (auto next = w.down[node].rbegin(); next != w.down[node].rend(); ++next)
                if (!placed[*next]) stack.push_back(*next);
        }
    };
    for (std::size_t at = 0; at < count; ++at)
        if (w.up[at].empty()) visit(at);
    for (std::size_t at = 0; at < w.layer.size(); ++at)
        if (!placed[at]) visit(at);
    return w;
}

// The order in each layer: barycentres of the neighbours in the layer just placed, swept down then up, stable for ties;
// the order with the fewest crossings is kept.
void order(Working& w) {
    std::vector<std::vector<std::size_t>> best = w.layers;
    std::size_t fewest = all_crossings(w);
    std::vector<double> position(w.layer.size(), 0);
    const auto number = [&](const std::vector<std::size_t>& layer) {
        for (std::size_t index = 0; index < layer.size(); ++index) position[layer[index]] = static_cast<double>(index);
    };
    for (const auto& layer : w.layers) number(layer);
    for (int sweep = 0; sweep < 8 && fewest > 0; ++sweep) {
        const bool downwards = sweep % 2 == 0;
        const std::size_t layers = w.layers.size();
        for (std::size_t step = 1; step < layers; ++step) {
            const std::size_t at = downwards ? step : layers - 1 - step;
            auto& layer = w.layers[at];
            std::vector<std::pair<double, std::size_t>> keyed;
            for (std::size_t index = 0; index < layer.size(); ++index) {
                const auto& neighbours = downwards ? w.up[layer[index]] : w.down[layer[index]];
                double sum = 0;
                for (const std::size_t neighbour : neighbours) sum += position[neighbour];
                keyed.emplace_back(neighbours.empty() ? static_cast<double>(index) : sum / static_cast<double>(neighbours.size()), layer[index]);
            }
            std::ranges::stable_sort(keyed, {}, &std::pair<double, std::size_t>::first);
            for (std::size_t index = 0; index < layer.size(); ++index) layer[index] = keyed[index].second;
            number(layer);
        }
        if (const std::size_t now = all_crossings(w); now < fewest) fewest = now, best = w.layers;
    }
    w.layers = std::move(best);
}

}  // namespace

std::vector<Vec> layered(const Graph& graph, const LayoutOptions& options) {
    if (graph.nodes.empty()) return {};
    Working w = working(graph, options);
    order(w);
    // Across each layer: packed in its order, then each node pulled towards the middle of its neighbours (the layers
    // before and after, in turn), the order and the gaps kept.
    std::vector<double> centre(w.layer.size(), 0);
    for (const auto& layer : w.layers) {
        double along = 0;
        for (const std::size_t node : layer) {
            centre[node] = along + w.breadth[node] / 2;
            along += w.breadth[node] + options.node_gap;
        }
    }
    const auto settle = [&](std::vector<std::size_t>& layer, const std::vector<double>& wanted) {
        // Left to right, each no nearer its left neighbour than the gap; then right to left the same; then the average.
        std::vector<double> forward = wanted, backward = wanted;
        for (std::size_t index = 1; index < layer.size(); ++index) {
            const double least = forward[index - 1] + (w.breadth[layer[index - 1]] + w.breadth[layer[index]]) / 2 + options.node_gap;
            forward[index] = std::max(forward[index], least);
        }
        for (std::size_t index = layer.size(); index-- > 1;) {
            const double most = backward[index] - (w.breadth[layer[index - 1]] + w.breadth[layer[index]]) / 2 - options.node_gap;
            backward[index - 1] = std::min(backward[index - 1], most);
        }
        // Each pass keeps the gaps; their mean keeps them too (the order is the same in both).
        for (std::size_t index = 0; index < layer.size(); ++index) centre[layer[index]] = (forward[index] + backward[index]) / 2;
    };
    for (int round = 0; round < 8; ++round) {
        const bool downwards = round % 2 == 0;
        for (std::size_t step = 0; step < w.layers.size(); ++step) {
            auto& layer = w.layers[downwards ? step : w.layers.size() - 1 - step];
            std::vector<double> wanted;
            for (const std::size_t node : layer) {
                const auto& neighbours = round < 4 ? (downwards ? w.up[node] : w.down[node]) : (w.up[node].size() >= w.down[node].size() ? w.up[node] : w.down[node]);
                if (neighbours.empty()) {
                    wanted.push_back(centre[node]);
                    continue;
                }
                double sum = 0;
                for (const std::size_t neighbour : neighbours) sum += centre[neighbour];
                wanted.push_back(sum / static_cast<double>(neighbours.size()));
            }
            settle(layer, wanted);
        }
    }
    // Along the flow: each layer as deep as its deepest node, the gap between.
    std::vector<double> start(w.layers.size(), 0), deepest(w.layers.size(), 0);
    for (std::size_t node = 0; node < w.layer.size(); ++node) deepest[static_cast<std::size_t>(w.layer[node])] = std::max(deepest[static_cast<std::size_t>(w.layer[node])], w.depth[node]);
    for (std::size_t layer = 1; layer < w.layers.size(); ++layer) start[layer] = start[layer - 1] + deepest[layer - 1] + options.layer_gap;
    // The leftmost at 0.
    double least = std::numeric_limits<double>::infinity();
    for (std::size_t node = 0; node < w.real; ++node) least = std::min(least, centre[node] - w.breadth[node] / 2);
    std::vector<Vec> out(w.real);
    const bool down = options.direction == Direction::down;
    for (std::size_t node = 0; node < w.real; ++node) {
        const std::size_t layer = static_cast<std::size_t>(w.layer[node]);
        const double across = centre[node] - w.breadth[node] / 2 - least;
        const double along = start[layer] + (deepest[layer] - w.depth[node]) / 2;
        out[node] = down ? Vec{across, along} : Vec{along, across};
    }
    return out;
}

std::size_t crossings(const Graph& graph, Direction direction) {
    // Two edges cross when their curves do: sampled as polylines.
    std::vector<std::vector<Vec>> lines;
    for (const Edge& edge : graph.edges) {
        const Route route = route_of(graph, edge, direction);
        std::vector<Vec> line;
        for (const std::array<Vec, 4>& curve : route.cubics())
            for (int step = 0; step <= 16; ++step) line.push_back(cubic_point(curve, step / 16.0));
        lines.push_back(std::move(line));
    }
    const auto cross = [](Vec a, Vec b, Vec c, Vec d) {
        const auto side = [](Vec p, Vec q, Vec r) { return (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x); };
        const double d1 = side(c, d, a), d2 = side(c, d, b), d3 = side(a, b, c), d4 = side(a, b, d);
        return ((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) && ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0));
    };
    std::size_t count = 0;
    for (std::size_t one = 0; one < lines.size(); ++one)
        for (std::size_t other = one + 1; other < lines.size(); ++other) {
            bool met = false;
            for (std::size_t a = 0; a + 1 < lines[one].size() && !met; ++a)
                for (std::size_t b = 0; b + 1 < lines[other].size() && !met; ++b) met = cross(lines[one][a], lines[one][a + 1], lines[other][b], lines[other][b + 1]);
            count += met;
        }
    return count;
}

}  // namespace omui::graph
