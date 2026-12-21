// The second acceptance (the design 2026-12-20 §20 items 6, 7, 15) over the timeline designer, the plugin an agent wrote
// live (modules/plugins/animation): the designer drawn in the editors over hanim's `timeline` subject, headless —
// one drag of a clip's start is one edit (one `timeline.edit` in the kernel's book of changes) and the person's `undo`
// gives the timeline's file its bytes back (item 7); an agent edits the designer's view through the plugin's design and
// the next settle shows it, its undo putting the view's bytes back (item 6); the plugin's write beyond its author's
// level refused, saying so (item 15); and `mstudio plugin check` passes on it.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import meng.agent.control;
import mlibs.json;
import openas;
import omui.host.headless;
import mstudio.editors;
import mstudio.cli;
import hanim.timeline.tool;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace editors = mstudio::editors;

namespace {

// The designer in mstudio's package (`modules/plugins/animation` of it): the package is the repository's root in this
// tree and its `modules/` in the repository exported alone (system.repos.xdef.ts), where tools/ stays at the root.
std::filesystem::path plugin_source_of() {
    const std::filesystem::path repository = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path().parent_path();
    for (const std::filesystem::path& package : {repository, repository / "modules"})
        if (std::filesystem::exists(package / "modules" / "plugins" / "animation" / "animation.timeline.plugin.xdef.ts")) return package / "modules" / "plugins" / "animation";
    return repository / "modules" / "plugins" / "animation";
}
const std::filesystem::path plugin_source = plugin_source_of();

constexpr std::string_view promo = R"({"$format": "timeline@1", "timeline": {
  "rate": 30,
  "tracks": [
    {"name": "picture", "kind": "video", "clips": [
      {"name": "title", "source": "title.view.xdef.json", "at": "0f", "length": "2s", "properties": [
        {"name": "opacity", "keys": [["0f", 0], ["15f", 1, "out_cubic"], ["45f", 1]]}
      ]},
      {"name": "fight", "source": "fight", "at": "2s", "length": "90f", "properties": [{"name": "opacity", "keys": [["0f", 0], ["9f", 1]]}]}
    ]}
  ]
}})";

struct Reply {
    std::string data, code, text;
    bool done = false;
};

Reply ask(agent::Session& session, std::string_view line) {
    Reply out;
    session.request(line, [&](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const auto root = parsed->root();
        const auto kind = root["kind"].text().value_or("");
        if (kind == "data" && out.data.empty()) out.data = root["data"].dump();
        if (kind == "error") {
            out.code = root["code"].text().value_or("");
            out.text = root["text"].text().value_or("");
        }
        if (kind == "result") out.done = root["exitCode"].integer() == 0;
    });
    return out;
}

std::string read(const std::filesystem::path& file) { return mcpplibs::os::fs::read(file).value_or(""); }

// A project with the promo's timeline, and the designer copied beside it (its files, not its history).
struct Project {
    std::filesystem::path root, plugin, timeline;
    explicit Project(std::string_view name) {
        root = std::filesystem::temp_directory_path() / "mstudio-timeline-designer" / std::string(name);
        std::error_code error;
        std::filesystem::remove_all(root, error);
        std::filesystem::create_directories(root / "plugins", error);
        plugin = root / "plugins" / "animation";
        std::filesystem::create_directories(plugin, error);
        for (const auto& entry : std::filesystem::directory_iterator(plugin_source, error))
            if (!mcpplibs::os::fs::utf8(entry.path().filename()).starts_with('.'))
                std::filesystem::copy(entry.path(), plugin / entry.path().filename(), std::filesystem::copy_options::recursive, error);
        timeline = root / "promo.timeline.xdef.json";
        (void)mcpplibs::os::fs::write_atomic(timeline, promo);
    }
};

