// omui.ui.graph:model — a graph as data: nodes with ports, edges between them, their addresses, a layered layout and
// the curves edges are drawn along. No picture and no input: what the editor edits, what a designer (a state machine's,
// a node network's) reads and writes, and what a test checks.
//
// A node has an id, a label, a place (its top-left, in the graph's own units), a size and ports — inputs on the side
// the flow comes from, outputs on the side it goes to; a node without ports is its own one port each way. An edge goes
// from a node's output (`a` or `a.out`) to a node's input (`b` or `b.in`).
export module omui.ui.graph:model;

import std;
import omui.core;

export namespace omui::graph {

struct Vec {
    double x = 0, y = 0;
    friend constexpr bool operator==(const Vec& a, const Vec& b) noexcept { return a.x == b.x && a.y == b.y; }
};

struct Port {
    std::string id, label;
    friend bool operator==(const Port&, const Port&) noexcept;  // defaulted in model.cpp: GCC 16.1 fails on it inline in an importer
};

struct Node {
    std::string       id, label;
    std::string       kind;          // what it is to its domain ("initial", "parallel"): drawn as its accent
    Vec               at;            // its top-left
    Vec               size{160, 48};
    std::vector<Port> inputs, outputs;
    bool              locked = false;  // shown, not moved, renamed or taken out
    bool              placed = true;   // `at` was given (a layout places the others)
    friend bool operator==(const Node&, const Node&) noexcept;  // defaulted in model.cpp: GCC 16.1 fails on it inline in an importer
};

// One end of an edge: a node, and one of its ports (empty: the node's side).
struct End {
    std::string node, port;
    friend bool operator==(const End&, const End&) noexcept;  // defaulted in model.cpp: GCC 16.1 fails on it inline in an importer
};

struct Edge {
    std::string id;
    End         from, to;
    std::string label;
    friend bool operator==(const Edge&, const Edge&) noexcept;  // defaulted in model.cpp: GCC 16.1 fails on it inline in an importer
};

struct Graph {
    std::vector<Node> nodes;
    std::vector<Edge> edges;
    friend bool operator==(const Graph&, const Graph&) noexcept;  // defaulted in model.cpp: GCC 16.1 fails on it inline in an importer

    [[nodiscard]] const Node* node(std::string_view id) const noexcept;
    [[nodiscard]] Node*       node(std::string_view id) noexcept;
    [[nodiscard]] const Edge* edge(std::string_view id) const noexcept;
    // A new id from `base` no node (or edge) has: `base`, `base-2`, `base-3` …
    [[nodiscard]] std::string free_node_id(std::string_view base) const;
    [[nodiscard]] std::string free_edge_id() const;
};

// ── As data ──
// { nodes: [{ id, label?, kind?, at?: [x, y], size?: [w, h], inputs?: [id | { id, label }], outputs?: […], locked? }],
//   edges: [{ id?, from: "a" | "a.out", to: "b" | "b.in", label? }] }: the graph, or the first thing wrong with its place
// ("nodes[2].id: …"). A missing or repeated id, an edge's end at no node or no such port are problems; an edge
// without an id is given one. Nodes without `at` are laid out (`placed` false).
[[nodiscard]] std::expected<Graph, std::string> read(const Value& graph);
// The same as a Value (what `edited` hands out and `graph` holds); `read(write(g)) == g` for a graph every node of
// which is placed.
[[nodiscard]] Value write(const Graph& graph);

// "a" or "a.out" (a node's id holds no dot).
[[nodiscard]] std::optional<End> parse_end(std::string_view text);
[[nodiscard]] std::string        end_text(const End& end);

// ── Addresses ──
// `node.<id>`, `edge.<id>`: what the editor chooses, and its items' keys.
struct Address {
    enum class Kind : std::uint8_t { node, edge };
    Kind        kind = Kind::node;
    std::string id;
    friend bool operator==(const Address&, const Address&) = default;
};
[[nodiscard]] std::optional<Address> parse_address(std::string_view text);
[[nodiscard]] std::string            address_of(const Address& address);

// ── Layout ──
// The flow: down the page (inputs on the top side, outputs on the bottom) or across it (left to right).
enum class Direction : std::uint8_t { down, right };
struct LayoutOptions {
    Direction direction = Direction::down;
    double    layer_gap = 64;  // between layers, along the flow
    double    node_gap = 32;   // between nodes of a layer
};
// A layered layout (Sugiyama's frame): cycles broken by a depth-first order (the edges against it reversed), layers by
// the longest path from the sources, an edge across layers through a point on each, the order in each layer by
// barycentres swept down and up (the fewest crossings kept), and each node pulled towards its neighbours within the
// layer's order. The same graph gives the same places on every platform. Each node's top-left, by its index.
[[nodiscard]] std::vector<Vec> layered(const Graph& graph, const LayoutOptions& options = {});
// The edges crossing one another with the nodes where they are (what the layout keeps low).
[[nodiscard]] std::size_t crossings(const Graph& graph, Direction direction);

// ── Geometry ──
// Where an edge's end meets its node: on the side the flow leaves by (an output) or enters by (an input), its ports
// spread along it.
[[nodiscard]] Vec port_position(const Node& node, std::string_view port, bool output, Direction direction) noexcept;
// A point of a cubic (its start, two controls and its end).
[[nodiscard]] Vec cubic_point(const std::array<Vec, 4>& curve, double t) noexcept;

// The path an edge is drawn along, one cubic or three, and where its label goes.
//   Between nodes that face each other it is one cubic from side to side (a back edge between nodes without ports
//   leaves by the input side and enters by the output side). Edges between the same two nodes run side by side, each to
//   the right of the way it goes. One that would pass through a node, or goes back between ports, goes round in three:
//   under the nodes across the page, right of them down it. An edge to itself loops out and back.
struct Route {
    std::array<std::array<Vec, 4>, 3> pieces{};
    std::size_t                       count = 0;
    Vec                               label{};        // the point of the path its label is by
    Vec                               side{0, -1};    // the way off the path the label lies (a unit)
    [[nodiscard]] std::span<const std::array<Vec, 4>> cubics() const noexcept { return {pieces.data(), count}; }
    [[nodiscard]] Vec middle() const noexcept { return count ? cubic_point(pieces[count / 2], 0.5) : Vec{}; }
};
[[nodiscard]] Route route_of(const Graph& graph, const Edge& edge, Direction direction) noexcept;
// How far a point is from a path.
[[nodiscard]] double distance_to(const Route& route, Vec point) noexcept;

struct Bounds {
    Vec low{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
    Vec high{-std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()};
    [[nodiscard]] bool empty() const noexcept { return low.x > high.x; }
};
[[nodiscard]] Bounds bounds_of(const Graph& graph) noexcept;
// The nodes, and every edge's path and label: what a view of the whole graph holds (a label's size is estimated, at
// life size).
[[nodiscard]] Bounds extent_of(const Graph& graph, Direction direction) noexcept;

// The nearest multiple of `step`; `step` of 0 or less: the value itself.
[[nodiscard]] double snap(double value, double step) noexcept;

}  // namespace omui::graph
