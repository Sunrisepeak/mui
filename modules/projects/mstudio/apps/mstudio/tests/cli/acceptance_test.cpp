// The first acceptance of the editor foundation (the design 2026-12-20 §20, the plan's A1), headless, over hanim's
// documents served by their domain plugin alone (no view plugin of hanim's): the generic editors open them (item 2);
// a person and two agents edit one document at once — different properties in parallel, a property the person
// holds refused to an agent with when to try again, each undo one's own, an undo refused where another changed the
// place since (item 3); the same requests replayed give the same text and pixels (item 4); a property set in the
// panel and the same request sent as a command give the same text, the same fact and the same inverse (item 11).
// And the curve editor (plan 2026-12-21 ED1): a step's easing dragged by its handle, one write, held while dragged;
// direct manipulation over the preview (ED3): an object's box dragged, snapped, one write, held while dragged; the
// console (ED7): a request typed and answered, the log `log` gives, a trace summed; the editors read by a screen
// reader and spoken in English and Chinese (ED10).
// Items 1, 12, 13 and 16 are the suites' (workbench_test, meng.agent's levels and governance tests, the editors'
// governed and interface cases); items 5 and 14 are measured on the real window (the acceptance's ledger rows).
import std;
import mlibs.stats;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import mlibs.hash;
import mlibs.json;
import mstudio.editors;
import omui.host.headless;
import omui.agent;
import omui.accessibility;
import mlibs.i18n;
import hanim.studio;
import openas;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace editors = mstudio::editors;

namespace {

const std::filesystem::path examples =
    std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path().parent_path().parent_path() / "hanim" / "apps" / "hanim" / "examples";

// A project of its own holding a copy of `bounce`, made anew each time.
std::filesystem::path fresh() {
    static int made = 0;
    const auto directory = std::filesystem::temp_directory_path() / std::format("mstudio-acceptance-{}", ++made);
    std::error_code ignored;
    std::filesystem::remove_all(directory, ignored);
    std::filesystem::create_directories(directory);
    std::filesystem::copy_file(examples / "bounce.animation.xdef.json", directory / "bounce.animation.xdef.json");
    return directory;
}

// Two shots made in code: the first's dot is drawn with a name of its own module.
std::filesystem::path two_shots() {
    const auto directory = fresh();
    std::filesystem::remove(directory / "bounce.animation.xdef.json");
    std::filesystem::create_directories(directory / "src");
    std::ofstream(directory / "mcpp.toml", std::ios::binary) << "[package]\nnamespace = \"demo\"\nname = \"shots\"\nversion = \"0.1.0\"\n\n"
                                                                "[package.metadata.openmui.entries]\none = \"src/one.ts#one\"\ntwo = \"src/two.ts#two\"\n";
    std::ofstream(directory / "src" / "one.ts", std::ios::binary) << R"(import { animation } from "hanim";

const R = 12;

export const one = animation({
  size: [200, 100],
  objects: [{ id: "dot", shape: { circle: R }, fill: "#c0c8e0", at: [40, 50] }],
  program: { do: "wait", duration: 1 },
});
)";
    std::ofstream(directory / "src" / "two.ts", std::ios::binary) << R"(import { animation } from "hanim";

export const two = animation({
  size: [200, 100],
  objects: [{ id: "plain", shape: { circle: 8 }, fill: "#3dd28a", at: [160, 50] }],
  program: { do: "wait", duration: 1 },
});
)";
    return directory;
}

std::string text_of(const std::filesystem::path& directory) { return mcpplibs::os::fs::read(directory / "bounce.animation.xdef.json").value_or(""); }

// hanim's documents as their domain plugin, the one plugin enabled.
struct Domain final : mstudio::Plugin {
    hanim::studio::Documents documents;
    explicit Domain(const std::filesystem::path& directory) : documents(directory) {}
    std::vector<agent::Subject*> subjects() override { return {&documents}; }
};
Domain* made = nullptr;  // the one plugin, while it is active

mstudio::Manifest domain_manifest() {
    mstudio::Manifest manifest;
    manifest.name = "hanim.documents";
    manifest.version = {0, 1, 0};
    manifest.role = mstudio::Role::domain;
    manifest.tier = mstudio::Tier::builtin;
    manifest.design = std::string(agent::design_protocol);
    manifest.effects = {"read", "reversible"};
    return manifest;
}

// What a request answered: its records, its data, its error's code and how it ended.
struct Said {
    std::string records, data, code;
    bool done = false;
};
Said say(agent::Session& session, std::string_view line) {
    Said out;
    session.request(line, [&](std::string_view record) {
        out.records += record;
        out.records += '\n';
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const auto kind = parsed->root()["kind"].text().value_or("");
        if (kind == "data") out.data = parsed->root()["data"].dump();
        if (kind == "error") out.code = parsed->root()["code"].text().value_or("");
        if (kind == "result") out.done = parsed->root()["exitCode"].integer().value_or(1) == 0;
    });
    return out;
}

