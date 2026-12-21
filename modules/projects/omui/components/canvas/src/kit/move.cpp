// drag, resize and snap: moving nodes and changing their size, meeting
// their neighbours' lines on the way. drag and resize are behaviour files
// (behaviors/, their gestures) with native parts here (D-401); snap has no
// gesture of its own and stays a C++ behaviour the others ask.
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

// Snap's live instances (a behaviour named "snap" may be a program's own:
// only canvas-kit's is asked).
std::vector<const Snap*>& snaps() {
    static std::vector<const Snap*> all;
    return all;
}

WorldRect union_of(const Scene& s, std::span<const NodeRef> nodes) {
    WorldRect u;
    bool first = true;
    for (NodeRef n : nodes) {
        u = first ? s.rect(n) : u.united(s.rect(n));
        first = false;
    }
    return u;
}

// A point an operation was given (`pointer.world`, `pointer`): its x and y.
std::optional<std::array<double, 2>> point_of(const Value& v) {
    const Value *x = v.get("x"), *y = v.get("y");
    if (!x || !y || !x->is_number() || !y->is_number()) return std::nullopt;
    return std::array<double, 2>{x->as_double(), y->as_double()};
}

// drag's native part (drag.behavior.xdef.ts is its gesture): what a press
// holds — the chosen nodes and where each was — placed by a travel, snapped;
// put back; told as `moved`; and the nodes' `move_to`.
class DragNative final : public Native {
public:
    static constexpr std::array<NativeOperation, 6> operations{{
        {{"grab", "grab(keys, point)", "Hold the nodes (the selection) where they are, pressed at a world point."}, 2, 2},
        {{"raise_held", "raise_held(pressed)", "Raise what is held above the rest, the pressed node on top."}, 1, 1},
        {{"drag_held", "drag_held(travel)", "Place what is held by a world {x, y} from where it was, snapped to what is near."}, 1, 1},
        {{"put_back", "put_back()", "Put what is held back where it was."}, 0, 0},
        {{"commit_held", "commit_held(event)", "Tell the canvas's listeners the event with the keys and how far they went, if they moved."}, 1, 1},
        {{"let_go", "let_go()", "The press ends: snapping's guides go."}, 0, 0},
    }};

    explicit DragNative(std::string_view args) {
        if (!args.empty()) warn("canvas-kit: drag takes no arguments, not `{}`", args);
    }

    std::optional<std::string> run(Host& h, std::size_t operation, std::span<const Value> args) override {
        Scene& s = h.scene();
        switch (operation) {
            case 0: {  // grab
                const auto at = point_of(args[1]);
                if (!at) return std::format("a point is {{x, y}}, not {}", expr::text_of(args[1]));
                moving_.clear();
                keys_.clear();
                if (const Value::List* keys = args[0].list())
                    for (const Value& key : *keys)
                        if (auto n = s.find(key.as_string())) {
                            const WorldRect r = s.rect(*n);
                            moving_.push_back({*n, r.x, r.y});
                            keys_.emplace_back(key.as_string());
                        }
                std::vector<NodeRef> nodes;
                for (const Moving& m : moving_) nodes.push_back(m.node);
                from_ = union_of(s, nodes);
                dx_ = dy_ = 0;
                return std::nullopt;
            }
            case 1: {  // raise_held: above the rest, the pressed one on top
                const std::string_view pressed = args[0].as_string();
                for (const Moving& m : moving_)
                    if (s.valid(m.node) && s.key(m.node) != pressed) s.raise(m.node);
                if (auto p = s.find(pressed)) s.raise(*p);
                return std::nullopt;
            }
            case 2: {  // drag_held
                const auto travel = point_of(args[0]);
                if (!travel) return std::format("a travel is {{x, y}}, not {}", expr::text_of(args[0]));
                if (moving_.empty()) return std::nullopt;
                double dx = (*travel)[0], dy = (*travel)[1];
                if (Snap* snap = Snap::of(h)) {
                    const auto r = snap->snap(h, keys_, {from_.x + dx, from_.y + dy, from_.width, from_.height});
                    dx += r.dx, dy += r.dy;
                }
                place(s, dx, dy);
                return std::nullopt;
            }
            case 3: {  // put_back
                place(s, 0, 0);
                if (Snap* snap = Snap::of(h)) snap->done(h);
                return std::nullopt;
            }
            case 4: {  // commit_held
                if (dx_ != 0 || dy_ != 0) h.committed(args[0].as_string(), Value{}.set("keys", keys_value(keys_)).set("dx", Value(dx_)).set("dy", Value(dy_)));
                return std::nullopt;
            }
            default: {  // let_go
                if (Snap* snap = Snap::of(h)) snap->done(h);
                return std::nullopt;
            }
        }
    }