// hanim's documents as the designer requires them (`hanim.documents`): here the timelines alone, lent by the window.
struct Lent final : mstudio::Plugin {
    agent::Subject* subject = nullptr;
    std::vector<agent::Subject*> subjects() override { return {subject}; }
};
mstudio::Manifest documents_manifest() {
    mstudio::Manifest manifest;
    manifest.name = "hanim.documents";
    manifest.version = {0, 1, 0};
    manifest.role = mstudio::Role::domain;
    manifest.tier = mstudio::Tier::builtin;
    manifest.design = std::string(agent::design_protocol);
    manifest.effects = {"read", "reversible"};
    return manifest;
}

// The workbench's window over the project: hanim's timelines designed, the designer in an area showing `promo` at 1 s.
struct Window {
    std::vector<agent::Subject*> held;
    mstudio::PluginHost host{{.workbench_major = mstudio::workbench_major,
                              .request = [this](const mstudio::Manifest& plugin, std::string_view request) { return answered(plugin, request); },
                              .limits = {},
                              .told = {},
                              .author_cap = {}}};
    hanim::timeline::tool::Timelines timelines;
    std::unique_ptr<mstudio::Workbench> workbench;
    std::unique_ptr<mstudio::PluginDesign> design;
    std::unique_ptr<editors::Studio> studio;
    std::shared_ptr<meng::agent::control::Levels> levels = std::make_shared<meng::agent::control::Levels>();
    omui::Headless headless{[] {
        omui::HeadlessOptions options;
        options.size = {960, 720};
        return options;
    }()};

    // `designer`: the layout's one area is the designer showing `promo` (else an outline: nothing opens a timeline).
    explicit Window(const Project& project, bool designer = true) : timelines(project.root) {
        host.add_builtin(documents_manifest(), [this](const mstudio::Manifest&) {
            auto made = std::make_unique<Lent>();
            made->subject = &timelines;
            return made;
        });
        expect(fatal(host.enable("hanim.documents").has_value()));
        const auto name = host.discover_plugin(project.plugin);
        expect(fatal(name.has_value())) << (name ? "" : mstudio::to_text(name.error()));
        mstudio::Layout layout;
        mstudio::LayoutNode area;
        area.kind = mstudio::LayoutNode::Kind::area;
        area.area = designer ? mstudio::Area{.id = "designer", .editor = "animation-timeline", .of = "promo", .state = R"({"time":1})"}
                             : mstudio::Area{.id = "outline", .editor = "outline", .of = {}, .state = {}};
        layout.home = "designer";
        layout.windows.push_back({.id = "main", .title = "Meng Studio", .root = std::move(area)});
        workbench = std::make_unique<mstudio::Workbench>(std::move(layout), host);
        editors::add_editors(*workbench);
        (void)host.enable(*name);
        if (designer) expect(fatal(host.find(*name)->state == mstudio::PluginState::active)) << "an area that opens a timeline activates it once it is enabled";
        design = std::make_unique<mstudio::PluginDesign>(host, *name);
        held = {workbench.get()};
        std::ranges::copy(host.subjects(), std::back_inserter(held));  // the timelines among them, through the lent plugin
        studio = std::make_unique<editors::Studio>(*workbench, std::vector<agent::Subject*>{&timelines});
        editors::attach(*studio, headless.runtime());
        headless.mount("main", editors::window(*studio));
        headless.settle();
    }
    ~Window() { editors::detach(*studio, headless.runtime()); }

