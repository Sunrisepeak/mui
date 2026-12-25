// The generic editors and the window, headless over the suite's poster (a designed subject): the layout drawn as
// areas; the outline lists the poster's nodes and pressing one selects it, as the request an agent sends; pressing a
// pixel of the preview selects the shape that drew it; an agent's change on another session shows in the preview's
// pixels; a tab chosen is `workbench.area.show`; and each of these is on the person's record.
import std;
import mstudio.editors;
import omui.core;
import omui.host.headless;
import meng.agent;
import meng.agent.cts;
import meng.agent.control;
import mlibs.hash;
import mlibs.json;
import mlibs.testing;
import mlibs.trace;
import mlibs.image;
import mcpplibs.os;
import mlibs.crypto;
import mstudio.assets;
import omui.agent;
import omui.ui.base;
import omui.ui.palette;
import openas;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace editors = mstudio::editors;

namespace {

// What governs a workbench's agents, as an application makes it: they may edit, and every session shares its books.
mstudio::Governance governed() {
    return {.access = std::make_shared<meng::agent::control::Access>(meng::agent::control::policy_of(meng::agent::control::Level::edit, std::vector<std::string>{})),
            .levels = std::make_shared<meng::agent::control::Levels>(),
            .approvals = std::make_shared<agent::Approvals>(),
            .claims = std::make_shared<agent::Claims>(),
            .facts = std::make_shared<agent::Facts>(),
            .changes = std::make_shared<agent::Changes>(),
            .annotations = std::make_shared<agent::Annotations>(),
            .clock = [] { return 0.0; }};
}

// The pictures these cases keep (made once: asked again, a scratch directory starts empty).
const std::filesystem::path& pictures() {
    static const std::filesystem::path directory = mlibs::testing::scratch_dir("mstudio-editors");
    return directory;
}

// A second designed subject beside the poster: cards, each with its lines, drawn as a sheet of one colour a card.
struct Cards final : agent::DesignSubject {
    std::vector<std::pair<std::string, std::vector<std::string>>> cards{{"menu", {"tea", "bread"}}, {"list", {"milk"}}};

    std::string_view name() const noexcept override { return "card"; }
    std::string_view interface_name() const noexcept override { return "card@1"; }
    agent::Capabilities capabilities() const noexcept override { return {.observation = true}; }
    std::span<const agent::control::CatalogEntry> operations() const noexcept override { return {}; }
    std::uint64_t state_hash() const override {
        std::string all;
        for (const auto& [card, lines] : cards) {
            all += card + ":";
            for (const std::string& line : lines) all += line + ",";
        }
        return mlibs::hash::fnv1a(all);
    }
    void operate(std::string_view, const agent::Request&, agent::Answer& answer) override { answer.result(); }
    agent::Facets facets() const noexcept override { return {.structure = true, .properties = true, .preview = true}; }
    std::expected<std::vector<agent::DesignNode>, std::string> children(std::string_view at) override {
        std::vector<agent::DesignNode> out;
        for (const auto& [card, lines] : cards) {
            if (at.empty()) out.push_back({.address = card, .kind = "card", .label = card, .children = lines.size()});
            for (const std::string& line : lines)
                if (at == card) out.push_back({.address = std::format("{}/{}", card, line), .kind = "text", .label = line, .children = 0});
        }
        return out;
    }
    std::expected<std::vector<agent::DesignProperty>, std::string> properties(std::string_view at) override {
        return std::vector<agent::DesignProperty>{{.name = "said", .type = agent::ValueType::text, .value = agent::json_text(at)}};
    }
    std::expected<agent::Picture, std::string> preview(const agent::PreviewAsk& ask) override {
        const auto card = std::ranges::find(cards, ask.at, [](const auto& one) { return one.first; });
        if (card == cards.end()) return std::unexpected(std::format("no card `{}`", ask.at));
        std::string bytes(160 * 96 * 4, '\0');
        for (std::size_t at = 0; at < bytes.size(); at += 4) bytes[at + (card == cards.begin() ? 0 : 2)] = '\xff', bytes[at + 3] = '\xff';
        return agent::Picture{.format = std::string(agent::rgba8), .width = 160, .height = 96, .bytes = std::move(bytes)};
    }
};

// A subject whose sources are nodes too, their text written whole, as a project's code is: a module that says `bad` is
// refused.
struct Modules final : agent::DesignSubject, agent::Sources {
    std::map<std::string, std::string> all{{"src/one.ts", "const a = 1;\nconst b = 2;\nconst c = 3;\n"}};
    bool slow = false;  // answers only when `answer` is called, as one does that has another program do the work
    std::optional<std::pair<agent::Answer, std::string>> owed;
    void answer() {
        auto [reply, now] = std::move(*std::exchange(owed, std::nullopt));
        if (now.contains("bad")) return reply.fail("invalid-argument", "src/one.ts:2: `bad` is no name");
        all["src/one.ts"] = now;
        reply.data("{}");
        reply.result();
    }

    std::string_view name() const noexcept override { return "modules"; }
    std::string_view interface_name() const noexcept override { return "modules@1"; }
    agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const agent::control::CatalogEntry> operations() const noexcept override {
        static constexpr std::array<agent::control::Parameter, 2> parameters{{{"file", "string", "the module", false}, {"now", "string", "its text", false}}};
        static constexpr std::array<agent::control::CatalogEntry, 1> entries{
            {{{"modules.write", openas::Effect::reversible, false}, "Write a module", parameters, "json", agent::control::Cost::instant, "the answer's undo", false, false, false}}};
        return entries;
    }
    std::string state() override { return std::format("{:016x}", state_hash()); }
    std::uint64_t state_hash() const override {
        std::string whole;
        for (const auto& [file, text] : all) whole += file + "\n" + text;
        return mlibs::hash::fnv1a(whole);
    }
    void operate(std::string_view, const agent::Request& request, agent::Answer& answer) override {
        const std::string file(request["file"].text().value_or("")), now(request["now"].text().value_or(""));
        if (slow) return void(owed.emplace(answer.later(), now));
        if (now.contains("bad")) return answer.fail("invalid-argument", file + ":2: `bad` is no name");
        const std::string was = std::exchange(all[file], now);
        answer.changed(file, "text", "set", agent::json_text(now));
        answer.undo(std::format(R"({{"op":"modules.write","file":{},"now":{}}})", agent::json_text(file), agent::json_text(was)));
        answer.data("{}");
    }
    agent::Facets facets() const noexcept override { return {.sources = true, .operations = true, .structure = true, .properties = true}; }
    agent::Sources* sources() noexcept override { return this; }
    std::expected<std::vector<agent::DesignNode>, std::string> children(std::string_view at) override {
        std::vector<agent::DesignNode> out;
        for (const auto& [file, text] : all)
            if (at.empty()) out.push_back({.address = file, .kind = "module", .label = file, .children = 0});
        return out;
    }
    std::expected<std::vector<agent::DesignProperty>, std::string> properties(std::string_view at) override {
        const auto found = all.find(std::string(at));
        if (found == all.end()) return std::unexpected(std::format("no node `{}`", at));
        return std::vector<agent::DesignProperty>{{.name = "text", .type = agent::ValueType::text, .value = agent::json_text(found->second),
                                                   .write = std::format(R"({{"op":"modules.write","file":{},"now":{{"$value":{{}}}}}})", agent::json_text(at))}};
    }
    std::map<std::string, std::string> texts() override { return all; }
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason) override { return all = texts, std::string("{}"); }
};

struct Desk {
    mstudio::PluginHost plugins;
    agent::cts::Poster poster;
    agent::Subject* domain = &poster;
    // The poster is one picture: its preview names no document ("").
    mstudio::Workbench workbench{editors::first_layout({}), plugins};
    std::unique_ptr<editors::Studio> studio;
    omui::Headless headless{[] {
        omui::HeadlessOptions options;
        options.size = {800, 480};
        return options;
    }()};
    // The poster's editors, or another designed domain's; one beside it.
    explicit Desk(agent::Subject* other = nullptr, agent::Subject* beside = nullptr) {
        if (other) domain = other;
        editors::add_editors(workbench);
        std::vector<agent::Subject*> domains{domain};
        if (beside) domains.push_back(beside);
        studio = std::make_unique<editors::Studio>(workbench, std::move(domains));
        headless.mount("main", editors::window(*studio));
        headless.settle();
    }
    // What is in the window, by its id: a node, or a row of the outline (`outline.outline/sky`).
    omui::NodeId node(std::string_view id) { return headless.find(id); }
    omui::Rect bounds(std::string_view id) { return headless.bounds(id); }
    // A press at the middle of a node, as a person's.
    bool press(std::string_view id) { return headless.click(id) && headless.settle() > 0; }
    void govern(const mstudio::Governance& rule) {
        workbench.govern(rule);
        studio->share(rule);
    }
    // An area's state, as the layout keeps it.
    std::string state(std::string_view id) {
        for (const mstudio::Area* area : mstudio::areas_of(workbench.layout()))
            if (area->id == id) return area->state;
        return {};
    }
    // A person's drag from the middle of a node by (dx, dy), in steps, then let go.
    bool drag(std::string_view id, float dx, float dy) {
        const omui::Rect box = bounds(id);
        if (box.width <= 0 || box.height <= 0) return false;
        const omui::Point at{box.x + box.width / 2, box.y + box.height / 2};
        headless.step({omui::PointerEvent{.kind = omui::PointerKind::down, .position = at, .button = omui::MouseButton::left, .buttons = 1}});
        for (int step = 1; step <= 4; ++step)
            headless.step({omui::PointerEvent{.kind = omui::PointerKind::move, .position = {at.x + dx * step / 4, at.y + dy * step / 4}, .buttons = 1}});
        headless.step({omui::PointerEvent{.kind = omui::PointerKind::up, .position = {at.x + dx, at.y + dy}, .button = omui::MouseButton::left}});
        headless.settle();
        return true;
    }
    // Where the preview draws the poster (160 × 96, fitted and centred in its node's content).
    omui::Rect picture() {
        const omui::Rect box = bounds("preview.preview");
        const float fit = std::min((box.width - 24) / 160.0f, (box.height - 24) / 96.0f);
        return {box.x + (box.width - 160 * fit) / 2, box.y + (box.height - 96 * fit) / 2, 160 * fit, 96 * fit};
    }
    // The window's pixel at a point of the poster's own pixels.
    std::array<std::uint8_t, 4> pixel(double x, double y) {
        const omui::Rect place = picture();
        const auto& surface = headless.pixels();
        const int column = static_cast<int>(place.x + (x + 0.5) * place.width / 160), row = static_cast<int>(place.y + (y + 0.5) * place.height / 96);
        const auto& colour = surface.row(row)[column];
        return {colour.r, colour.g, colour.b, colour.a};
    }
};

}  // namespace