    void describe(Host&, NodeRef, spec::SemanticNode& node) override {
        node.actions.push_back({"move_to", spec::Effect::reversible, {}, {}, {{"x", "f64"}, {"y", "f64"}}});
    }

    std::optional<ActResult> act(Host& h, NodeRef n, std::string_view action, const Value& args) override {
        if (action != "move_to") return std::nullopt;
        const Value *x = args.get("x"), *y = args.get("y");
        if (!x || !y || !x->is_number() || !y->is_number()) return ActResult::fail("move_to takes x and y, numbers");
        Scene& s = h.scene();
        const WorldRect r = s.rect(n);
        const double dx = x->as_double() - r.x, dy = y->as_double() - r.y;
        // A kind that carries (a workspace) takes what lies on it along, as a person's drag of it does.
        std::vector<NodeRef> along;
        if (s.kind_of(n).carries) s.carried(n, along);
        std::vector<std::string> keys{std::string(s.key(n))};
        s.move(n, x->as_double(), y->as_double());
        for (NodeRef m : along) {
            const WorldRect q = s.rect(m);
            s.move(m, q.x + dx, q.y + dy);
            keys.emplace_back(s.key(m));
        }
        h.committed("moved", Value{}.set("keys", keys_value(keys)).set("dx", Value(dx)).set("dy", Value(dy)));
        return ActResult::done(Value(static_cast<std::int64_t>(keys.size())));
    }

private:
    void place(Scene& s, double dx, double dy) {
        for (const Moving& m : moving_)
            if (s.valid(m.node)) s.move(m.node, m.x + dx, m.y + dy);
        dx_ = dx, dy_ = dy;
    }

    struct Moving {
        NodeRef node;
        double  x, y;
    };
    std::vector<Moving>      moving_;
    std::vector<std::string> keys_;
    WorldRect                from_;
    double                   dx_ = 0, dy_ = 0;
};

// resize's native part (resize.behavior.xdef.ts is its gesture): the handles
// on the one chosen node — where they are (the field `handle`), drawn — the
// rectangle a travel makes (snapped, ⇧ keeping proportions, never below 8 px
// on screen), put back, told as `resized`; and the nodes' `resize`.
class ResizeNative final : public Native {
public:
    static constexpr std::array<NativeOperation, 5> operations{{
        {{"hold_handle", "hold_handle(handle, point)", "Hold the chosen node by a handle (clockwise from the top-left), pressed at a world point."}, 2, 2},
        {{"resize_to", "resize_to(point, keep)", "Move the held handle to a world point, snapped; `keep`: a corner keeps the proportions."}, 2, 2},
        {{"commit_resized", "commit_resized()", "Tell the canvas's listeners `resized`, if the node changed."}, 0, 0},
        {{"put_back", "put_back()", "Put the node back as it was."}, 0, 0},
        {{"let_go", "let_go()", "The press ends: snapping's guides go."}, 0, 0},
    }};
    static constexpr std::array<FieldInfo, 1> fields{{{"handle", sc::InputKind::number}}};

    explicit ResizeNative(std::string_view args) {
        if (!args.empty()) warn("canvas-kit: resize takes no arguments, not `{}`", args);
    }

    // The handle under a press (clockwise from the top-left), -1 for none.
    double field(Host& h, std::size_t, const PointerInput* in) const override {
        if (!in) return -1;
        const auto n = target(h);
        if (!n) return -1;
        const auto handle = handle_at(screen_of(h, h.scene().rect(*n)), in->screen);
        return handle ? *handle : -1;
    }

