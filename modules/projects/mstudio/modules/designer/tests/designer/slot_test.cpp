// The designer in omui's designer slot, on TypeScript: the slot's suite (omui.player.cts — an edit on screen the frame
// after its answer, commit, discard, a refusal with its way out) with this designer linked, and Live Design's
// structured verbs editing the TypeScript where each node was built (design.locate, set, insert, remove, commit).
import std;
import mcpplibs.mtest;
import mlibs.testing;
import mlibs.ts;
import omui.core;
import omui.view;
import omui.player;
import omui.player.cts;
import omui.host.headless;
import omui.lang.js;
import omui.ui.base;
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
          player_(host_.runtime(), manifest_of(dir, "org.openmui.designer-slot"), {lang::js::typescript()}, {.design = true}) {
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
}};
