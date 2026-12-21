// select and delete: what is chosen, and removing it. select is a behaviour
// file (behaviors/select.behavior.xdef.ts) with its native part here (D-401);
// delete, one key and an action, stays a C++ behaviour.
module omui.ui.canvas.kit;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.canvas;
import omui.expr;
import mlibs.statechart;
import :parts;
import :chart;

namespace omui {  // names this file uses unqualified, from their owner
using mlibs::log::warn;
}

namespace omui::kit {

namespace {

// select's native part (select.behavior.xdef.ts is its gesture): the
// marquee — where it began, what it touches chosen, drawn while the behaviour
// is in `marquee` — what is in view chosen whole, the selection's outlines,
// and the nodes' `select` and `deselect`.
class SelectNative final : public Native {
public:
    static constexpr std::array<NativeOperation, 3> operations{{
        {{"marquee_from", "marquee_from(point, add)", "Begin a marquee at a world point; `add`: what is chosen stays, else nothing is."}, 2, 2},
        {{"marquee_to", "marquee_to(point)", "Draw the marquee to a world point, choosing what it touches."}, 1, 1},
        {{"select_in_view", "select_in_view()", "Choose what is in view (a scene of a million nodes is not chosen whole by accident)."}, 0, 0},
    }};

    explicit SelectNative(std::string_view args) {
        if (!args.empty() && args != "marquee") warn("canvas-kit: select takes `marquee` or nothing, not `{}`", args);
    }

    std::optional<std::string> run(Host& h, std::size_t operation, std::span<const Value> args) override {
        const auto point = [](const Value& v) -> std::optional<std::array<double, 2>> {
            const Value *x = v.get("x"), *y = v.get("y");
            if (!x || !y || !x->is_number() || !y->is_number()) return std::nullopt;
            return std::array<double, 2>{x->as_double(), y->as_double()};
        };
        switch (operation) {
            case 0: {  // marquee_from
                const auto at = point(args[0]);
                if (!at) return std::format("a point is {{x, y}}, not {}", expr::text_of(args[0]));
                from_ = to_ = *at;
                base_ = args[1].as_bool() ? h.selection() : std::vector<std::string>{};
                h.select(base_);
                return std::nullopt;
            }
            case 1: {  // marquee_to
                const auto at = point(args[0]);
                if (!at) return std::format("a point is {{x, y}}, not {}", expr::text_of(args[0]));
                to_ = *at;
                choose(h);
                h.redraw();
                return std::nullopt;
            }
            default: {  // select_in_view
                std::vector<NodeRef> seen;
                h.scene().query(h.camera().visible(h.viewport()), seen);
                std::vector<std::string> keys;
                keys.reserve(seen.size());
                for (NodeRef n : seen) keys.emplace_back(h.scene().key(n));
                h.select(std::move(keys));
                return std::nullopt;
            }
        }
    }

    void paint_over(Host& h, mrender::DisplayList& list, const Gesture& gesture) override {
        const Color c = accent(h);
        Scene& s = h.scene();
        const WorldRect view = h.camera().visible(h.viewport());
        const double zoom = h.camera().zoom;
        for (const std::string& key : h.selection()) {
            const auto n = s.find(key);
            if (!n || !s.rect(*n).overlaps(view)) continue;
            const Rect r = grow(screen_of(h, s.rect(*n)), 2);
            const float radius = static_cast<float>(s.radius(*n) * zoom) + 2;
            list.stroke_round_rect(r, CornerRadii::all(radius), 2, mrender::Paint::solid(c));
        }
        // The marquee, once it has a size (a press alone draws nothing).
        if (gesture.in("marquee") && (from_[0] != to_[0] || from_[1] != to_[1])) {
            const Rect m = marquee(h);
            list.fill_rect(m, c.with_alpha(0.12f));
            list.stroke_round_rect(m, {}, 1, mrender::Paint::solid(c.with_alpha(0.8f)));
        }
    }