    std::optional<std::string> run(Host& h, std::size_t operation, std::span<const Value> args) override {
        Scene& s = h.scene();
        switch (operation) {
            case 0: {  // hold_handle
                const auto n = target(h);
                const auto at = point_of(args[1]);
                if (!n || !at || !args[0].is_number()) return std::string("hold_handle takes a handle of the one chosen node and a point");
                node_ = *n;
                handle_ = static_cast<int>(args[0].as_int());
                from_ = s.rect(*n);
                start_ = *at;
                changed_ = false;
                return std::nullopt;
            }
            case 1: {  // resize_to
                const auto at = point_of(args[0]);
                if (!at) return std::format("a point is {{x, y}}, not {}", expr::text_of(args[0]));
                if (!s.valid(node_)) return std::nullopt;
                const auto [ex, ey] = edges(handle_);
                const double dx = (*at)[0] - start_[0], dy = (*at)[1] - start_[1];
                double l = from_.x, t = from_.y, r = from_.right(), b = from_.bottom();
                if (ex < 0) l += dx;
                if (ex > 0) r += dx;
                if (ey < 0) t += dy;
                if (ey > 0) b += dy;
                if (Snap* snap = Snap::of(h)) {
                    const std::array<std::string, 1> self{std::string(s.key(node_))};
                    const auto c = snap->snap(h, self, {l, t, r - l, b - t}, {ex < 0, false, ex > 0}, {ey < 0, false, ey > 0});
                    if (ex < 0) l += c.dx;
                    if (ex > 0) r += c.dx;
                    if (ey < 0) t += c.dy;
                    if (ey > 0) b += c.dy;
                }
                // ⇧ on a corner: the proportions it had.
                if (args[1].as_bool() && ex != 0 && ey != 0 && from_.height > 0) {
                    const double aspect = from_.width / from_.height;
                    const double w = r - l, hgt = b - t;
                    if (std::abs(w) / aspect > std::abs(hgt)) {
                        const double nh = std::abs(w) / aspect;
                        if (ey < 0) t = b - nh;
                        else b = t + nh;
                    } else {
                        const double nw = std::abs(hgt) * aspect;
                        if (ex < 0) l = r - nw;
                        else r = l + nw;
                    }
                }
                const double least = 8 / h.camera().zoom;
                if (r - l < least) {
                    if (ex < 0) l = r - least;
                    else r = l + least;
                }
                if (b - t < least) {
                    if (ey < 0) t = b - least;
                    else b = t + least;
                }
                s.move(node_, l, t);
                s.resize(node_, static_cast<float>(r - l), static_cast<float>(b - t));
                changed_ = true;
                return std::nullopt;
            }
            case 2:  // commit_resized
                if (changed_ && s.valid(node_)) commit(h, node_);
                return std::nullopt;
            case 3:  // put_back
                if (s.valid(node_)) {
                    s.move(node_, from_.x, from_.y);
                    s.resize(node_, static_cast<float>(from_.width), static_cast<float>(from_.height));
                }
                return std::nullopt;
            default:  // let_go
                if (Snap* snap = Snap::of(h)) snap->done(h);
                return std::nullopt;
        }
    }

    void paint_over(Host& h, mrender::DisplayList& list, const Gesture&) override {
        const auto n = target(h);
        if (!n) return;
        const Rect r = screen_of(h, h.scene().rect(*n));
        if (std::min(r.width, r.height) < 24) return;  // too small to hold handles
        const Color c = accent(h), fill = h.services().theme().color("surface", Color::hex(0xffffff));
        for (int i = 0; i < 8; ++i) {
            const Point p = handle_point(r, i);
            const Rect box{p.x - 4, p.y - 4, 8, 8};
            list.fill_rect(box, fill);
            list.stroke_round_rect(box, {}, 1.5f, mrender::Paint::solid(c));
        }
    }

    void describe(Host&, NodeRef, spec::SemanticNode& node) override {
        node.actions.push_back({"resize", spec::Effect::reversible, {}, {}, {{"height", "f64"}, {"width", "f64"}}});
    }

