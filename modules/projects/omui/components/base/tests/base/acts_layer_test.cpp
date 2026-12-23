// The layer participants' acts are drawn on (D-433, D-437): how much of it is shown changes nothing under it. The same
// work done with every motion and with none, side by side, frame by frame: the same tree, the same answers of where each
// participant is, and the same drawing under the layer at every frame of the way, not only once all is still; turned off,
// the picture is the one without the layer. What is done is in the picture at the frame it was in without it.
import std;
import mrender.vector;
import mlibs.text.harfbuzz;
import omui.ui.base;
import omui.host.headless;
import mlibs.hash;
import mlibs.testing;
import meng.agent;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;
using meng::agent::Act;
using meng::agent::ActKind;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

std::uint64_t hash_of(const mrender::raster::Surface& pixels) {
    Hash hash;
    for (int y = 0; y < pixels.height(); ++y) hash.bytes(std::as_bytes(std::span(pixels.row(y), static_cast<std::size_t>(pixels.width()))));
    return hash.value();
}

// A page two participants work on: values set, a thing put in and taken out, each an act told as a session tells it.
struct Page {
    Headless h;
    Signal<double> volume{20};
    Signal<bool> extra{false};
    std::uint64_t acts = 0, batches = 0;

    // `shown`: how much of it; "": no such layer at all.
    explicit Page(std::string shown) : h(HeadlessOptions{.size = {520, 320}, .fonts = &fonts()}) {
        if (!shown.empty()) h.mount(agent_presence_slot, agent_presence({.id = "presence"}));
        h.mount("main", column({.id = "page", .padding = 24, .gap = 18, .background = "surface"},
                               {row({.id = "actions", .gap = 12}, {button({.id = "save", .text = "Save"}), button({.id = "share", .text = "Share"})}),
                                slider({.id = "volume", .label = "Volume", .value = volume, .width = 200}),
                                dynamic([this] {
                                    std::vector<Element> out;
                                    if (extra.get()) out.push_back(button({.id = "extra", .text = "Extra", .width = 160}));
                                    return out;
                                })}));
        (void)h.settle();
        if (!shown.empty()) h.runtime().set(h.runtime().find(agent_presence_slot), "shown", Value(shown));
        (void)h.settle();
    }

    // The frame's drawing in two: what lies under the layer, and the layer's own. The same list is the same picture.
    struct Drawn {
        std::uint64_t under = 0, layer = 0;
    };
    [[nodiscard]] Drawn drawn() {
        Runtime& rt = h.runtime();
        const NodeId node = rt.find(agent_presence_slot);
        mrender::DisplayList under, layer;
        int inside = 0;
        for (const mrender::Command& command : rt.display_list().commands()) {
            const auto* begin = std::get_if<mrender::BeginNode>(&command);
            if (inside > 0 ? begin != nullptr : begin && rt.node_at_index(begin->node) == node) ++inside;
            (inside > 0 ? layer : under).append_command(command);
            if (inside > 0 && std::holds_alternative<mrender::EndNode>(command)) --inside;
        }
        return {under.hash(), layer.hash()};
    }

    void act(std::string actor, ActKind kind, std::string path, const std::function<void()>& does) {
        meng::agent::Acts& book = *h.runtime().kernel_books().acts;
        const double now = h.now().count();
        Act one{.number = 0, .actor = std::move(actor), .kind = kind, .operation = "page.do", .targets = {{"ui", std::move(path)}}, .place = {}, .time = {}, .property = "value", .before = "1", .after = "2",
                .intent = {}, .code = {}, .text = {}, .at = now};
        one.number = book.begin(one);
        h.runtime().kernel_books().presence->point(one.actor, meng::agent::Pointed{.target = one.targets.front(), .place = {}, .time = {}, .doing = {}}, now);
        does();
        one.ended = now, one.batch = ++batches;
        book.end(one);
    }

