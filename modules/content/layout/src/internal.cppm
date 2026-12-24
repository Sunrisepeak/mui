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
    bool                folded = false;  // left out by the container that folds it (Folding); read where that still folds

    Rect  frame;
    Size  content;
    float baseline = 0;

    struct Entry {
        Request request;
        Size    size;
        float   baseline = 0;

        // Whether this measurement answers `wanted` too: the same constraints but for the room offered on an axis,
        // where it was measured unbounded there and came out no larger than the room now offered (more room than
        // the content takes changes nothing: a line wraps at a width it does not reach, fit-content takes the
        // content's size); for a leaf, also the size it measured to given back as its decided size on that axis.
        [[nodiscard]] bool serves(const Request& wanted, bool leaf) const noexcept {
            if (request.parent_width != wanted.parent_width || request.parent_height != wanted.parent_height ||
                request.intrinsic_width != wanted.intrinsic_width)
                return false;
            const auto axis = [&](std::optional<float> had_size, Available had_room, std::optional<float> wanted_size, Available room,
                                  float measured) {
                if (had_size == wanted_size && had_room == room) return true;
                if (had_size || had_room.kind != Available::Kind::max_content) return false;
                if (!wanted_size) return room.is_definite() && measured <= room.value;
                return leaf && *wanted_size == measured;
            };
            return axis(request.width, request.avail_width, wanted.width, wanted.avail_width, size.width) &&
                   axis(request.height, request.avail_height, wanted.height, wanted.avail_height, size.height);
        }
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
