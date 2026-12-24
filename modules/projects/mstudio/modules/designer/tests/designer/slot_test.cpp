// The designer in omui's designer slot, on TypeScript: the slot's suite (omui.player.cts — an edit on screen the frame
// after its answer, commit, discard, a refusal with its way out) with this designer linked, and Live Design's
// structured verbs editing the TypeScript where each node was built (design.locate, set, insert, remove, commit).
import std;
import mcpplibs.mtest;
import mlibs.testing;
import mlibs.ts;
import mcpplibs.os;
import meng.agent;
import omui.core;
import omui.view;
import omui.player;
import omui.player.cts;
import omui.host.headless;
import omui.lang.js;
import omui.entry.player;
import omui.ui.base;
import omui.agent;
import mstudio.designer;

using namespace mcpplibs::mtest;
namespace lang = omui::lang;

namespace {

omui::player::Manifest manifest_of(const std::filesystem::path& dir, std::string_view id) {
    omui::player::Manifest manifest;
    manifest.id = std::string(id);
    manifest.base = dir;
    manifest.scripts = {{"ts", "app.ts"}};
    return manifest;
}

// A TypeScript application in development mode on a headless host: its scripts on their own thread, waited for.
class TypeScriptApp final : public omui::player::cts::Application {
public:
    explicit TypeScriptApp(const std::filesystem::path& dir)
        : host_(omui::HeadlessOptions{.level = omui::HeadlessLevel::pixels, .size = {240, 120}}),
          player_(host_.runtime(), manifest_of(dir, "org.openmui.designer-slot"), {lang::js::typescript()},
                  {.design = true, .twin = omui::twins(manifest_of(dir, "org.openmui.designer-slot"))}) {
        expect(player_.start().has_value());
    }
    omui::Runtime& runtime() override { return host_.runtime(); }
    omui::player::Player& player() override { return player_; }
    void settle() override {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!player_.idle() && std::chrono::steady_clock::now() < deadline) {
            (void)host_.step();
            (void)lang::js::let_page_run();  // the script thread's
        }
        host_.settle();
    }
    void frame() override { (void)host_.step(); }
    std::vector<std::uint8_t> picture() override {
        const auto bytes = host_.pixels().bytes();
        return {bytes.begin(), bytes.end()};
    }
    omui::Headless& host() { return host_; }

private:
    omui::Headless       host_;
    omui::player::Player player_;
};

std::string file_text(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

std::string name_of(omui::Headless& host, std::string_view id) {
    auto node = host.tree().node(id);
    return node ? node->name : std::string("<none>");
}

}  // namespace

