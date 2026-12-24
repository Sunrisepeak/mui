// The semantic tree: compact snapshots, paging, deltas, queries, actions by
// id, wait conditions, the spec's checks; recording a session and replaying
// it to the same tree.
import std;
import mlibs.text.harfbuzz;
import omui.semantic;
import mlibs.trace;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace omui;
namespace sem = omui::semantic;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

RuntimeOptions options() {
    RuntimeOptions o;
    o.fonts = &fonts();
    o.size = {320, 200};
    return o;
}

struct App {
    Signal<int>  count{0};
    Signal<bool> toast{false};
    std::vector<std::string> log;

    View view() {
        auto button = [this](std::string id, std::string label) {
            return box({.id = id, .width = 60, .height = 24, .label = label,
                        .on = {{"press", [this, id](const Value&) { log.push_back(id); }}}});
        };
        return column({.padding = 8, .gap = 4}, {
            text({.id = "title", .text = "Notes", .style = "title"}),
            text({.id = "count", .text = derive([c = count] { return std::format("{} notes", c.get()); })}),
            row({.gap = 4}, {
                button("add", "Add note").on("press", [c = count](const Value&) { c.set(c.peek() + 1); }),
                button("delete", "Delete all").prop("verb", Source{Value("notes.clear"), {}, {}}),
            }),
            when([t = toast] { return t.get(); },
                 [] {
                     return box({.id = "toast", .height = 20, .label = "Saved",
                                 .animate = {{"enter", Transition::tween(seconds(0.2))}}});
                 }),
        });
    }
};

// A holder of a thousand items no node stands for (a long list's, S-7), their revision moved only when one is renamed.
struct Holder {
    static constexpr std::string_view name = "test-holder";
    static constexpr Role role = Role::list;
    Services*        services = nullptr;
    NodeId           node;
    std::uint64_t    revision = 1;
    std::string      first = "Item 0";
    mutable int      reads = 0;
    void mount(Services& s, NodeId n) { services = &s, node = n; }
    [[nodiscard]] std::vector<spec::SemanticNode> virtual_items(std::string_view path) const {
        ++reads;
        std::vector<spec::SemanticNode> out(1000);
        for (std::size_t i = 0; i < out.size(); ++i) {
            out[i].id = std::format("{}/k{}", path, i);
            out[i].role = Role::list_item;
            out[i].name = i == 0 ? first : std::format("Item {}", i);
            out[i].states.set(State::offscreen);
        }
        return out;
    }
    [[nodiscard]] std::uint64_t items_revision() const { return revision; }
};

InputEvent pointer(PointerKind kind, float x, float y) {
    PointerEvent e;
    e.kind = kind;
    e.position = {x, y};
    e.button = MouseButton::left;
    return e;
}

}  // namespace