    // The work, at the frame it is done.
    void work(int frame) {
        switch (frame) {
            case 2: return act("agent:ada", ActKind::set, "main/volume", [&] { volume.set(70); });
            case 6: return act("agent:bo", ActKind::insert, "main/extra", [&] { extra.set(true); });
            case 9: return act("agent:ada", ActKind::set, "main/actions/save", [] {});
            case 40: return act("agent:bo", ActKind::select, "main/actions/share", [] {});
            case 60: return act("agent:ada", ActKind::remove, "main/extra", [&] { extra.set(false); });
            default: return;
        }
    }

    // What the tree says, but for the layer's own node.
    [[nodiscard]] std::string tree() {
        std::string out;
        for (const auto& node : h.tree().snapshot().nodes)
            if (!node.id.starts_with(agent_presence_slot)) out += spec::to_value(node).json() + "\n";
        return out;
    }
    [[nodiscard]] std::string where() const {
        std::string out;
        const auto& book = *const_cast<Headless&>(h).runtime().kernel_books().presence;
        for (const std::string_view who : {"agent:ada", "agent:bo"})
            if (const auto* one = book.of(who); one && one->pointer) out += std::format("{} {} {:.4f}\n", who, one->pointer->target.at, one->pointed);
        return out;
    }
};

}  // namespace