static UTest cases{"designer.slot", [] {
    omui::register_base_components();
    omui::player::cts::declare({.make = [](const std::filesystem::path& dir) -> std::unique_ptr<omui::player::cts::Application> {
                                    return std::make_unique<TypeScriptApp>(dir);
                                },
                                .first = "import { text, mount } from \"openmui\";\nmount(\"main\", text({ id: \"title\", text: \"First\" }));\n",
                                .second = "import { text, mount } from \"openmui\";\nmount(\"main\", text({ id: \"title\", text: \"Second, longer\" }));\n",
                                .broken = "import { text, mount } from \"openmui\";\nmount(\"main\", text({ id: \"title\", text: \"First\" ));\n"},
                               {.subject = "mstudio.designer"});

    "Live Design's structured operations edit the TypeScript where each node was built: set, insert, remove — then commit writes it"_test = [] {
        const auto dir = mlibs::testing::scratch_dir("designer-structured");
        const std::string source = R"ts(import { column, text, button, mount } from "openmui";
const title: string = "Settings";
mount("main", column({ gap: 8 }, [
  text({ id: "title", text: title }),
  button({ id: "save", text: "Save" }),
  text({ id: "note", text: "Changes apply at once" }),
]));
)ts";
        std::ofstream(dir / "app.ts", std::ios::binary) << source;
        TypeScriptApp app(dir);
        app.settle();
        omui::Headless& host = app.host();
        expect(eq(name_of(host, "main/save"), std::string("Save")));
        const auto invoke = [&](std::string_view verb, omui::Value args) {
            omui::Invocation call;
            call.args = std::move(args);
            call.actor = {"agent", "designer", {}};
            const omui::Envelope answer = host.runtime().verbs().invoke(verb, call);
            app.settle();
            return std::pair{answer.exit_code().value_or(-1), answer.data_value() ? *answer.data_value() : omui::Value{}};
        };
        const auto text_of = [&] {
            const auto sources = invoke("design.sources", omui::Value(omui::Value::Map{})).second;
            return std::string(sources.get("scripts")->list()->front().get("text")->as_string());
        };

        // Where the save button was built, then a property set there.
        const auto [located, place] = invoke("design.locate", omui::Value{}.set("node", "main/save"));
        expect(eq(located, 0) && place.get("line")->as_int() == 5) << place.json();
        const auto [set, set_answer] = invoke("design.set", omui::Value{}.set("node", "main/save").set("props", omui::Value{}.set("text", "Save all")));
        expect(eq(set, 0)) << set_answer.json();
        expect(eq(name_of(host, "main/save"), std::string("Save all"))) << "run at once";
        expect(text_of().contains(R"(  button({ id: "save", text: "Save all" }),)")) << text_of();
        expect(set_answer.get("source") && set_answer.get("source")->get("line")->as_int() == 5 &&
               set_answer.get("source")->get("before")->as_string() == R"(  button({ id: "save", text: "Save" }),)")
            << set_answer.json();
        // A child inserted after the title into the column (found by its line), laid out as its siblings; the note removed with its line.
        const auto [column_found, column_place] = invoke("design.locate", omui::Value{}.set("path", "app.ts").set("line", 3));
        const std::string column_id = column_found == 0 && !column_place.get("nodes")->list()->empty()
                                          ? std::string(column_place.get("nodes")->list()->front().get("node")->as_string())
                                          : std::string();
        expect(!column_id.empty()) << column_place.json();
        const auto [added, added_answer] =
            invoke("design.insert", omui::Value{}.set("parent", column_id).set("code", R"(text({ id: "hint", text: "Saved on every change" }))").set("index", 1));
        expect(eq(added, 0)) << added_answer.json();
        expect(eq(name_of(host, "main/hint"), std::string("Saved on every change")));
        expect(text_of().contains("  text({ id: \"title\", text: title }),\n  text({ id: \"hint\", text: \"Saved on every change\" }),\n  button(")) << text_of();
        const auto [removed, removed_answer] = invoke("design.remove", omui::Value{}.set("node", "main/note"));
        expect(eq(removed, 0)) << removed_answer.json();
        expect(eq(name_of(host, "main/note"), std::string("<none>")));
        expect(!text_of().contains("Changes apply at once") && text_of().contains("Save all\" }),\n]));")) << text_of();
        // A change of looks alone: nothing changes in meaning; it is seen at the node its line draws, and its maker's words are said there.
        const auto [looked, look] = invoke("design.edit", omui::Value{}.set("path", "app.ts").set("find", "id: \"save\", text").set("put", "id: \"save\", width: 140, text").set("say", "Room for its words"));
        expect(eq(looked, 0) && look.get("changes")->get("changed")->list()->empty()) << look.json();
        expect(look.get("node") && eq(std::string(look.get("node")->as_string()), std::string("main/save"))) << look.json();
        const auto notes = host.runtime().agent_notes();
        expect(!notes.empty() && notes.back().node == "main/save" && notes.back().text == "Room for its words") << (notes.empty() ? std::string("no note") : notes.back().text);
        // The file is untouched until commit writes it — the TypeScript the one source.
        expect(eq(file_text(dir / "app.ts"), source));
        const auto [committed, commit_answer] = invoke("design.commit", omui::Value(omui::Value::Map{}));
        expect(eq(committed, 0)) << commit_answer.json();
        expect(eq(file_text(dir / "app.ts"), text_of()));
        auto checked = mlibs::ts::compile(dir / "app.ts");
        expect(checked.has_value()) << (checked ? "" : checked.error().text()) << " — what was written still compiles";
    };
    "several at once, by place (LD10, D-488): two properties both kept, one property told, a claim holds the text, a merged text keeps what the other expects"_test = [] {
        const auto dir = mlibs::testing::scratch_dir("designer-places");
        const std::string source = R"ts(import { column, row, text, button, mount } from "openmui";
const accent: string = "Save";
mount("main", column({ gap: 8 }, [
  text({ id: "title", text: "Settings" }),
  row({ id: "bar" }, [button({ id: "save", text: accent }), button({ id: "cancel", text: "Cancel" })]),
]));
)ts";
        std::ofstream(dir / "app.ts", std::ios::binary) << source;
        TypeScriptApp app(dir);
        app.settle();
        omui::Headless& host = app.host();
        const auto as = [&](std::string_view who, std::string_view verb, omui::Value args) {
            omui::Invocation call;
            call.args = std::move(args);
            call.actor = {who == "ana" ? "person" : "agent", std::string(who), {}};
            omui::Envelope answer = host.runtime().verbs().invoke(verb, call);
            app.settle();
            return answer;
        };
        const auto ok = [](const omui::Envelope& answer) { return answer.exit_code().value_or(-1) == 0; };
        const auto set = [](std::string_view node, std::string_view name, omui::Value value) {
            return omui::Value{}.set("node", node).set("props", omui::Value{}.set(name, std::move(value)));
        };
        const auto text_of = [&] { return app.player().text("app.ts").value_or(""); };
        const auto whole = [](const std::string& text) { return omui::Value{}.set("path", "app.ts").set("text", text); };
        const auto changed = [](std::string text, std::string_view find, std::string_view put) {
            const auto at = text.find(find);
            expect(at != std::string::npos) << find;
            if (at != std::string::npos) text.replace(at, find.size(), put);
            return text;
        };

        // One component, two properties; the same property, told and not written.
        expect(ok(as("ada", "design.set", set("main/bar/cancel", "text", "Back").set("say", "shorter"))));
        expect(ok(as("ben", "design.set", set("main/bar/cancel", "width", 90))));
        expect(text_of().contains(R"(text: "Back", width: 90 })")) << text_of();
        const std::string before = text_of();
        const omui::Envelope refused = as("ben", "design.set", set("main/bar/cancel", "text", "Close"));
        expect(!ok(refused) && refused.ndjson().contains("\"code\":\"stale\"") && eq(text_of(), before)) << refused.ndjson();
        expect(refused.ndjson().contains("`cancel`.text") && refused.ndjson().contains("agent:ada") && refused.ndjson().contains("shorter") &&
               refused.ndjson().contains("over"))
            << refused.ndjson();
        const omui::Envelope insisted = as("ben", "design.set", set("main/bar/cancel", "text", "Close").set("over", true));
        expect(ok(insisted) && insisted.ndjson().contains("\"over\":[")) << insisted.ndjson();
        const omui::Envelope told = as("ada", "design.changes", omui::Value(omui::Value::Map{}));
        expect(told.ndjson().contains("\"told\":[") && told.ndjson().contains("`cancel`.text")) << told.ndjson();

        // Where each works is seen, and refuses no one.
        const auto claims = host.runtime().claims();
        expect(std::ranges::any_of(claims, [](const auto& held) { return held.kind == meng::agent::ClaimKind::work && held.part == "main/bar/cancel"; }));

        // A claim holds the node's code too; a person is never held.
        expect(host.runtime().claim({.part = "main/bar/save", .intent = "relabelling", .seconds = 60}, {"agent", "ada", {}}).has_value());
        const omui::Envelope held = as("ben", "design.set", set("main/bar/save", "width", 120));
        expect(!ok(held) && held.ndjson().contains("holds") && held.ndjson().contains("relabelling")) << held.ndjson();
        expect(ok(as("ben", "design.sources", omui::Value(omui::Value::Map{}))));
        const omui::Envelope held_text = as("ben", "design.edit", whole(changed(text_of(), "button({ id: \"save\", text: accent })", "button({ id: \"save\", text: \"Keep\" })")));
        expect(!ok(held_text) && held_text.ndjson().contains("holds")) << held_text.ndjson();
        expect(ok(as("ben", "design.set", set("main/title", "text", "Preferences")))) << "another place";
        expect(ok(as("ana", "design.set", set("main/bar/save", "width", 130))));

        // A definition another changes: whoever works at a place that uses it is told.
        expect(ok(as("ada", "design.set", set("main/bar/save", "grow", 1))));
        // Taking back writes as an edit does: not at a place another holds.
        const omui::Envelope made = as("ada", "design.changes", omui::Value{}.set("actor", "agent:ada").set("limit", 1));
        expect(fatal(made.data_value() && made.data_value()->get("steps") && made.data_value()->get("steps")->list() && !made.data_value()->get("steps")->list()->empty())) << made.ndjson();
        const std::string grown = text_of();
        const omui::Envelope kept = as("ben", "design.changes.revert", omui::Value{}.set("step", *made.data_value()->get("steps")->list()->back().get("id")));
        expect(!ok(kept) && kept.ndjson().contains("holds") && kept.ndjson().contains("relabelling") && eq(text_of(), grown)) << kept.ndjson();
        const std::string read = text_of();
        expect(ok(as("ben", "design.edit", whole(changed(read, "accent: string = \"Save\"", "accent: string = \"Store\"")).set("over", true))));
        const omui::Envelope news = as("ada", "design.changes", omui::Value(omui::Value::Map{}));
        expect(news.ndjson().contains("\"definition\":\"accent\"") && news.ndjson().contains("`save`")) << news.ndjson();

        // A merged text that no longer holds what the other expects of it is not run.
        expect(ok(as("ada", "design.sources", omui::Value(omui::Value::Map{}))));
        const std::string adas = text_of();
        expect(ok(as("ben", "design.expect", omui::Value{}.set("say", "a way out stays").set("query", omui::Value{}.set("id", "main/bar/cancel")))));
        expect(ok(as("ben", "design.set", set("main/title", "text", "Options"))));
        const std::string running = text_of();
        const omui::Envelope breaks = as("ada", "design.edit", whole(changed(adas, ", button({ id: \"cancel\", text: \"Close\", width: 90 })", "")));
        expect(!ok(breaks) && breaks.ndjson().contains("agent:ben") && breaks.ndjson().contains("a way out stays") && eq(text_of(), running)) << breaks.ndjson();
    };

    "a change of one property is seen as what it is (D-481): its act says from what to what; what a press does, in its maker's words"_test = [] {
        const auto dir = mlibs::testing::scratch_dir("designer-values");
        std::ofstream(dir / "app.ts", std::ios::binary) << R"ts(import { column, text, button, signal, mount } from "openmui";
const open = signal(false);
mount("main", column({ gap: 8, align: "start" }, [
  button({ id: "save", text: "Save", width: 280, onActivated: () => open.set(false) }),
  text({ id: "note", text: "Kept here" }),
]));
)ts";
        TypeScriptApp app(dir);
        app.settle();
        omui::Runtime& runtime = app.host().runtime();
        omui::agent::ProcessSession session(runtime, {.app = "org.openmui.designer-slot", .default_actor = "agent:designer"});
        std::vector<meng::agent::Act> seen;
        const auto following = runtime.kernel_books().acts->on_act([&](const meng::agent::Act& act) {
            if (act.ended >= 0) seen.push_back(act);
        });
        const auto edit = [&](std::string_view find, std::string_view put, std::string_view say) {
            std::string answered;
            const std::string args = omui::Value{}.set("path", "app.ts").set("find", find).set("put", put).set("say", say).json();
            session.request(std::format(R"({{"op":"invoke","verb":"design.edit","args":{}}})", args), [&](std::string_view record) { answered += record; });
            app.settle();
            expect(answered.contains("\"exitCode\":0")) << answered.substr(0, 600);
            expect(fatal(!seen.empty())) << find;
            return seen.back();
        };
        const auto of = [](const meng::agent::Act& act, std::string_view node) { return !act.targets.empty() && act.targets.front().subject == "ui" && act.targets.front().at == node; };

        const meng::agent::Act wider = edit("width: 280", "width: 320", "room for its words");
        expect(wider.kind == meng::agent::ActKind::set && of(wider, "main/save")) << meng::agent::act_kind_name(wider.kind);
        expect(wider.property == "width" && wider.before == "280" && wider.after == "320") << wider.property << wider.before << wider.after;
        const meng::agent::Act renamed = edit(R"(text: "Save")", R"(text: "Save all")", "says how much");
        expect(renamed.property == "text" && renamed.before == R"("Save")" && renamed.after == R"("Save all")") << renamed.property << renamed.before << renamed.after;
        const meng::agent::Act added = edit(R"(text: "Kept here")", R"(text: "Kept here", color: "accent")", "in the accent");
        expect(added.property == "color" && of(added, "main/note") && added.after == R"("accent")") << added.property << added.before << added.after;
        // Nothing drawn is another: its frame, and what its maker says of it.
        const meng::agent::Act pressed = edit("open.set(false)", "open.set(true)", "opens the card when pressed");
        expect(of(pressed, "main/save") && pressed.property == "opens the card when pressed" && pressed.before.empty() && pressed.after.empty())
            << pressed.property << pressed.before << pressed.after;
    };

    "the time of a write on a file of 500 lines (LD10): ordinary, merged with another's change, and tried in a stand-in"_test = [] {
        if (mcpplibs::os::env::get("OMUI_BENCH").value_or("").empty()) skip("a time is of a release build: OMUI_BENCH=1");
        constexpr int items = 497, repeats = 100;
        const auto dir = mlibs::testing::scratch_dir("designer-write-time");
        std::string source = "import { column, text, mount } from \"openmui\";\nmount(\"main\", column({ id: \"all\" }, [\n";
        for (int item = 0; item < items; ++item) source += std::format("  text({{ id: \"t{}\", text: \"line {}\" }}),\n", item, item);
        source += "]));\n";
        std::ofstream(dir / "app.ts", std::ios::binary) << source;
        TypeScriptApp app(dir);
        app.settle();
        const auto as = [&](std::string_view who, std::string_view verb, omui::Value args) {
            omui::Invocation call;
            call.args = std::move(args);
            call.actor = {"agent", std::string(who), {}};
            return app.host().runtime().verbs().invoke(verb, call);
        };
        const auto with = [](std::string text, int item, int turn) {
            const std::string from = std::format("id: \"t{}\", text: \"", item);
            const auto begin = text.find(from) + from.size();
            text.replace(begin, text.find('"', begin) - begin, std::format("turn {}", turn));
            return text;
        };
        // Each writer sends the whole text from what it last had: with two, each write merges the other's.
        const auto measured = [&](std::string_view kind, int writers) {
            std::array<std::string, 2> had;
            for (int writer = 0; writer < writers; ++writer) {
                (void)as(writer ? "ben" : "ada", "design.sources", omui::Value(omui::Value::Map{}));
                had[static_cast<std::size_t>(writer)] = app.player().text("app.ts").value_or("");
            }
            std::vector<double> whole, ran;
            for (int turn = 0; turn < repeats; ++turn) {
                const auto writer = static_cast<std::size_t>(turn % writers);
                had[writer] = with(had[writer], static_cast<int>(writer) * 248 + turn, turn + static_cast<int>(kind.size()) * 1000);
                const omui::Value args = omui::Value{}.set("path", "app.ts").set("text", had[writer]);
                const auto begun = std::chrono::steady_clock::now();
                const omui::Envelope answer = as(writer ? "ben" : "ada", "design.edit", args);
                whole.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count());
                expect(fatal(answer.exit_code().value_or(-1) == 0)) << answer.ndjson().substr(0, 400);
                if (const omui::Value* data = answer.data_value(); data && data->get("took_ms")) ran.push_back(data->get("took_ms")->as_double());
                app.settle();
            }
            std::ranges::sort(whole);
            std::ranges::sort(ran);
            std::println("write time, 500 lines, {}: median {:.2f} ms, p99 {:.2f} ms of {} (of it the script run: median {:.2f} ms)", kind,
                         whole[whole.size() / 2], whole[(whole.size() * 99 + 99) / 100 - 1], whole.size(), ran.empty() ? 0.0 : ran[ran.size() / 2]);
        };
        measured("ordinary", 1);
        measured("merged", 2);
        (void)as("ben", "design.expect", omui::Value{}.set("say", "the last line stays").set("query", omui::Value{}.set("id", std::format("main/all/t{}", items - 1))));
        measured("merged, stand-in", 2);
    };

    "the least checks in the thinking time (LD9, D-486): what a change brings wrong comes with its maker's next answer, once; what is right costs nothing"_test = [] {
        const auto dir = mlibs::testing::scratch_dir("designer-checks");
        std::ofstream(dir / "app.ts", std::ios::binary) << R"ts(import { column, text, mount } from "openmui";
mount("main", column({ gap: 8, align: "start" }, [
  text({ id: "title", text: "Settings" }),
  text({ id: "note", text: "Changes apply at once" }),
]));
)ts";
        TypeScriptApp app(dir);
        app.settle();
        omui::Headless& host = app.host();
        omui::agent::Protocol protocol(host.runtime());
        const auto invoke = [&](std::string_view verb, omui::Value args) {
            omui::Invocation call;
            call.args = std::move(args);
            call.actor = {"agent", "designer", {}};
            const omui::Envelope answer = host.runtime().verbs().invoke(verb, call);
            app.settle();
            return std::pair{answer.exit_code().value_or(-1), answer.data_value() ? *answer.data_value() : omui::Value{}};
        };
        const auto edit = [&](std::string find, std::string put) {
            (void)invoke("design.sources", omui::Value(omui::Value::Map{}));
            const auto [exit, answer] = invoke("design.edit", omui::Value{}.set("path", "app.ts").set("find", std::move(find)).set("put", std::move(put)));
            expect(eq(exit, 0)) << answer.json();
        };
        // What the next answer to it would carry, once the checks have had their time: none of the frames' is theirs.
        const auto told = [&] {
            for (int frame = 0; frame < 240; ++frame) app.frame();
            const omui::Value beside = protocol.told("agent:designer");
            std::string out;
            if (const omui::Value* lines = beside.get("checks"); lines && lines->list())
                for (const omui::Value& line : *lines->list()) out += std::string(line.as_string()) + "\n";
            return out;
        };

        edit(R"(text: "Settings")", R"(text: "All settings")");
        expect(eq(told(), std::string())) << "nothing wrong: nothing said";
        edit(R"(text: "All settings")", R"(text: "All settings", color: "#eeeeee")");
        const std::string lines = told();
        expect(lines.contains("title") && lines.contains("contrast")) << lines;
        expect(std::ranges::count(lines, '\n') <= 3 && lines.size() <= 403) << lines;

        edit(R"(text: "Changes apply at once")", R"(text: "Changes apply at once.")");
        expect(eq(told(), std::string())) << "said once";

        edit(R"(, color: "#eeeeee")", "");
        expect(eq(told(), std::string())) << "mended: nothing said";
    };
}};