// The workbench over the project, its editors in a window, and the books every participant shares.
struct Desk {
    std::filesystem::path project;
    mstudio::PluginHost plugins;
    std::unique_ptr<mstudio::Workbench> workbench;
    std::unique_ptr<editors::Studio> studio;
    mstudio::Governance rule{.access = std::make_shared<agent::control::Access>(agent::control::policy_of(agent::control::Level::edit, {})),
                             .levels = std::make_shared<agent::control::Levels>(),
                             .approvals = std::make_shared<agent::Approvals>(),
                             .claims = std::make_shared<agent::Claims>(),
                             .facts = std::make_shared<agent::Facts>(),
                             .changes = std::make_shared<agent::Changes>(),
                             .clock = [] { return 0.0; }};
    double now = 0;
    omui::Headless headless;
    // Served to agents over an endpoint (`editors::attach`: the application's own books and governance), or governed
    // by the books above with the agents' sessions in the process.
    explicit Desk(const std::filesystem::path& endpoints = {}, std::filesystem::path over = {})
        : project(over.empty() ? fresh() : std::move(over)), headless([&] {
              omui::HeadlessOptions options;
              options.size = {960, 560};
              if (!endpoints.empty()) {
                  options.level = omui::HeadlessLevel::session;
                  options.app = "studio-acceptance";
                  options.endpoint_directory = endpoints;
              }
              return options;
          }()) {
        plugins.add_builtin(domain_manifest(), [dir = project](const mstudio::Manifest&) {
            auto domain = std::make_unique<Domain>(dir);
            made = domain.get();
            return domain;
        });
        expect(fatal(plugins.enable("hanim.documents").has_value()));
        plugins.on_change([](std::string_view what, const mstudio::PluginEntry& plugin) {
            if (plugin.manifest.name == "hanim.documents" && (what == "deactivated" || what == "disabled")) made = nullptr;
        });
        rule.clock = [this] { return now; };
        workbench = std::make_unique<mstudio::Workbench>(editors::first_layout({.document = "bounce"}), plugins);
        editors::add_editors(*workbench);
        studio = std::make_unique<editors::Studio>(*workbench, plugins.subjects());
        // hanim's moments in vectors, as `mstudio open` gives them: the preview draws them with the window's renderer.
        studio->draws("document", [](std::string_view of, double time) -> std::expected<editors::Drawing, std::string> {
            if (!made) return std::unexpected(std::string("hanim's documents are not active"));
            auto drawn = made->documents.drawn(of, time);
            if (!drawn) return std::unexpected(drawn.error());
            return editors::Drawing{.list = drawn->list, .width = drawn->width, .height = drawn->height, .background = drawn->background};
        });
        if (endpoints.empty()) {
            workbench->govern(rule);
            studio->share(rule);
        } else {
            editors::attach(*studio, headless.runtime());
        }
        headless.mount("main", editors::window(*studio));
        headless.settle();
    }
    ~Desk() {
        if (headless.endpoint()) editors::detach(*studio, headless.runtime());
    }
    // An agent's session on the same books.
    agent::SubjectSession agent_session(std::string name) {
        std::vector<agent::Subject*> subjects{workbench.get()};
        std::ranges::copy(plugins.subjects(), std::back_inserter(subjects));
        return agent::SubjectSession(std::move(subjects), {.access = rule.access, .actor = {openas::Kind::agent, std::move(name), {}}, .facts = rule.facts,
                                                           .changes = rule.changes, .claims = rule.claims, .clock = [this] { return now; }, .approvals = rule.approvals,
                                                           .levels = rule.levels});
    }
    omui::NodeId node(std::string_view id) { return headless.find(id); }
    omui::Rect bounds(std::string_view id) { return headless.bounds(id); }
    bool press(std::string_view id) { return headless.click(id) && headless.settle() > 0; }
    // The person's hand on a node's middle: pressed, then moved `dx` across, frame by frame; let go by `release`.
    omui::Point grab(std::string_view id) {
        const omui::Rect box = bounds(id);
        const omui::Point at{box.x + box.width / 2, box.y + box.height / 2};
        headless.step({omui::PointerEvent{.kind = omui::PointerKind::down, .position = at, .button = omui::MouseButton::left, .buttons = 1}});
        return at;
    }
    void drag_to(omui::Point at) { headless.step({omui::PointerEvent{.kind = omui::PointerKind::move, .position = at, .buttons = 1}}); }
    void release(omui::Point at) {
        headless.step({omui::PointerEvent{.kind = omui::PointerKind::up, .position = at, .button = omui::MouseButton::left, .buttons = 0}});
        headless.settle();
    }
    // The middle of an item a component draws (a curve's key or handle): a node of the semantic tree, not of the runtime.
    omui::Point item(std::string_view id) {
        const omui::Rect box = headless.bounds(id);
        return box.empty() ? omui::Point{-1, -1} : box.center();
    }
    // A point of the document's own (480 × 320) where the preview shows it, fitted and centred.
    omui::Point shown(double x, double y) {
        const omui::Rect box = bounds("preview.preview");
        const float fit = std::min((box.width - 24) / 480.0f, (box.height - 24) / 320.0f);
        const float left = box.x + (box.width - 480 * fit) / 2, top = box.y + (box.height - 320 * fit) / 2;
        return {left + static_cast<float>(x) * fit, top + static_cast<float>(y) * fit};
    }
};

}  // namespace

