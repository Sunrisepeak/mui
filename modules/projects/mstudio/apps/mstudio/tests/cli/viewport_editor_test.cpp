// The 3D viewport editor's acceptance (the plan's ED4) over hanim's documents, headless: a document's world opened
// in an area of the editor type `viewport` shows each node the world places, at its place and size. A handle's edit
// writes the node's `at`, `rotation` and `scale` through their properties' requests: a move and a turn together are
// one transaction, so the person's undo gives the file back its bytes. A press on a pixel selects the node that drew it.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import mlibs.json;
import omui.host.headless;
import mstudio.editors;
import hanim.studio;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace editors = mstudio::editors;

namespace {

const std::filesystem::path examples =
    std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path().parent_path().parent_path() / "hanim" / "apps" / "hanim" / "examples";

std::string read(const std::filesystem::path& file) { return mcpplibs::os::fs::read(file).value_or(""); }

// A directory holding a copy of hanim's world example.
std::filesystem::path project(std::string_view name) {
    const auto root = std::filesystem::temp_directory_path() / "mstudio-viewport" / std::string(name);
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    std::filesystem::copy_file(examples / "world-orbit.animation.xdef.json", root / "world-orbit.animation.xdef.json", error);
    return root;
}

// The workbench's window over the documents, one area showing the world in three dimensions.
struct Window {
    std::filesystem::path root;
    mstudio::PluginHost host;
    hanim::studio::Documents documents;
    std::unique_ptr<mstudio::Workbench> workbench;
    std::unique_ptr<editors::Studio> studio;
    omui::Headless headless{[] {
        omui::HeadlessOptions options;
        options.size = {800, 560};
        return options;
    }()};

    explicit Window(std::string_view name) : root(project(name)), documents(root) {
        mstudio::Layout layout;
        mstudio::LayoutNode area;
        area.kind = mstudio::LayoutNode::Kind::area;
        area.area = mstudio::Area{.id = "world", .editor = "viewport", .of = "world-orbit/world", .state = R"({"time":0})"};
        layout.home = "world";
        layout.windows.push_back({.id = "main", .title = "Meng Studio", .root = std::move(area)});
        workbench = std::make_unique<mstudio::Workbench>(std::move(layout), host);
        editors::add_editors(*workbench);
        studio = std::make_unique<editors::Studio>(*workbench, std::vector<agent::Subject*>{&documents});
        editors::attach(*studio, headless.runtime());
        headless.mount("main", editors::window(*studio));
        headless.settle();
    }
    ~Window() { editors::detach(*studio, headless.runtime()); }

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
    // One of the viewport's actions, as an agent on the interface sends it (the same path a handle's drag takes):
    // empty when done, else what it answered.
    std::string act(std::string_view action, omui::Value args) {
        const omui::NodeId view = node("viewport.world.view");
        if (!headless.runtime().valid(view)) return "no viewport";
        omui::Invocation call;
        call.actor = {"person", "you", {}};
        call.args = std::move(args);
        const auto answer = headless.tree().act(headless.runtime().path(view), action, call);
        headless.settle();
        if (answer.exit_code() == std::optional<int>(0)) return {};
        std::string said = std::format("{} at {}:", action, headless.runtime().path(view));
        for (const auto& record : answer.records()) said += " " + record.json();
        return said;
    }
    std::string scene() {
        const omui::NodeId view = node("viewport.world.view");
        return headless.runtime().valid(view) ? headless.runtime().get(view, "scene").json() : std::string();
    }
    // A node of the world as the document has it now.
    mlibs::json::Document world_node(std::string_view id) {
        auto parsed = mlibs::json::Document::parse(read(root / "world-orbit.animation.xdef.json"), "document");
        for (const auto& each : parsed->root()["world"]["nodes"].items())
            if (each["id"].text() == id) return *mlibs::json::Document::parse(each.dump(), "node");
        return *mlibs::json::Document::parse("{}", "node");
    }
};

}  // namespace

