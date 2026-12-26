// mlibs.geom.api:bvh — a tree of boxes over things that have boxes: what is near a place, and what a ray meets
// first, without asking every thing (the foundation plan's §5.7, D-184: the ray query is a capability of
// geometry — physics' sweeps, picking, lines of sight, sound's occlusion and a renderer's tracing stand on it).
//
//     const geom::Bvh tree = geom::bvh_of(boxes);                       // any things, by their boxes
//     geom::each_within(tree, region, [&](std::uint32_t item) { … });   // those whose box may touch `region`
//     const auto hit = geom::nearest(tree, ray, [&](std::uint32_t item) { return geom::meet(ray, shapes[item]); });
//
//     const geom::Bvh over = geom::bvh_of(mesh);                        // a mesh's triangles
//     const auto at = geom::meet(ray, mesh, over);                      // the triangle and how far
//
// The same things in the same order make the same tree, bit for bit, on every machine: a node is cut at the
// middle thing along its longest axis, by the things' centres and then their numbers, and a query walks it in a
// stated order — so what a ray meets first is the same answer everywhere, and of two things as near, the one with
// the lower number. A query allocates nothing. The form carries a version: a builder that makes better trees (by
// surface area) fills the same nodes.
export module mlibs.geom.api:bvh;

import std;
import mlibs.math;
import :solid;
import :mesh;

// The walks' test of a node's two children at once (not exported; named, so an importer's walk may use it).
namespace mlibs::geom::walking {

// Four floats in one register (GNU vector types: SSE, NEON or wasm SIMD), each lane computed as one float is.
using Lanes [[gnu::vector_size(16)]] = float;

// A ray as two boxes are tested against it: x and y of both in one register, z of both in another.
struct Probe {
    Lanes from_across, along_across, from_deep, along_deep;
    bool  flat;  // it runs along some axis' faces: tested a box at a time
    explicit Probe(const Ray& ray) noexcept
        : from_across{ray.from.x, ray.from.y, ray.from.x, ray.from.y}, along_across{ray.along.x, ray.along.y, ray.along.x, ray.along.y}, from_deep{ray.from.z, ray.from.z, ray.from.z, ray.from.z},
          along_deep{ray.along.z, ray.along.z, ray.along.z, ray.along.z}, flat(ray.along.x == 0 || ray.along.y == 0 || ray.along.z == 0) {}
};

struct Pair {
    float first, second;  // how far along the ray each box is met; below 0: it is not
};

// What `meet(ray, box)` says of each of two boxes, to the bit: the same subtractions, divisions and comparisons, a
// lane each, so two boxes cost little more than one did.
[[nodiscard]] inline Pair meet_both(const Ray& ray, const Probe& probe, const Box3& first, const Box3& second) noexcept {
    static_assert(sizeof(Box3) == 6 * sizeof(float) && std::is_trivially_copyable_v<Box3>);
    if (probe.flat) {
        const std::optional<float> one = meet(ray, first), other = meet(ray, second);
        return {one ? *one : -1.0f, other ? *other : -1.0f};
    }
    // A box's six floats in two reads: low.x low.y low.z high.x, and low.z high.x high.y high.z.
    Lanes first_low, first_high, second_low, second_high;
    __builtin_memcpy(&first_low, &first, sizeof(Lanes)), __builtin_memcpy(&first_high, reinterpret_cast<const char*>(&first) + 2 * sizeof(float), sizeof(Lanes));
    __builtin_memcpy(&second_low, &second, sizeof(Lanes)), __builtin_memcpy(&second_high, reinterpret_cast<const char*>(&second) + 2 * sizeof(float), sizeof(Lanes));
    const Lanes low_across = __builtin_shufflevector(first_low, second_low, 0, 1, 4, 5), high_across = __builtin_shufflevector(first_high, second_high, 1, 2, 5, 6);
    const Lanes low_deep = __builtin_shufflevector(first_low, second_low, 2, 2, 6, 6), high_deep = __builtin_shufflevector(first_high, second_high, 3, 3, 7, 7);
    const Lanes to_low = (low_across - probe.from_across) / probe.along_across, to_high = (high_across - probe.from_across) / probe.along_across;
    const Lanes deep_low = (low_deep - probe.from_deep) / probe.along_deep, deep_high = (high_deep - probe.from_deep) / probe.along_deep;
    const Lanes in = to_low > to_high ? to_high : to_low, out = to_low > to_high ? to_low : to_high;
    const Lanes deep_in = deep_low > deep_high ? deep_high : deep_low, deep_out = deep_low > deep_high ? deep_low : deep_high;
    const Lanes none{}, all = Lanes{} + std::numeric_limits<float>::max();
    // As `std::max` and `std::min` keep them, x then y then z: lanes 0 and 2 hold the two boxes' x, 1 and 3 their y.
    const Lanes in_y = __builtin_shufflevector(in, in, 1, 1, 3, 3), out_y = __builtin_shufflevector(out, out, 1, 1, 3, 3);
    Lanes nearest = none < in ? in : none, farthest = out < all ? out : all;
    nearest = nearest < in_y ? in_y : nearest, farthest = out_y < farthest ? out_y : farthest;
    nearest = nearest < deep_in ? deep_in : nearest, farthest = deep_out < farthest ? deep_out : farthest;
    return {!first.empty() && nearest[0] <= farthest[0] ? nearest[0] : -1.0f, !second.empty() && nearest[2] <= farthest[2] ? nearest[2] : -1.0f};
}

}  // namespace mlibs::geom::walking

