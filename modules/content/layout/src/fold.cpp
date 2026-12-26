// What a container that folds leaves out: whose items take part, in which order, and the flags the layout reads.
module mlibs.layout.api;

import std;
import mlibs.geom;
import :internal;
import :fold;

namespace mlibs::layout {

namespace {

bool is_row(Direction direction) { return direction == Direction::row || direction == Direction::row_reverse; }

}  // namespace

bool Folding::folds(const Style& style, bool row) {
    return style.display == Display::flex && style.wrap == Wrap::no_wrap && is_row(style.direction) == row &&
           (row ? style.overflow_x : style.overflow_y) == Overflow::fold;
}

bool Folding::folds(const Style& style) { return folds(style, is_row(style.direction)); }

bool Folding::decided_above(const Engine& engine, NodeId node, bool row) {
    const Engine::Node& own = engine.at(node);
    if (own.parent == no_node || own.style.position == Position::absolute) return false;
    const Engine::Node& above = engine.at(own.parent);
    return !above.measure && folds(above.style, row);
}

Folding::Folding(Engine& engine_, NodeId container, bool row) : engine(engine_), outer(container), along_row(row) {
    gather(container);
    // The lowest priority first; of one priority the last in the line first.
    std::ranges::reverse(parts);
    std::ranges::stable_sort(parts, {}, &Part::priority);
}

void Folding::gather(NodeId container) {
    for (const NodeId child : engine.at(container).children) {
        Engine::Node& item = engine.at(child);
        const bool takes_part = item.style.display != Display::none && item.style.position != Position::absolute;
        if (takes_part && item.style.when_folded) {
            ways.push_back({child, 0, item.folded});
            continue;
        }
        if (takes_part && item.style.priority > 0) parts.push_back({child, item.style.priority, item.folded});
        else if (item.folded) engine.fold(child, false, outer);  // it had a priority: it has none now
        if (takes_part && !item.measure && folds(item.style, along_row)) gather(child);
    }
}

void Folding::unfold() {
    left = 0;
    for (const Part& part : parts) engine.fold(part.node, false, outer);
    for (const Part& way : ways) engine.fold(way.node, true, outer);
}

void Folding::fold_all() {
    left = parts.size();
    for (const Part& part : parts) engine.fold(part.node, true, outer);
    for (const Part& way : ways) engine.fold(way.node, parts.empty(), outer);
}

bool Folding::leave() {
    if (left == parts.size()) return false;
    if (left == 0)
        for (const Part& way : ways) engine.fold(way.node, false, outer);
    engine.fold(parts[left++].node, true, outer);
    return true;
}

void Folding::restore() {
    for (const Part& part : parts) engine.fold(part.node, part.was, outer);
    for (const Part& way : ways) engine.fold(way.node, way.was, outer);
}

bool Engine::folded(NodeId node) const {
    const Node& own = at(node);
    return own.folded && own.parent != no_node && Folding::folds(at(own.parent).style);
}

// Left out, or in again: what is between it and the container that decides is measured anew; that container itself is
// being laid out, and what it was measured to be stands.
void Engine::fold(NodeId node, bool out, NodeId within) {
    if (at(node).folded == out) return;
    at(node).folded = out;
    for (NodeId stale = node; stale != no_node && stale != within; stale = at(stale).parent) at(stale).invalidate();
}

}  // namespace mlibs::layout