    std::optional<ActResult> act(Host& h, NodeRef n, std::string_view action, const Value& args) override {
        if (action != "resize") return std::nullopt;
        const Value *w = args.get("width"), *hg = args.get("height");
        if (!w || !hg || !w->is_number() || !hg->is_number() || !(w->as_double() > 0) || !(hg->as_double() > 0))
            return ActResult::fail("resize takes a width and a height above 0");
        h.scene().resize(n, static_cast<float>(w->as_double()), static_cast<float>(hg->as_double()));
        commit(h, n);
        return ActResult::done();
    }

private:
    // The node with handles: the selection, when it is one node.
    static std::optional<NodeRef> target(Host& h) {
        if (h.selection().size() != 1) return std::nullopt;
        return h.scene().find(h.selection().front());
    }

    // Handles clockwise from the top-left: which edges each moves (-1: left /
    // top, 1: right / bottom).
    static std::pair<int, int> edges(int handle) {
        constexpr std::array<std::pair<int, int>, 8> e{{{-1, -1}, {0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}}};
        return e[static_cast<std::size_t>(std::clamp(handle, 0, 7))];
    }
    static Point handle_point(Rect r, int handle) {
        const auto [ex, ey] = edges(handle);
        return {r.x + r.width * static_cast<float>(ex + 1) / 2, r.y + r.height * static_cast<float>(ey + 1) / 2};
    }
    static std::optional<int> handle_at(Rect r, Point p) {
        if (std::min(r.width, r.height) < 24) return std::nullopt;
        // Corners first: they overlap the sides' near the ends.
        for (int i : {0, 2, 4, 6, 1, 3, 5, 7}) {
            const Point c = handle_point(r, i);
            if (std::abs(p.x - c.x) <= 6 && std::abs(p.y - c.y) <= 6) return i;
        }
        return std::nullopt;
    }

    static void commit(Host& h, NodeRef n) {
        const WorldRect r = h.scene().rect(n);
        h.committed("resized", Value{}
                                   .set("key", Value(h.scene().key(n)))
                                   .set("x", Value(r.x))
                                   .set("y", Value(r.y))
                                   .set("width", Value(r.width))
                                   .set("height", Value(r.height)));
    }

    NodeRef               node_;
    int                   handle_ = 0;
    WorldRect             from_;
    std::array<double, 2> start_{};
    bool                  changed_ = false;
};

}  // namespace

// ── snap ─────────────────────────────────────────────────────────────────

Snap::Snap(std::string_view args) {
    // "snap": to the other nodes; "snap:grid": and the grid's lines; "snap:20": and every 20 units.
    if (args == "grid") grid_ = -1;
    else if (!args.empty()) {
        double v = 0;
        const auto [p, ec] = std::from_chars(args.data(), args.data() + args.size(), v);
        if (ec == std::errc{} && p == args.data() + args.size() && v > 0) grid_ = v;
        else warn("canvas-kit: snap takes `grid`, a spacing above 0 or nothing, not `{}`", args);
    }
    snaps().push_back(this);
}

Snap::~Snap() { std::erase(snaps(), this); }

Snap* Snap::of(Host& h) {
    Behavior* b = h.behavior("snap");
    if (!b || std::ranges::find(snaps(), b) == snaps().end()) return nullptr;
    return static_cast<Snap*>(b);
}