export namespace mlibs::geom {

[[nodiscard]] constexpr bool overlap(const Box3& one, const Box3& other) noexcept {
    return !one.empty() && !other.empty() && one.low.x <= other.high.x && other.low.x <= one.high.x && one.low.y <= other.high.y && other.low.y <= one.high.y &&
           one.low.z <= other.high.z && other.low.z <= one.high.z;
}

inline constexpr std::uint32_t bvh_version = 1;
struct Bvh {
    // A leaf (count > 0) holds `order[first … first + count)`; a node within (count == 0) has its two children at
    // `first` and `first + 1`. The root is node 0; of no things there are no nodes.
    struct Node {
        Box3          bounds;
        std::uint32_t first = 0, count = 0;
    };
    std::uint32_t              version = bvh_version;
    std::vector<Node>          nodes;
    std::vector<std::uint32_t> order;  // the things' numbers, leaf by leaf
    std::uint32_t              depth = 0;  // of its deepest leaf (the root alone: 1)
};
struct BvhOptions {
    std::uint32_t leaf = 4;  // things in a leaf, at most
};
[[nodiscard]] Bvh bvh_of(std::span<const Box3> boxes, const BvhOptions& options = {});
[[nodiscard]] Bvh bvh_of(const Mesh& mesh, const BvhOptions& options = {});
// The same tree over its things as they are now, moved but none come or gone: each leaf the box of its things, each node that
// of its two children — several times sooner than a tree made again, and a poorer one the farther they have moved from each
// other (its boxes overlap). False, and the tree as it was: it is not one of so many things.
[[nodiscard]] bool refit(Bvh& tree, std::span<const Box3> boxes);
[[nodiscard]] bool refit(Bvh& tree, const Mesh& mesh);
// A tree made a part at a time: when it is done it is the tree `bvh_of` makes of the same boxes, node for node —
// so a tree of many things can be made over several frames, the same on every machine (the work is counted in
// things looked at, not in time). The boxes are the caller's and stay as they are until it is done.
class BvhBuild {
public:
    BvhBuild() = default;
    explicit BvhBuild(std::span<const Box3> boxes, const BvhOptions& options = {}) { begin(boxes, options); }
    // Begins a tree over `boxes` (one being made is given up). `room`: a tree no longer needed, in whose room the
    // new one is made — of as many things, nothing is allocated.
    void begin(std::span<const Box3> boxes, const BvhOptions& options = {}, Bvh room = {});
    // Gives up the tree being made.
    void drop() noexcept { begun_ = false, waiting_.clear(); }
    // Makes nodes until `things` things have been looked at — one node at the least, and a node is never made in
    // two parts (the root looks at every thing). True when the tree is whole.
    bool step(std::size_t things);
    [[nodiscard]] bool begun() const noexcept { return begun_; }
    [[nodiscard]] bool done() const noexcept { return begun_ && waiting_.empty(); }
    // The tree — whole once done — leaving this as it was before it began.
    [[nodiscard]] Bvh take() noexcept;

private:
    struct Part {
        std::uint32_t node = 0, first = 0, count = 0, depth = 0;
    };
    std::span<const Box3> boxes_;
    std::uint32_t         leaf_ = 4;
    Bvh                   tree_;
    std::vector<Part>     waiting_;  // the nodes still to make, the next one last
    bool                  begun_ = false;
};
// What is wrong with a tree over these boxes, or nothing: every thing in one leaf once, each node's box holding
// what is under it, no leaf over the size, no node unreached.
[[nodiscard]] std::expected<void, std::string> check(const Bvh& tree, std::span<const Box3> boxes, const BvhOptions& options = {});

// The deepest a walk goes: a tree of 2^32 things cut at the middle is no deeper.
inline constexpr std::size_t bvh_stack = 64;

// Every thing in a leaf whose box touches `region`, in the tree's order (a thing's own box may still miss it:
// the caller's test).
template <class Visit>
requires std::invocable<Visit&, std::uint32_t>
void each_within(const Bvh& tree, const Box3& region, Visit&& visit) {
    if (tree.nodes.empty()) return;
    std::array<std::uint32_t, bvh_stack> stack{};
    std::size_t held = 0;
    stack[held++] = 0;
    while (held) {
        const Bvh::Node& node = tree.nodes[stack[--held]];
        if (!overlap(node.bounds, region)) continue;
        if (node.count) {
            for (std::uint32_t at = node.first; at < node.first + node.count; ++at) std::invoke(visit, tree.order[at]);
        } else if (held + 2 <= stack.size()) {
            stack[held++] = node.first + 1, stack[held++] = node.first;  // the first child first
        }
    }
}

struct RayHit {
    std::uint32_t item = 0;
    float         distance = 0;
};
// The thing a ray meets first, no further than `farthest`: `meet_item(item)` is how far along the ray it meets
// that thing, or nothing. Of two as near, the lower number.
template <class Meet>
requires std::invocable<Meet&, std::uint32_t>
[[nodiscard]] std::optional<RayHit> nearest(const Bvh& tree, const Ray& ray, Meet&& meet_item, float farthest = std::numeric_limits<float>::max()) {
    std::optional<RayHit> best;
    if (tree.nodes.empty()) return best;
    struct Waiting {
        std::uint32_t node;
        float         distance;
    };
    std::array<Waiting, bvh_stack> stack{};
    std::size_t held = 0;
    const walking::Probe probe(ray);
    if (const auto root = meet(ray, tree.nodes[0].bounds); root && *root <= farthest) stack[held++] = {0, *root};
    while (held) {
        const Waiting next = stack[--held];
        if (best && next.distance > best->distance) continue;
        const Bvh::Node& node = tree.nodes[next.node];
        if (node.count) {
            for (std::uint32_t at = node.first; at < node.first + node.count; ++at) {
                const std::uint32_t item = tree.order[at];
                const std::optional<float> distance = std::invoke(meet_item, item);
                if (!distance || *distance > farthest) continue;
                if (!best || *distance < best->distance || (*distance == best->distance && item < best->item)) best = RayHit{item, *distance};
            }
            continue;
        }
        const auto [first, second] = walking::meet_both(ray, probe, tree.nodes[node.first].bounds, tree.nodes[node.first + 1].bounds);
        const bool take_first = first >= 0 && first <= farthest, take_second = second >= 0 && second <= farthest;
        if (held + 2 > stack.size()) continue;
        // The nearer child is walked first (it is pushed last); as near, the first.
        if (take_first && take_second) {
            const bool first_nearer = first <= second;
            stack[held++] = first_nearer ? Waiting{node.first + 1, second} : Waiting{node.first, first};
            stack[held++] = first_nearer ? Waiting{node.first, first} : Waiting{node.first + 1, second};
        } else if (take_first) {
            stack[held++] = {node.first, first};
        } else if (take_second) {
            stack[held++] = {node.first + 1, second};
        }
    }
    return best;
}

// Whether a ray meets any thing no further than `farthest`: true exactly where `nearest` has an answer, found without
// looking for the nearest — what a line of sight or a shadow asks.
template <class Meet>
requires std::invocable<Meet&, std::uint32_t>
[[nodiscard]] bool blocked(const Bvh& tree, const Ray& ray, Meet&& meet_item, float farthest = std::numeric_limits<float>::max()) {
    if (tree.nodes.empty()) return false;
    std::array<std::uint32_t, bvh_stack> stack{};
    std::size_t held = 0;
    const walking::Probe probe(ray);
    if (const auto root = meet(ray, tree.nodes[0].bounds); root && *root <= farthest) stack[held++] = 0;
    while (held) {
        const Bvh::Node& node = tree.nodes[stack[--held]];
        if (node.count) {
            for (std::uint32_t at = node.first; at < node.first + node.count; ++at)
                if (const std::optional<float> distance = std::invoke(meet_item, tree.order[at]); distance && *distance <= farthest) return true;
            continue;
        }
        if (held + 2 > stack.size()) continue;
        const auto [first, second] = walking::meet_both(ray, probe, tree.nodes[node.first].bounds, tree.nodes[node.first + 1].bounds);
        const bool take_first = first >= 0 && first <= farthest, take_second = second >= 0 && second <= farthest;
        // The nearer child first: what is near is the likelier to stop the ray.
        if (take_first && take_second) {
            const bool first_nearer = first <= second;
            stack[held++] = first_nearer ? node.first + 1 : node.first;
            stack[held++] = first_nearer ? node.first : node.first + 1;
        } else if (take_first) {
            stack[held++] = node.first;
        } else if (take_second) {
            stack[held++] = node.first + 1;
        }
    }
    return false;
}

// The triangle of a mesh a ray meets first (its front or its back), through a tree made of that mesh.
[[nodiscard]] std::optional<RayHit> meet(const Ray& ray, const Mesh& mesh, const Bvh& tree, float farthest = std::numeric_limits<float>::max());
// Whether a triangle of the mesh is met no further than `farthest`, through its tree.
[[nodiscard]] bool blocked(const Ray& ray, const Mesh& mesh, const Bvh& tree, float farthest = std::numeric_limits<float>::max());

}  // namespace mlibs::geom