    std::string answered(const mstudio::Manifest& plugin, std::string_view request) {
        const auto author = plugin.author.empty() ? std::nullopt : openas::parse(plugin.author);
        agent::SubjectSession session(held, {.actor = author.value_or(openas::Actor{openas::Kind::program, plugin.name, {}})});
        const Reply reply = ask(session, request);
        if (!reply.code.empty()) return std::format(R"({{"error":{{"code":{},"text":{}}}}})", agent::json_text(reply.code), agent::json_text(reply.text));
        return std::format(R"({{"data":{}}})", reply.data.empty() ? std::string("null") : reply.data);
    }
    omui::NodeId node(std::string_view tail) {
        omui::Runtime& runtime = headless.runtime();
        std::vector<omui::NodeId> stack{runtime.root()};
        while (!stack.empty()) {
            const omui::NodeId at = stack.back();
            stack.pop_back();
            if (runtime.path(at).ends_with(tail)) return at;
            std::ranges::copy(runtime.children(at), std::back_inserter(stack));
        }
        return {};
    }
    // The middle of an item a component draws (a key): a node of the semantic tree, not of the runtime.
    omui::Point item(std::string_view id) {
        for (const auto& each : headless.tree().snapshot({}).nodes)
            if (each.id.ends_with(std::format("/{}", id)) && each.bounds) return {each.bounds->x + each.bounds->width / 2, each.bounds->y + each.bounds->height / 2};
        return {-1, -1};
    }
    // A click at a node's middle.
    bool press(std::string_view tail) {
        const omui::NodeId found = node(tail);
        if (!headless.runtime().valid(found)) return false;
        const omui::Rect box = headless.runtime().drawn_bounds(found);
        headless.click({box.x + box.width / 2, box.y + box.height / 2});
        headless.settle();
        return true;
    }
    void step(omui::PointerKind kind, omui::Point at) {
        headless.step({omui::PointerEvent{.kind = kind, .position = at, .button = omui::MouseButton::left, .buttons = kind == omui::PointerKind::up ? 0u : 1u}});
    }
    // A press at one point, moved to another in four steps, let go there.
    void stroke(omui::Point from, omui::Point to) {
        step(omui::PointerKind::down, from);
        for (int part = 1; part <= 4; ++part) step(omui::PointerKind::move, {from.x + (to.x - from.x) * part / 4, from.y + (to.y - from.y) * part / 4});
        step(omui::PointerKind::up, to);
        headless.settle();
    }
    std::string text(std::string_view tail) {
        const omui::NodeId found = node(tail);
        if (!headless.runtime().valid(found)) return "(none)";
        const omui::Value value = headless.runtime().get(found, "text");
        return value.type() == omui::Value::Type::text ? std::string(value.as_string()) : std::string("(not text)");
    }
    double number(std::string_view tail) {
        const omui::NodeId found = node(tail);
        if (!headless.runtime().valid(found)) return -1;
        const omui::Value value = headless.runtime().get(found, "value");
        return value.is_number() ? value.as_double() : -1;
    }
    // A person's drag across a node: down at its middle, moved `pixels` to the right in steps, up.
    bool drag(std::string_view tail, float pixels) {
        const omui::NodeId found = node(tail);
        if (!headless.runtime().valid(found)) return false;
        const omui::Rect box = headless.runtime().drawn_bounds(found);
        const omui::Point at{box.x + box.width / 2, box.y + box.height / 2};
        headless.step({omui::PointerEvent{.kind = omui::PointerKind::down, .position = at, .button = omui::MouseButton::left, .buttons = 1}});
        for (float moved = 4; moved <= pixels; moved += 4)
            headless.step({omui::PointerEvent{.kind = omui::PointerKind::move, .position = {at.x + moved, at.y}, .buttons = 1}});
        headless.step({omui::PointerEvent{.kind = omui::PointerKind::up, .position = {at.x + pixels, at.y}, .button = omui::MouseButton::left}});
        headless.settle();
        return true;
    }
};

// The kernel's changes of a subject, as the person's session reads them: each batch's operation, once.
std::vector<std::string> batches(editors::Studio& studio, std::string_view subject) {
    const auto read = studio.ask(std::format(R"({{"op":"changes","subject":{},"since":0}})", agent::json_text(subject)));
    std::vector<std::string> out;
    std::set<std::int64_t> seen;
    if (auto parsed = mlibs::json::Document::parse(read.data.empty() ? std::string_view("{}") : std::string_view(read.data), "changes"))
        for (const auto& change : parsed->root()["changes"].items())
            if (seen.insert(change["batch"].integer().value_or(-1)).second) out.push_back(change["fact"].dump());
    return out;
}

}  // namespace

