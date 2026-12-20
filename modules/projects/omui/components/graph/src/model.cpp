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

std::array<Vec, 4> edge_curve(const Graph& graph, const Edge& edge, Direction direction) noexcept {
    const Node* from = graph.node(edge.from.node);
    const Node* to = graph.node(edge.to.node);
    if (!from || !to) return {};
    const Vec start = port_position(*from, edge.from.port, true, direction), end = port_position(*to, edge.to.port, false, direction);
    const bool down = direction == Direction::down;
    if (from == to) {
        // A loop: out of the output side, round the node's far edge, back into the input side.
        const double reach = (down ? from->size.x : from->size.y) * 0.75 + 24;
        if (down) return {start, Vec{start.x + reach, start.y + 48}, Vec{end.x + reach, end.y - 48}, end};
        return {start, Vec{start.x + 48, start.y + reach}, Vec{end.x - 48, end.y + reach}, end};
    }
    // Along the flow, at least half the gap (more when the edge goes back against it).
    const double gap = down ? end.y - start.y : end.x - start.x;
    const double pull = std::max(40.0, gap > 0 ? gap / 2 : std::abs(gap) / 2 + 60);
    if (down) return {start, Vec{start.x, start.y + pull}, Vec{end.x, end.y - pull}, end};
    return {start, Vec{start.x + pull, start.y}, Vec{end.x - pull, end.y}, end};
}

Vec cubic_point(const std::array<Vec, 4>& c, double t) noexcept {
    const double u = 1 - t;
    const double a = u * u * u, b = 3 * u * u * t, d = 3 * u * t * t, e = t * t * t;
    return {a * c[0].x + b * c[1].x + d * c[2].x + e * c[3].x, a * c[0].y + b * c[1].y + d * c[2].y + e * c[3].y};
}

double distance_to(const std::array<Vec, 4>& curve, Vec point) noexcept {
    constexpr int steps = 32;
    double best = std::numeric_limits<double>::infinity();
    Vec previous = curve[0];
    for (int step = 1; step <= steps; ++step) {
        const Vec next = cubic_point(curve, static_cast<double>(step) / steps);
        // The distance to the segment previous–next.
        const double dx = next.x - previous.x, dy = next.y - previous.y, length = dx * dx + dy * dy;
        const double t = length > 0 ? std::clamp(((point.x - previous.x) * dx + (point.y - previous.y) * dy) / length, 0.0, 1.0) : 0.0;
        best = std::min(best, std::hypot(previous.x + dx * t - point.x, previous.y + dy * t - point.y));
        previous = next;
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
        const auto curve = edge_curve(graph, edge, direction);
        std::vector<Vec> line;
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
