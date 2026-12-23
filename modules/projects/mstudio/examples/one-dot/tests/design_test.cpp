// One Dot designed where it is made: a shot's module is a document of the project; one number of it changed in the
// design changes that place in the source and nothing else, the picture is drawn anew, and taking the change back
// gives the bytes back. The picture that answers a change is sharp (no motion blur), the whole one follows when the
// shot has stood a moment. What the steps take is printed; none is asserted.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.json;
import hanim.studio;

using namespace mcpplibs::mtest;
namespace os = mcpplibs::os;

namespace {

std::filesystem::path project() { return std::filesystem::path(std::source_location::current().file_name()).parent_path().parent_path(); }

// Every module of the project, by its path from it.
std::map<std::string, std::string> modules(const std::filesystem::path& root) {
    std::map<std::string, std::string> out;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root / "src"))
        if (entry.is_regular_file()) out[entry.path().lexically_relative(root).generic_string()] = os::fs::read(entry.path()).value_or("");
    return out;
}

struct Said {
    std::optional<mlibs::json::Document> data;
    std::string error;
    int code = 1;
};
Said ask(meng::agent::SubjectSession& session, const std::string& request) {
    Said said;
    for (const std::string& record : meng::agent::answer_to(session, request, std::chrono::minutes(1)).records) {
        auto read = mlibs::json::Document::parse(record, "record");
        if (!read) continue;
        const auto kind = read->root()["kind"].text();
        if (kind == "error") said.error = read->root()["text"].text().value_or("");
        if (kind == "result") said.code = static_cast<int>(read->root()["exitCode"].integer().value_or(1));
        if (kind == "data") said.data.emplace(std::move(*read));
    }
    return said;
}

double milliseconds(std::chrono::steady_clock::time_point since) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - since).count();
}

}  // namespace

UTest cases{"one_dot.design", [] {
    "one number of a shot changed: that place in the source alone, the picture anew, and taken back the same bytes"_test = [] {
        const auto root = temp_dir() / "one-dot";
        std::filesystem::create_directories(root);
        std::filesystem::copy_file(project() / "mcpp.toml", root / "mcpp.toml");
        for (const std::string_view part : {"src", "assets", "data"})
            std::filesystem::copy(project() / part, root / part, std::filesystem::copy_options::recursive);
        const auto before = modules(root);

        hanim::studio::Documents documents{root};
        meng::agent::SubjectSession session(std::vector<meng::agent::Subject*>{&documents});
        const std::string shot = "src/shots/walk.ts#walk", node = shot + "/objects/law";
        const auto opened = std::chrono::steady_clock::now();
        const auto tree = documents.children("");
        std::println("    opened in {:.0f} ms", milliseconds(opened));
        expect(fatal(tree.has_value())) << (tree ? "" : tree.error());
        expect(std::ranges::contains(*tree, shot, &meng::agent::DesignNode::address)) << "a shot is a document";

        // The words written over the shot stand at a place its module writes.
        const auto properties = documents.properties(node);
        expect(fatal(properties.has_value())) << (properties ? "" : properties.error());
        const auto at = std::ranges::find(*properties, std::string("at"), &meng::agent::DesignProperty::name);
        expect(fatal(at != properties->end() && at->value == "[470,270]" && !at->write.empty())) << (at != properties->end() ? at->value : "no `at`");
        std::string set = at->write;
        set.replace(set.find(R"({"$value":{}})"), std::string_view(R"({"$value":{}})").size(), "[470,300]");

        // What code computes is shown and not written: the camera follows someone who walks.
        const auto world = documents.properties(shot + "/world");
        expect(fatal(world.has_value())) << (world ? "" : world.error());
        const auto fov = std::ranges::find(*world, std::string("camera/fov"), &meng::agent::DesignProperty::name);
        const auto seen = std::ranges::find(*world, std::string("fov"), &meng::agent::DesignProperty::name);
        const auto& camera = fov != world->end() ? fov : seen;
        expect(fatal(camera != world->end()));
        expect(camera->write.empty() && camera->computed.starts_with("src/shots/walk.ts:")) << camera->name << ": " << camera->computed << " " << camera->write;

        const meng::agent::PreviewAsk ask_picture{.at = shot, .asset = {}, .time = 4.0, .format = {}, .scale = 0.5};  // the words are written by then
        const auto first = documents.preview(ask_picture);
        expect(fatal(first.has_value())) << (first ? "" : first.error());

        const auto asked = std::chrono::steady_clock::now();
        const Said changed = ask(session, set);
        const double edit = milliseconds(asked);
        expect(fatal(eq(changed.code, 0))) << changed.error;
        // Its picture on the CPU: a shot seen through its look has no list a device draws (`drawn`). The one that
        // answers a change is sharp (no motion blur); the whole one follows when the shot has stood a moment.
        auto quarter = ask_picture;
        quarter.scale = 0.25;
        const auto small = documents.preview(quarter);
        const double shown = milliseconds(asked);
        const auto rendering = std::chrono::steady_clock::now();
        const auto second = documents.preview(ask_picture);
        const double half = milliseconds(rendering);
        expect(fatal(small.has_value() && second.has_value())) << (second ? "" : second.error());
        expect(small->sharp && second->sharp && !first->sharp) << "which of the two it is";
        expect(second->bytes != first->bytes) << "the picture is the new one";
        std::println("    a number changed in {:.0f} ms; its picture ({}×{}) {:.0f} ms after it was asked; {}×{} in {:.0f} ms", edit, small->width, small->height, shown,
                     second->width, second->height, half);
        std::this_thread::sleep_for(std::chrono::milliseconds(350));
        const auto settled = std::chrono::steady_clock::now();
        const auto whole = documents.preview(quarter);
        expect(fatal(whole.has_value())) << (whole ? "" : whole.error());
        std::println("    the whole picture ({}×{}) once it has stood: {:.0f} ms", whole->width, whole->height, milliseconds(settled));
        expect(!whole->sharp) << "the whole one";

        auto expected = before;
        std::string& walk = expected.at("src/shots/walk.ts");
        const auto place = walk.find("at: [470, 270]");
        expect(fatal(place != std::string::npos));
        walk.replace(place, std::string_view("at: [470, 270]").size(), "at: [470, 300]");
        documents.flush();
        expect(modules(root) == expected) << "that place alone";

        const std::string undo(changed.data->root()["data"]["undo"].dump());
        const Said taken_back = ask(session, undo);
        expect(eq(taken_back.code, 0)) << undo << ": " << taken_back.error;
        documents.flush();
        expect(modules(root) == before) << "the same bytes";
    };
}};
