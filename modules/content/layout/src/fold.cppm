// openmui.layout:fold — what a container that folds leaves out (openmui V-8, Overflow::fold): its items that have a
// priority, and those of its items that fold too, in one order; the outermost decides for all of them, each time it is
// placed at a size, from that size alone — the same room always shows the same items.
module mlibs.layout.api:fold;

import std;
import mlibs.geom;
import :style;
import :engine;
import :internal;

namespace mlibs::layout {

struct Folding {
    // Along a line of one row or column that folds. A node its parent's folding decides for does not decide itself.
    [[nodiscard]] static bool folds(const Style& style, bool row);
    [[nodiscard]] static bool folds(const Style& style);  // along its own line
    [[nodiscard]] static bool decided_above(const Engine& engine, NodeId node, bool row);

    struct Part {
        NodeId       node = no_node;
        std::uint8_t priority = 0;
        bool         was = false;  // out as it was found
    };

    Folding(Engine& engine, NodeId container, bool row);

    // Everything in, and nothing in that is there for what is left out.
    void unfold();
    // Only what always stays, and the way to the rest.
    void fold_all();
    // The next leaves (its place in the order); false: none is left that may.
    [[nodiscard]] bool leave();
    // As it was found: a measurement leaves no trace.
    void restore();
    [[nodiscard]] bool empty() const noexcept { return parts.empty(); }

private:
    void gather(NodeId container);

    Engine&           engine;
    NodeId            outer;
    bool              along_row;
    std::vector<Part> parts;  // the first to leave first
    std::vector<Part> ways;   // `when_folded`
    std::size_t       left = 0;
};

}  // namespace mlibs::layout