static UTest cases{"mstudio.viewport_editor", [] {
    "the world in three dimensions: every node it places, at its place, its size its mesh's times its scale"_test = [] {
        Window window("shown");
        const std::string scene = window.scene();
        for (const std::string_view id : {"world-orbit_world_floor", "world-orbit_world_crate", "world-orbit_world_ball", "world-orbit_world_wave"})
            expect(scene.contains(std::format("\"{}\"", id))) << id << " in " << scene;
        auto parsed = mlibs::json::Document::parse(scene, "scene");
        expect(fatal(parsed.has_value()));
        for (const auto& object : parsed->root()["objects"].items()) {
            if (object["id"].text() == "world-orbit_world_crate") {
                expect(object["mesh"].text() == "box" && object["position"].dump() == "[-0.9,-0.1,0]") << object.dump();
                expect(std::abs(object["scale"][0].number().value_or(0) - 0.8) < 1e-6) << "the box's side: " << object.dump();
            }
            if (object["id"].text() == "world-orbit_world_ball") expect(object["mesh"].text() == "sphere" && std::abs(object["scale"][1].number().value_or(0) - 0.7) < 1e-6) << object.dump();
        }
    };

    "a move and a turn are one transaction of `at` and `rotation`; the person's undo gives the file back its bytes"_test = [] {
        Window window("edit");
        const std::string before = read(window.root / "world-orbit.animation.xdef.json");
        const omui::Value turn = omui::Value(omui::Value::List{omui::Value(0.0), omui::Value(0.7071067811865476), omui::Value(0.0), omui::Value(0.7071067811865476)});
        const std::string moved = window.act("set_transform", omui::Value{}
                                                     .set("object", "world-orbit_world_crate")
                                                     .set("position", omui::Value(omui::Value::List{omui::Value(0.5), omui::Value(0.25), omui::Value(0.0)}))
                                                     .set("rotation", turn)
                                                     .set("scale", omui::Value()));
        expect(fatal(moved.empty())) << moved;
        const auto crate = window.world_node("crate");
        expect(crate.root()["at"].dump() == "[0.5,0.25,0]") << crate.root().dump();
        expect(crate.root()["rotation"].is_array() && std::abs(crate.root()["rotation"][1].number().value_or(0) - 0.707107) < 1e-5) << crate.root().dump();
        const auto changes = window.studio->ask(R"({"op":"changes"})");
        expect(changes.data.contains(R"("batch":1)") && !changes.data.contains(R"("batch":2)")) << "the crate's place and turn, one batch, nothing else: " << changes.data;
        expect(window.studio->ask(R"({"op":"undo"})").done);
        expect(read(window.root / "world-orbit.animation.xdef.json") == before) << "one undo takes both back, to the byte";
    };

    "a resize writes the scale times the size's change; a press on a pixel selects the node that drew it"_test = [] {
        Window window("size");
        const std::string sized = window.act("scale_object", omui::Value{}.set("object", "world-orbit_world_ball").set("x", 1.4).set("y", 1.4).set("z", 1.4));
        expect(fatal(sized.empty())) << sized;
        const auto ball = window.world_node("ball");
        expect(std::abs(ball.root()["scale"].number().value_or(0) - 2) < 1e-6) << "0.7 across made 1.4: twice, as one number: " << ball.root().dump();
        // The viewport's own first view (not the document's camera): the crate left of its middle, at the middle the
        // wave's surface, drawn as a flat plane.
        const omui::NodeId view = window.node("viewport.world.view");
        const omui::Rect box = window.headless.runtime().drawn_bounds(view);
        const auto pressed = [&](float across, float down) {
            window.headless.click({box.x + box.width * across, box.y + box.height * down});
            window.headless.settle();
            const auto selection = window.studio->selection.peek();
            return selection.size() == 1u ? selection.front() : std::format("{} selected", selection.size());
        };
        const std::string middle = pressed(0.5f, 0.5f), crate = pressed(0.44f, 0.485f);
        expect(middle == "world-orbit/world/wave" && crate == "world-orbit/world/crate") << middle << ", " << crate;
    };
}};
