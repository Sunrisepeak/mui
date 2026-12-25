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
    const std::filesystem::path deep = os::fs::extended(root);  // the long spelling: a test's directory is deep, and Windows has a limit
    for (const auto& entry : std::filesystem::recursive_directory_iterator(deep / "src"))
        if (entry.is_regular_file()) out[entry.path().lexically_relative(deep).generic_string()] = os::fs::read(entry.path()).value_or("");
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
        std::filesystem::create_directories(os::fs::extended(root));
        std::filesystem::copy_file(os::fs::extended(project() / "mcpp.toml"), os::fs::extended(root / "mcpp.toml"));
        for (const std::string_view part : {"src", "assets", "data"})
            std::filesystem::copy(os::fs::extended(project() / part), os::fs::extended(root / part), std::filesystem::copy_options::recursive);
        const auto before = modules(root);

        hanim::studio::Documents documents{root};
        double now = 0;  // the clock a change's age is read on: the test says when the shot has stood
        documents.clock([&now] { return now; });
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

        // A number a shot gives a function of the stage is written where the shot gives it: its camera's angle. What code
        // computes is shown and not written: where the light is, carried by someone who walks.
        const auto world = documents.properties(shot + "/world"), light = documents.properties(shot + "/world/dot");
        expect(fatal(world.has_value() && light.has_value())) << (world ? "" : world.error()) << (light ? "" : light.error());
        const auto fov = std::ranges::find(*world, std::string("camera/fov"), &meng::agent::DesignProperty::name);
        expect(fatal(fov != world->end()));
        expect(eq(fov->value, std::string("36")) && !fov->write.empty() && fov->computed.empty()) << fov->computed;
        const auto carried = std::ranges::find(*light, std::string("at"), &meng::agent::DesignProperty::name);
        expect(fatal(carried != light->end()));
        expect(carried->write.empty() && carried->computed.starts_with("src/shots/walk.ts:")) << carried->computed << " " << carried->write;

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
        now = 1;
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

    "its modules are its sources, each once, a node found in them; a world's node boxed where it is drawn"_test = [] {
        const auto root = temp_dir() / "one-dot-sources";
        std::filesystem::create_directories(os::fs::extended(root));
        std::filesystem::copy_file(os::fs::extended(project() / "mcpp.toml"), os::fs::extended(root / "mcpp.toml"), std::filesystem::copy_options::overwrite_existing);
        for (const std::string_view part : {"src", "assets", "data"})
            std::filesystem::copy(os::fs::extended(project() / part), os::fs::extended(root / part), std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing);
        hanim::studio::Documents documents{root};
        const std::string shot = "src/shots/home.ts#home";

        const auto texts = documents.sources()->texts();
        expect(texts.contains("src/shots/home.ts") && texts.contains("src/stage.ts") && texts.contains("src/film.ts")) << "the modules it is made from";
        expect(std::ranges::none_of(texts, [](const auto& one) { return one.first.contains('#') || one.first.starts_with('/'); })) << "by their paths";
        expect(eq(texts.at("src/stage.ts"), os::fs::read(root / "src/stage.ts").value_or("")));

        // A node written in the shot is found there; one a function of the stage makes, at what makes it.
        const auto grains = documents.source_of(shot + "/world/grains");
        expect(fatal(grains.has_value())) << (grains ? "" : grains.error());
        expect(eq(grains->path, std::string("src/shots/home.ts")));
        const auto line_of = [&](const meng::agent::SourcePlace& place) {
            std::string_view text = texts.at(place.path);
            for (std::size_t line = 1; line < place.line && text.contains('\n'); ++line) text.remove_prefix(text.find('\n') + 1);
            return std::string(text.substr(0, text.find('\n')));
        };
        expect(line_of(*grains).contains("id: \"grains\"")) << grains->line << ": " << line_of(*grains);
        const auto letter = documents.source_of(shot + "/world/letter-3");
        expect(fatal(letter.has_value())) << (letter ? "" : letter.error());
        expect(texts.contains(letter->path) && letter->line > 0) << letter->path << ":" << letter->line;
        std::println("    letter-3 is written at {}:{}: {}", letter->path, letter->line, line_of(*letter));

        constexpr double moment = 12;  // the eye has gone back: the word is in view
        const auto boxes = documents.boxes(shot, moment);
        expect(fatal(boxes.has_value())) << (boxes ? "" : boxes.error());
        for (const auto& box : *boxes) std::println("    box {} {},{} {}×{}", box.address, box.x, box.y, box.width, box.height);
        const auto box_of = [&](const std::string& address) { return std::ranges::find(*boxes, address, &meng::agent::DesignBox::address); };
        const auto three = box_of(shot + "/world/letter-3");
        expect(fatal(three != boxes->end())) << "a world's node has a box";
        expect(box_of(shot + "/world/grains") != boxes->end()) << "a cloud's is its points'";
        const double x = three->x + three->width / 2, y = three->y + three->height / 2;
        const auto there = documents.at(shot, x, y, moment);
        expect(fatal(there.has_value())) << (there ? "" : there.error());
        expect(!there->empty() && there->front() == shot + "/world/letter-3") << (there->empty() ? std::string("nothing") : there->front());
        for (const auto& [px, py] : {std::pair{three->x - 4, y}, std::pair{three->x + three->width + 3, y}, std::pair{x, three->y - 4}}) {
            const auto beside = documents.at(shot, px, py, moment);
            expect(beside.has_value() && (beside->empty() || beside->front() != shot + "/world/letter-3")) << "outside its box, not its pixel";
        }
    };
}};