static UTest cases{"mstudio.timeline_designer", [] {
    "item 7: one drag of a clip's start is one timeline.edit; the person's undo gives the file its bytes back"_test = [] {
        const Project project("drag");
        Window window(project);
        expect(window.text("timeline.title") == "promo at 1 s") << window.text("timeline.title") << " — " << window.text("area.designer.missing");
        expect(window.number("clip1/at") == 2.0 && window.text("clip0/playing") == "playing" && window.text("clip1/playing").empty())
            << window.number("clip1/at") << " " << window.text("clip0/playing");
        const std::string before = read(project.timeline);
        expect(fatal(window.drag("clip1/at", 24)));
        const std::string after = read(project.timeline);
        expect(after != before) << "the drag wrote the timeline";
        expect(window.number("clip1/at") > 2.0) << "the row shows where the clip starts now: " << window.number("clip1/at");
        const auto made = batches(*window.studio, "timeline");
        expect(made.size() == 1) << "one drag, one edit: " << made.size();
        const auto facts = window.studio->ask(R"({"op":"log","subject":"timeline"})");
        expect(facts.data.contains(R"("operation":"timeline.edit")") && facts.data.contains(R"("by":{"kind":"person")")) << facts.data;
        const auto undone = window.studio->ask(R"({"op":"undo"})");
        expect(undone.done) << undone.text;
        expect(read(project.timeline) == before) << "its bytes back";
        window.headless.settle();
        expect(window.number("clip1/at") == 2.0) << window.number("clip1/at");
    };

    "item 6: an agent edits the designer's view through its design; the next settle shows it; undo puts the bytes back"_test = [] {
        const Project project("view");
        Window window(project);
        agent::SubjectSession helper({window.design.get()}, {.actor = {openas::Kind::agent, "claude", {}}});
        const auto file = project.plugin / "ui" / "animation-timeline.view.xdef.ts";
        const std::string before = read(file);
        std::string after = before;
        after.replace(after.find("'{} at {} s'"), 12, "'{} · {} s'");
        const Reply props = ask(helper, R"({"op":"props","subject":"plugin","at":"ui/animation-timeline.view.xdef.ts"})");
        auto parsed = mlibs::json::Document::parse(props.data, "props");
        expect(fatal(props.done && parsed.has_value())) << props.text;
        std::string request = parsed->root()["properties"][0]["write"].dump();
        request.replace(request.find(R"({"$value":{}})"), 13, agent::json_text(after));
        expect(fatal(ask(helper, request).done));
        window.headless.settle();
        expect(window.text("timeline.title") == "promo · 1 s") << window.text("timeline.title");
        expect(ask(helper, R"({"op":"undo"})").done);
        expect(read(file) == before);
        window.headless.settle();
        expect(window.text("timeline.title") == "promo at 1 s") << window.text("timeline.title");
    };

    "item 15: the designer's write beyond its author's level is refused, saying so; within it, it runs"_test = [] {
        const Project project("author");
        Window window(project);
        window.workbench->govern({.levels = window.levels});
        const std::string author = window.host.find("animation.timeline")->author();
        expect(author.starts_with("agent:")) << author;
        window.levels->agents[author] = meng::agent::control::Level::observe;
        const auto refused = window.studio->ask(R"({"op":"animation.timeline.snap","frames":5})");
        expect(refused.code == "refused" && refused.text.contains(author) && refused.text.contains("up to read")) << refused.text;
        expect(window.studio->ask(R"({"op":"animation.timeline.clips","of":"promo","time":1})").done) << "its reading runs";
        window.levels->agents[author] = meng::agent::control::Level::edit;
        expect(window.studio->ask(R"({"op":"animation.timeline.snap","frames":5})").done) << "raised by a person: it runs";
    };

    "an agent's operation wakes the designer where nothing opens a timeline; the window serves it to its agents from then on"_test = [] {
        const Project project("wake");
        Window window(project, false);
        const auto served = [&] {
            return std::ranges::any_of(window.headless.runtime().subjects(), [](const agent::Subject* subject) { return subject->name() == "animation.timeline"; });
        };
        expect(window.host.find("animation.timeline")->state == mstudio::PluginState::enabled) << "nothing opens a timeline here";
        expect(!served());
        auto& books = window.headless.runtime().kernel_books();
        expect(fatal(static_cast<bool>(books.wake))) << "the window gives its agents' sessions what wakes a plugin";
        const auto brought = books.wake("animation.timeline.clips");
        expect(brought.size() == 1u && brought.front()->name() == "animation.timeline");
        expect(window.host.find("animation.timeline")->state == mstudio::PluginState::active);
        expect(served()) << "its subject is the window's agents' from now on";
        expect(books.wake("nothing.here.at.all").empty()) << "an operation no plugin declares brings nothing";
    };

    "DS1: every clip's keys on the dope sheet, a box across both clips and one drag one batch; the chosen clip's curve, a key's value dragged one write; each undone to the byte"_test = [] {
        const Project project("keys");
        Window window(project);
        const std::string before = read(project.timeline);
        // The title's keys at 0.5 s and 1.5 s, a second apart; the fight's first at 2 s.
        const omui::Point half = window.item("keys/promo_0_0_opacity.k1"), late = window.item("keys/promo_0_0_opacity.k2"), fight = window.item("keys/promo_0_1_opacity.k0");
        expect(fatal(half.x > 0 && late.x > half.x && fight.y > half.y)) << "the dope sheet's keys drawn";
        const float second = late.x - half.x;
        const auto x_at = [&](double seconds) { return half.x + static_cast<float>((seconds - 0.5) * second); };
        // A box from 0.25 s to 2.15 s over both rows: three keys; then one drag of one of them a fifth of a second on.
        window.stroke({x_at(0.25), half.y - 9}, {x_at(2.15), fight.y + 9});
        window.stroke(half, {half.x + second * 0.2f, half.y});
        expect(read(project.timeline) != before) << "the drag wrote the timeline";
        const auto made = batches(*window.studio, "timeline");
        expect(made.size() == 1) << "two clips' keys, one drag: one batch, not " << made.size();
        expect(window.studio->ask(R"({"op":"undo"})").done);
        expect(read(project.timeline) == before) << "its bytes back";
        window.headless.settle();
        // The title chosen: its opacity a curve of value over its time. Its second key's value dragged down is one write.
        expect(fatal(window.press("clip0/label"))) << "the title's name pressed";
        const std::size_t made_before = batches(*window.studio, "timeline").size();
        const omui::Point key = window.item("curves/promo_0_0_opacity.k1");
        expect(fatal(key.x > 0)) << "the curve's key drawn: " << window.text("curves.title");
        window.stroke(key, {key.x, key.y + 40});
        const std::string curved = read(project.timeline);
        expect(curved != before) << "the drag wrote the title's keys";
        expect(eq(batches(*window.studio, "timeline").size(), made_before + 1)) << "one more batch";
        expect(window.studio->ask(R"({"op":"undo"})").done);
        expect(read(project.timeline) == before) << "its bytes back";
    };

    "mstudio plugin check passes on the designer as it is in the repository"_test = [] {
        std::ostringstream out, err;
        const int code = mstudio::cli::run(std::vector<std::string>{"mstudio", "plugin", "check", mcpplibs::os::fs::utf8(plugin_source)}, out, err);
        expect(eq(code, 0) && out.str().contains(R"("failed":0)")) << out.str() << err.str();
    };
}};
