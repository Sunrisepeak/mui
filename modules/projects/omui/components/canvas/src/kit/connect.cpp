// connect: edges between nodes, drawn by ⌥-dragging from one to another — a
// behaviour file (behaviors/connect.behavior.xdef.ts) with its native part
// here (D-401).
module omui.ui.canvas.kit;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.canvas;
import mlibs.statechart;
import :parts;
import :chart;

namespace omui {  // names this file uses unqualified, from their owner
using mlibs::log::warn;
}

namespace omui::kit {

namespace {

// connect's native part (connect.behavior.xdef.ts is its gesture): the node
// it connects from, the one under the pointer, the preview drawn while the
// behaviour is in `connecting`, the edge told as `connected`; and the nodes'
// `connect` and `disconnect`.
class ConnectNative final : public Native {
public:
    static constexpr std::array<NativeOperation, 4> operations{{
        {{"connect_from", "connect_from(node, pointer)", "Begin an edge at a node, the pointer at a screen point."}, 2, 2},
        {{"connect_over", "connect_over(over, pointer)", "The pointer at a screen point, over what it is over (`over`; null: nothing): the edge would end at that node."}, 2, 2},
        {{"connect_made", "connect_made()", "Connect the two, when it is over another node, and let go."}, 0, 0},
        {{"connect_drop", "connect_drop()", "Let go without connecting."}, 0, 0},
    }};

    explicit ConnectNative(std::string_view args) {
        if (!args.empty()) warn("canvas-kit: connect takes no arguments, not `{}`", args);
    }

    std::optional<std::string> run(Host& h, std::size_t operation, std::span<const Value> args) override {
        Scene& s = h.scene();
        const auto at = [&](const Value& v) {
            const Value *x = v.get("x"), *y = v.get("y");
            if (x && y) at_ = {static_cast<float>(x->as_double()), static_cast<float>(y->as_double())};
        };
        switch (operation) {
            case 0:  // connect_from
                from_ = std::string(args[0].as_string());
                to_.clear();
                at(args[1]);
                h.redraw();
                return std::nullopt;
            case 1: {  // connect_over
                at(args[1]);
                const Value* over = args[0].is_null() ? nullptr : args[0].get("node");
                to_ = over && over->as_string() != from_ ? std::string(over->as_string()) : std::string{};
                h.redraw();
                return std::nullopt;
            }
            case 2:  // connect_made
                if (!from_.empty() && !to_.empty() && s.find(from_) && s.find(to_)) connect(h, from_, to_);
                [[fallthrough]];
            default:  // connect_drop
                from_.clear();
                to_.clear();
                h.redraw();
                return std::nullopt;
        }
    }

    void paint_over(Host& h, mrender::DisplayList& list, const Gesture&) override {
        if (from_.empty()) return;
        Scene& s = h.scene();
        const auto a = s.find(from_);
        if (!a) return;
        const Color c = accent(h);
        const Rect ra = screen_of(h, s.rect(*a));
        Point end = at_;
        if (const auto b = to_.empty() ? std::nullopt : s.find(to_)) {
            const Rect rb = screen_of(h, s.rect(*b));
            list.stroke_round_rect(grow(rb, 3), CornerRadii::all(static_cast<float>(s.radius(*b) * h.camera().zoom) + 3), 2, mrender::Paint::solid(c));
            end = rb.center();
        }
        line(list, ra.center(), end, 2, c);
        mrender::Path dot;
        dot.add_circle(end, 4);
        list.fill_path(dot, mrender::FillRule::nonzero, mrender::Paint::solid(c));
    }

    void describe(Host& h, NodeRef n, spec::SemanticNode& node) override {
        node.actions.push_back({"connect", spec::Effect::reversible, {}, {}, {{"to", "string"}}});
        if (!h.scene().edges_of(h.scene().key(n)).empty())
            node.actions.push_back({"disconnect", spec::Effect::reversible, {}, {}, {{"to", "string"}}});
    }

    std::optional<ActResult> act(Host& h, NodeRef n, std::string_view action, const Value& args) override {
        if (action != "connect" && action != "disconnect") return std::nullopt;
        Scene& s = h.scene();
        const std::string self(s.key(n));
        const Value* to = args.get("to");
        const auto other = to ? node_of(s, *to) : std::nullopt;
        if (!other) return ActResult::fail(std::format("{} takes `to`, the key of a node in the scene", action));
        const std::string target(s.key(*other));
        if (target == self) return ActResult::fail(std::format("a node does not {} to itself", action));
        if (action == "connect") return ActResult::done(Value(connect(h, self, target)));
        // Every edge between the two, either way.
        std::vector<std::string> gone;
        for (const world::Edge* e : s.edges_of(self))
            if ((e->from == self && e->to == target) || (e->from == target && e->to == self)) gone.push_back(e->key);
        if (gone.empty()) return ActResult::fail(std::format("`{}` and `{}` are not connected", self, target));
        for (const std::string& k : gone) {
            s.disconnect(k);
            h.committed("disconnected", Value{}.set("edge", Value(k)).set("from", Value(self)).set("to", Value(target)));
        }
        return ActResult::done();
    }

private:
    static std::string connect(Host& h, const std::string& from, const std::string& to) {
        const std::string key = h.scene().connect({.from = from, .to = to});
        h.committed("connected", Value{}.set("edge", Value(key)).set("from", Value(from)).set("to", Value(to)));
        return key;
    }

    std::string from_, to_;
    Point       at_{};
};

}  // namespace

const NativeKind& connect_native() {
    static const NativeKind kind{ConnectNative::operations, {}, [](std::string_view args) -> std::unique_ptr<Native> { return std::make_unique<ConnectNative>(args); }};
    return kind;
}

}  // namespace omui::kit