Snap::Result Snap::snap(Host& h, std::span<const std::string> moving, const WorldRect& p, std::array<bool, 3> xs, std::array<bool, 3> ys) {
    Scene& s = h.scene();
    const double zoom = h.camera().zoom;
    const double reach = threshold_ / zoom;
    const std::array<double, 3> px{p.x, p.x + p.width / 2, p.right()}, py{p.y, p.y + p.height / 2, p.bottom()};
    double bx = reach, by = reach;  // the nearest found, within reach
    std::optional<double> cx, cy;
    // The other nodes in view.
    near_.clear();
    s.query(h.camera().visible(h.viewport()), near_);
    std::erase_if(near_, [&](NodeRef n) { return std::ranges::find(moving, s.key(n)) != moving.end(); });
    auto consider = [](double line, double at, double& best, std::optional<double>& c) {
        const double d = line - at;
        if (std::abs(d) < best) {
            best = std::abs(d);
            c = d;
        }
    };
    for (NodeRef n : near_) {
        const WorldRect r = s.rect(n);
        const std::array<double, 3> rx{r.x, r.x + r.width / 2, r.right()}, ry{r.y, r.y + r.height / 2, r.bottom()};
        for (std::size_t i = 0; i < 3; ++i) {
            if (xs[i])
                for (double line : rx) consider(line, px[i], bx, cx);
            if (ys[i])
                for (double line : ry) consider(line, py[i], by, cy);
        }
    }
    // The grid's lines (its edges only: a centre on a line is not what a grid is for).
    double step = grid_ > 0 ? grid_ : 0;
    if (grid_ < 0)
        if (auto base = grid_base(h)) step = grid_step(*base, zoom);
    if (step > 0)
        for (std::size_t i : {std::size_t{0}, std::size_t{2}}) {
            if (xs[i]) consider(std::round(px[i] / step) * step, px[i], bx, cx);
            if (ys[i]) consider(std::round(py[i] / step) * step, py[i], by, cy);
        }
    const Result out{cx.value_or(0), cy.value_or(0)};
    // The guides: every node line the snapped rectangle now lies on.
    guides_.clear();
    const WorldRect q{p.x + out.dx, p.y + out.dy, p.width, p.height};
    const std::array<double, 3> qx{q.x, q.x + q.width / 2, q.right()}, qy{q.y, q.y + q.height / 2, q.bottom()};
    const double eps = 1e-6 * std::max(1.0, std::abs(q.x) + std::abs(q.y));
    for (NodeRef n : near_) {
        const WorldRect r = s.rect(n);
        const std::array<double, 3> rx{r.x, r.x + r.width / 2, r.right()}, ry{r.y, r.y + r.height / 2, r.bottom()};
        for (std::size_t i = 0; i < 3; ++i) {
            if (cx && xs[i])
                for (double line : rx)
                    if (std::abs(line - qx[i]) <= eps) guides_.push_back({true, line, std::min(q.y, r.y), std::max(q.bottom(), r.bottom())});
            if (cy && ys[i])
                for (double line : ry)
                    if (std::abs(line - qy[i]) <= eps) guides_.push_back({false, line, std::min(q.x, r.x), std::max(q.right(), r.right())});
        }
    }
    if (!guides_.empty()) h.redraw();
    return out;
}

void Snap::done(Host& h) {
    if (guides_.empty()) return;
    guides_.clear();
    h.redraw();
}

void Snap::paint_over(Host& h, mrender::DisplayList& list) {
    const Color c = h.services().theme().color("danger", Color::hex(0xdc2626));
    const world::Camera cam = h.camera();
    const Size vp = h.viewport();
    for (const Guide& g : guides_) {
        Point a = g.vertical ? cam.to_screen(g.at, g.from, vp) : cam.to_screen(g.from, g.at, vp);
        Point b = g.vertical ? cam.to_screen(g.at, g.to, vp) : cam.to_screen(g.to, g.at, vp);
        // On a pixel's centre: one crisp pixel wide.
        if (g.vertical) a.x = b.x = std::floor(a.x) + 0.5f;
        else a.y = b.y = std::floor(a.y) + 0.5f;
        line(list, a, b, 1, c);
    }
}

const NativeKind& drag_native() {
    static const NativeKind kind{DragNative::operations, {}, [](std::string_view args) -> std::unique_ptr<Native> { return std::make_unique<DragNative>(args); }};
    return kind;
}
const NativeKind& resize_native() {
    static const NativeKind kind{ResizeNative::operations, ResizeNative::fields, [](std::string_view args) -> std::unique_ptr<Native> { return std::make_unique<ResizeNative>(args); }};
    return kind;
}
std::unique_ptr<Behavior> make_snap(std::string_view args) { return std::make_unique<Snap>(args); }

}  // namespace omui::kit