static UTest cases{"mstudio.acceptance", [] {
    test("item 2: hanim's documents through their domain plugin alone — outline, properties, timeline, a pixel to its object") = [] {
        Desk desk;
        for (const std::string_view id : {"outline.outline/bounce", "outline.outline/bounce.objects.ball", "outline.outline/bounce.program", "outline.outline/bounce.program.0"})
            expect(desk.bounds(id).width > 0) << id << ": objects and steps in the outline";
        // A pixel of the ball (at [120, 70], radius 28) at the preview's moment: its object selected.
        const omui::Point ball = desk.shown(120, 70);
        desk.headless.click(ball);
        desk.headless.settle();
        expect(desk.workbench->selection(desk.studio->person()) == std::vector<std::string>{"bounce/objects/ball"}) << "the pixel's object selected";
        // Its properties, one edited as its type is and written by the request the facet gives.
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"properties","beside":"preview","side":"right","id":"props"})").done);
        desk.headless.settle();
        expect(desk.bounds("properties.props.fill").width > 0 && desk.bounds("properties.props.rotation").width > 0);
        expect(desk.headless.runtime().perform(desk.node("properties.props.rotation"), "set_value", omui::Value{}.set("value", 30.0)));
        desk.headless.settle();
        expect(text_of(desk.project).contains(R"("rotation": 30)")) << text_of(desk.project);
        // The timeline: its moment moves the document's preview.
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"timeline","beside":"preview","side":"bottom","id":"tl"})").done);
        desk.headless.settle();
        expect(desk.headless.act("timeline.tl.tracks", "seek_to", omui::Value{}.set("time", 1.0)).empty());
        desk.headless.settle();
        bool moved = false;
        for (const mstudio::Area* each : mstudio::areas_of(desk.workbench->layout()))
            if (each->id == "preview") moved = each->state.contains("\"time\":1");
        expect(moved) << "the preview's moment is the timeline's";
    };

    test("a node copied in one document and pasted into another, in the window; where a name is not known there, its values, said on the bar") = [] {
        const omui::Modifiers ctrl{omui::Modifier::ctrl};
        const auto copy_paste = [&](Desk& desk, std::string_view from, std::string_view onto) {
            const auto select = [&](std::string_view address) {
                expect(desk.studio->ask(std::format(R"({{"op":"select","subject":"document","at":["{}"]}})", address)).done);
                desk.headless.settle();
            };
            select(from);
            desk.headless.key(omui::Key::c, ctrl);
            select(onto);
            desk.headless.key(omui::Key::v, ctrl);
            desk.headless.settle();
        };
        const auto undo = [&](Desk& desk) {
            desk.headless.key(omui::Key::z, ctrl);
            desk.headless.settle();
        };
        {
            const std::filesystem::path project = fresh();
            const std::string other = R"({"version": 1, "size": [64, 32], "objects": [{"id": "disc", "shape": {"circle": 6}, "fill": "#000000", "at": [8, 16]}], "program": {"do": "wait", "duration": 1}})";
            std::ofstream(project / "two.animation.xdef.json", std::ios::binary) << other;
            Desk desk({}, project);
            copy_paste(desk, "bounce/objects/ball", "two/objects/disc");
            const auto two = [&] { return mcpplibs::os::fs::read(project / "two.animation.xdef.json").value_or(""); };
            expect(two().contains("\"ball\"")) << two() << desk.headless.text("workbench.told");
            expect(desk.studio->selection.peek() == std::vector<std::string>{"two/objects/ball"}) << "the copy is chosen";
            undo(desk);
            expect(eq(two(), other)) << "taken back to the byte";
        }
        const std::filesystem::path project = two_shots();
        const auto two = [&] { return mcpplibs::os::fs::read(project / "src" / "two.ts").value_or(""); };
        const std::string before = two();
        Desk desk({}, project);
        copy_paste(desk, "src/one.ts#one/objects/dot", "src/two.ts#two/objects/plain");
        expect(two().contains("circle: 12")) << two() << desk.headless.text("workbench.told");
        expect(desk.headless.text("workbench.told") == "Copied as values: `R` is not known there") << desk.headless.text("workbench.told");
        undo(desk);
        expect(eq(two(), before)) << "taken back to the byte";
    };

    test("item 3: a person and two agents at once — parallel properties, a held property refused with retry_after, each undo one's own") = [] {
        Desk desk;
        auto first = desk.agent_session("first");
        auto second = desk.agent_session("second");
        expect(desk.press("outline.outline/bounce.objects.ball"));
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"properties","beside":"preview","side":"right","id":"props"})").done);
        desk.headless.settle();
        // The person drags the ball's rotation across its field (synthesized input): the property is held meanwhile.
        const omui::Point grabbed = desk.grab("properties.props.rotation");
        const omui::Point dragged{grabbed.x + 20, grabbed.y};
        desk.drag_to({grabbed.x + 10, grabbed.y});
        desk.drag_to(dragged);
        // Meanwhile: another property of the same ball, and another object, go through at once.
        expect(say(first, R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#3366ff"})").done);
        expect(say(second, R"({"op":"document.set","node":"bounce/objects/star","property":"fill","value":"#ff00aa"})").done);
        // The held property: refused, with who holds it and when to try again.
        const Said held = say(second, R"({"op":"document.set","node":"bounce/objects/ball","property":"rotation","value":90})");
        expect(!held.done && held.code == "refused" && held.data.contains("retry_after") && held.data.contains("person:you")) << held.records;
        // The person lets go: their value written (20 px, five steps of 0.1), the property free.
        desk.release(dragged);
        expect(text_of(desk.project).contains(R"("rotation": 0.5)")) << text_of(desk.project);
        desk.now += 3;  // past a gesture's lease, whatever was left
        // Each undo is one's own: the second agent's star, then the first's ball fill; the person's rotation stays.
        expect(say(second, R"({"op":"undo"})").done);
        expect(!text_of(desk.project).contains("#ff00aa") && text_of(desk.project).contains("#3366ff")) << "the second's step alone taken back";
        expect(say(first, R"({"op":"undo"})").done);
        expect(!text_of(desk.project).contains("#3366ff") && text_of(desk.project).contains(R"("rotation": 0.5)")) << "the first's step alone taken back";
        // Where another changed the place since, the undo is refused with a way out.
        expect(say(first, R"({"op":"document.set","node":"bounce/objects/ball","property":"scale","value":2})").done);
        expect(desk.studio->ask(R"({"op":"document.set","node":"bounce/objects/ball","property":"scale","value":3})").done);
        const Said refused = say(first, R"({"op":"undo"})");
        expect(!refused.done && refused.code == "refused" && refused.records.contains("\"next\"")) << refused.records;
    };

    test("item 14: while a person drags, two agents over the endpoint are answered at every safe point; their latency") = [] {
        omui::agent::install();
        const auto endpoints = std::filesystem::temp_directory_path() / "mstudio-acceptance-endpoint";
        std::error_code ignored;
        std::filesystem::remove_all(endpoints, ignored);
        std::filesystem::create_directories(endpoints);
        Desk desk(endpoints);
        if (!desk.headless.endpoint()) return skip("local endpoints are not served here");
        expect(desk.press("outline.outline/bounce.objects.ball"));
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"properties","beside":"preview","side":"right","id":"props"})").done);
        desk.headless.settle();
        const omui::Point grabbed = desk.grab("properties.props.rotation");
        desk.drag_to({grabbed.x + 8, grabbed.y});
        // Two agents, each its own connection, each a request at a time: the ball's rotation the person holds
        // (refused, with when to try again), then the star's fill (applied).
        std::atomic<bool> stop = false;
        struct Kept {
            std::vector<double> seconds;
            std::size_t applied = 0, refused = 0, other = 0;
        };
        std::array<Kept, 2> kept;
        const auto agent_loop = [&](std::size_t which) {
            auto client = omui::agent::Client::connect("studio-acceptance", endpoints);
            if (!client) return;
            for (std::size_t asked = 0; !stop.load(); ++asked) {
                const std::string line = asked % 2 == 0
                    ? std::format(R"({{"op":"document.set","node":"bounce/objects/ball","property":"rotation","value":{},"actor":"agent:a{}"}})", asked, which)
                    : std::format(R"({{"op":"document.set","node":"bounce/objects/star","property":"fill","value":"#{:02x}2266","actor":"agent:a{}"}})", asked % 256, which);
                const auto request = omui::parse_json(line);
                if (!request) return;
                const auto began = std::chrono::steady_clock::now();
                const auto records = client->call(*request, std::chrono::seconds(5));
                kept[which].seconds.push_back(std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count());
                std::string said;
                for (const omui::Value& record : records) said += record.json();
                if (said.contains(R"("exitCode":0)")) ++kept[which].applied;
                else if (said.contains("retry_after")) ++kept[which].refused;
                else ++kept[which].other;
            }
        };
        std::jthread one(agent_loop, 0), two(agent_loop, 1);
        // The person drags for two seconds' frames at 120 a second, back and forth across the field: the property held.
        constexpr int frames = 240;
        std::vector<double> frame_seconds;
        auto next = std::chrono::steady_clock::now();
        for (int frame = 0; frame < frames; ++frame) {
            const auto began = std::chrono::steady_clock::now();
            desk.drag_to({grabbed.x + 8 + static_cast<float>(frame % 40), grabbed.y});
            frame_seconds.push_back(std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count());
            next += std::chrono::microseconds(8333);
            std::this_thread::sleep_until(next);
        }
        stop = true;
        // A last few frames answer what is still waiting.
        for (int frame = 0; frame < 8; ++frame) desk.headless.step();
        one.join();
        two.join();
        desk.release({grabbed.x + 8, grabbed.y});
        std::vector<double> all;
        for (const Kept& each : kept) all.append_range(each.seconds);
        std::ranges::sort(all);
        expect(fatal(all.size() > 100)) << all.size() << " requests answered";
        const double p50 = mlibs::stats::quantile(all, 0.5), p99 = mlibs::stats::quantile(all, 0.99);
        for (std::size_t which = 0; which < kept.size(); ++which) {
            expect(kept[which].seconds.size() >= frames / 4) << std::format("agent {} was answered {} times in {} frames", which, kept[which].seconds.size(), frames);
            expect(kept[which].applied > 0 && kept[which].refused > 0 && kept[which].other == 0)
                << std::format("agent {}: {} applied, {} refused with retry_after, {} else", which, kept[which].applied, kept[which].refused, kept[which].other);
        }
        metric("agent.latency.p50", p50, "s");
        metric("agent.latency.p99", p99, "s");
        metric("agent.requests", static_cast<double>(all.size()), "1");
        // The headless frame here is the reference renderer's, in a debug build: what bounds the latency in this run.
        std::ranges::sort(frame_seconds);
        metric("frame.p50", mlibs::stats::quantile(frame_seconds, 0.5), "s");
        metric("frame.p99", mlibs::stats::quantile(frame_seconds, 0.99), "s");
        std::println("item 14: {} requests from two agents in {} frames while the person dragged; latency p50 {:.2f} ms, p99 {:.2f} ms; the frame p50 {:.2f} ms, "
                     "p99 {:.2f} ms (headless, the CPU reference renderer)",
                     all.size(), frames, p50 * 1000, p99 * 1000, mlibs::stats::quantile(frame_seconds, 0.5) * 1000, mlibs::stats::quantile(frame_seconds, 0.99) * 1000);
    };

    test("the domain plugin disabled and enabled again while shown: the studio holds its subjects by its name, never the old ones") = [] {
        Desk desk;
        expect(desk.bounds("outline.outline/bounce").width > 0);
        expect(fatal(desk.studio->ask(R"({"op":"workbench.plugin.disable","name":"hanim.documents"})").done));
        desk.headless.settle();
        expect(desk.studio->domain().empty()) << "no domain while it is off: " << desk.studio->domain();
        expect(fatal(desk.studio->ask(R"({"op":"workbench.plugin.enable","name":"hanim.documents"})").done));
        desk.headless.settle();
        expect(desk.studio->domain() == "document") << desk.studio->domain();
        expect(desk.bounds("outline.outline/bounce").width > 0) << "its documents in the outline again";
        // The person's write reaches the documents made anew.
        expect(desk.studio->ask(R"({"op":"document.set","node":"bounce/objects/ball","property":"rotation","value":45})").done);
        made->documents.flush();
        expect(text_of(desk.project).contains(R"("rotation": 45)")) << text_of(desk.project);
    };

    test("item 4: the same requests replayed give the same text byte for byte and the same preview pixels") = [] {
        constexpr std::array<std::string_view, 4> requests{
            R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#22aa66"})",
            R"({"op":"document.set","node":"bounce/objects/star","property":"scale","value":0.6})",
            R"({"op":"document.set","node":"bounce/objects/ball","property":"rotation","value":15})",
            R"({"op":"document.set","node":"bounce/objects/box","property":"hidden","value":false})",
        };
        std::array<std::string, 2> texts;
        std::array<std::uint64_t, 2> hashes{};
        for (std::size_t run = 0; run < 2; ++run) {
            const auto project = fresh();
            hanim::studio::Documents documents(project);
            agent::SubjectSession session({&documents}, {.actor = {openas::Kind::agent, "replayer", {}}});
            for (const std::string_view request : requests) expect(say(session, request).done) << request;
            texts[run] = text_of(project);
            const auto picture = documents.preview({.at = "bounce", .time = 0.8, .format = std::string(agent::rgba8), .scale = 1});
            expect(fatal(picture.has_value()));
            hashes[run] = mlibs::hash::fnv1a(picture->bytes);
        }
        expect(texts[0] == texts[1]) << "the text, byte for byte";
        expect(hashes[0] == hashes[1]) << "the preview's pixels";
    };

    test("item 11: one write path — the panel and the command give the same text, the same fact and the same inverse") = [] {
        // The panel: the person sets the ball's scale in the properties editor.
        Desk panel;
        expect(panel.press("outline.outline/bounce.objects.ball"));
        expect(panel.studio->ask(R"({"op":"workbench.area.open","editor":"properties","beside":"preview","side":"right","id":"props"})").done);
        panel.headless.settle();
        expect(panel.headless.runtime().perform(panel.node("properties.props.scale"), "set_value", omui::Value{}.set("value", 1.5)));
        panel.headless.settle();
        // The command: the same operation by its name, as `mstudio`'s command line or an agent sends it.
        const auto project = fresh();
        hanim::studio::Documents documents(project);
        auto facts = std::make_shared<agent::Facts>();
        auto book = std::make_shared<agent::Changes>();
        agent::SubjectSession command({&documents}, {.actor = {openas::Kind::person, "you", {}}, .facts = facts, .changes = book, .command_line = true});
        expect(say(command, R"({"op":"document.set","node":"bounce/objects/ball","property":"scale","value":1.5})").done);
        expect(text_of(panel.project) == text_of(project)) << "the same text";
        const auto by_panel = panel.rule.facts->read({.limit = 256});
        const auto by_command = facts->read({.limit = 256});
        const auto written = [](const std::vector<agent::Fact>& kept) {
            return std::ranges::find_if(kept, [](const agent::Fact& fact) { return fact.operation == "document.set"; });
        };
        const auto one = written(by_panel), two = written(by_command);
        expect(fatal(one != by_panel.end() && two != by_command.end()));
        expect(one->subject == two->subject && one->effect == two->effect && one->outcome == two->outcome && one->request == two->request &&
               openas::format(one->actor) == openas::format(two->actor))
            << one->request << " / " << two->request;
        const auto panel_changes = panel.rule.changes->read({.since = 0, .subject = "document", .at = {}, .limit = 64});
        const auto command_changes = book->read({.since = 0, .subject = "document", .at = {}, .limit = 64});
        expect(fatal(!panel_changes.empty() && !command_changes.empty()));
        expect(panel_changes.back().undo == command_changes.back().undo && !command_changes.back().undo.empty()) << command_changes.back().undo;
    };

    test("ED1: a step's easing as a curve — a handle dragged is one write, held from agents while the hand is down, undone to the byte") = [] {
        Desk desk;
        auto other = desk.agent_session("other");
        const std::string original = text_of(desk.project);
        // The move of the ball after it lands (the sequence's third step, its first item): `in_out_cubic`.
        expect(desk.studio->ask(R"({"op":"select","subject":"document","at":["bounce/program/2/0"]})").done);
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"curves","beside":"preview","side":"right","id":"ease"})").done);
        desk.headless.settle();
        const omui::NodeId editor = desk.node("curves.ease.editor");
        expect(fatal(desk.headless.runtime().valid(editor))) << "the curve editor in the area";
        expect(desk.headless.runtime().get(editor, "curves").json().contains("in_out_cubic")) << desk.headless.runtime().get(editor, "curves").json();
        // A named easing made a Bézier fitted to it, so its controls can move: one write.
        expect(desk.headless.runtime().perform(editor, "to_bezier", omui::Value{}.set("curve", "ease").set("key", 0)));
        desk.headless.settle();
        const std::string fitted = text_of(desk.project);
        expect(fitted != original && fitted.contains("cubic-bezier(")) << fitted;
        // The person drags the first control: held meanwhile, written once when the hand lets go.
        const omui::Point control = desk.item("curves.ease.editor/ease.h0.1");
        expect(fatal(control.x >= 0)) << "the control drawn";
        const omui::Rect drawn = desk.bounds("curves.ease.editor");
        expect(control.x >= drawn.x && control.x <= drawn.x + drawn.width && control.y >= drawn.y && control.y <= drawn.y + drawn.height)
            << std::format("the control at {} {} within the editor {} {} {} {}", control.x, control.y, drawn.x, drawn.y, drawn.width, drawn.height);
        expect(desk.headless.runtime().hit_test(control) == desk.node("curves.ease.editor")) << "what is there: " << desk.headless.runtime().path(desk.headless.runtime().hit_test(control));
        desk.headless.step({omui::PointerEvent{.kind = omui::PointerKind::down, .position = control, .button = omui::MouseButton::left, .buttons = 1}});
        desk.drag_to({control.x + 12, control.y - 6});
        desk.drag_to({control.x + 24, control.y - 12});
        const Said held = say(other, R"({"op":"document.set","node":"bounce/program/2/0","property":"ease","value":"linear"})");
        expect(!held.done && held.code == "refused" && held.data.contains("retry_after")) << held.records;
        expect(text_of(desk.project) == fitted) << "nothing written while the hand is down";
        desk.release({control.x + 24, control.y - 12});
        const std::string dragged = text_of(desk.project);
        expect(dragged != fitted && dragged.contains("cubic-bezier(")) << dragged;
        // One gesture, one change: the conversion and the drag, two batches of the person's.
        std::set<std::int64_t> batches;
        for (const auto& change : desk.rule.changes->read({.since = 0, .subject = "document", .at = {}, .limit = 64})) batches.insert(static_cast<std::int64_t>(change.batch));
        expect(batches.size() == 2u) << batches.size();
        desk.now += 3;  // past a gesture's lease
        expect(desk.studio->ask(R"({"op":"undo"})").done);
        expect(text_of(desk.project) == fitted) << "the drag taken back to the byte";
        expect(desk.studio->ask(R"({"op":"undo"})").done);
        expect(text_of(desk.project) == original) << "and the conversion";
    };

    test("ED3: the ball moved by hand over the preview — snapped to the page's middle, one write, held from agents while the hand is down, undone to the byte") = [] {
        Desk desk;
        auto other = desk.agent_session("other");
        const std::string original = text_of(desk.project);
        // Where the ball is drawn at the preview's moment (0 s), as the domain's `space` says.
        auto agent = desk.agent_session("reader");
        const Said space = say(agent, R"({"op":"space","subject":"document","of":"bounce","time":0})");
        auto parsed = mlibs::json::Document::parse(space.data.empty() ? std::string_view("{}") : std::string_view(space.data), "space");
        expect(fatal(space.done && parsed.has_value())) << space.records;
        std::array<double, 4> ball{};
        for (const auto& box : parsed->root()["boxes"].items())
            if (box["address"].text() == "bounce/objects/ball")
                for (std::size_t index = 0; index < 4; ++index) ball[index] = box["box"][index].number().value_or(0);
        expect(fatal(ball[2] > 0)) << "the ball has a box: " << space.data;
        expect(parsed->root()["boxes"][0]["moves"].dump() == R"(["at/0","at/1"])") << "moved by its `at`";
        // The person drags it from its middle to two pixels off the page's middle: it meets the middle.
        const omui::Point from = desk.shown(ball[0] + ball[2] / 2, ball[1] + ball[3] / 2), middle = desk.shown(240, 160);
        desk.headless.step({omui::PointerEvent{.kind = omui::PointerKind::down, .position = from, .button = omui::MouseButton::left, .buttons = 1}});
        desk.drag_to({(from.x + middle.x) / 2, (from.y + middle.y) / 2});
        desk.drag_to({middle.x + 2, middle.y + 1});
        const Said held = say(other, R"({"op":"document.set","node":"bounce/objects/ball","property":"at","value":[100,100]})");
        expect(!held.done && held.code == "refused" && held.data.contains("retry_after")) << held.records;
        expect(text_of(desk.project) == original) << "nothing written while the hand is down";
        desk.release({middle.x + 2, middle.y + 1});
        expect(desk.workbench->selection(desk.studio->person()) == std::vector<std::string>{"bounce/objects/ball"}) << "the box pressed: its node selected";
        // Its `at` moved by what put the box's middle on the page's: (120, 70) + (240, 160) − the box's middle.
        const Said props = say(agent, R"({"op":"props","subject":"document","at":"bounce/objects/ball"})");
        auto at = mlibs::json::Document::parse(props.data.empty() ? std::string_view("{}") : std::string_view(props.data), "props");
        expect(fatal(at.has_value()));
        std::optional<mlibs::json::Node> found;
        for (const auto& property : at->root()["properties"].items())
            if (property["name"].text() == "at") found = property["value"];
        expect(fatal(found.has_value()));
        const auto value = *found;
        const double x = value[0].number().value_or(-1), y = value[1].number().value_or(-1);
        expect(std::abs(x - (120 + 240 - (ball[0] + ball[2] / 2))) < 1e-6 && std::abs(y - (70 + 160 - (ball[1] + ball[3] / 2))) < 1e-6) << value.dump();
        std::set<std::int64_t> batches;
        for (const auto& change : desk.rule.changes->read({.since = 0, .subject = "document", .at = {}, .limit = 64})) batches.insert(static_cast<std::int64_t>(change.batch));
        expect(eq(batches.size(), std::size_t{1})) << "one gesture, one change";
        expect(say(other, R"({"op":"document.set","node":"bounce/objects/ball","property":"rotation","value":15})").done) << "the hand let go: an agent writes again";
        expect(say(other, R"({"op":"undo"})").done);
        expect(desk.studio->ask(R"({"op":"undo"})").done);
        expect(text_of(desk.project) == original) << "the move taken back to the byte: " << text_of(desk.project);
    };

    test("ED7: the console — a request typed is answered and on record; its log is what `log` answers; a trace recorded and summed") = [] {
        Desk desk;
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"console","beside":"preview","side":"right","id":"con"})").done);
        desk.headless.settle();
        omui::Runtime& runtime = desk.headless.runtime();
        const omui::NodeId line = desk.node("console.con.line");
        expect(fatal(runtime.valid(line))) << "the request line";
        // A request as an agent sends it, then a bare operation's name, then one that fails: each answered in turn.
        for (const std::string_view request : {R"({"op":"document.set","node":"bounce/objects/ball","property":"rotation","value":20})", "subjects",
                                               R"({"op":"document.set","node":"bounce/objects/nothing","property":"rotation","value":1})"}) {
            expect(runtime.perform(line, "set_value", omui::Value{}.set("value", std::string(request))));
            // Enter in the line: sent.
            runtime.focus(line);
            desk.headless.step({omui::KeyEvent{omui::KeyKind::down, omui::Key::enter, {}, false}, omui::KeyEvent{omui::KeyKind::up, omui::Key::enter, {}, false}});
            desk.headless.settle();
        }
        const auto text = [&](std::string_view id) {
            const omui::NodeId found = desk.node(id);
            const omui::Value value = runtime.valid(found) ? runtime.get(found, "text") : omui::Value{};
            return value.type() == omui::Value::Type::text ? std::string(value.as_string()) : std::string();
        };
        expect(text_of(desk.project).contains(R"("rotation": 20)")) << "the first request ran, as the person";
        expect(text("console.con.answer.1").contains("\"subjects\"")) << text("console.con.answer.1");
        expect(text("console.con.answer.2").starts_with("not-found")) << "the failure said: " << text("console.con.answer.2");
        // Its log: the lines `log` answers, fact by fact, up to the last it shows.
        std::vector<std::string> shown;
        for (std::size_t index = 0; !text(std::format("console.con.log.{}", index)).empty(); ++index) shown.push_back(text(std::format("console.con.log.{}", index)));
        expect(fatal(!shown.empty())) << "the log shows facts";
        const std::vector<std::string> asked = editors::log_lines(*desk.studio, "", false, 50);
        expect(asked.size() >= shown.size() && std::equal(shown.begin(), shown.end(), asked.begin())) << shown.back() << " | " << asked.back();
        expect(std::ranges::any_of(shown, [](const std::string& one) { return one.contains("document.set") && one.contains("→ done"); })) << "the request on record";
        expect(std::ranges::any_of(shown, [](const std::string& one) { return one.contains("document.set") && !one.contains("→ done"); })) << "and the failure";
        // A trace: recorded while the window draws a few frames, then summed by span.
        expect(fatal(desk.press("console.con.trace")));
        for (int frame = 0; frame < 3; ++frame) desk.headless.step();
        expect(fatal(desk.press("console.con.trace")));
        expect(!text("console.con.trace.0").empty()) << "a span summed: " << text("console.con.trace.0");
    };

    test("ED10: the editors as a screen reader reads them — every control named, in English and in Chinese, the language switched live") = [] {
        Desk desk;
        for (const std::string_view open : {R"({"op":"workbench.area.open","editor":"properties","beside":"preview","side":"right","id":"props"})",
                                            R"({"op":"workbench.area.open","editor":"keys","beside":"props","side":"bottom","id":"keys"})",
                                            R"({"op":"workbench.area.open","editor":"console","beside":"preview","side":"bottom","id":"con"})",
                                            R"({"op":"workbench.area.open","editor":"participants","beside":"con","side":"right","id":"who"})"})
            expect(desk.studio->ask(open).done) << open;
        desk.headless.settle();
        omui::Runtime& runtime = desk.headless.runtime();
        const auto text = [&](std::string_view id) {
            const omui::NodeId found = desk.node(id);
            const omui::Value value = runtime.valid(found) ? runtime.get(found, "text") : omui::Value{};
            return value.type() == omui::Value::Type::text ? std::string(value.as_string()) : std::string();
        };
        // What a button that shows a figure alone is called.
        const auto called = [&](std::string_view id) {
            const omui::NodeId found = desk.node(id);
            const omui::Value value = runtime.valid(found) ? runtime.get(found, "label") : omui::Value{};
            return value.type() == omui::Value::Type::text ? std::string(value.as_string()) : std::string();
        };
        // Every node a reader can act on has a name, in each language.
        const auto unnamed = [&] {
            omui::accessibility::Mirror mirror(runtime);
            const auto read = mirror.refresh();
            std::vector<std::string> out;
            std::size_t acting = 0;
            using omui::accessibility::Action;
            // What a person acts on (pressed, focused, set, stepped), not what only scrolls into view.
            for (const auto& node : read.nodes)
                if (node.has(Action::click) || node.has(Action::focus) || node.has(Action::set_value) || node.has(Action::increment) || node.has(Action::expand)) {
                    ++acting;
                    if (node.label.empty()) {
                        std::string path;
                        for (const auto& each : desk.headless.tree().snapshot({}).nodes)
                            if (omui::accessibility::key_of(each.id) == node.key) path = each.id;
                        out.push_back(std::format("{} ({})", path, node.role));
                    }
                }
            expect(acting > 20) << "the window's controls: " << acting;
            return out;
        };
        const auto english = unnamed();
        std::string listed;
        for (const std::string& one : english) listed += one + "; ";
        expect(english.empty()) << "unnamed: " << listed;
        expect(eq(text("properties.props.empty"), std::string("Select a node (in the outline, or a pixel of the preview): its properties show here.")));
        expect(eq(called("workbench.stop"), std::string("Stop agents")));
        // Chinese, chosen while the window is open: the editors speak it at the next settle.
        omui::languages().request({*mlibs::i18n::Locale::parse("zh-Hans")});
        desk.headless.settle();
        expect(eq(text("properties.props.empty"), std::string("选择一个节点（在大纲中，或预览中的一个像素）：它的属性显示在这里。")));
        expect(eq(called("workbench.stop"), std::string("停止 Agent")));
        expect(eq(text("keys.keys.empty"), std::string("选择节点（在大纲、时间线或预览中）：它们带关键帧的属性显示在这里，每个一行。")));
        const auto chinese = unnamed();
        expect(chinese.empty()) << "unnamed: " << (chinese.empty() ? std::string() : chinese.front());
        omui::languages().request({*mlibs::i18n::Locale::parse("en")});
        desk.headless.settle();
        expect(eq(called("workbench.stop"), std::string("Stop agents"))) << "and back";
    };
}};