static UTest cases{"mstudio.editors", [] {
    test("the layout is drawn: the outline beside the preview, each under its title") = [] {
        Desk desk;
        const omui::Rect outline = desk.bounds("area.outline"), preview = desk.bounds("area.preview");
        expect(outline.width > 0 && preview.width > 0) << "both areas are in the window";
        expect(outline.x < preview.x && preview.width > outline.width * 2) << "the split's shares are 1 and 3";
        expect(desk.bounds("area.outline.editor").width > 0 && desk.bounds("area.preview.editor").width > 0) << "which editor, at its head";
        expect(desk.headless.save_png(pictures() / "window.png").has_value());
    };

    test("every panel as wide as it is opened: nothing in it lies past its edge, where no one could press it") = [] {
        Desk desk;
        desk.govern(governed());
        desk.headless.runtime().resize({1280, 800}, 1);
        desk.headless.settle();
        for (const mstudio::EditorType& editor : desk.workbench.editors()) {
            if (editor.share >= 0.5) continue;
            const std::string side = editor.share < 0.3 ? "right" : "bottom";
            expect(fatal(desk.studio->ask(std::format(R"({{"op":"workbench.area.open","editor":"{}","side":"{}","beside":"preview","id":"held"}})", editor.id, side)).done)) << editor.id;
            desk.headless.settle();
            expect(desk.bounds("area.held").width > 0) << editor.id;
            for (const omui::LookProblem& problem : desk.headless.runtime().look_problems())
                expect(problem.kind != "outside") << editor.id << problem.node << problem.fact;
            expect(fatal(desk.studio->ask(R"({"op":"workbench.area.close","area":"held"})").done));
            desk.headless.settle();
        }
    };

    test("an area's head: over the whole window and back, split, another editor in its place, closed; each the request an agent sends") = [] {
        Desk desk;
        const auto areas = [&] {
            std::vector<std::string> out;
            for (const mstudio::Area* area : mstudio::areas_of(desk.workbench.layout())) out.push_back(area->id + ":" + area->editor);
            return out;
        };
        using Areas = std::vector<std::string>;
        const float beside = desk.bounds("area.preview").width;
        expect(desk.press("area.preview.maximize"));
        expect(desk.bounds("area.outline").width == 0 && desk.bounds("area.preview").width > beside + 100) << desk.bounds("area.preview").width;
        expect(desk.press("area.preview.maximize"));
        expect(desk.bounds("area.outline").width > 0 && std::abs(desk.bounds("area.preview").width - beside) < 1) << "back among the others";
        expect(desk.press("area.outline.more"));
        expect(desk.press("area.outline.more.split_down"));
        expect(areas() == Areas{"outline:outline", "outline-2:outline", "preview:preview"}) << areas()[1];
        expect(desk.press("area.outline-2.editor"));
        expect(desk.press("area.outline-2.choice.history"));
        expect(areas() == Areas{"outline:outline", "outline-2:history", "preview:preview"});
        expect(desk.bounds("area.outline-2.choice.history").width == 0) << "the choice made, it is closed";
        expect(desk.press("area.outline-2.more") && desk.press("area.outline-2.more.close"));
        expect(areas() == Areas{"outline:outline", "preview:preview"});
        std::string answered;
        desk.studio->session().request(R"({"op":"log","subject":"workbench"})", [&](std::string_view record) {
            if (record.contains("\"kind\":\"data\"")) answered = record;
        });
        for (const std::string_view operation : {"workbench.area.maximize", "workbench.area.open", "workbench.area.switch", "workbench.area.close"}) expect(answered.contains(operation)) << operation;
    };

    test("a divider dragged by hand is one request when it is let go; the area it does not touch stays as large as it was") = [] {
        Desk desk;
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"properties","beside":"preview","side":"right","id":"props"})").done);
        desk.headless.settle();
        const float outline = desk.bounds("area.outline").width, preview = desk.bounds("area.preview").width, props = desk.bounds("area.props").width;
        expect(desk.drag("split.outline.preview/handle", 60, 0));
        expect(std::abs(desk.bounds("area.outline").width - outline - 60) < 2 && std::abs(desk.bounds("area.preview").width - preview + 60) < 2) << desk.bounds("area.outline").width << outline;
        expect(std::abs(desk.bounds("area.props").width - props) < 1.5f) << desk.bounds("area.props").width << props;
        std::string answered;
        desk.studio->session().request(R"({"op":"log","subject":"workbench"})", [&](std::string_view record) {
            if (record.contains("\"kind\":\"data\"")) answered = record;
        });
        std::size_t asked = 0;
        for (std::size_t at = answered.find("workbench.area.resize\""); at != std::string::npos; at = answered.find("workbench.area.resize\"", at + 1)) ++asked;
        expect(asked >= 1 && asked <= 2) << "one request on record, not one a step" << asked;
        expect(desk.studio->ask(R"({"op":"workbench.layout.reset"})").done);
    };

    test("the window's keys: a command found in the palette; the person's last change taken back and done again; an area over the whole window") = [] {
        Desk desk;
        desk.govern(governed());
        const auto& commands = omui::palette::command_set(desk.studio->command_set());
        for (const std::string_view id : {"poster.set", "workbench.area.open", "workbench.plugin.enable", "window.undo"}) expect(commands.find(id) != nullptr) << id << "every operation is a command here";
        expect(!desk.studio->finding.peek());
        desk.headless.key(omui::Key::k, omui::Modifiers{omui::Modifier::ctrl});
        desk.headless.settle();
        expect(desk.studio->finding.peek() && desk.bounds("workbench.commands").width > 200);
        expect(desk.headless.save_png(pictures() / "commands.png").has_value());
        desk.headless.key(omui::Key::escape);
        desk.headless.settle();
        expect(!desk.studio->finding.peek());
        const auto x = [&] {
            const auto reply = desk.studio->ask(R"({"op":"props","subject":"poster","at":"sky/sun","names":["x"]})");
            const auto read = mlibs::json::Document::parse(reply.data, "props");
            return read ? read->root()["properties"][0]["value"].number().value_or(-1) : -1;
        };
        const double before = x();
        expect(desk.studio->ask(R"({"op":"poster.set","at":"sky/sun","property":"x","value":41})").done && x() == 41);
        desk.headless.key(omui::Key::z, omui::Modifiers{omui::Modifier::ctrl});
        desk.headless.settle();
        expect(eq(x(), before)) << "taken back";
        desk.headless.key(omui::Key::z, omui::Modifiers(omui::Modifier::ctrl) | omui::Modifier::shift);
        desk.headless.settle();
        expect(eq(x(), 41.0)) << "done again";
        // The area under the pointer is the one in front.
        expect(desk.press("outline.outline/sky"));
        desk.headless.key(omui::Key::space, omui::Modifiers{omui::Modifier::shift});
        desk.headless.settle();
        expect(desk.workbench.layout().windows.front().maximized == "outline") << desk.workbench.layout().windows.front().maximized;
    };

    test("a command an agent runs is asked as the agent, never as the person, and the window's own commands are the person's") = [] {
        Desk desk;
        desk.govern(governed());
        const auto& commands = omui::palette::command_set(desk.studio->command_set());
        const omui::Actor ada{"agent", "ada", {}};
        const auto* undo = commands.find("window.undo");
        const auto* set = commands.find("poster.set");
        expect(undo != nullptr && set != nullptr);
        if (!undo || !set) return;
        const auto refused = commands.run(*undo, {}, {}, ada);
        expect(!refused.ok && refused.text.contains("person")) << refused.text;
        omui::Value args;
        args.set("at", "sky/sun").set("property", "x").set("value", 41);
        const auto made = commands.run(*set, args, {}, ada);
        expect(made.ok) << made.text;
        std::string log;
        desk.studio->session().request(R"({"op":"log","subject":"poster"})", [&](std::string_view record) {
            if (record.contains("\"kind\":\"data\"")) log = record;
        });
        expect(log.contains(R"("by":{"kind":"agent","name":"ada"})")) << log;
    };

    test("the window looks as the person says: dense and neutral, light or dark; a theme it has is not put again") = [] {
        Desk desk;
        omui::Runtime& runtime = desk.headless.runtime();
        editors::attach(*desk.studio, runtime);
        expect(runtime.theme().density == 0.8f && !runtime.theme().dark && runtime.theme().name == "neutral+compact") << runtime.theme().name;
        expect(desk.studio->ask(R"({"op":"workbench.settings.set","name":"window.appearance","value":"dark"})").done);
        desk.studio->refresh();
        expect(runtime.theme().dark && runtime.theme().density == 0.8f) << runtime.theme().name;
        desk.headless.settle();
        expect(desk.headless.save_png(pictures() / "window-dark.png").has_value());
        expect(!desk.studio->ask(R"({"op":"workbench.settings.set","name":"window.appearance","value":"pink"})").done);
        editors::detach(*desk.studio, runtime);
    };

    test("a request still under way as the window ends asks the time: the last moment the window had") = [] {
        Desk desk;
        std::function<double()> clock;
        {
            omui::Headless window;
            editors::attach(*desk.studio, window.runtime());
            clock = desk.studio->workbench().governance().clock;
            window.advance(omui::seconds(1.5));
            expect(clock() >= 1.5 && clock() == window.runtime().now().count()) << clock();
            editors::detach(*desk.studio, window.runtime());
        }
        expect(clock() >= 1.5) << clock();
    };

    test("the outline opens and closes a node and keeps it with its area; a search lists what has the words, wherever it is") = [] {
        Desk desk;
        const auto sun = [&] { return desk.bounds("outline.outline/sky.sun").width; };
        expect(sun() > 0) << "a small tree is opened by itself";
        const omui::NodeId tree = desk.node("outline.outline");
        const auto sky = desk.headless.runtime().virtual_item(tree, "sky");
        expect(fatal(sky.has_value() && sky->states.has(omui::State::expanded)));
        expect(desk.headless.runtime().act_item(tree, "sky", "collapse", {.actor = {"person", "you", {}}}).exit_code() == std::optional<int>(0));
        desk.headless.settle();
        expect(sun() == 0);
        const std::string kept = desk.state("outline");
        expect(kept.contains("expanded") && kept.contains("ground") && !kept.contains("sky")) << kept;
        expect(desk.studio->ask(R"({"op":"workbench.area.state","area":"outline","state":{"expanded":["sky"]}})").done);
        desk.headless.settle();
        expect(sun() > 0 && desk.bounds("outline.outline/ground.house").width == 0) << "as the area says, whoever said it";
        // Selected elsewhere, a node inside a closed one is shown.
        expect(desk.studio->ask(R"({"op":"select","subject":"poster","at":["ground/house"]})").done);
        desk.headless.settle();
        expect(desk.bounds("outline.outline/ground.house").width > 0);
        expect(desk.headless.runtime().perform(desk.node("outline.outline.search"), "set_value", omui::Value{}.set("value", std::string("hou"))));
        desk.headless.settle();
        expect(desk.bounds("outline.outline/ground.house").width > 0 && desk.bounds("outline.outline/sky").width == 0) << "found alone";
        expect(desk.press("outline.outline/ground.house"));
        expect(desk.workbench.selection("person:you") == std::vector<std::string>{"ground/house"});
    };

    test("the outline lists the poster's nodes; pressing one selects it, as the request an agent sends") = [] {
        Desk desk;
        for (const std::string_view id : {"outline.outline/sky", "outline.outline/sky.sun", "outline.outline/ground", "outline.outline/ground.house"})
            expect(desk.bounds(id).width > 0) << id;
        expect(desk.press("outline.outline/sky.sun"));
        expect(desk.workbench.selection("person:you") == std::vector<std::string>{"sky/sun"});
        expect(desk.studio->selection.peek() == std::vector<std::string>{"sky/sun"});
        // An agent reads the person's selection by the catalog.
        agent::SubjectSession other({&desk.workbench}, {.actor = {openas::Kind::agent, "helper", {}}, .presence = desk.workbench.governance().presence});
        std::string answered;
        other.request(R"({"op":"presence","of":"person:you","answer":"yes"})", [&](std::string_view record) {
            if (record.contains("\"kind\":\"data\"")) answered = record;
        });
        expect(answered.contains("sky/sun")) << answered;
    };

    test("a project of several subjects: the outline lists each; one chosen in is the window's; a document pressed twice is shown, and what showed the one before with it") = [] {
        Cards cards;
        Desk desk(nullptr, &cards);
        desk.govern(governed());
        const auto shown = [&](std::string_view id) -> const mstudio::Area& {
            const auto areas = mstudio::areas_of(desk.workbench.layout());
            return **std::ranges::find(areas, id, &mstudio::Area::id);
        };
        for (const std::string_view id : {"outline.outline/poster_", "outline.outline/sky.sun", "outline.outline/card_", "outline.outline/card_menu", "outline.outline/card_menu.tea"})
            expect(desk.bounds(id).width > 0) << id;
        expect(desk.studio->designs() == std::vector<std::string>{"poster", "card"} && desk.studio->domain() == "poster");
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"properties","beside":"preview","side":"right","id":"props"})").done);
        expect(desk.press("outline.outline/card_menu.tea"));
        expect(desk.studio->domain() == "card" && desk.studio->selection.peek() == std::vector<std::string>{"menu/tea"});
        expect(desk.bounds("properties.props.said").width > 0) << "its properties, in its own subject";
        // Pressed twice, its document is what the preview shows; pressed twice again elsewhere, that one.
        const auto twice = [&](std::string_view id) {
            const omui::Rect box = desk.bounds(id);
            const omui::Point at{box.x + box.width / 2, box.y + box.height / 2};
            for (const int clicks : {1, 2}) {
                desk.headless.step({omui::PointerEvent{.kind = omui::PointerKind::down, .position = at, .button = omui::MouseButton::left, .buttons = 1, .clicks = static_cast<std::uint8_t>(clicks)}});
                desk.headless.step({omui::PointerEvent{.kind = omui::PointerKind::up, .position = at, .button = omui::MouseButton::left, .clicks = static_cast<std::uint8_t>(clicks)}});
            }
            desk.headless.settle();
        };
        twice("outline.outline/card_menu.tea");
        expect(shown("preview").of == "menu" && shown("preview").subject == "card") << shown("preview").subject << shown("preview").of;
        const auto red = desk.pixel(80, 48);
        expect(red[0] > 200 && red[2] < 60) << red[0] << red[2];
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"source","of":"menu","subject":"card","beside":"preview","side":"bottom","id":"text"})").done);
        desk.headless.settle();
        twice("outline.outline/card_list");
        expect(shown("preview").of == "list" && shown("text").of == "list" && shown("text").subject == "card") << "what showed the same goes along";
        const auto blue = desk.pixel(80, 48);
        expect(blue[2] > 200 && blue[0] < 60) << blue[0] << blue[2];
        // Another document looked at is in nobody's undo: what is taken back is the area opened, the preview as it is.
        expect(desk.studio->ask(R"({"op":"undo"})").done && shown("preview").of == "list") << shown("preview").of;
        expect(std::ranges::none_of(mstudio::areas_of(desk.workbench.layout()), [](const mstudio::Area* area) { return area->id == "text"; }));
        // Named without its subject, a document is the first's that has it.
        expect(desk.studio->domain({.id = "x", .editor = "preview", .of = "list/milk", .state = {}}) == "card");
        expect(desk.studio->domain({.id = "x", .editor = "preview", .of = "sky", .state = {}}) == "poster");
        // The poster again: the window's own subject is where the person is, and nothing of the cards is chosen in it.
        expect(desk.press("outline.outline/sky.sun"));
        expect(desk.studio->domain() == "poster" && desk.studio->chosen("card").empty() && desk.studio->chosen("poster").size() == 1u);
        // Who is inside something closed is said at it.
        expect(desk.studio->ask(R"({"op":"workbench.area.state","area":"outline","state":{"expanded":["poster:"]}})").done);
        agent::SubjectSession helper({&desk.workbench, &desk.poster, &cards}, {.actor = {openas::Kind::agent, "helper", {}}, .presence = desk.workbench.governance().presence});
        helper.request(R"({"op":"select","subject":"card","at":["menu/tea"]})", [](std::string_view) {});
        desk.studio->refresh();
        desk.headless.settle();
        const auto row = desk.headless.runtime().virtual_item(desk.node("outline.outline"), "card_");
        expect(row && row->description == "helper has this selected") << (row ? row->description : std::string("no row"));
        expect(desk.headless.save_png(pictures() / "project.png").has_value());
    };

    test("the structure by hand: one put in where it is taken, chosen then; taken out, several as one; put up and down; what cannot be says why") = [] {
        Desk desk;
        desk.govern(governed());
        const std::string first = desk.poster.text();
        const auto at = [&](std::string_view address) { return static_cast<std::ptrdiff_t>(desk.poster.text().find(std::format("\"id\":\"{}\"", address))); };
        expect(desk.press("outline.outline/sky.sun"));
        desk.headless.key(omui::Key::insert);
        desk.headless.settle();
        const std::vector<std::string> made = desk.studio->selection.peek();
        expect(fatal(made.size() == 1u && made.front().starts_with("sky/") && made.front() != "sky/sun")) << (made.empty() ? std::string("nothing") : made.front());
        expect(at(made.front().substr(4)) > at("sun")) << "beside what was chosen, in what holds it";
        expect(desk.bounds("outline.outline/" + editors::id_of(made.front())).width > 0);
        desk.headless.key(omui::Key::up, omui::Modifiers{omui::Modifier::alt});
        desk.headless.settle();
        expect(at(made.front().substr(4)) < at("sun")) << "a place up";
        desk.headless.key(omui::Key::down, omui::Modifiers{omui::Modifier::alt});
        desk.headless.settle();
        expect(at(made.front().substr(4)) > at("sun")) << "and down again";
        desk.headless.key(omui::Key::delete_);
        desk.headless.settle();
        expect(desk.poster.text() == first && desk.studio->selection.peek().empty());
        // Several, one of them inside another, are one edit.
        expect(desk.studio->ask(R"({"op":"select","subject":"poster","at":["ground/field","ground","sky/sun"]})").done);
        desk.headless.settle();
        desk.headless.key(omui::Key::backspace);
        desk.headless.settle();
        expect(!desk.poster.text().contains("ground") && !desk.poster.text().contains("sun"));
        desk.headless.key(omui::Key::z, omui::Modifiers{omui::Modifier::ctrl});
        desk.headless.settle();
        expect(desk.poster.text() == first) << "taken back whole";
        // Nothing chosen: the bar says so, and one put in goes to the top.
        expect(desk.studio->ask(R"({"op":"select","subject":"poster","at":[]})").done);
        desk.headless.key(omui::Key::delete_);
        desk.headless.settle();
        expect(desk.headless.text("workbench.told") == "Nothing is selected.") << desk.headless.text("workbench.told");
        desk.headless.key(omui::Key::insert);
        desk.headless.settle();
        const std::vector<std::string> layer = desk.studio->selection.peek();
        expect(layer.size() == 1u && !layer.front().contains('/')) << (layer.empty() ? std::string("nothing") : layer.front());
        expect(desk.headless.text("workbench.told").empty()) << "done: nothing more to say";
        // The same from the row's own menu.
        const omui::Rect row = desk.bounds("outline.outline/sky.sun");
        const omui::Point press{row.x + row.width / 2, row.y + row.height / 2};
        desk.headless.step({omui::PointerEvent{.kind = omui::PointerKind::down, .position = press, .button = omui::MouseButton::right, .buttons = 2}});
        desk.headless.step({omui::PointerEvent{.kind = omui::PointerKind::up, .position = press, .button = omui::MouseButton::right}});
        desk.headless.settle();
        expect(desk.studio->selection.peek() == std::vector<std::string>{"sky/sun"}) << "what the menu is asked on is what is chosen";
        expect(desk.headless.save_png(pictures() / "structure.png").has_value());
        expect(desk.press("outline.outline.menu.remove") && !desk.poster.text().contains("sun")) << desk.poster.text();
    };

    test("the outline dragged and copied: a node moved where the line or the outline says, the chosen as one; a copy beside it, or pasted where one would be put in; each undone as one") = [] {
        Desk desk;
        desk.govern(governed());
        const std::string first = desk.poster.text();
        const auto at = [&](std::string_view address) { return static_cast<std::ptrdiff_t>(desk.poster.text().find(std::format("\"id\":\"{}\"", address))); };
        const auto hand = [&](omui::PointerKind kind, omui::Point where) {
            omui::PointerEvent event{.kind = kind, .position = where};
            if (kind != omui::PointerKind::move) event.button = omui::MouseButton::left;
            if (kind != omui::PointerKind::up) event.buttons = 1;
            desk.headless.step({event});
        };
        // A row dragged onto another, `part` of the way down it.
        const auto carry = [&](std::string_view from, std::string_view to, float part) {
            const omui::Rect source = desk.bounds(from), target = desk.bounds(to);
            const omui::Point start{source.x + source.width / 2, source.y + source.height / 2}, end{target.x + target.width / 2, target.y + target.height * part};
            hand(omui::PointerKind::move, start);
            hand(omui::PointerKind::down, start);
            hand(omui::PointerKind::move, {(start.x + end.x) / 2, (start.y + end.y) / 2});
            hand(omui::PointerKind::move, end);
            hand(omui::PointerKind::up, end);
            desk.headless.settle();
        };
        const auto undo = [&] {
            desk.headless.key(omui::Key::z, omui::Modifiers{omui::Modifier::ctrl});
            desk.headless.settle();
        };
        using Chosen = std::vector<std::string>;
        // Into another layer: its address is another, and it is chosen there.
        carry("outline.outline/ground.house", "outline.outline/sky", 0.5f);
        expect(desk.studio->selection.peek() == Chosen{"sky/house"}) << desk.headless.text("workbench.told");
        expect(at("house") < at("ground")) << desk.poster.text();
        undo();
        expect(fatal(desk.poster.text() == first));
        // Before a shape, and a layer before a layer.
        carry("outline.outline/sky.sun", "outline.outline/ground.field", 0.2f);
        expect(desk.studio->selection.peek() == Chosen{"ground/sun"} && at("ground") < at("sun") && at("sun") < at("field")) << desk.poster.text();
        undo();
        carry("outline.outline/ground", "outline.outline/sky", 0.1f);
        expect(at("ground") < at("sky")) << desk.poster.text();
        undo();
        expect(fatal(desk.poster.text() == first));
        // Onto what is inside it: nowhere. Where the design takes none: said, nothing changed.
        carry("outline.outline/ground", "outline.outline/ground.field", 0.2f);
        expect(desk.poster.text() == first);
        carry("outline.outline/sky", "outline.outline/ground.field", 0.2f);
        expect(desk.poster.text() == first && !desk.headless.text("workbench.told").empty()) << "a layer goes into no layer";
        // Several chosen are one edit.
        expect(desk.studio->ask(R"({"op":"select","subject":"poster","at":["ground/field","ground/house"]})").done);
        desk.headless.settle();
        carry("outline.outline/ground.house", "outline.outline/sky", 0.5f);
        expect(desk.studio->selection.peek() == Chosen{"sky/field", "sky/house"}) << desk.headless.text("workbench.told");
        expect(at("sun") < at("field") && at("field") < at("house") && at("house") < at("ground")) << desk.poster.text();
        undo();
        expect(fatal(desk.poster.text() == first)) << "taken back whole";
        // A copy beside the original, with a name of its own.
        expect(desk.press("outline.outline/sky.sun"));
        desk.headless.key(omui::Key::d, omui::Modifiers{omui::Modifier::ctrl});
        desk.headless.settle();
        const Chosen copy = desk.studio->selection.peek();
        expect(fatal(copy.size() == 1u && copy.front() != "sky/sun" && copy.front().starts_with("sky/"))) << desk.headless.text("workbench.told");
        expect(at("sun") < at(copy.front().substr(4)) && at(copy.front().substr(4)) < at("ground")) << desk.poster.text();
        undo();
        expect(fatal(desk.poster.text() == first));
        // Nothing copied yet; then copied, and pasted beside what is chosen, in what takes it.
        desk.headless.key(omui::Key::v, omui::Modifiers{omui::Modifier::ctrl});
        desk.headless.settle();
        expect(desk.headless.text("workbench.told") == "Nothing is copied yet.") << desk.headless.text("workbench.told");
        expect(desk.press("outline.outline/sky.sun"));
        desk.headless.key(omui::Key::c, omui::Modifiers{omui::Modifier::ctrl});
        expect(desk.press("outline.outline/ground.field"));
        desk.headless.key(omui::Key::v, omui::Modifiers{omui::Modifier::ctrl});
        desk.headless.settle();
        const Chosen pasted = desk.studio->selection.peek();
        expect(fatal(pasted.size() == 1u && pasted.front().starts_with("ground/"))) << desk.headless.text("workbench.told");
        // (Named within its layer: the name may be the original's.)
        const auto in_ground = static_cast<std::ptrdiff_t>(desk.poster.text().find(std::format("\"id\":\"{}\"", pasted.front().substr(7)), static_cast<std::size_t>(at("ground"))));
        expect(at("field") < in_ground && in_ground < at("house")) << desk.poster.text();
        undo();
        // What was copied taken out since: said.
        expect(desk.press("outline.outline/sky.sun"));
        desk.headless.key(omui::Key::delete_);
        desk.headless.settle();
        desk.headless.key(omui::Key::v, omui::Modifiers{omui::Modifier::ctrl});
        desk.headless.settle();
        expect(desk.headless.text("workbench.told") == "It is no longer there.") << desk.headless.text("workbench.told");
        undo();
        // From the row's own menu, a layer with what it holds.
        const omui::Rect row = desk.bounds("outline.outline/ground");
        const omui::Point press{row.x + row.width / 2, row.y + row.height / 2};
        desk.headless.step({omui::PointerEvent{.kind = omui::PointerKind::down, .position = press, .button = omui::MouseButton::right, .buttons = 2}});
        desk.headless.step({omui::PointerEvent{.kind = omui::PointerKind::up, .position = press, .button = omui::MouseButton::right}});
        desk.headless.settle();
        expect(desk.headless.save_png(pictures() / "copy-menu.png").has_value());
        expect(desk.press("outline.outline.menu.duplicate"));
        const Chosen layer = desk.studio->selection.peek();
        expect(layer.size() == 1u && layer.front() != "ground" && !layer.front().contains('/')) << desk.headless.text("workbench.told");
        undo();
        expect(desk.poster.text() == first);
        // A drag given up.
        const omui::Rect source = desk.bounds("outline.outline/ground.house"), onto = desk.bounds("outline.outline/sky.sun");
        hand(omui::PointerKind::move, {source.x + 60, source.y + source.height / 2});
        hand(omui::PointerKind::down, {source.x + 60, source.y + source.height / 2});
        hand(omui::PointerKind::move, {onto.x + 60, onto.y + onto.height * 0.2f});
        desk.headless.key(omui::Key::escape);
        hand(omui::PointerKind::up, {onto.x + 60, onto.y + onto.height * 0.2f});
        desk.headless.settle();
        expect(desk.poster.text() == first) << "given up";
    };

    test("an area's head dragged onto another area: a side of it or among its tabs; a tab out of its group; Escape gives up") = [] {
        Desk desk;
        desk.govern(governed());
        const auto areas = [&] {
            std::string out;
            for (const mstudio::Area* area : mstudio::areas_of(desk.workbench.layout())) out += (out.empty() ? "" : " ") + area->id;
            return out;
        };
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"history","beside":"preview","side":"bottom","id":"past"})").done);
        desk.headless.settle();
        const auto hand = [&](omui::PointerKind kind, omui::Point where) {
            omui::PointerEvent event{.kind = kind, .position = where};
            if (kind != omui::PointerKind::move) event.button = omui::MouseButton::left;
            if (kind != omui::PointerKind::up) event.buttons = 1;
            desk.headless.step({event});
        };
        // A point of an area, in its shares.
        const auto in = [&](std::string_view id, float x, float y) {
            const omui::Rect box = desk.bounds(id);
            return omui::Point{box.x + box.width * x, box.y + box.height * y};
        };
        // From a place in a head (its empty stretch, or a tab) to a place of an area.
        const auto carry = [&](omui::Point from, omui::Point to) {
            hand(omui::PointerKind::move, from);
            hand(omui::PointerKind::down, from);
            hand(omui::PointerKind::move, to);
            hand(omui::PointerKind::up, to);
            desk.headless.settle();
        };
        const auto head = [&](std::string_view id) {
            const omui::Rect box = desk.bounds(std::format("area.{}.head", id));
            return omui::Point{box.x + box.width * 0.55f, box.y + box.height / 2};
        };
        // To the left of the outline.
        carry(head("past"), in("area.outline", 0.08f, 0.5f));
        expect(desk.bounds("area.past").x < desk.bounds("area.outline").x) << areas();
        expect(desk.studio->ask(R"({"op":"undo"})").done);
        desk.headless.settle();
        // Carried over two areas and given up: nothing moves.
        const std::string before = areas();
        const omui::Point start = head("past");
        hand(omui::PointerKind::move, start);
        hand(omui::PointerKind::down, start);
        hand(omui::PointerKind::move, in("area.preview", 0.5f, 0.85f));
        hand(omui::PointerKind::move, in("area.outline", 0.5f, 0.5f));
        desk.headless.key(omui::Key::escape);
        hand(omui::PointerKind::up, in("area.outline", 0.5f, 0.5f));
        desk.headless.settle();
        expect(areas() == before) << areas();
        // Among the tabs of another, then a tab of them out to a side of its own group.
        carry(head("past"), in("area.preview", 0.5f, 0.5f));
        expect(desk.bounds("tab.past").width > 0 && desk.bounds("tab.preview").width > 0) << areas();
        const omui::Rect tab = desk.bounds("tab.preview");
        carry({tab.x + tab.width / 2, tab.y + tab.height / 2}, in("area.past", 0.92f, 0.5f));
        expect(desk.bounds("tab.past").width == 0 && desk.bounds("area.preview").x > desk.bounds("area.past").x) << areas();
        // A press that does not travel is a press: the head's button does what it did.
        expect(desk.press("area.outline.more") && desk.bounds("area.outline.more.close").width > 0);
    };

    test("a row and an area's head on their way, in the window's own look, light and dark") = [] {
        Desk desk;
        desk.govern(governed());
        omui::Runtime& runtime = desk.headless.runtime();
        editors::attach(*desk.studio, runtime);
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"history","beside":"preview","side":"bottom","id":"past"})").done);
        const auto hand = [&](omui::PointerKind kind, omui::Point where) {
            omui::PointerEvent event{.kind = kind, .position = where};
            if (kind != omui::PointerKind::move) event.button = omui::MouseButton::left;
            if (kind != omui::PointerKind::up) event.buttons = 1;
            desk.headless.step({event});
        };
        // Pressed at one place and carried to another, pictured there, then given up.
        const auto pictured = [&](omui::Point from, omui::Point to, const std::string& name) {
            hand(omui::PointerKind::move, from);
            hand(omui::PointerKind::down, from);
            hand(omui::PointerKind::move, to);
            expect(desk.headless.save_png(pictures() / name).has_value());
            desk.headless.key(omui::Key::escape);
            hand(omui::PointerKind::up, to);
            desk.headless.settle();
        };
        for (const std::string_view look : {"light", "dark"}) {
            expect(desk.studio->ask(std::format(R"({{"op":"workbench.settings.set","name":"window.appearance","value":"{}"}})", look)).done);
            desk.studio->refresh();
            desk.headless.settle();
            expect(runtime.theme().dark == (look == "dark")) << runtime.theme().name;
            const std::string_view suffix = look == "dark" ? "-dark" : "";
            const omui::Rect source = desk.bounds("outline.outline/ground.house"), onto = desk.bounds("outline.outline/sky.sun");
            pictured({source.x + 60, source.y + source.height / 2}, {onto.x + 60, onto.y + onto.height * 0.2f}, std::format("row-carried{}.png", suffix));
            const omui::Rect head = desk.bounds("area.past.head"), preview = desk.bounds("area.preview");
            pictured({head.x + head.width * 0.55f, head.y + head.height / 2}, {preview.x + preview.width * 0.5f, preview.y + preview.height * 0.85f}, std::format("head-carried{}.png", suffix));
        }
        editors::detach(*desk.studio, runtime);
    };

    test("in a low area the picture gives way, and what plays it stays in sight") = [] {
        Desk desk;
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"timeline","beside":"preview","side":"bottom","id":"tl"})").done);
        desk.headless.settle();
        const omui::Rect area = desk.bounds("area.preview"), controls = desk.bounds("preview.preview.run");
        expect(controls.height > 0 && controls.bottom() <= area.bottom() + 0.5f) << controls.bottom() << area.bottom();
        expect(desk.press("preview.preview.run.play") && desk.press("preview.preview.run.play")) << "played and paused by hand";
    };

    test("chosen in the outline, a node's box is chosen over the picture; no box made again") = [] {
        Desk desk;
        const omui::NodeId boxes = desk.node("preview.preview.boxes");
        expect(fatal(desk.headless.runtime().valid(boxes)));
        expect(desk.press("outline.outline/ground.field"));
        const omui::Value chosen = desk.headless.runtime().get(boxes, "selected");
        expect(chosen.list() && chosen.list()->size() == 1u) << chosen.json();
        expect(desk.node("preview.preview.boxes") == boxes);
    };

    test("pressing a pixel of the preview selects the shape that drew it, at the area's moment") = [] {
        Desk desk;
        expect(desk.studio->ask(R"({"op":"workbench.area.state","area":"preview","state":{"time":0.5}})").done);
        desk.headless.settle();
        const auto probe = agent::cts::Poster::probe();
        const omui::Rect place = desk.picture();
        desk.headless.click(omui::Point{static_cast<float>(place.x + (probe.x + 0.5) * place.width / 160), static_cast<float>(place.y + (probe.y + 0.5) * place.height / 96)});
        desk.headless.settle();
        expect(desk.workbench.selection("person:you") == std::vector<std::string>{probe.drawn});
    };

    test("the preview looked at nearer: a wheel about the cursor, moved, one request once the hand rests; whole again at a press") = [] {
        Desk desk;
        const auto state = [&] { return desk.state("preview"); };
        expect(desk.studio->ask(R"({"op":"select","subject":"poster","at":["ground/house"]})").done);
        desk.headless.settle();
        const omui::Rect whole = desk.bounds("preview.preview.boxes/n0"), place = desk.picture();
        const auto x_of = [&](double x) { return static_cast<float>(place.x + x * place.width / 160); };
        const auto y_of = [&](double y) { return static_cast<float>(place.y + y * place.height / 96); };
        const auto under = desk.pixel(128, 24);
        // Four turns away from the hand, at the sun: it stays under the cursor, all about it larger.
        for (int turn = 0; turn < 4; ++turn) desk.headless.scroll({x_of(128.5), y_of(24.5)}, {0, -100}, false);
        expect(state().empty()) << "nothing sent while the hand turns it: " << state();
        desk.headless.advance(omui::seconds(0.4));
        desk.headless.settle();
        expect(state().contains("\"view\"") && state().contains("\"zoom\"")) << state();
        expect(desk.headless.text("preview.preview.run.zoom").ends_with("%")) << desk.headless.text("preview.preview.run.zoom");
        const auto& surface = desk.headless.pixels();
        const auto& seen = surface.row(static_cast<int>(y_of(24.5)))[static_cast<int>(x_of(128.5))];
        expect(std::abs(seen.r - under[0]) < 8 && std::abs(seen.g - under[1]) < 8 && std::abs(seen.b - under[2]) < 8) << seen.r << seen.g << seen.b;
        const omui::Rect nearer = desk.bounds("preview.preview.boxes/n0");
        expect(whole.width > 0 && std::abs(nearer.width / whole.width - std::exp(1.0)) < 0.05) << whole.width << nearer.width;
        // A press names the same shape where it is drawn now.
        desk.headless.click(omui::Point{x_of(128.5), y_of(24.5)});
        desk.headless.settle();
        expect(desk.workbench.selection("person:you") == std::vector<std::string>{"sky/sun"});
        // An agent sets where it looks as a person does; pressed, it is whole again.
        expect(desk.studio->ask(R"({"op":"workbench.area.state","area":"preview","state":{"view":{"x":80,"y":48,"zoom":2}}})").done);
        desk.headless.settle();
        expect(desk.headless.text("preview.preview.run.zoom") == "200%") << desk.headless.text("preview.preview.run.zoom");
        expect(desk.press("preview.preview.run.zoom") && !state().contains("view")) << state();
        const omui::Rect back = desk.bounds("preview.preview.boxes/n0");
        expect(std::abs(back.x - whole.x) < 0.5f && std::abs(back.width - whole.width) < 0.5f);
        // Every box, or the chosen ones alone.
        expect(desk.press("preview.preview.run.boxes") && state().contains(R"("boxes":true)")) << state();
        expect(desk.press("preview.preview.run.boxes") && !state().contains("boxes")) << state();
    };

    test("an agent's change on another session shows in the preview's pixels") = [] {
        Desk desk;
        expect(desk.studio->ask(R"({"op":"workbench.area.state","area":"preview","state":{"time":0.5}})").done);
        desk.headless.settle();
        const auto before = desk.pixel(128, 24);
        expect(before[0] > 200 && before[2] < 120) << "the sun is yellow";
        agent::SubjectSession other({&desk.poster}, {.actor = {openas::Kind::agent, "helper", {}}});
        bool done = false;
        other.request(R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#3366ff"})", [&](std::string_view record) {
            if (record.contains("\"kind\":\"result\"") && record.contains("\"exitCode\":0")) done = true;
        });
        expect(done);
        const std::uint64_t before_state = desk.studio->state.peek();
        desk.studio->refresh();  // what the application's timer does a few times a second
        expect(desk.studio->state.peek() != before_state) << "the domain's state moved on";
        const auto picture = desk.studio->picture("poster", 0.5, 1);
        expect(picture.has_value() && (*picture)->row(24)[128].b > 200) << "the picture read again is blue";
        desk.headless.settle();
        const auto after = desk.pixel(128, 24);
        expect(after[2] > 200 && after[0] < 120) << std::format("the sun is blue: {} {} {}", after[0], after[1], after[2]);
    };

    test("a picture drawn while the design was being changed is asked again once it has stood: the views show the whole one") = [] {
        // A domain whose picture is red and sharp while it is being changed, blue and whole when it stands.
        struct Softer final : agent::DesignSubject {
            std::uint64_t version = 1;
            bool changing = false;
            std::string_view name() const noexcept override { return "soft"; }
            std::string_view interface_name() const noexcept override { return "soft@1"; }
            agent::Capabilities capabilities() const noexcept override { return {.observation = true}; }
            std::span<const agent::control::CatalogEntry> operations() const noexcept override { return {}; }
            std::uint64_t state_hash() const override { return version; }
            void operate(std::string_view, const agent::Request&, agent::Answer& answer) override { answer.result(); }
            agent::Facets facets() const noexcept override { return {.preview = true}; }
            std::expected<agent::Picture, std::string> preview(const agent::PreviewAsk&) override {
                std::string bytes(160 * 96 * 4, '\0');
                for (std::size_t at = 0; at < bytes.size(); at += 4) bytes[at + (changing ? 0 : 2)] = '\xff', bytes[at + 3] = '\xff';
                return agent::Picture{.format = std::string(agent::rgba8), .width = 160, .height = 96, .bytes = std::move(bytes), .sharp = changing};
            }
        } softer;
        Desk desk(&softer);
        editors::attach(*desk.studio, desk.headless.runtime());
        softer.changing = true, ++softer.version;
        desk.studio->refresh();
        desk.headless.settle();
        const auto sharp = desk.pixel(80, 48);
        expect(sharp[0] > 200 && sharp[2] < 60) << "the sharp one while it changes";
        softer.changing = false;  // it stands: nothing else says so
        desk.headless.advance(omui::seconds(0.6));
        desk.headless.settle();
        const auto whole = desk.pixel(80, 48);
        expect(whole[2] > 200 && whole[0] < 60) << std::format("the whole one after a moment: {} {} {}", whole[0], whole[1], whole[2]);
        editors::detach(*desk.studio, desk.headless.runtime());
    };

    test("a change in an agent's transaction shows at the frame after it, as any other: before its commit") = [] {
        Desk desk;
        editors::attach(*desk.studio, desk.headless.runtime());
        expect(desk.studio->ask(R"({"op":"workbench.area.state","area":"preview","state":{"time":0.5}})").done);
        desk.headless.settle();
        const auto before = desk.pixel(128, 24);
        const auto& books = desk.headless.runtime().kernel_books();
        agent::SubjectSession ada({&desk.poster}, {.actor = {openas::Kind::agent, "ada", {}}, .facts = books.facts, .changes = books.changes});
        ada.request(R"({"op":"begin"})", [](std::string_view) {});
        ada.request(R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#3366ff"})", [](std::string_view) {});
        desk.headless.advance(omui::seconds(1.0 / 60));
        const auto after = desk.pixel(128, 24);
        expect(before[2] < 120 && after[2] > 200) << std::format("blue {} before, {} at the next frame", before[2], after[2]);
        editors::detach(*desk.studio, desk.headless.runtime());
    };

    test("a picture still owed is not kept: the views ask again at the next frame until it is drawn") = [] {
        // A domain whose picture is drawn elsewhere: asked the first few times after a change, it has nothing yet.
        struct Later final : agent::DesignSubject {
            std::uint64_t version = 1;
            int owed = 0, asked = 0;
            std::string_view name() const noexcept override { return "later"; }
            std::string_view interface_name() const noexcept override { return "later@1"; }
            agent::Capabilities capabilities() const noexcept override { return {.observation = true}; }
            std::span<const agent::control::CatalogEntry> operations() const noexcept override { return {}; }
            std::uint64_t state_hash() const override { return version; }
            void operate(std::string_view, const agent::Request&, agent::Answer& answer) override { answer.result(); }
            agent::Facets facets() const noexcept override { return {.preview = true}; }
            std::expected<agent::Picture, std::string> preview(const agent::PreviewAsk&) override {
                ++asked;
                const bool not_yet = owed > 0;
                if (not_yet) --owed;
                std::string bytes(160 * 96 * 4, '\0');
                for (std::size_t at = 0; at < bytes.size(); at += 4) bytes[at + (not_yet ? 0 : 2)] = not_yet ? '\0' : '\xff', bytes[at + 3] = '\xff';
                return agent::Picture{.format = std::string(agent::rgba8), .width = 160, .height = 96, .bytes = std::move(bytes), .pending = not_yet};
            }
        } later;
        Desk desk(&later);
        editors::attach(*desk.studio, desk.headless.runtime());
        desk.headless.settle();
        later.owed = 6, later.asked = 0, ++later.version;
        desk.studio->refresh();
        desk.headless.settle();  // a run does not wait for what is owed
        expect(later.asked >= 1 && desk.pixel(80, 48)[2] < 60) << "nothing of the new one yet";
        const auto frames = [&](int count) {
            for (int frame = 0; frame < count; ++frame) desk.headless.advance(omui::seconds(1.0 / 60)), desk.headless.settle();
        };
        frames(30);
        const auto there = desk.pixel(80, 48);
        expect(later.owed == 0 && there[2] > 200) << std::format("drawn once it is there: {} {} {}", there[0], there[1], there[2]);
        const int asked = later.asked;
        frames(30);
        expect(later.asked == asked) << "drawn: kept, and not asked again";
        editors::detach(*desk.studio, desk.headless.runtime());
    };

    test("a tab chosen is workbench.area.show; the tab group draws its front area") = [] {
        Desk desk;
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"outline","beside":"preview","side":"tab","id":"layers"})").done);
        desk.headless.settle();
        expect(desk.bounds("tab.preview").width > 0 && desk.bounds("tab.layers").width > 0);
        expect(desk.bounds("area.layers").width > 0) << "the area opened is in front";
        expect(desk.bounds("area.preview").width == 0);
        expect(desk.press("tab.preview"));
        expect(desk.bounds("area.preview").width > 0 && desk.bounds("area.layers").width == 0);
        const mstudio::LayoutNode& group = desk.workbench.layout().windows.front().root.children[1];
        expect(group.kind == mstudio::LayoutNode::Kind::tabs && group.active == 0);
    };

    test("the properties of the node selected, each edited by its type and written by the request the facet gives") = [] {
        Desk desk;
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"properties","beside":"preview","side":"right","id":"props"})").done);
        desk.headless.settle();
        expect(desk.bounds("properties.props.empty").width > 0) << "nothing selected: it says what to do";
        expect(desk.press("outline.outline/sky.sun"));
        for (const std::string_view id : {"properties.props.x", "properties.props.fill", "properties.props.start"})
            expect(desk.bounds(id).width > 0) << id;
        // The person sets x by the number field: the request the facet gave (poster.set), on the person's record.
        const omui::NodeId x = desk.node("properties.props.x");
        expect(desk.headless.runtime().perform(x, "set_value", omui::Value{}.set("value", 100.0)));
        desk.headless.settle();
        expect(desk.poster.text().contains("\"x\":100")) << desk.poster.text();
        std::string answered;
        desk.studio->session().request(R"({"op":"log","subject":"poster"})", [&](std::string_view record) {
            if (record.contains("\"kind\":\"data\"")) answered = record;
        });
        expect(answered.contains("poster.set") && answered.contains("\"name\":\"you\"")) << answered;
        expect(desk.bounds("properties.props.x").width > 0) << "the field is drawn again, with the new value";
        // A choice offers the property's words as a list to pick from; the one picked is written.
        const omui::NodeId kind = desk.node("properties.props.kind");
        expect(fatal(desk.headless.runtime().semantic_node(kind).role == omui::Role::combo_box)) << "a choice is not a text to type";
        const std::string before = desk.poster.text();
        expect(desk.headless.runtime().perform(kind, "set_value", omui::Value{}.set("value", "rect")));
        desk.headless.settle();
        expect(desk.poster.text() != before && !desk.poster.text().contains("\"circle\"")) << desk.poster.text();
    };

    test("the timeline: moving its moment moves the document's previews; pressing a span selects what it times") = [] {
        Desk desk;
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"timeline","beside":"preview","side":"bottom","id":"tl"})").done);
        desk.headless.settle();
        expect(desk.bounds("timeline.tl.tracks").width > 0);
        expect(desk.headless.act("timeline.tl.tracks", "seek_to", omui::Value{}.set("time", 1.0)).empty());
        desk.headless.settle();
        const mstudio::Area* shown = nullptr;
        for (const mstudio::Area* each : mstudio::areas_of(desk.workbench.layout()))
            if (each->id == "preview") shown = each;
        expect(shown && shown->state.contains("\"time\":1")) << (shown ? shown->state : "none");
        expect(desk.press("timeline.tl.tracks/sky:sun"));  // a span: an item `tracks` draws
        expect(desk.workbench.selection("person:you") == std::vector<std::string>{"sky/sun"});
        // Played in the preview, the playhead goes with it (run mode): the preview's own moment; stopped, it stays there.
        const auto playhead = [&] {
            const omui::Value value = desk.headless.runtime().semantic_node(desk.node("timeline.tl.tracks")).value;
            return value.get("time") ? value.get("time")->as_double() : -1.0;
        };
        const auto previewed = [&] { return desk.headless.runtime().get(desk.node("preview.preview.run.moment"), "value").as_double(); };
        // Its button by the action, not the point: in a window this low the preview's controls are under the timeline.
        expect(desk.headless.act("preview.preview.run.play", "activate").empty());
        const double begun = playhead();
        desk.headless.advance(omui::seconds(0.5));
        desk.headless.settle();
        const double playing = playhead();
        expect(std::abs(std::fmod(playing - begun + 2.0, 2.0) - 0.5) < 0.1) << "half a second on: " << playing << " from " << begun;
        expect(std::abs(playing - previewed()) < 0.05) << "the preview's moment: " << previewed() << " against " << playing;
        expect(desk.headless.act("preview.preview.run.play", "activate").empty());
        const double stopped = playhead();
        desk.headless.advance(omui::seconds(0.5));
        desk.headless.settle();
        expect(std::abs(playhead() - stopped) < 0.001) << playhead() << " after stopping at " << stopped;
    };

    test("the operations: the domain's catalog, an operation a form; Run sends the request on the person's record") = [] {
        Desk desk;
        expect(desk.studio->ask(R"({"op":"workbench.area.switch","area":"outline","editor":"operations"})").done);
        desk.headless.settle();
        expect(desk.bounds("operations.outline.poster.set").width > 0);
        // Each field given its text and submitted, as a person's typing and Enter (or an agent's actions) do.
        const auto fill = [&](std::string_view id, std::string_view text) {
            const omui::NodeId field = desk.node(id);
            expect(desk.headless.runtime().perform(field, "set_value", omui::Value{}.set("value", std::string(text)))) << id;
            expect(desk.headless.runtime().perform(field, "focus", {})) << id;
            desk.headless.key(omui::Key::enter);
            desk.headless.settle();
        };
        fill("operations.outline.poster.set.at", "sky/sun");
        fill("operations.outline.poster.set.property", "fill");
        fill("operations.outline.poster.set.value", "\"#3366ff\"");
        expect(desk.press("operations.outline.poster.set.run"));
        std::string asked;
        desk.studio->session().request(R"({"op":"log","limit":5})", [&](std::string_view record) { asked += record; });
        expect(desk.poster.text().contains("#3366ff")) << asked;
    };

    test("the source: the domain's sources as text, read only") = [] {
        Desk desk;
        expect(desk.studio->ask(R"({"op":"workbench.area.switch","area":"outline","editor":"source"})").done);
        desk.headless.settle();
        expect(desk.bounds("source.outline.text").width > 0);
        expect(desk.studio->sources().contains("poster.json"));
        // Changed, the line that is another is marked, for a moment (on the clock of the window that serves the studio).
        desk.studio->serve(desk.headless.runtime());
        const auto marked = [&] {
            const omui::Value value = desk.headless.runtime().semantic_node(desk.node("source.outline.text")).value;
            return value.get("marked") ? value.get("marked")->json() : std::string();
        };
        desk.headless.settle();
        expect(marked().empty()) << "nothing changed yet: " << marked();
        expect(desk.studio->ask(R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#3366ff"})").done);
        desk.studio->refresh();
        // (A frame or two: `settle` would wait out the mark's moment.)
        desk.headless.step();
        desk.headless.step();
        expect(!marked().empty()) << "the line written";
        desk.headless.step({}, desk.headless.runtime().now() + omui::seconds(4.5));
        desk.headless.settle();
        expect(marked().empty()) << "and then no more: " << marked();
        desk.studio->unserve();
    };

    test("several edits of a source are told apart: each its own lines, where they are now, in its author's colour") = [] {
        Desk desk;
        const auto changes = std::make_shared<agent::Changes>();
        const auto presence = std::make_shared<agent::Presence>();
        desk.govern({.changes = changes, .presence = presence});
        const std::uint64_t seen = desk.studio->changes_seen();
        const auto edited = [&](std::string_view who, std::string_view value) {
            changes->publish({agent::Delta{.subject = "project", .address = "poster/poster.json", .value = std::string(value), .actor = {openas::Kind::agent, std::string(who), {}}}});
        };
        edited("ada", R"({"lines":[20,21],"was":[20,20]})");
        edited("bo", R"({"lines":[3,7],"was":[3,4]})");
        const auto lines = desk.studio->lines_since(seen, "poster/poster.json", {.from = 3, .to = 24});
        expect(fatal(eq(lines.size(), std::size_t{2})));
        expect(lines[0].from == 23 && lines[0].to == 24 && lines[1].from == 3 && lines[1].to == 7) << lines[0].from << "–" << lines[0].to << ", " << lines[1].from << "–" << lines[1].to;
        expect(lines[0].hue >= 0 && lines[1].hue >= 0 && lines[0].hue != lines[1].hue);
        const auto whole = desk.studio->lines_since(seen, "poster/other.json", {.from = 1, .to = 2});
        expect(whole.size() == 1 && whole[0].from == 1 && whole[0].hue == lines[1].hue) << "no lines told: all that differs, whoever changed last";
    };

    test("a window with the bar in it: a review holds the picture under the bar, and the bar ends it") = [] {
        Desk desk;
        desk.govern(governed());
        desk.headless.settle();
        expect(fatal(desk.press("workbench.review.open") && desk.studio->reviewing.peek()));
        expect(!desk.headless.runtime().still().empty()) << "held";
        expect(desk.press("workbench.review.open") && !desk.studio->reviewing.peek()) << "pressed again: ended";
        expect(desk.headless.runtime().still().empty());
    };

    test("two tabs of one editor on one thing are told apart") = [] {
        Desk desk;
        expect(fatal(desk.studio->ask(R"({"op":"workbench.layout.set","layout":{"$format":"workbench@1","workbench":{"home":"a","windows":[{"id":"main","title":"P","root":{"tabs":[{"area":"a","editor":"preview"},{"area":"b","editor":"preview"}]}}]}}})").done));
        desk.headless.settle();
        std::vector<std::string> names;
        for (const auto& node : desk.headless.tree().snapshot().nodes)
            if (node.role == omui::Role::tab) names.push_back(node.name);
        expect(fatal(eq(names.size(), std::size_t{2})));
        expect(names[1] == names[0] + " (2)") << names[0] << ", " << names[1];
    };

    test("a source that is a node is written where it is read: typed it is the person's alone, over what others change meanwhile; kept it is one request; refused it says why and stays") = [] {
        Modules modules;
        Desk desk(&modules);
        expect(desk.studio->ask(R"({"op":"workbench.area.switch","area":"outline","editor":"source"})").done);
        desk.headless.settle();
        const auto shown = [&] { return std::string(desk.headless.text("source.outline.text")); };
        const auto type = [&](std::string_view text) {
            expect(desk.headless.runtime().perform(desk.node("source.outline.text"), "set_value", omui::Value{}.set("value", std::string(text))));
            desk.headless.settle();
        };
        const std::string begun = modules.all["src/one.ts"];
        type("const a = 1;\nconst b = 20;\nconst c = 3;\n");
        expect(modules.all["src/one.ts"] == begun && desk.bounds("source.outline.keep").width > 0) << "typed, and no one else's yet";
        // Another changes the line above meanwhile: it is taken in where the person types.
        agent::SubjectSession helper({&modules}, {.actor = {openas::Kind::agent, "helper", {}}});
        helper.request(R"({"op":"modules.write","file":"src/one.ts","now":"const a = 10;\nconst b = 2;\nconst c = 3;\n"})", [](std::string_view) {});
        desk.studio->refresh();
        desk.headless.settle();
        expect(eq(shown(), std::string("const a = 10;\nconst b = 20;\nconst c = 3;\n")));
        expect(desk.press("source.outline.keep"));
        expect(eq(modules.all["src/one.ts"], std::string("const a = 10;\nconst b = 20;\nconst c = 3;\n")) && desk.bounds("source.outline.keep").width == 0) << "kept over the other's";
        expect(desk.studio->ask(R"({"op":"undo"})").done && modules.all["src/one.ts"] == "const a = 10;\nconst b = 2;\nconst c = 3;\n") << "one request, taken back as one";
        desk.headless.settle();
        // What does not read is refused where it was typed, and is still there to be put right, or dropped.
        type("const a = 10;\nbad\nconst c = 3;\n");
        desk.headless.key(omui::Key::s, omui::Modifiers{omui::Modifier::ctrl});  // a save keeps what is typed first
        desk.headless.settle();
        expect(desk.headless.text("source.outline.refused").contains("`bad` is no name") && shown().contains("bad")) << desk.headless.text("source.outline.refused");
        // The same line changed by another too: said, not written over.
        helper.request(R"({"op":"modules.write","file":"src/one.ts","now":"const a = 10;\nconst b = 3;\nconst c = 3;\n"})", [](std::string_view) {});
        desk.studio->refresh();
        desk.headless.settle();
        type("const a = 10;\nconst b = 4;\nconst c = 3;\n");
        expect(desk.press("source.outline.keep"));
        expect(modules.all["src/one.ts"].contains("b = 3") && desk.headless.text("source.outline.refused").contains("the same lines")) << desk.headless.text("source.outline.refused");
        expect(desk.press("source.outline.drop"));
        expect(eq(shown(), modules.all["src/one.ts"]));
        // The same where the answer comes later: refused, what was typed is there again, and why.
        modules.slow = true;
        type("const a = 10;\nbad\nconst c = 3;\n");
        expect(desk.press("source.outline.keep"));
        expect(fatal(modules.owed.has_value()));
        modules.answer();
        desk.headless.settle();
        expect(desk.headless.text("source.outline.refused").contains("`bad` is no name") && shown().contains("bad")) << desk.headless.text("source.outline.refused") << shown();
        type("const a = 11;\nconst b = 3;\nconst c = 3;\n");
        expect(desk.press("source.outline.keep"));
        expect(fatal(modules.owed.has_value()));
        modules.answer();
        desk.headless.settle();
        expect(eq(shown(), modules.all["src/one.ts"]) && shown().contains("a = 11") && desk.bounds("source.outline.keep").width == 0) << shown();
    };

    test("governed: the status bar's level, a request waiting answered from the participants, history reviewed, activity with its basis") = [] {
        Desk desk;
        mstudio::Governance rule = governed();
        desk.govern(rule);
        desk.headless.settle();
        expect(desk.studio->policy.peek() == "Agents: edit") << desk.studio->policy.peek();
        expect(desk.bounds("workbench.level").width > 0 && desk.bounds("workbench.stop").width > 0);
        // An agent on the same books: a change (unreviewed) and a request that waits for the person.
        agent::SubjectSession helper({&desk.workbench, &desk.poster}, {.access = rule.access, .actor = {openas::Kind::agent, "helper", {}}, .facts = rule.facts,
                                                                       .changes = rule.changes, .claims = rule.claims, .approvals = rule.approvals, .levels = rule.levels});
        std::string answered;
        helper.request(R"({"op":"poster.set","at":"sky/sun","property":"x","value":40})", [&](std::string_view record) { answered += record; });
        expect(answered.contains("\"exitCode\":0")) << answered;
        rule.levels->level = meng::agent::control::Level::propose;
        desk.studio->refresh();
        expect(desk.studio->policy.peek() == "Agents: propose") << "the status bar follows the level";
        expect(desk.studio->ask(R"({"op":"workbench.area.switch","area":"outline","editor":"participants"})").done);
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"history","beside":"preview","side":"right","id":"hist"})").done);
        desk.headless.settle();
        expect(desk.bounds("participants.outline.agent_helper").width > 0) << "the helper is here";
        // A grant composed in the panel (CO2): who, the effect, operations, places and a budget; listed with what it let
        // run, and taken back by its number — the requests an agent would send.
        auto& runtime = desk.headless.runtime();
        for (const auto& [name, text] : {std::pair{"who", "agent:helper"}, std::pair{"operations", "poster.*"}, std::pair{"places", "sky/sun"}, std::pair{"runs", "5"}})
            expect(runtime.perform(desk.node(std::format("participants.outline.grant.{}", name)), "set_value", omui::Value{}.set("value", std::string(text)))) << name;
        expect(runtime.perform(desk.node("participants.outline.grant.give"), "activate", {}));
        desk.studio->refresh();
        desk.headless.settle();
        expect(fatal(rule.access->given().size() == 1u));
        expect(openas::format(rule.access->given()[0].grant) == "agent:helper=reversible@poster.*#sky/sun|runs=5") << openas::format(rule.access->given()[0].grant);
        const std::string listed = std::format("participants.outline.grants.{}", rule.access->given()[0].number);
        expect(runtime.valid(desk.node(listed))) << "listed with its use";
        expect(runtime.perform(desk.node(listed + ".revoke"), "activate", {}));
        desk.headless.settle();
        expect(rule.access->given().empty()) << "taken back";
        expect(desk.press("history.hist.1.review"));
        std::string changes;
        desk.studio->session().request(R"({"op":"changes","since":0})", [&](std::string_view record) { changes += record; });
        expect(changes.contains("\"reviewed\":true")) << changes;
        // The activity: the book of facts, each with its basis.
        const auto activity = desk.studio->ask(R"({"op":"workbench.area.switch","area":"hist","editor":"activity"})");
        expect(activity.done) << activity.code << ": " << activity.text;
        desk.headless.settle();
        expect(desk.bounds("activity.hist.1").width > 0) << "the helper's change on record";
        // Its hash chain (CO3): the head shown, verified from the panel and the outcome said beneath it.
        expect(desk.bounds("activity.hist.chain").width > 0 && desk.bounds("activity.hist.checked").width == 0);
        expect(desk.press("activity.hist.verify"));
        desk.headless.settle();
        expect(desk.bounds("activity.hist.checked").width > 0) << "the verification said";
        // The stop for all, from the status bar.
        rule.access->give({{openas::Kind::agent, "helper", {}}, openas::Effect::external, {"*"}});
        expect(desk.press("workbench.stop"));
        expect(rule.access->grants().empty());
        // After the stop the helper's write is refused, with its way out; the status bar says so.
        answered.clear();
        helper.request(R"({"op":"poster.set","at":"sky/sun","property":"x","value":60})", [&](std::string_view record) { answered += record; });
        expect(!answered.contains("\"exitCode\":0")) << answered;
        desk.headless.settle();
        expect(desk.studio->policy.peek() == "Agents: observe") << desk.studio->policy.peek();
        // The person's own hands are bound by nothing they allow others: they write, arrange, and raise the level again.
        const auto wrote = desk.studio->ask(R"({"op":"poster.set","at":"sky/sun","property":"x","value":70})");
        expect(wrote.done) << wrote.text;
        expect(desk.studio->ask(R"({"op":"undo"})").done);
        const auto raised = desk.studio->ask(R"({"op":"workbench.policy.set","level":"edit"})");
        expect(raised.done && rule.levels->level == meng::agent::control::Level::edit) << raised.text;
    };

    "on the canvas alone an editor asked for floats over it, and nothing there gives way; pinned, it is an area"_test = [] {
        Desk desk;
        expect(fatal(desk.studio->ask(R"({"op":"workbench.layout.set","layout":{"$format":"workbench@1","workbench":{"home":"canvas","windows":[{"id":"main","title":"P","root":{"area":"canvas","editor":"canvas"}}]}}})").done));
        desk.headless.settle();
        const omui::Rect whole = desk.bounds("canvas.canvas");
        expect(fatal(whole.width > 0));
        expect(desk.studio->open_editor("plugins").done);
        desk.headless.settle();
        const omui::Rect over = desk.bounds("canvas.canvas.floating");
        expect(over.width > 0 && over.x >= whole.x && over.bottom() <= whole.bottom()) << "within the canvas";
        expect(eq(desk.bounds("canvas.canvas").width, whole.width) && eq(mstudio::areas_of(desk.workbench.layout()).size(), std::size_t{1}));
        expect(desk.studio->open_editor("plugins").done);  // again: closed
        desk.headless.settle();
        expect(!(desk.bounds("canvas.canvas.floating").width > 0));
        expect(desk.studio->open_editor("plugins").done);
        desk.headless.settle();
        expect(desk.press("canvas.canvas.floating.pin"));
        desk.headless.settle();
        expect(eq(mstudio::areas_of(desk.workbench.layout()).size(), std::size_t{2}) && desk.bounds("canvas.canvas").width < whole.width);
        expect(!(desk.bounds("canvas.canvas.floating").width > 0));
    };

    "Escape on the canvas: what floats over it goes, then what is chosen is let go"_test = [] {
        Desk desk;
        expect(fatal(desk.studio->ask(R"({"op":"workbench.layout.set","layout":{"$format":"workbench@1","workbench":{"home":"canvas","windows":[{"id":"main","title":"P","root":{"area":"canvas","editor":"canvas"}}]}}})").done));
        expect(desk.studio->ask(R"({"op":"select","subject":"poster","at":"sky/sun"})").done && desk.studio->open_editor("plugins").done);
        desk.headless.settle();
        expect(desk.bounds("canvas.canvas.about").width > 0 && desk.bounds("canvas.canvas.floating").width > 0);
        desk.headless.key(omui::Key::escape);
        desk.headless.settle();
        expect(!(desk.bounds("canvas.canvas.floating").width > 0) && desk.bounds("canvas.canvas.about").width > 0) << "the panel first";
        desk.headless.key(omui::Key::escape);
        desk.headless.settle();
        expect(desk.studio->selection.peek().empty() && !(desk.bounds("canvas.canvas.about").width > 0)) << "then the choice";
    };

    test("the plugins: each here with its state, turned on and off by a press; one an agent wrote says what it may do and starts at the person's yes") = [] {
        Desk desk;
        const auto at = std::filesystem::path(temp_dir()) / "plugins" / "helper.count";
        std::filesystem::create_directories(at);
        const auto put = [&](std::string_view name, std::string_view text) { expect(fatal(mcpplibs::os::fs::write_atomic(at / name, text).has_value())); };
        put("helper.count.plugin.xdef.json", R"({"$format":"plugin@1","plugin":{"name":"helper.count","summary":"Counts what it is asked","version":"0.1.0","role":"service","tier":"script","entry":"main.ts","catalogs":["count.ops.xdef.json"],"effects":["read"],"author":"agent:helper"}})");
        put("count.ops.xdef.json", R"({"$format":"ops@2","ops":{"product":"count","doc":"Counts","operations":[{"name":"count.up","effect":"read","summary":"One more","result":"json"}]}})");
        put("main.ts", R"(import { operation } from "mstudio/plugin"; let count = 0; operation("count.up", () => ({ count: ++count }));)");
        expect(fatal(desk.workbench.plugins().discover(at.parent_path()).empty()));
        expect(desk.studio->ask(R"({"op":"workbench.area.switch","area":"outline","editor":"plugins"})").done);
        const auto look = [&] {
            desk.studio->refresh();
            desk.headless.settle();
        };
        look();
        auto& runtime = desk.headless.runtime();
        const std::string row = "plugins.outline.helper.count";
        expect(fatal(runtime.valid(desk.node(row + ".enable")))) << "it is here, off";
        expect(runtime.perform(desk.node(row + ".enable"), "activate", {}));
        look();
        expect(fatal(runtime.valid(desk.node(row + ".agree")))) << "asked first";
        expect(desk.workbench.plugins().find("helper.count")->state == mstudio::PluginState::found) << "and not started";
        expect(runtime.perform(desk.node(row + ".agree"), "activate", {}));
        look();
        expect(desk.workbench.plugins().find("helper.count")->state == mstudio::PluginState::active) << desk.workbench.plugins().find("helper.count")->why;
        expect(runtime.valid(desk.node(row + ".disable")) && !runtime.valid(desk.node(row + ".agree")));
        expect(runtime.perform(desk.node(row + ".disable"), "activate", {}));
        look();
        expect(desk.workbench.plugins().find("helper.count")->state == mstudio::PluginState::found);
    };

    test("shared with other machines (CO1): an invitation joins, a participant edits and is seen here with its link; each takes back its own; through a relay alike") = [] {
        namespace remote = meng::agent::remote;
        namespace crypto = mlibs::crypto;
        Desk desk;
        mstudio::Governance rule = governed();
        expect(!editors::authority_for(*desk.studio, {}).has_value()) << "nothing governed: not shared";
        desk.govern(rule);
        const crypto::SigningKey ben = crypto::SigningKey::generate();
        auto authority = editors::authority_for(*desk.studio, {.admit = [&](const crypto::PublicKey& key) -> std::expected<remote::Participant, std::string> {
                                                                   if (key != ben.public_key()) return std::unexpected(std::string("an unknown key"));
                                                                   return remote::Participant{.actor = {openas::Kind::agent, "ben", {}}, .restrictions = {}};
                                                               }});
        if constexpr (mcpplibs::os::is_emscripten) {
            expect(fatal(!authority.has_value()));
            expect(authority.error().contains("a page takes no connections")) << "refused, with what to do: " << authority.error();
            return;
        }
        expect(fatal(authority.has_value())) << (authority ? "" : authority.error());
        remote::Authority& host = **authority;
        // What a participant asks is served at the owner's safe point (the window's frame; here, this loop).
        const auto polled = [&host](const std::function<void()>& work) {
            std::atomic<bool> done{false};
            std::jthread working([&] {
                work();
                done = true;
            });
            while (!done) {
                (void)host.poll();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        };
        const auto ask_from = [&polled](agent::Session& session, std::string_view line) {
            std::string said;
            polled([&] { session.request(line, [&](std::string_view record) { said += record; }); });
            return said;
        };
        // The person invites from the panel; an invitation for whoever holds its code, as the authority signs it.
        expect(desk.studio->ask(R"({"op":"workbench.area.switch","area":"outline","editor":"participants"})").done);
        desk.headless.settle();
        auto& runtime = desk.headless.runtime();
        expect(runtime.perform(desk.node("participants.outline.grant.who"), "set_value", omui::Value{}.set("value", std::string("agent:ada"))));
        expect(runtime.perform(desk.node("participants.outline.grant.operations"), "set_value", omui::Value{}.set("value", std::string("poster.*,workbench.*,undo"))));
        expect(runtime.perform(desk.node("participants.outline.grant.invite"), "activate", {}));
        desk.headless.settle();
        expect(runtime.valid(desk.node("participants.outline.grant.said"))) << "the invitation and its code said";
        const auto invited = desk.studio->ask(R"({"op":"authority.invite","grant":"agent:ada=reversible@poster.*,workbench.*,undo"})");
        expect(fatal(invited.done)) << invited.text;
        const auto answer = *mlibs::json::Document::parse(invited.data, "answer");
        auto invitation = remote::read_invitation(answer.root()["invitation"].dump());
        expect(fatal(invitation.has_value()));
        const crypto::SigningKey ada = crypto::SigningKey::generate();
        auto joined = remote::RemoteSession::join(*invitation, ada, answer.root()["code"].text().value_or(""));
        expect(fatal(joined.has_value())) << (joined ? "" : joined.error());
        remote::RemoteSession& session = **joined;
        expect(openas::short_form(session.actor()) == "agent:ada");
        // Ada selects and edits from her machine: her place and the change are the workbench's, the fact sealed by her key.
        expect(ask_from(session, R"({"op":"select","subject":"poster","at":["sky/sun"]})").contains("\"exitCode\":0"));
        const std::string set = ask_from(session, R"({"op":"poster.set","at":"sky/sun","property":"x","value":40})");
        expect(set.contains("\"exitCode\":0")) << set;
        const auto present = desk.studio->ask(R"({"op":"workbench.participants"})");
        expect(present.data.contains("agent:ada")) << present.data;
        desk.studio->refresh();
        desk.headless.settle();
        expect(runtime.valid(desk.node("participants.outline.shared.agent_ada"))) << "seen here with her link";
        const auto facts = rule.facts->read({.since = 0, .subject = "poster", .failed = false, .limit = 10, .actor = "agent:ada"});
        expect(fatal(!facts.empty()));
        expect(remote::verify(facts.back()).has_value()) << "her change keeps her signature";
        // The person changes another property; each takes back their own.
        expect(desk.studio->ask(R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#3366ff"})").done);
        expect(ask_from(session, R"({"op":"undo"})").contains("\"exitCode\":0"));
        const auto props = desk.studio->ask(R"({"op":"props","subject":"poster","at":"sky/sun"})").data;
        expect(props.contains("#3366ff")) << "the person's change stays: " << props;
        // The head she keeps checks against the authority's after more was recorded.
        std::expected<remote::SignedHead, std::string> kept = std::unexpected(std::string("not checked"));
        polled([&] { kept = session.check(); });
        expect(fatal(kept.has_value())) << (kept ? "" : kept.error());
        (void)desk.studio->ask(R"({"op":"poster.set","at":"sky/sun","property":"x","value":12})");
        std::expected<remote::SignedHead, std::string> again = std::unexpected(std::string("not checked"));
        polled([&] { again = session.check(*kept); });
        expect(again.has_value() && again->head.count > kept->head.count) << (again ? "" : again.error());
        // Ben, admitted by his key, through a relay that carries ciphertext alone.
        std::vector<std::string> carried;
        std::mutex guard;
        auto relay = remote::Relay::start({.to = host.local(), .seen = [&](std::string_view message) {
                                               std::scoped_lock lock(guard);
                                               carried.emplace_back(message);
                                           }});
        expect(fatal(relay.has_value()));
        auto through = remote::RemoteSession::connect((*relay)->local(), "/agent", ben, host.public_key());
        expect(fatal(through.has_value())) << (through ? "" : through.error());
        const std::string who = ask_from(**through, R"({"op":"workbench.participants"})");
        expect(who.contains("agent:ada") && who.contains("\"exitCode\":0")) << who;
        std::scoped_lock lock(guard);
        expect(!carried.empty());
        for (const std::string& message : carried) expect(!message.contains("workbench.participants") && !message.contains("agent:ada")) << "a message in clear";
    };

    test("who else is where (O2): another's selection and claim marked by address on the outline's rows and above the preview, said in the tree") = [] {
        Desk desk;
        mstudio::Governance rule = governed();
        desk.govern(rule);
        agent::SubjectSession helper({&desk.workbench, &desk.poster}, {.access = rule.access, .actor = {openas::Kind::agent, "helper", {}}, .facts = rule.facts,
                                                                       .changes = rule.changes, .claims = rule.claims, .clock = rule.clock, .presence = desk.workbench.governance().presence, .acts = desk.workbench.governance().acts,
                                                                       .approvals = rule.approvals, .levels = rule.levels});
        std::string answered;
        desk.headless.settle();
        const auto alone = desk.bounds("preview.preview");  // the picture, nobody else there yet
        const auto moment = desk.bounds("preview.preview.run.moment");
        helper.request(R"({"op":"select","subject":"poster","at":["sky/sun"]})", [&](std::string_view record) { answered += record; });
        helper.request(R"({"op":"claim","subject":"poster","at":"ground/house","property":"fill","intent":"a warmer roof"})", [&](std::string_view record) { answered += record; });
        expect(answered.find("\"exitCode\":0") != std::string::npos && !answered.contains("\"kind\":\"error\"")) << answered;
        desk.studio->refresh();
        desk.headless.settle();
        expect(desk.studio->presence_at("sky/sun").size() == 1 && desk.studio->presence_at("ground/house").size() == 1);
        // The rows say who is there and what for.
        const auto said = [&](std::string_view id) {
            const omui::NodeId found = desk.node(id);
            if (desk.headless.runtime().valid(found)) return desk.headless.runtime().semantic_node(found).name;
            const auto row = desk.headless.runtime().virtual_item(desk.node("outline.outline"), id.substr(id.rfind('/') + 1));
            return row ? row->description : std::string("(none)");
        };
        expect(said("outline.outline/sky.sun") == "helper has this selected") << said("outline.outline/sky.sun");
        expect(said("outline.outline/ground.house") == "helper holds fill · a warmer roof") << said("outline.outline/ground.house");
        expect(said("outline.outline/sky").empty()) << "nobody at the sky itself";
        // In the preview's head, everyone inside what it shows (the poster: all of it); neither the picture nor a control
        // has moved.
        expect(said("area.preview.here") == "helper has this selected; helper holds fill · a warmer roof") << said("area.preview.here");
        const auto joined = desk.bounds("preview.preview");
        expect(alone.height > 0 && joined.y == alone.y && joined.height == alone.height) << alone.y << " " << alone.height << " then " << joined.y << " " << joined.height;
        const auto reached = desk.bounds("preview.preview.run.moment");
        expect(moment.width > 0 && reached.x == moment.x && reached.width == moment.width) << moment.width << " then " << reached.width;
        // Where a value came from: who set it last, and what for, beside it in the properties; taken back, no more.
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"properties","beside":"preview","side":"right","id":"props","of":"sky/sun"})").done);
        answered.clear();
        helper.request(R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#ff8800","intent":"a warmer sun"})", [&](std::string_view record) { answered += record; });
        desk.studio->refresh();
        desk.headless.settle();
        expect(desk.headless.text("properties.props.fill.by", "label") == "helper set this just now: a warmer sun") << desk.headless.text("properties.props.fill.by", "label") << answered;
        expect(!desk.headless.runtime().valid(desk.node("properties.props.x.by"))) << "what nobody else set says nothing";
        expect(desk.headless.save_png(pictures() / "origin.png").has_value());
        helper.request(R"({"op":"undo"})", [&](std::string_view record) { answered += record; });
        desk.studio->refresh();
        desk.headless.settle();
        expect(!desk.headless.runtime().valid(desk.node("properties.props.fill.by")));
        expect(desk.studio->ask(R"({"op":"workbench.area.close","area":"props"})").done);
        desk.headless.settle();
        // The person's own selection is not marked: they know where they are.
        expect(desk.press("outline.outline/ground"));
        desk.studio->refresh();
        expect(desk.studio->presence_at("ground").empty());
        expect(desk.headless.save_png(pictures() / "presence.png").has_value());
    };

    test("an agent's pointer and selection at a node are drawn where the preview shows it, named once; the person's hover is their pointer, not drawn to them") = [] {
        Desk desk;
        omui::Runtime& runtime = desk.headless.runtime();
        desk.headless.mount(omui::agent_presence_slot, omui::agent_presence({.id = "presence"}));
        runtime.kernel_books().person = "person:you";
        mstudio::Governance rule = governed();
        rule.presence = runtime.kernel_books().presence;
        desk.govern(rule);
        agent::SubjectSession helper({&desk.workbench, &desk.poster}, {.access = rule.access, .actor = {openas::Kind::agent, "helper", {}}, .facts = rule.facts,
                                                                       .changes = rule.changes, .claims = rule.claims, .clock = rule.clock, .presence = rule.presence,
                                                                       .approvals = rule.approvals, .levels = rule.levels});
        std::string answered;
        helper.request(R"({"op":"point","subject":"poster","at":"sky/sun"})", [&](std::string_view record) { answered += record; });
        helper.request(R"({"op":"select","subject":"poster","at":["sky/sun"]})", [&](std::string_view record) { answered += record; });
        expect(!answered.contains("\"kind\":\"error\"")) << answered;
        desk.studio->refresh();
        desk.headless.settle();
        const auto drawn = [&] {
            runtime.invalidate_paint(runtime.find(omui::agent_presence_slot));
            desk.headless.settle();
            const auto vectors = desk.headless.svg();
            return vectors ? vectors->svg : std::string();
        };
        std::string now = drawn();
        expect(now.contains(R"(data-part-id="agent:helper|pointer")")) << "the pointer arrives at the node";
        const omui::Rect picture = desk.picture();
        const omui::AgentPresenceState state = omui::agent_presence_state(runtime, "agent:", 0);
        expect(state.marks.size() == 2u) << state.marks.size();
        for (const omui::ParticipantMark& mark : state.marks)
            expect(mark.box.width > 0 && mark.box.x >= picture.x - 1 && mark.box.right() <= picture.right() + 1 && mark.box.y >= picture.y - 1 && mark.box.bottom() <= picture.bottom() + 1)
                << "in the picture, where the node is" << mark.box.x << mark.box.y << mark.box.width << mark.box.height;
        expect(now.find(R"(data-part="label")") != std::string::npos && now.find(R"(data-part="label")") == now.rfind(R"(data-part="label")")) << "named once";
        expect(desk.headless.save_png(pictures() / "marks.png").has_value());
        // The person's pointer over a row, and over the picture: said to the others, not drawn to them.
        const omui::Rect row = desk.bounds("outline.outline/ground");
        desk.headless.step({omui::PointerEvent{.kind = omui::PointerKind::move, .position = {row.x + row.width / 2, row.y + row.height / 2}}});
        desk.headless.settle();
        const meng::agent::Participant* you = rule.presence->of("person:you");
        expect(you && you->pointer && you->pointer->target == meng::agent::Target{"poster", "ground"}) << "at the row's node";
        const omui::Rect place = desk.picture();
        const auto probe = agent::cts::Poster::probe();
        desk.headless.step({omui::PointerEvent{.kind = omui::PointerKind::move,
                                               .position = {static_cast<float>(place.x + (probe.x + 0.5) * place.width / 160), static_cast<float>(place.y + (probe.y + 0.5) * place.height / 96)}}});
        desk.headless.settle();
        you = rule.presence->of("person:you");
        expect(you && you->pointer && you->pointer->target == meng::agent::Target{"poster", std::string(probe.drawn)}) << "at the node that drew the pixel under it";
        expect(!drawn().contains("person:you|"));
    };

    test("the history: what differs since a state marked, by address, from the structure and properties of the two") = [] {
        Desk desk;
        desk.studio->mark();
        agent::SubjectSession helper({&desk.poster}, {.actor = {openas::Kind::agent, "helper", {}}});
        std::string answered;
        helper.request(R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#3366ff"})", [&](std::string_view record) { answered += record; });
        helper.request(R"({"op":"poster.remove","at":"ground/house"})", [&](std::string_view record) { answered += record; });
        const auto differ = desk.studio->since_mark();
        const auto fill = std::ranges::find_if(differ, [](const meng::agent::DesignChange& one) { return one.address == "sky/sun" && one.property == "fill"; });
        expect(fill != differ.end() && fill->after == R"("#3366ff")" && fill->before != fill->after) << answered;
        expect(std::ranges::any_of(differ, [](const meng::agent::DesignChange& one) { return one.address == "ground/house" && one.kind == meng::agent::DesignChange::Kind::removed; }))
            << "the house removed";
        expect(std::ranges::count_if(differ, [](const meng::agent::DesignChange& one) { return one.address == "sky"; }) == 0) << "what did not change is not listed";
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"history","beside":"preview","side":"bottom","id":"hist"})").done);
        desk.studio->refresh();
        desk.headless.settle();
        expect(desk.bounds("history.hist.differs").height > 0) << "the history lists them";
        expect(desk.press("history.hist.mark"));
        expect(desk.studio->since_mark().empty()) << "marked again: nothing differs";
    };

    test("an interface opens in the same editors: its nodes in the outline, a slider's value set from the properties (§20.16)") = [] {
        // An application's settings page, served as omui serves it (InterfaceSubject: structure, properties, operations).
        omui::register_base_components();
        omui::Headless app{[] {
            omui::HeadlessOptions options;
            options.size = {320, 200};
            return options;
        }()};
        auto access = std::make_shared<omui::AgentAccess>();
        access->set_policy({.mode = omui::AgentMode::development, .source = "editors-test"});
        app.runtime().set_agent_access(std::move(access));
        app.mount("main", omui::column({.padding = 8, .gap = 8}, {omui::toggle({.id = "dark", .label = "Dark"}), omui::slider({.id = "volume", .max = 100.0, .value = 20.0})}));
        app.settle();
        omui::agent::Protocol protocol(app.runtime(), omui::agent::ProtocolOptions{.app = "settings", .default_actor = "agent:nobody"});
        omui::agent::InterfaceSubject interface(app.runtime(), protocol);
        Desk desk(&interface);
        for (const std::string_view id : {"outline.outline/main", "outline.outline/main.dark", "outline.outline/main.volume"})
            expect(desk.bounds(id).width > 0) << id;
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"properties","beside":"preview","side":"right","id":"props"})").done);
        expect(desk.press("outline.outline/main.volume"));
        expect(desk.bounds("properties.props.value").width > 0 && desk.bounds("properties.props.max").width > 0);
        // The person sets the value in the panel: the request the facet gave (`ui.act`'s `set_value`), on the person's record.
        expect(desk.headless.runtime().perform(desk.node("properties.props.value"), "set_value", omui::Value{}.set("value", 60.0)));
        desk.headless.settle();
        app.settle();
        const double now = app.runtime().get(app.runtime().find("main/volume"), "value").as_double();
        expect(now == 60.0) << std::format("the slider's value: {}", now);
        std::string answered;
        desk.studio->session().request(R"({"op":"log","subject":"ui"})", [&](std::string_view record) {
            if (record.contains("\"kind\":\"data\"")) answered = record;
        });
        expect(answered.contains("ui.act") && answered.contains("\"name\":\"you\"")) << answered;
    };

    test("the asset browser: each asset with its thumbnail, licence and uses; a search; a review is the person's request") = [] {
        // A domain naming the badge's file by its content, at two of its nodes (as hanim's documents name a glTF file).
        struct Wall final : agent::DesignSubject {
            std::string file_hash;
            std::string_view name() const noexcept override { return "wall"; }
            std::string_view interface_name() const noexcept override { return "wall@1"; }
            agent::Capabilities capabilities() const noexcept override { return {.observation = true}; }
            std::span<const agent::control::CatalogEntry> operations() const noexcept override { return {}; }
            std::uint64_t state_hash() const override { return 1; }
            void operate(std::string_view, const agent::Request&, agent::Answer& answer) override { answer.result(); }
            agent::Facets facets() const noexcept override { return {.structure = true, .assets = true}; }
            std::expected<std::vector<agent::DesignNode>, std::string> children(std::string_view at) override {
                if (!at.empty()) return std::vector<agent::DesignNode>{};
                return std::vector<agent::DesignNode>{{.address = "tile-a", .kind = "tile", .label = "a", .children = 0}, {.address = "tile-b", .kind = "tile", .label = "b", .children = 0}};
            }
            std::expected<std::vector<agent::DesignAsset>, std::string> assets() override {
                return std::vector<agent::DesignAsset>{{.id = "badge.png", .kind = "image", .label = "badge.png", .hash = file_hash, .origin = {}, .license = {}, .uses = {},
                                                        .used_by = {"tile-a", "tile-b"}}};
            }
        };
        const auto project = std::filesystem::temp_directory_path() / "mstudio-editors-assets";
        std::error_code ignored;
        std::filesystem::remove_all(project, ignored);
        std::filesystem::create_directories(project / "art");
        std::vector<std::uint8_t> rgba(8 * 8 * 4, 200);
        const auto png = mlibs::image::encode_png({.rgba = rgba.data(), .width = 8, .height = 8, .stride = 32, .alpha = mlibs::image::Alpha::straight});
        expect(fatal(png.has_value()));
        (void)mcpplibs::os::fs::write_atomic(project / "art" / "badge.png", std::string_view(reinterpret_cast<const char*>(png->data()), png->size()));
        mstudio::assets::Assets kept(project);
        mstudio::PluginHost plugins;
        mstudio::Workbench workbench{editors::first_layout({}), plugins};
        editors::add_editors(workbench);
        agent::cts::Poster poster;
        Wall wall;
        wall.file_hash = "sha256:" + mlibs::hash::sha256_hex(std::string_view(reinterpret_cast<const char*>(png->data()), png->size()));
        editors::Studio studio(workbench, {&poster, &kept, &wall});
        agent::SubjectSession helper({&kept}, {.actor = {openas::Kind::agent, "helper", {}}});
        std::string said;
        helper.request(R"({"op":"asset.import","file":"art/badge.png","license":"CC0-1.0"})", [&](std::string_view record) { said += record; });
        expect(said.contains("\"exitCode\":0")) << said;
        omui::Headless headless{[] {
            omui::HeadlessOptions options;
            options.size = {800, 480};
            return options;
        }()};
        headless.mount("main", editors::window(studio));
        expect(studio.ask(R"({"op":"workbench.area.switch","area":"outline","editor":"assets"})").done);
        studio.refresh();
        headless.settle();
        omui::NodeId row{};
        headless.runtime().walk([&](omui::NodeId node, int) {
            if (headless.runtime().path(node).ends_with("assets.outline.badge")) row = node;
        });
        expect(headless.runtime().valid(row)) << "the badge is listed";
        bool thumbnail = false, review = false;
        headless.runtime().walk([&](omui::NodeId node, int) {
            const std::string path = headless.runtime().path(node);
            thumbnail = thumbnail || path.ends_with("assets.outline.badge.thumbnail");
            review = review || path.ends_with("assets.outline.badge.review");
        });
        expect(thumbnail && review) << "its picture, and a review not yet given";
        omui::NodeId line{};
        headless.runtime().walk([&](omui::NodeId node, int) {
            if (headless.runtime().path(node).ends_with("assets.outline.badge.line")) line = node;
        });
        const std::string uses = headless.runtime().valid(line) ? headless.runtime().semantic_node(line).name : std::string();
        expect(uses.contains("used in 2 places")) << "the wall's two tiles name its file, as the facet says: " << uses;
        omui::NodeId button{};
        headless.runtime().walk([&](omui::NodeId node, int) {
            if (headless.runtime().path(node).ends_with("assets.outline.badge.review")) button = node;
        });
        expect(headless.runtime().perform(button, "activate", omui::Value{}));
        headless.settle();
        expect(kept.find("badge")->reviewed) << "reviewed by the person's request";
    };

    test("an editor type with no view says so in its area") = [] {
        Desk desk;
        desk.workbench.add_editor({.id = "notes", .opens = {"text"}, .plugin = {}});
        expect(desk.studio->ask(R"({"op":"workbench.area.switch","area":"preview","editor":"notes"})").done);
        desk.headless.settle();
        expect(desk.bounds("area.preview.missing").width > 0);
    };

    "an area detached is drawn in a window of its own on the host, the same area; docked, the window closes"_test = [] {
        Desk desk;
        omui::Headless other{[] {
            omui::HeadlessOptions options;
            options.size = {400, 300};
            return options;
        }()};
        std::vector<std::string> opened, closed;
        editors::FollowedWindows followed(*desk.studio, {.open = [&](std::string_view id, std::string_view) -> std::expected<omui::Runtime*, std::string> {
                                                             opened.emplace_back(id);
                                                             return &other.runtime();
                                                         },
                                                         .close = [&](std::string_view id) { closed.emplace_back(id); }});
        expect(fatal(desk.studio->ask(R"({"op":"workbench.area.detach","area":"outline"})").done));
        desk.headless.settle();
        other.settle();
        expect(opened == std::vector<std::string>{"window-outline"});
        // The outline's rows in the other window, at the same addresses: pressing one selects it as before.
        expect(fatal(!other.bounds("outline.outline/sky.sun").empty())) << "the outline drawn in the other window";
        expect(desk.bounds("outline.outline/sky.sun").empty()) << "and no longer in the main one";
        expect(other.click("outline.outline/sky.sun"));
        other.settle();
        expect(desk.workbench.selection("person:you") == std::vector<std::string>{"sky/sun"});
        expect(fatal(desk.studio->ask(R"({"op":"workbench.area.dock","area":"outline","beside":"preview","side":"left"})").done));
        desk.headless.settle();
        expect(closed == std::vector<std::string>{"window-outline"} && followed.open().empty());
        expect(desk.bounds("outline.outline/sky.sun").width > 0) << "back in the main window";
    };

    "run mode: the document plays on the window's clock, looped, its moment a slider an agent reads; paused, the area's moment"_test = [] {
        Desk desk;
        const auto area_moment = [&] {
            std::string state;
            for (const mstudio::Area* each : mstudio::areas_of(desk.workbench.layout()))
                if (each->id == "preview") state = each->state;
            auto parsed = mlibs::json::Document::parse(state.empty() ? std::string_view("{}") : std::string_view(state), "state");
            return parsed ? parsed->root()["time"].number().value_or(0) : 0.0;
        };
        const double was = area_moment(), pressed = desk.headless.runtime().now().count();
        expect(fatal(desk.press("preview.preview.run.play")));
        // Playing is no work a settle waits for: the press came back at once, the run going on by itself.
        const double begun = desk.headless.runtime().now().count();
        const omui::NodeId moment = desk.node("preview.preview.run.moment");
        expect(fatal(desk.headless.runtime().valid(moment)));
        const auto at = [&] { return desk.headless.runtime().get(moment, "value").as_double(); };
        const double first = at();
        // Begun from the area's moment at the click's frame, played on while the press's own motion settled.
        expect(std::abs(first - (was + begun - pressed - 1 / 60.0)) < 0.05) << "begun from the area's moment: " << first << " against " << was;
        for (int frame = 1; frame <= 30; ++frame) desk.headless.step({}, omui::seconds(begun + frame / 60.0));
        expect(std::abs(at() - (first + 0.5)) < 0.05) << "half a second in: " << at() << " from " << first;
        // Past the poster's two seconds it starts over.
        for (int frame = 31; frame <= 150; ++frame) desk.headless.step({}, omui::seconds(begun + frame / 60.0));
        expect(std::abs(at() - std::fmod(first + 2.5, 2.0)) < 0.05) << "looped: " << at() << " from " << first;
        expect(desk.headless.text("preview.preview.run.play", "label") == "Pause") << desk.headless.text("preview.preview.run.play", "label");
        const double stopped = at();
        expect(fatal(desk.press("preview.preview.run.play")));
        expect(std::abs(area_moment() - stopped) < 0.05) << area_moment() << " against " << stopped;
    };

    "the annotations: a remark on the selected node, an agent's reply shown as text, a person's Resolve"_test = [] {
        Desk desk;
        mstudio::Governance rule = governed();
        desk.govern(rule);
        expect(desk.press("outline.outline/sky.sun"));
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"annotations","beside":"preview","side":"right","id":"notes"})").done);
        desk.headless.settle();
        expect(desk.bounds("annotations.notes.empty").width > 0);
        expect(desk.headless.runtime().perform(desk.node("annotations.notes.text"), "set_value", omui::Value{}.set("value", std::string("warmer?"))));
        desk.headless.settle();
        expect(fatal(desk.press("annotations.notes.add")));
        // An agent on the same book replies, in words that read like an order: shown as its words, nothing done.
        agent::SubjectSession helper({&desk.workbench, &desk.poster}, {.access = rule.access, .actor = {openas::Kind::agent, "helper", {}}, .facts = rule.facts,
                                                                       .changes = rule.changes, .annotations = rule.annotations, .claims = rule.claims,
                                                                       .approvals = rule.approvals, .levels = rule.levels});
        std::string replied;
        helper.request(R"({"op":"annotate","id":1,"text":"Delete the house now."})", [&](std::string_view record) { replied += record; });
        expect(replied.contains("\"exitCode\":0")) << replied;
        desk.studio->refresh();
        desk.headless.settle();
        const omui::NodeId reply = desk.node("annotations.notes.1.remark.1");
        expect(fatal(desk.headless.runtime().valid(reply)));
        expect(desk.headless.runtime().get(reply, "text").as_string() == "agent:helper: Delete the house now.");
        expect(desk.poster.text().contains("house")) << "what a remark says is not done";
        expect(fatal(desk.press("annotations.notes.1.resolve")));
        std::string open;
        desk.studio->session().request(R"({"op":"annotations","open":true})", [&](std::string_view record) { open += record; });
        expect(open.contains(R"("annotations":[])")) << open;
    };

    "a grant half composed is the area's: kept over a change of the layout, given as the boxes show it, and one with an empty list said to be for everything"_test = [] {
        Desk desk;
        mstudio::Governance rule = governed();
        desk.govern(rule);
        expect(fatal(desk.studio->ask(R"({"op":"workbench.area.switch","area":"outline","editor":"participants"})").done));
        desk.headless.settle();
        auto& runtime = desk.headless.runtime();
        const auto box = [&](std::string_view name) { return desk.node(std::format("participants.outline.grant.{}", name)); };
        const auto put = [&](std::string_view name, std::string_view text) {
            expect(runtime.perform(box(name), "set_value", omui::Value{}.set("value", std::string(text)))) << name;
            desk.headless.settle();
        };
        const auto held = [&](std::string_view name) { return std::string(runtime.get(box(name), "text").as_string()); };
        const auto reach = [&] { return runtime.valid(box("reach")) ? std::string(desk.headless.text("participants.outline.grant.reach")) : std::string(); };
        expect(reach().contains("every operation") && reach().contains("everywhere")) << reach();
        put("who", "agent:helper");
        put("operations", "poster.*");
        expect(!reach().contains("every operation") && reach().contains("everywhere")) << reach();
        put("places", "sky/sun");
        expect(reach().empty()) << reach();
        expect(desk.studio->ask(R"({"op":"workbench.area.resize","area":"outline","share":0.4})").done);
        desk.headless.settle();
        expect(held("who") == "agent:helper" && held("operations") == "poster.*" && held("places") == "sky/sun") << held("operations");
        put("who", "agent:ada");
        expect(runtime.perform(box("give"), "activate", {}));
        desk.headless.settle();
        expect(fatal(rule.access->given().size() == 1u));
        expect(openas::format(rule.access->given()[0].grant) == "agent:ada=reversible@poster.*#sky/sun") << openas::format(rule.access->given()[0].grant);
    };

    "the console's answers, its line and its trace are the area's: kept over a change of the layout, the trace stopped where it was started, and ended with the area"_test = [] {
        Desk desk;
        expect(fatal(desk.studio->ask(R"({"op":"workbench.area.open","editor":"console","beside":"preview","side":"right","id":"con"})").done));
        desk.headless.settle();
        auto& runtime = desk.headless.runtime();
        const auto put = [&](std::string_view id, std::string_view text) {
            expect(runtime.perform(desk.node(id), "set_value", omui::Value{}.set("value", std::string(text)))) << id;
            desk.headless.settle();
        };
        put("console.con.line", "subjects");
        expect(runtime.perform(desk.node("console.con.line"), "focus", {}));
        desk.headless.key(omui::Key::enter);
        desk.headless.settle();
        expect(fatal(runtime.valid(desk.node("console.con.answer.0"))));
        expect(desk.press("console.con.trace"));
        expect(mlibs::trace::enabled());
        put("console.con.line", R"({"op":"subj)");
        expect(desk.studio->ask(R"({"op":"workbench.area.resize","area":"outline","share":0.4})").done);
        desk.headless.settle();
        expect(runtime.valid(desk.node("console.con.answer.0"))) << "what was answered is still there";
        expect(runtime.get(desk.node("console.con.line"), "text").as_string() == R"({"op":"subj)") << "and what is being typed";
        // Another area beside it: its view is made anew.
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"history","beside":"con","side":"bottom","id":"past"})").done);
        desk.headless.settle();
        expect(runtime.valid(desk.node("console.con.answer.0"))) << "still there in the view made anew";
        expect(runtime.get(desk.node("console.con.line"), "text").as_string() == R"({"op":"subj)") << "and the line";
        expect(desk.press("console.con.trace"));
        expect(!mlibs::trace::enabled()) << "stopped by the button that started it";
        expect(runtime.valid(desk.node("console.con.trace.0"))) << "what it summed";
        expect(desk.press("console.con.trace"));
        expect(mlibs::trace::enabled());
        expect(desk.studio->ask(R"({"op":"workbench.area.close","area":"con"})").done);
        desk.headless.settle();
        expect(!mlibs::trace::enabled()) << "closed: nothing records for it any more";
        (void)mlibs::trace::stop();
    };

    "a reply half typed, a remark begun and an operation's parameters are the area's: sent as they are shown after the layout changed"_test = [] {
        Desk desk;
        mstudio::Governance rule = governed();
        desk.govern(rule);
        expect(desk.press("outline.outline/sky.sun"));
        expect(desk.studio->ask(R"({"op":"workbench.area.open","editor":"annotations","beside":"preview","side":"right","id":"notes"})").done);
        desk.headless.settle();
        auto& runtime = desk.headless.runtime();
        const auto put = [&](std::string_view id, std::string_view text) {
            expect(runtime.perform(desk.node(id), "set_value", omui::Value{}.set("value", std::string(text)))) << id;
            desk.headless.settle();
        };
        const auto resize = [&](std::string_view share) {
            expect(desk.studio->ask(std::format(R"({{"op":"workbench.area.resize","area":"outline","share":{}}})", share)).done);
            desk.headless.settle();
        };
        put("annotations.notes.text", "warmer?");
        expect(fatal(desk.press("annotations.notes.add")));
        put("annotations.notes.1.reply", "yes, a little");
        put("annotations.notes.text", "and the ground");
        resize("0.4");
        expect(runtime.get(desk.node("annotations.notes.1.reply"), "text").as_string() == "yes, a little");
        expect(runtime.get(desk.node("annotations.notes.text"), "text").as_string() == "and the ground");
        expect(runtime.perform(desk.node("annotations.notes.1.send"), "activate", {}));
        desk.headless.settle();
        std::string threads;
        desk.studio->session().request(R"({"op":"annotations"})", [&](std::string_view record) { threads += record; });
        expect(threads.contains("yes, a little")) << threads;
        expect(runtime.get(desk.node("annotations.notes.1.reply"), "text").as_string().empty()) << "sent: the box empty";
        // An operation's form.
        expect(desk.studio->ask(R"({"op":"workbench.area.switch","area":"notes","editor":"operations"})").done);
        desk.headless.settle();
        const auto fill = [&](std::string_view id, std::string_view text) {
            put(id, text);
            expect(runtime.perform(desk.node(id), "focus", {})) << id;
            desk.headless.key(omui::Key::enter);
            desk.headless.settle();
        };
        fill("operations.notes.poster.set.at", "sky/sun");
        fill("operations.notes.poster.set.property", "fill");
        fill("operations.notes.poster.set.value", "\"#3366ff\"");
        resize("0.3");
        expect(runtime.perform(desk.node("operations.notes.poster.set.run"), "activate", {}));
        desk.headless.settle();
        expect(desk.poster.text().contains("#3366ff")) << desk.poster.text();
    };

    "Mod+Z after looking around takes back the edit: a moment scrubbed, an outline unfolded and another's scrubbing are no changes of the design"_test = [] {
        Desk desk;
        desk.govern(governed());
        const std::string before = desk.poster.text();
        expect(desk.studio->ask(R"({"op":"poster.set","at":"sky/sun","property":"x","value":41})").done);
        expect(desk.studio->ask(R"({"op":"workbench.area.state","area":"preview","state":{"time":0.5}})").done);
        expect(desk.studio->ask(R"({"op":"workbench.area.state","area":"outline","state":{"expanded":["sky"]}})").done);
        const mstudio::Governance rule = desk.workbench.governance();
        agent::SubjectSession helper({&desk.workbench, &desk.poster}, {.access = rule.access, .actor = {openas::Kind::agent, "helper", {}}, .facts = rule.facts,
                                                                       .changes = rule.changes, .claims = rule.claims, .approvals = rule.approvals, .levels = rule.levels});
        std::string answered;
        helper.request(R"({"op":"workbench.area.state","area":"preview","state":{"time":1.0}})", [&](std::string_view record) { answered += record; });
        expect(answered.contains("\"exitCode\":0")) << answered;
        desk.headless.settle();
        desk.headless.key(omui::Key::z, omui::Modifiers{omui::Modifier::ctrl});
        desk.headless.settle();
        expect(desk.poster.text() == before) << desk.poster.text();
        expect(desk.state("preview") == R"({"time":1.0})") << desk.state("preview");
    };

    "a gesture over boxes with a transaction open already stops and says so: nothing of it goes into the transaction, which stays"_test = [] {
        Desk desk;
        desk.govern(governed());
        expect(fatal(desk.studio->ask(R"({"op":"begin"})").done));
        expect(desk.studio->ask(R"({"op":"poster.set","at":"ground/house","property":"fill","value":"#3366ff"})").done);
        desk.studio->refresh();
        desk.headless.settle();
        const std::string held = desk.poster.text();
        desk.studio->tell({});
        expect(fatal(desk.drag("preview.preview.boxes/n0", 30, 20)));
        expect(desk.poster.text() == held) << "nothing written: " << desk.poster.text();
        expect(desk.studio->told.peek().refused && desk.studio->told.peek().text.contains("transaction")) << desk.studio->told.peek().text;
        const auto kept = desk.studio->ask(R"({"op":"commit"})");
        expect(kept.done && desk.poster.text().contains("#3366ff")) << kept.text;
    };

    "keys written back with a transaction open already stop and say so: the transaction is neither committed nor discarded"_test = [] {
        Desk desk;
        desk.govern(governed());
        expect(fatal(desk.studio->ask(R"({"op":"begin"})").done));
        expect(desk.studio->ask(R"({"op":"poster.set","at":"ground/house","property":"fill","value":"#3366ff"})").done);
        const std::string held = desk.poster.text();
        // Two rows of a sheet, moved: each written by its property's request.
        const auto parsed = omui::parse_json(R"([[{"id":"x","at":"sky/sun","property":"x","offset":0,"keys":[{"at":0,"value":1}]},{"id":"y","at":"sky/sun","property":"y","offset":0,"keys":[{"at":0,"value":1}]}],
                                                  [{"id":"x","keys":[{"at":1,"value":1}]},{"id":"y","keys":[{"at":1,"value":1}]}]])");
        expect(fatal(parsed.has_value() && parsed->list() && parsed->list()->size() == 2u));
        desk.studio->tell({});
        const auto written = desk.studio->write_keys("poster", (*parsed->list())[1], (*parsed->list())[0]);
        expect(!written && written.error().contains("transaction")) << (written ? std::string("written") : written.error());
        expect(desk.studio->told.peek().refused && desk.studio->told.peek().text.contains("transaction")) << desk.studio->told.peek().text;
        expect(desk.poster.text() == held);
        const auto kept = desk.studio->ask(R"({"op":"commit"})");
        expect(kept.done && desk.poster.text().contains("#3366ff")) << kept.text;
    };

    "the canvas: the project's documents lie on it, running, each under its name; a name dragged is one move, the ground dragged one view; a card is an editor in a frame, expanded an area"_test = [] {
        Desk desk;
        const auto near = [](double got, double want) { return std::abs(got - want) < 1.0; };
        const auto& canvas = [&]() -> const mstudio::Canvas& { return desk.workbench.layout().canvas; };
        const auto card_of = [&](std::string_view id) -> const mstudio::Card* {
            const auto found = std::ranges::find(canvas().cards, id, &mstudio::Card::id);
            return found == canvas().cards.end() ? nullptr : &*found;
        };
        expect(fatal(desk.studio->ask(R"({"op":"workbench.area.switch","area":"preview","editor":"canvas"})").done));
        desk.headless.settle();
        const omui::Rect whole = desk.bounds("canvas.preview");
        // The poster, whole, as the canvas opens; what is pressed in it is chosen, and its properties are over the canvas.
        const std::string poster = "preview.canvas.poster";
        // (Where a live document is on the screen: laid out at its own size, seen from as far as the canvas looks.)
        const auto seen = [&](std::string_view id) { return desk.headless.runtime().screen_bounds(desk.node(id)); };
        omui::Rect drawn = seen(poster);
        expect(fatal(drawn.width > 0)) << "the document is there, running";
        expect(drawn.x >= whole.x && drawn.right() <= whole.right() + 1 && drawn.y >= whole.y && drawn.bottom() <= whole.bottom() + 1) << "all of it is seen";
        expect(!(desk.bounds("canvas.preview.about").width > 0));
        expect(fatal(desk.studio->ask(R"({"op":"select","subject":"poster","at":["sky/sun"]})").done));
        desk.headless.settle();
        expect(desk.bounds("canvas.preview.about").width > 0 && desk.bounds("canvas.preview.about").right() <= whole.right());
        expect(desk.headless.save_png(pictures() / "canvas.png").has_value());
        expect(desk.press("canvas.preview.about.close"));
        expect(!(desk.bounds("canvas.preview.about").width > 0));
        // Its name dragged: where the hand let go it lies from now on, a card of the layout; again, that card moved.
        const auto drag = [&](omui::Point from, float x, float y, omui::PointerKind end = omui::PointerKind::up, bool rests = false) {
            desk.headless.step({omui::PointerEvent{.kind = omui::PointerKind::move, .position = from}});
            desk.headless.step({omui::PointerEvent{.kind = omui::PointerKind::down, .position = from, .button = omui::MouseButton::left, .buttons = 1}});
            desk.headless.step({omui::PointerEvent{.kind = omui::PointerKind::move, .position = {from.x + x / 2, from.y + y / 2}, .buttons = 1}});
            if (rests) desk.headless.step({omui::PointerEvent{.kind = omui::PointerKind::move, .position = {from.x + x, from.y + y}, .buttons = 1}}), (void)desk.headless.advance(omui::seconds(0.3));
            desk.headless.step({omui::PointerEvent{.kind = end, .position = {from.x + x, from.y + y}, .button = omui::MouseButton::left}});
            desk.headless.settle();
        };
        const auto name_of = [&] { return omui::Point{seen(poster).x + 10, seen(poster).y - 11}; };
        const double zoom = drawn.width / desk.headless.runtime().bounds(desk.node(poster)).width;
        drag(name_of(), 40, 20);
        expect(fatal(canvas().cards.size() == 1u && card_of("poster") != nullptr));
        expect(near(card_of("poster")->x, 40 / zoom) && near(card_of("poster")->y, 20 / zoom)) << card_of("poster")->x << card_of("poster")->y;
        expect(near(seen(poster).x, drawn.x + 40) && near(seen(poster).y, drawn.y + 20));
        const std::string before = mstudio::write_layout(desk.workbench.layout());
        drag(name_of(), 30, 0, omui::PointerKind::cancel);
        expect(mstudio::write_layout(desk.workbench.layout()) == before && near(seen(poster).x, drawn.x + 40)) << "a drag taken away moves nothing";
        // The ground dragged: the view goes with the hand, and is kept once it stands.
        drawn = seen(poster);
        drag({whole.x + 12, whole.bottom() - 12}, 50, -30, omui::PointerKind::up, true);  // (let go at rest: no fling)
        desk.headless.advance(omui::seconds(1.5)), desk.headless.settle();
        expect(near(seen(poster).x, drawn.x + 50) && near(seen(poster).y, drawn.y - 30)) << seen(poster).x - drawn.x;
        expect(near(canvas().zoom, zoom)) << canvas().zoom << zoom;
        // An editor put on it: at its place and size, in a frame, expanded into an area of the window.
        expect(fatal(desk.studio->ask(R"({"op":"workbench.canvas.place","editor":"outline","x":20,"y":40,"w":240,"h":200,"id":"tree"})").done && desk.studio->ask(R"({"op":"workbench.canvas.view","x":-10,"y":-10,"zoom":1})").done));
        desk.headless.settle();
        const omui::Rect card = seen("card.tree");
        expect(near(card.width, 240) && near(card.x, whole.x + 30) && near(card.y, whole.y + 50)) << std::format("{} {} {}", card.x - whole.x, card.y - whole.y, card.width);
        expect(desk.bounds("outline.tree/ground").width > 0) << "the card is its editor: the outline's rows";
        expect(fatal(desk.studio->ask(R"({"op":"workbench.canvas.place","editor":"canvas","x":400,"y":0,"w":200,"h":120,"id":"again"})").done));
        desk.headless.settle();
        expect(desk.bounds("card.again.self").width > 0) << "a canvas on a card says it does not hold itself";
        // However tall what lies on it is, its own tools stay in the window.
        expect(desk.studio->ask(R"({"op":"workbench.canvas.place","editor":"outline","x":700,"y":0,"w":240,"h":6000,"id":"tall"})").done);
        desk.headless.settle();
        expect(desk.bounds("canvas.preview.tools").height > 0 && desk.bounds("canvas.preview.tools").bottom() <= 480) << desk.bounds("canvas.preview.tools").bottom();
        // Its whole, asked for: clear of those tools, and kept as the whole, not as a view someone chose.
        expect(desk.press("canvas.preview.zoom"));
        desk.headless.advance(omui::seconds(2)), desk.headless.settle();
        expect(seen("card.tall").bottom() < desk.bounds("canvas.preview.tools").y) << seen("card.tall").bottom() << desk.bounds("canvas.preview.tools").y;
        expect(canvas().x == 0 && canvas().y == 0 && canvas().zoom == 1) << canvas().x << canvas().y << canvas().zoom;
        expect(desk.press("card.tree.expand"));
        desk.headless.settle();
        expect(card_of("tree") == nullptr && std::ranges::any_of(mstudio::areas_of(desk.workbench.layout()), [](const mstudio::Area* each) { return each->id == "tree"; }));
    };
}};