    void describe(Host& h, NodeRef n, spec::SemanticNode& node) override {
        // A canvas chooses many: `select` adds to the choice, `deselect` takes out.
        if (selected(h, h.scene().key(n))) node.actions.push_back({"deselect", spec::Effect::reversible, {}, {}, {}});
        else node.actions.push_back({"select", spec::Effect::reversible, {}, {}, {}});
    }

    std::optional<ActResult> act(Host& h, NodeRef n, std::string_view action, const Value&) override {
        const std::string key(h.scene().key(n));
        std::vector<std::string> keys = h.selection();
        const bool was = std::ranges::find(keys, key) != keys.end();
        if (action == "select") {
            if (!was) keys.push_back(key);
        } else if (action == "deselect") {
            std::erase(keys, key);
        } else {
            return std::nullopt;
        }
        h.select(std::move(keys));
        // Each taken back by the other (S-12), when it changed the choice.
        if (was == (action == "select")) return ActResult::done();
        return ActResult::done().undo_by(was ? "select" : "deselect");
    }

private:
    Rect marquee(Host& h) const {
        const Point a = h.camera().to_screen(from_[0], from_[1], h.viewport()), b = h.camera().to_screen(to_[0], to_[1], h.viewport());
        return Rect::ltrb(std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y));
    }

    void choose(Host& h) {
        const WorldRect r{std::min(from_[0], to_[0]), std::min(from_[1], to_[1]), std::abs(to_[0] - from_[0]), std::abs(to_[1] - from_[1])};
        std::vector<std::string> keys = base_;
        if (!r.empty()) {
            hits_.clear();
            h.scene().query(r, hits_);
            for (NodeRef n : hits_)
                if (std::string_view k = h.scene().key(n); std::ranges::find(keys, k) == keys.end()) keys.emplace_back(k);
        }
        h.select(std::move(keys));
    }

    std::array<double, 2>    from_{}, to_{};
    std::vector<std::string> base_;  // chosen before the marquee (⇧ adds to it)
    std::vector<NodeRef>     hits_;
};

// Delete or Backspace removes what is chosen; a node's `delete` removes it
// (irreversible: it states its answer, "yes").
class Delete final : public Behavior {
public:
    explicit Delete(std::string_view args) {
        if (!args.empty()) warn("canvas-kit: delete takes no arguments, not `{}`", args);
    }
    std::string_view name() const override { return "delete"; }

    bool key(Host& h, const KeyEvent& e) override {
        if ((e.key != Key::delete_ && e.key != Key::backspace) || h.selection().empty()) return false;
        const std::vector<std::string> keys = h.selection();
        remove(h, keys);
        return true;
    }

    void describe(Host&, NodeRef, spec::SemanticNode& node) override {
        node.actions.push_back({"delete", spec::Effect::irreversible, {}, "yes", {}});
    }

    std::optional<ActResult> act(Host& h, NodeRef n, std::string_view action, const Value&) override {
        if (action != "delete") return std::nullopt;
        const std::array<std::string, 1> keys{std::string(h.scene().key(n))};
        remove(h, keys);
        return ActResult::done();
    }

private:
    static void remove(Host& h, std::span<const std::string> keys) {
        Scene& s = h.scene();
        std::vector<std::string> gone;
        for (const std::string& k : keys)
            if (auto n = s.find(k); n && s.remove(*n)) gone.push_back(k);
        if (gone.empty()) return;
        std::vector<std::string> left = h.selection();
        std::erase_if(left, [&](const std::string& k) { return std::ranges::find(gone, k) != gone.end(); });
        h.select(std::move(left));
        h.committed("deleted", Value{}.set("keys", keys_value(gone)));
    }
};

}  // namespace

const NativeKind& select_native() {
    static const NativeKind kind{SelectNative::operations, {}, [](std::string_view args) -> std::unique_ptr<Native> { return std::make_unique<SelectNative>(args); }};
    return kind;
}
std::unique_ptr<Behavior> make_delete(std::string_view args) { return std::make_unique<Delete>(args); }

}  // namespace omui::kit