static UTest cases{"semantic", [] {

    "compact snapshots lift wrappers; ids stay paths"_test = [] {
        Runtime rt(options());
        App app;
        rt.mount("main", app.view());
        rt.frame();
        sem::Tree tree(rt);
        auto snap = tree.snapshot();
        expect(snap.nodes.front().id == "app" && snap.nodes.front().role == Role::application);
        std::vector<std::string> ids;
        for (const auto& n : snap.nodes) ids.push_back(n.id);
        expect(std::ranges::find(ids, "main/row:0") == ids.end()) << "a nameless row is lifted, its children keep their paths";
        expect(std::ranges::find(ids, "main/row:0/add") != ids.end());
        auto main = tree.node("main");
        expect(main.has_value());
        auto app_node = snap.nodes.front();
        expect(app_node.children == std::vector<std::string>{"main/title", "main/count", "main/row:0/add", "main/row:0/delete"}) << std::format("{}", app_node.children);
        // The full tree keeps every node.
        sem::Tree full(rt, {.compact = false});
        expect(full.snapshot().nodes.size() == rt.node_count());
        // Subtree, depth, interactive and paging.
        auto inter = tree.snapshot({.interactive = true});
        expect(inter.nodes.size() == 2 && inter.nodes[0].id == "main/row:0/add");
        auto page = tree.snapshot({.offset = 1, .limit = 2});
        expect(page.total == 5 && page.nodes.size() == 2 && page.nodes[0].id == "main/title");
        auto shallow = tree.snapshot({.depth = 0});
        expect(shallow.nodes.size() == 1 && shallow.nodes[0].children.size() == 4);
        // A node's child list bounded: its first ids, and how many there are.
        auto bounded = tree.snapshot({.depth = 0, .children_limit = 2});
        expect(bounded.nodes[0].children == std::vector<std::string>{"main/title", "main/count"}) << std::format("{}", bounded.nodes[0].children);
        const Value bv = bounded.to_value();
        const Value* top = &(*bv.get("nodes")->list())[0];
        expect(top->get("children_total") && top->get("children_total")->as_int() == 4) << bv.json();
        expect(!snap.to_value().get("nodes")->list()->front().get("children_total")) << "not said where nothing was cut";
        auto v = snap.to_value();
        expect(v.get("nodes") && v.get("nodes")->list()->size() == 5);
    };

    "queries: role, name glob, state, place, interactive"_test = [] {
        Runtime rt(options());
        App app;
        rt.mount("main", app.view());
        rt.frame();
        sem::Tree tree(rt);
        auto q = sem::Query::parse(parse_json(R"({"name":"Delete*"})").value());
        expect(q.has_value());
        auto found = tree.find(*q);
        expect(found.size() == 1 && found[0].id == "main/row:0/delete");
        expect(found[0].action("activate") && found[0].action("activate")->verb == "notes.clear");
        expect(tree.find({.role = Role::text}).size() == 2);
        expect(tree.find({.name = "? notes"}).size() == 1) << "? is one character";
        expect(tree.find({.states = {State::focusable}}).size() == 2);
        expect(tree.find({.at = Point{20, 60}}).size() >= 1);
        expect(tree.find({.within = Rect{0, 0, 320, 30}, .interactive = true}).empty());
        expect(tree.find({.under = "main", .limit = 1}).size() == 1);
        expect(sem::glob("删除*", "删除全部") && !sem::glob("删除?", "删除全部") && sem::glob("删除??", "删除全部"));
        auto bad = sem::Query::parse(parse_json(R"({"role":"buton"})").value());
        expect(!bad && bad.error().message.contains("buton") && bad.error().code == sem::QueryError::unknown_role && bad.error().where == "role");
        auto unknown = sem::Query::parse(parse_json(R"({"colour":"red"})").value());
        expect(!unknown && unknown.error().message.contains("colour") && unknown.error().code == sem::QueryError::unknown_field);
        auto rt_q = sem::Query::parse(q->to_value());
        expect(rt_q && rt_q->name == "Delete*");
    };

    "changes answer only the difference"_test = [] {
        Runtime rt(options());
        App app;
        rt.mount("main", app.view());
        rt.frame();
        sem::Tree tree(rt);
        auto first = tree.changes();
        expect(first.added.size() == 5 && first.updated.empty() && first.removed.empty());
        expect(tree.changes().empty()) << "nothing happened";
        app.count.set(3);
        rt.frame();
        auto d = tree.changes();
        expect(d.added.empty() && d.removed.empty() && d.updated.size() == 1 && d.updated[0].id == "main/count");
        expect(d.updated[0].name == "3 notes");
        app.toast.set(true);
        rt.frame({seconds(0), {}});
        auto t = tree.changes();
        expect(t.added.size() == 1 && t.added[0].id == "main/toast");
        app.toast.set(false);
        rt.frame({seconds(1), {}});
        expect(tree.changes().removed == std::vector<std::string>{"main/toast"});
    };

    "a view scrolled: only places are read again — the view whole, each node where it is now — and the tree is what a reading of it all gives"_test = [] {
        Runtime rt(options());
        Signal<std::string> fifth{std::string("Row 5")};
        std::vector<Element> rows;
        for (int index = 0; index < 12; ++index)
            rows.push_back(index == 5 ? text({.id = "r5", .text = derive([fifth] { return fifth.get(); })}) : text({.id = std::format("r{}", index), .text = std::format("Row {}", index)}));
        rt.mount("main", column({}, {scroll({.id = "list", .width = 300, .height = 100}, {column({.id = "rows", .gap = 10}, std::move(rows))})}));
        expect(rt.frame({seconds(0), {}}).failure.empty());
        sem::Tree tree(rt);
        (void)tree.changes();
        const auto whole = [&] {
            sem::Tree fresh(rt);
            return fresh.snapshot({}).nodes;
        };
        // The wheel (a touchpad's, precise: the view jumps): where things are moved, nothing else did.
        const std::uint64_t content = rt.semantic_content_revision();
        WheelEvent wheel;
        wheel.position = {50, 50};
        wheel.delta = {0, 45};
        wheel.precise = true;
        expect(rt.frame({seconds(0), {wheel}}).failure.empty());
        expect(eq(rt.semantic_content_revision(), content)) << "a scroll moved places only";
        mlibs::trace::start();
        const auto scrolled = tree.changes();
        const auto read = mlibs::trace::stop().summary();
        const auto spans = [&](std::string_view name) { return std::ranges::count(read, name, &mlibs::trace::Stat::name); };
        expect(spans("semantic.moved") == 1 && spans("semantic.refresh") == 0) << "only places read again, not every node";
        expect(scrolled.added.empty() && scrolled.removed.empty());
        const auto view = std::ranges::find(scrolled.updated, std::string("main/list"), &spec::SemanticNode::id);
        expect(view != scrolled.updated.end()) << "the view says where it is now";
        const auto row = std::ranges::find(scrolled.updated, std::string("main/list/rows/r3"), &spec::SemanticNode::id);
        expect(row != scrolled.updated.end() && row->bounds && row->name == "Row 3");
        expect(tree.snapshot({}).nodes == whole()) << "what a reading of it all gives";
        // A row's words change while the view scrolls: that is read, whole.
        fifth.set("Row five");
        wheel.delta = {0, 30};
        expect(rt.frame({seconds(0), {wheel}}).failure.empty());
        expect(rt.semantic_content_revision() != content);
        const auto renamed = tree.changes();
        const auto five = std::ranges::find(renamed.updated, std::string("main/list/rows/r5"), &spec::SemanticNode::id);
        expect(five != renamed.updated.end() && five->name == "Row five");
        expect(tree.snapshot({}).nodes == whole());
        // Back up past where it began: offscreen rows come into sight, others leave it, all as a whole read says.
        wheel.delta = {0, -75};
        expect(rt.frame({seconds(0), {wheel}}).failure.empty());
        (void)tree.changes();
        expect(tree.snapshot({}).nodes == whole());
    };

    "a view scrolled, to a reader of places in views: a scroll alone says nothing of a node that only moved — what comes into sight or leaves it, and its bounds current"_test = [] {
        Runtime rt(options());
        Signal<std::string> fifth{std::string("Row 5")};
        std::vector<Element> rows;
        for (int index = 0; index < 12; ++index)
            rows.push_back(index == 5 ? text({.id = "r5", .text = derive([fifth] { return fifth.get(); })}) : text({.id = std::format("r{}", index), .text = std::format("Row {}", index)}));
        rt.mount("main", column({}, {scroll({.id = "list", .width = 300, .height = 100}, {column({.id = "rows", .gap = 10}, std::move(rows))})}));
        expect(rt.frame({seconds(0), {}}).failure.empty());
        sem::Tree tree(rt, {.scrolled_places = true});
        (void)tree.changes();
        const auto offscreen = [&] {
            sem::Tree fresh(rt);
            std::map<std::string, bool> out;
            for (const spec::SemanticNode& n : fresh.snapshot({}).nodes) out[n.id] = n.states.has(State::offscreen);
            return out;
        };
        const auto before = offscreen();
        WheelEvent wheel;
        wheel.position = {50, 50};
        wheel.delta = {0, 45};
        wheel.precise = true;
        expect(rt.frame({seconds(0), {wheel}}).failure.empty());
        const auto scrolled = tree.changes();
        const auto after = offscreen();
        expect(scrolled.added.empty() && scrolled.removed.empty());
        for (const spec::SemanticNode& n : scrolled.updated)
            expect(before.at(n.id) != after.at(n.id)) << n.id << " only moved, or only scrolled";
        std::size_t turned = 0;
        for (const auto& [id, off] : after) turned += before.at(id) != off ? 1 : 0;
        expect(eq(scrolled.updated.size(), turned) && turned > 0) << scrolled.updated.size() << " said, " << turned << " came into sight or left it";
        // Every node where it is now all the same, as a whole read has it.
        sem::Tree fresh(rt);
        expect(tree.snapshot({}).nodes == fresh.snapshot({}).nodes);
        // A row's words change while the view scrolls: that is said.
        fifth.set("Row five");
        wheel.delta = {0, 30};
        expect(rt.frame({seconds(0), {wheel}}).failure.empty());
        const auto renamed = tree.changes();
        const auto five = std::ranges::find(renamed.updated, std::string("main/list/rows/r5"), &spec::SemanticNode::id);
        expect(five != renamed.updated.end() && five->name == "Row five");
        expect(std::ranges::none_of(renamed.updated, [](const spec::SemanticNode& n) { return n.id == "main/list/rows"; })) << "what scrolls only moved";
    };

    "a holder's thousand items: read once while their revision stays, and only what changed is answered"_test = [] {
        Runtime rt(options());
        Signal<std::string> status{std::string("Ready")};
        Element rows;
        rows.id = "rows";
        rows.type = &component_type<Holder>();
        rt.mount("main", column({}, {std::move(rows), text({.id = "status", .text = derive([status] { return status.get(); })})}));
        expect(rt.frame().failure.empty());
        Holder* holder = rt.component<Holder>(rt.find("main/rows"));
        expect(holder != nullptr);
        if (!holder) return;
        sem::Tree tree(rt);
        const auto first = tree.changes();
        expect(first.added.size() > 1000 && first.updated.empty()) << std::format("{} added", first.added.size());
        const auto snapshot = tree.snapshot({.root = "main/rows", .depth = 1});
        expect(!snapshot.nodes.empty() && snapshot.nodes.front().children.size() == 1000 && snapshot.nodes.front().children[999] == "main/rows/k999");
        expect(eq(holder->reads, 1));
        // Something else changes: the items are carried as they were, not read, not answered.
        status.set("Saved");
        expect(rt.frame().failure.empty());
        const auto saved = tree.changes();
        expect(saved.added.empty() && saved.removed.empty() && saved.updated.size() == 1 && saved.updated[0].id == "main/status")
            << std::format("{} updated", saved.updated.size());
        expect(eq(holder->reads, 1)) << "their revision did not move";
        // One item renamed, the revision moved: read again; that item alone is answered (the holder's children are the same).
        holder->first = "First item";
        holder->revision = 2;
        holder->services->invalidate_semantics(holder->node);
        expect(rt.frame().failure.empty());
        const auto renamed = tree.changes();
        expect(renamed.updated.size() == 1 && renamed.updated[0].id == "main/rows/k0" && renamed.updated[0].name == "First item")
            << std::format("{} updated", renamed.updated.size());
        expect(eq(holder->reads, 2));
        expect(tree.node("main/rows/k0")->name == "First item" && tree.node("main/rows/k999")->name == "Item 999");
        expect(tree.changes().empty()) << "nothing since";
    };

    "actions by id, and conditions to wait for"_test = [] {
        Runtime rt(options());
        App app;
        rt.mount("main", app.view());
        rt.frame({seconds(0), {}});
        sem::Tree tree(rt);
        auto e = tree.act("main/row:0/add", "activate");
        expect(e.exit_code() == std::optional<int>(0));
        expect(app.count.peek() == 1);
        auto none = tree.act("main/nothing", "activate");
        expect(none.exit_code() == std::optional<int>(1));
        expect(none.records().front().body.get("code")->as_string() == "not-found");
        auto c = sem::Condition::parse(parse_json(R"({"q":{"id":"main/toast"},"settled":true})").value());
        expect(c.has_value());
        expect(!tree.check(*c).satisfied);
        app.toast.set(true);
        rt.frame({seconds(0), {}});
        auto w = tree.check(*c);
        expect(!w.satisfied && w.why.find("animating") != std::string::npos) << w.why;
        rt.frame({seconds(0.3), {}});
        rt.frame({seconds(0.3), {}});
        expect(tree.check(*c).satisfied);
        auto gone = sem::Condition::parse(parse_json(R"({"q":{"id":"main/toast"},"absent":true})").value());
        expect(!tree.check(*gone).satisfied);
        expect(!sem::Condition::parse(parse_json(R"({"absent":true})").value()).has_value());
    };

    "a settled window is the application's: what a slot set apart shows of those at work keeps no one waiting"_test = [] {
        Runtime rt(options());
        const Signal<bool> here(false), done(false);
        const auto comes = [](Signal<bool> when_true, std::string id) {
            return column({}, {when([when_true] { return when_true.get(); }, [id] { return text({.id = id, .text = id, .animate = {{"enter", Transition::tween(seconds(0.2))}}}); })});
        };
        rt.mount("people", comes(here, "pointer"));
        rt.mount("main", comes(done, "toast"));
        rt.set_slot_presented("people", false);
        rt.frame({seconds(0), {}});
        sem::Tree tree(rt);
        const sem::Condition settled{.query = std::nullopt, .settled = true};
        here.set(true);
        rt.frame({seconds(0.05), {}});
        const auto pointer = tree.node("people/pointer");
        expect(pointer && pointer->states.has(State::animating)) << "it moves, and says so";
        expect(tree.check(settled).satisfied) << tree.check(settled).why;
        done.set(true);
        rt.frame({seconds(0.05), {}});
        const auto waited = tree.check(settled);
        expect(!waited.satisfied && waited.why.contains("main/toast")) << waited.why;
    };

    "the spec's checks over the tree"_test = [] {
        Runtime rt(options());
        rt.mount("main", column({}, {
                                        box({.id = "nameless", .width = 10, .height = 10, .on = {{"press", [](const Value&) {}}}}),
                                        box({.id = "ok", .width = 10, .height = 10, .label = "OK", .on = {{"press", [](const Value&) {}}}}),
                                    }));
        rt.frame();
        sem::Tree tree(rt);
        auto v = tree.violations();
        expect(v.size() == 1 && v[0].clause == "S-6" && v[0].id == "main/nameless") << std::format("{}", v.size());
    };

    "a recorded session replays to the same tree"_test = [] {
        // Everything that happens is driven by recorded input and actions:
        // the second note shows the toast.
        auto mount = [](Runtime& rt, App& app) {
            rt.mount("main", app.view());
            rt.on(rt.find("main/row:0/add"), "press", [&app](const Value&) {
                if (app.count.peek() >= 2) app.toast.set(true);
            });
        };
        meng::agent::session::Session session;
        std::uint64_t end = 0;
        {
            Runtime rt(options());
            App app;
            mount(rt, app);
            sem::Tree tree(rt);
            sem::Recorder rec(tree, session);
            rec.frame({seconds(0), {}});
            const Point c = rt.bounds(rt.find("main/row:0/add")).center();
            rec.frame({seconds(0.1), {pointer(PointerKind::down, c.x, c.y), pointer(PointerKind::up, c.x, c.y)}});
            rec.checkpoint("after a click");
            Invocation agent;
            agent.actor = {"agent", "qa", {}};
            rec.act("main/row:0/add", "activate", agent);
            rec.act("main/row:0/delete", "activate", agent);  // no such verb: an error, recorded as such
            rec.frame({seconds(0.2), {}});
            rec.checkpoint("toast entering");
            rt.set_device_tier(mlibs::pipeline::Tier::t1, "a slower board");  // as a host would find it: an input, recorded
            rt.set_motion_choice("ink");                                // the person's motion, chosen in a setting: one too
            rec.frame({seconds(0.5), {}});
            rec.checkpoint();
            end = tree.digest();
            expect(app.count.peek() == 2 && app.toast.peek()) << std::format("count {}", app.count.peek());
        }
        expect(session.of("frame").size() == 4 && session.of("act").size() == 2 && session.of("check").size() == 3);
        // How it was drawn: at the start, and the tier the host changed.
        expect(session.of("adapt").size() == 2 && session.of("adapt")[1]->body.contains("\"tier\":\"T1\"") &&
                  session.of("adapt")[1]->body.contains("\"choice\":\"ink\"")) << "the adaptations recorded, the person's motion with them";
        expect(session.header.width == 320 && session.header.clock == "virtual");
        auto back = meng::agent::session::Session::parse(session.ndjson());
        expect(back.has_value());
        {
            Runtime rt(options());
            App app;
            mount(rt, app);
            sem::Tree tree(rt);
            auto r = sem::replay(tree, *back);
            expect(r.ok()) << std::format("{}", r.mismatches);
            expect(r.frames == 4 && r.actions == 2 && r.checkpoints == 3);
            expect(r.digest == end);
            expect(rt.adaptation().tier == mlibs::pipeline::Tier::t1 && rt.motion_choice() == "ink") << "replayed, drawn as the recording was";
        }
        {
            // Up to a time: seeking a bug to the moment before it.
            Runtime rt(options());
            App app;
            mount(rt, app);
            sem::Tree tree(rt);
            sem::Player player(tree, *back);
            auto& r = player.advance_to(0.05);
            expect(r.ok() && r.frames == 1 && r.actions == 0 && r.checkpoints == 0);
            expect(app.count.peek() == 0);
            // Then on: the click, its checkpoint and the agent's two actions at 0.1.
            player.advance_to(0.15);
            expect(r.ok() && r.frames == 2 && r.actions == 2 && r.checkpoints == 1);
            expect(app.count.peek() == 2 && !player.done());
            player.finish();
            expect(player.done() && r.ok() && r.digest == end);
        }
        {
            // A different interface does not agree with the recording, and says where.
            Runtime rt(options());
            rt.mount("main", column({}, {text({.text = "something else"})}));
            sem::Tree tree(rt);
            auto r = sem::replay(tree, *back);
            expect(!r.ok() && r.mismatches.front().find("after a click") != std::string::npos) << std::format("{}", r.mismatches);
        }
    };
}};
