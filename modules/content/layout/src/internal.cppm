// openmui.layout:internal — the engine's node storage and requests, shared by
// the implementation units (engine, flex, grid) and exported to no one.
module mlibs.layout.api:internal;

import std;
import mlibs.geom;
import :style;
import :engine;

namespace mlibs::layout {

// ── nodes and caches ──────────────────────────────────────────────────────

struct Engine::Request {
    std::optional<float> width;   // border box decided by the parent
    std::optional<float> height;
    Available            avail_width;
    Available            avail_height;
    std::optional<float> parent_width;   // the parent's content box, for percentages
    std::optional<float> parent_height;
    // Internal width contribution: flex may return an intrinsic height that
    // must not be consumed as a normal layout result. Its separate cache key
    // lets auto-width ancestors share the unbounded measurement safely.
    bool                 intrinsic_width = false;
    bool                 perform = false;

    [[nodiscard]] bool same_constraints(const Request& o) const noexcept {
        return width == o.width && height == o.height && avail_width == o.avail_width &&
               avail_height == o.avail_height && parent_width == o.parent_width && parent_height == o.parent_height && intrinsic_width == o.intrinsic_width;
    }
};

struct Engine::Node {
    Style               style;
    NodeId              parent = no_node;
    std::vector<NodeId> children;
    MeasureFn           measure = nullptr;
    void*               context = nullptr;
    BaselineFn          baseline_fn = nullptr;
    bool                alive = true;

    Rect  frame;
    Size  content;
    float baseline = 0;

    struct Entry {
        Request request;
        Size    size;
        float   baseline = 0;
    };
    // The sizes asked for: most nodes are asked a few ways, kept inline; a container measured more ways (a scroll's
    // content: its min-content, max-content and offered widths, each intrinsic and not) keeps the rest beside them,
    // up to `cache_most`, so a layout that asks the same of it again finds every answer (its capacity kept across
    // invalidations: no allocation once warm).
    static constexpr std::size_t cache_slots = 8;
    static constexpr std::size_t cache_most = 32;
    std::array<Entry, cache_slots> cache{};
    std::vector<Entry>             more;
    std::uint8_t                   cache_count = 0;
    std::uint8_t                   cache_next = 0;  // the next to replace once all `cache_most` are taken
    std::optional<Entry>           performed;

    void invalidate() noexcept {
        cache_count = 0;
        cache_next = 0;
        more.clear();
        performed.reset();
    }
};

}  // namespace mlibs::layout