static UTest cases{"ui.base.acts_layer", [] {
    register_base_components();

    "shown in full or not at all, the work is the same: the tree, the answers and every pixel under the layer, at every frame"_test = [] {
        Page full("full"), off("off"), without("");
        int moving = 0, changes = 0;
        Page::Drawn last;
        for (int frame = 0; frame < 150; ++frame) {
            full.work(frame), off.work(frame), without.work(frame);
            (void)full.h.step();
            (void)off.h.step();
            (void)without.h.step();
            expect(full.h.now() == off.h.now());
            expect(eq(full.where(), off.where())) << frame;
            expect(full.tree() == off.tree()) << std::format("the tree differs at frame {}", frame);
            const Page::Drawn shown = full.drawn(), hidden = off.drawn();
            expect(shown.under == hidden.under) << std::format("what lies under the layer differs at frame {}", frame);
            expect(hash_of(off.h.pixels()) == hash_of(without.h.pixels())) << std::format("turned off, it is still seen at frame {}", frame);
            moving += frame > 0 && shown.layer != last.layer ? 1 : 0, changes += frame > 0 && shown.under != last.under ? 1 : 0;
            last = shown;
        }
        expect(moving > 90) << std::format("the layer was moving in {} frames", moving);
        expect(changes >= 3) << std::format("what lies under it changed {} times", changes);
    };

    "shown, it is there: the picture differs while an act is shown and is another once it is over"_test = [] {
        Page full("full"), off("off");
        int differs = 0;
        for (int frame = 0; frame < 60; ++frame) {
            full.work(frame), off.work(frame);
            (void)full.h.step();
            (void)off.h.step();
            differs += hash_of(full.h.pixels()) != hash_of(off.h.pixels()) ? 1 : 0;
        }
        expect(differs > 50) << differs;
        (void)full.h.save_png(scratch_dir("acts-layer") / "full.png");
    };

    "work played again, its next act on record: the pointer has come and drawn the frame as the thing comes to be there"_test = [] {
        Page page("full");
        Runtime& rt = page.h.runtime();
        // A first run saw where it comes to be.
        page.extra.set(true);
        (void)page.h.settle();
        const std::optional<Rect> there = place_shown(rt, {"ui", "main/extra"});
        expect(fatal(there.has_value()));
        page.extra.set(false);
        (void)page.h.settle();
        expect(!place_shown(rt, {"ui", "main/extra"}).has_value());
        rt.kernel_books().foreseen = [&](std::uint64_t act) { return act == 2 ? std::vector<Rect>{*there} : std::vector<Rect>{}; };
        page.act("agent:ada", ActKind::point, "main/actions/save", [] {});
        page.h.advance(seconds(1));
        const double due = page.h.now().count() + 1;
        rt.kernel_books().acts->expect({.number = 2, .actor = "agent:ada", .kind = ActKind::insert, .operation = "page.do", .targets = {{"ui", "main/extra"}}, .place = {}, .time = {}, .property = {},
                                        .before = {}, .after = {}, .intent = {}, .code = {}, .text = {}, .at = due, .ended = due});
        const auto pointer = [&]() -> std::string {
            const auto vectors = page.h.svg();
            const std::size_t at = vectors ? vectors->svg.find(R"(data-part="act")") : std::string::npos;
            return at == std::string::npos ? std::string() : vectors->svg.substr(at, 40);
        };
        bool drawn_before = false;
        while (page.h.now().count() < due - 1.0 / 60) (void)page.h.step(), drawn_before = drawn_before || !pointer().empty();
        expect(drawn_before) << "its frame is drawn out before it is there";
        page.act("agent:ada", ActKind::insert, "main/extra", [&] { page.extra.set(true); });
        (void)page.h.step();
        (void)page.h.save_png(scratch_dir("acts-layer") / "as-it-comes.png");
        expect(place_shown(rt, {"ui", "main/extra"}) == there);
    };

    "a role's own motions are those of whoever has it here, and no one else's"_test = [] {
        // What is drawn of an act by each of two participants; ada with a role, or without.
        const auto drawn = [](bool with_role) {
            Page page("full");
            Runtime& rt = page.h.runtime();
            if (with_role)
                rt.kernel_books().role_of = [](const openas::Actor& actor) {
                    return openas::format(actor) == "agent:ada" ? std::make_shared<const meng::agent::Role>(meng::agent::Role{.name = "reviewer", .doc = {}}) : nullptr;
                };
            Theme theme = rt.theme();
            const auto put = put_acts(theme, *parse_json(R"({"set@reviewer": {"pieces": ["underline"]}, "set": {"pieces": ["frame"]}})"));
            expect(fatal(put.has_value()));
            rt.set_theme(theme);
            std::map<std::string, std::string> out;
            for (const std::string_view who : {"agent:ada", "agent:bo"}) {
                page.act(std::string(who), ActKind::set, "main/actions/save", [] {});
                // The first frame it is seen in.
                for (int frame = 0; frame < 90 && !out.contains(std::string(who)); ++frame) {
                    (void)page.h.step();
                    const auto vectors = page.h.svg();
                    const std::string svg = vectors ? vectors->svg : std::string();
                    const std::size_t at = svg.find(std::format(R"(data-part="act" data-part-id="{}|)", who));
                    if (at != std::string::npos) out[std::string(who)] = svg.substr(at, svg.find("</g>", at) - at);
                }
            }
            for (const AgentPresenceState& one : agent_presence_states(rt)) expect(one.role == (with_role && one.actor == "agent:ada" ? "reviewer" : "")) << one.actor << one.role;
            return out;
        };
        auto role = drawn(true), none = drawn(false);
        expect(fatal(role.size() == 2 && none.size() == 2)) << role.size() << " and " << none.size();
        expect(role["agent:ada"] != none["agent:ada"]) << role["agent:ada"];
        expect(role["agent:bo"] == none["agent:bo"]) << role["agent:bo"] << " | " << none["agent:bo"];
    };

    "where a person wants less motion, everyone is marked and nothing moves"_test = [] {
        Page less("full");
        less.h.runtime().set_reduce_motion(true);
        for (int frame = 0; frame < 12; ++frame) less.work(frame), (void)less.h.step();
        (void)less.h.settle();
        const std::uint64_t still = hash_of(less.h.pixels());
        for (int frame = 0; frame < 20; ++frame) (void)less.h.step();
        expect(hash_of(less.h.pixels()) == still);
    };
}};
