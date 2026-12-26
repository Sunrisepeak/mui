// What a studio keeps to open and play faster changes no answer (RS9, the responsive studio's R7): one project opened
// with nothing kept, with what it evaluates being kept, and with it kept from before. Each time its tree, every node's
// properties, its sources and its pictures at several moments are the same, byte for byte.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.ts;
import mlibs.json;
import meng.agent;
import openas;
import mstudio.project;

using namespace mcpplibs::mtest;
namespace fs = std::filesystem;

namespace {

void write(const fs::path& file, std::string_view text) {
    fs::create_directories(file.parent_path());
    expect(fatal(mcpplibs::os::fs::write_atomic(file, text).has_value())) << file.string();
}

// Every answer of the project's designs, one after another.
std::string answers(const fs::path& directory) {
    auto opened = mstudio::Project::open({.directory = directory, .name = "kept", .domains = {mstudio::animation()}, .record = false});
    expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
    std::vector<meng::agent::Subject*> subjects = (*opened)->plugins().subjects();
    meng::agent::SubjectSession session(subjects, {.actor = {openas::Kind::agent, "reader", {}}});
    std::string all;
    const auto ask = [&](const std::string& request) {
        std::string answer;
        session.request(request, [&](std::string_view record) { answer += std::format("{}\n", record); });
        all += std::format("{}\n{}", request, answer);
        return answer;
    };
    for (const std::string_view subject : {"document", "code"}) {
        if (std::ranges::none_of(subjects, [&](const meng::agent::Subject* one) { return one->name() == subject; })) continue;
        ask(std::format(R"({{"op":"sources","subject":"{}"}})", subject));
        const std::string tree = ask(std::format(R"({{"op":"tree","subject":"{}","depth":8,"limit":2000}})", subject));
        const auto read = mlibs::json::Document::parse(tree.substr(0, tree.find('\n')), "tree");
        expect(fatal(read.has_value()));
        for (const auto& node : read->root()["data"]["nodes"].items())
            ask(std::format(R"({{"op":"props","subject":"{}","at":{}}})", subject, meng::agent::json_text(node["address"].text().value_or(""))));
    }
    for (const std::string_view document : {"src/one.ts#one", "src/two.ts#two"})
        for (const double time : {0.0, 0.4, 1.0}) ask(std::format(R"({{"op":"preview","subject":"document","at":"{}","time":{},"format":"image/png"}})", document, time));
    return all;
}

}  // namespace

static UTest cases{"mstudio.project.kept_answers", [] {
    "opened with nothing kept, keeping, and from what was kept: the same answers and pictures, byte for byte"_test = [] {
        const fs::path directory = temp_dir() / "kept-answers", kept = temp_dir() / "kept-answers.kept";
        std::error_code error;
        fs::remove_all(directory, error), fs::remove_all(kept, error);
        write(directory / "mcpp.toml", "[package]\nname = \"kept\"\nversion = \"0.1.0\"\n[package.metadata.openmui]\ndomains = [\"hanim\"]\n[package.metadata.openmui.entries]\none = \"src/one.ts\"\ntwo = \"src/two.ts\"\n");
        write(directory / "src" / "colours.ts", "export const warm = \"#ff8a3d\";\nexport const deep = \"#141a33\";\n");
        write(directory / "src" / "one.ts", "import { animation, parallel, sequence } from \"hanim\";\nimport { deep, warm } from \"./colours\";\nexport const one = animation({ size: [320, 180], background: deep,\n"
                                            "  objects: [{ id: \"dot\", shape: { circle: 18 }, at: [40, 90], fill: warm }, { id: \"name\", text: \"One\", at: [160, 40], fill: \"#ffffff\" }],\n"
                                            "  program: sequence(parallel({ do: \"move_to\", object: \"dot\", to: [280, 90], duration: 0.8 }, { do: \"fade_in\", object: \"name\", duration: 0.5 }), { do: \"scale_to\", object: \"dot\", to: 1.6, duration: 0.4 }) });\n");
        write(directory / "src" / "two.ts", "import { animation } from \"hanim\";\nimport { warm } from \"./colours\";\nexport const two = animation({ size: [200, 200], objects: Array.from({ length: 9 }, (_, index) => ({ id: `box${index}`, shape: { rect: [30, 30] }, at: [40 + 60 * (index % 3), 40 + 60 * Math.floor(index / 3)], fill: warm })),\n"
                                            "  program: { do: \"rotate_to\", object: \"box4\", to: 90, duration: 1 } });\n");
        // (What was written a moment ago is not kept: it may be written again within the clock's grain.)
        for (const auto& file : fs::recursive_directory_iterator(directory))
            if (file.is_regular_file()) fs::last_write_time(file.path(), fs::file_time_type::clock::now() - std::chrono::minutes(1));
        const auto fresh = [&] { fs::remove_all(directory / ".mstudio", error); };
        mlibs::ts::keep_evaluated({}, "");
        const std::string none = answers(directory);
        expect(fatal(none.contains("box4") && none.contains("image/png"))) << none.substr(0, 2000);
        fresh();
        mlibs::ts::keep_evaluated(kept, "kept-answers");
        const std::string keeping = answers(directory);
        expect(!fs::is_empty(kept)) << "it kept what it evaluated";
        const std::string from = answers(directory);
        mlibs::ts::keep_evaluated({}, "");
        const auto apart = [](const std::string& one, const std::string& other) {
            const auto [here, there] = std::ranges::mismatch(one, other);
            const auto at = static_cast<std::size_t>(here - one.begin());
            return std::format("{} and {} bytes, apart at {}: …{}", one.size(), other.size(), at, one.substr(at > 80 ? at - 80 : 0, 200));
        };
        expect(keeping == none) << apart(none, keeping);
        expect(from == none) << apart(none, from);
        fs::remove_all(directory, error), fs::remove_all(kept, error);
    };
}};
