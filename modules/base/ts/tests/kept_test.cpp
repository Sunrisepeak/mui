// What modules evaluated to, kept (`keep_evaluated`): given again without running anything while every text it was made of
// is the same, the same data to the byte; run again once one is another, the named modules' and who evaluates among them.
import std;
import mlibs.ts;
import mcpplibs.os;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace ts = mlibs::ts;
namespace fs = std::filesystem;

namespace {

const std::string define = "export const defineShape = (value) => ({ kind: \"shape\", format: \"shape@1\", value });\n";

struct Project {
    fs::path directory = fs::temp_directory_path() / std::format("mlibs-ts-kept-{}", std::random_device{}()), kept = directory / "kept";
    Project() {
        fs::create_directories(directory / "src");
        ts::keep_evaluated(kept, "one");
    }
    ~Project() {
        ts::keep_evaluated({}, {});
        std::error_code error;
        fs::remove_all(directory, error);
    }
    // Written a while ago, as a project's files are when it is opened (`now`: just now).
    fs::path write(std::string_view name, std::string_view text, bool now = false) const {
        const fs::path file = directory / name;
        std::ofstream(file, std::ios::binary) << text;
        if (!now) fs::last_write_time(file, fs::file_time_type::clock::now() - std::chrono::minutes(1));
        return file;
    }
    [[nodiscard]] std::size_t files() const {
        std::error_code error;
        return static_cast<std::size_t>(std::ranges::distance(fs::directory_iterator(kept, error), fs::directory_iterator()));
    }
};
// Options no module can run by: what comes was kept.
ts::DataOptions options(bool runs, std::string_view named = define) { return {.time = runs ? std::chrono::milliseconds(2000) : std::chrono::milliseconds(-1), .modules = {{"shape/define", std::string(named)}}}; }

}  // namespace

static UTest cases{"mlibs.ts.kept", [] {
    "a data module and the files it imports: kept, and run again once one of them, a named module or who evaluates is another"_test = [] {
        Project project;
        project.write("src/side.ts", "export const side: number = 4;\n");
        const auto file = project.write("src/square.ts", "import { defineShape } from \"shape/define\";\nimport { side } from \"./side.ts\";\nexport default defineShape({ side, corners: [1, 2, 3, 4] });\n");
        const auto first = ts::evaluate(file, options(true));
        expect(fatal(first.has_value())) << (first ? "" : first.error().text());
        expect(first->kind == "shape" && first->json.contains("4"));
        expect(project.files() == 1u);
        const auto again = ts::evaluate(file, options(false));
        expect(fatal(again.has_value())) << "nothing runs: " << (again ? "" : again.error().text());
        expect(again->json == first->json && again->kind == first->kind && again->format == first->format);
        expect(!ts::evaluate(file, options(false, define + "\n")).has_value()) << "another define module";
        ts::keep_evaluated(project.kept, "two");
        expect(!ts::evaluate(file, options(false)).has_value()) << "another program";
        ts::keep_evaluated(project.kept, "one");
        project.write("src/side.ts", "export const side: number = 5;\n");
        expect(!ts::evaluate(file, options(false)).has_value()) << "a file it imports";
        const auto other = ts::evaluate(file, options(true));
        expect(fatal(other.has_value()));
        expect(other->json.contains("5") && project.files() == 1u) << "in the place of the one before";
    };

    "a project's contents: every export, what it holds, its literals and calls, as they were made"_test = [] {
        Project project;
        project.write("src/parts.ts", "import { defineShape } from \"shape/define\";\nconst point = (x: number, y: number) => ({ x, y });\nexport const dot = defineShape({ at: point(1, 2) });\nexport const line = defineShape([point(0, 0), point(3, 4)]);\n");
        const auto entry = project.write("src/film.ts", "import { defineShape } from \"shape/define\";\nimport { knob } from \"mlibs/knob\";\nimport { dot } from \"./parts.ts\";\nexport default defineShape({ first: dot, pace: knob(\"pace\", 1.5, { min: 0.5 }) });\n");
        const auto asked = [&](bool runs) {
            ts::DataOptions out = options(runs);
            out.root = project.directory, out.calls = true;
            return out;
        };
        const std::array entries{entry};
        const auto first = ts::contents(entries, asked(true));
        expect(fatal(first.has_value())) << (first ? "" : first.error().text());
        const auto again = ts::contents(entries, asked(false));
        expect(fatal(again.has_value())) << (again ? "" : again.error().text());
        expect(first->exports.size() == 3u && again->exports.size() == 3u && again->files == first->files && again->calls.size() == first->calls.size() && !again->calls.empty());
        for (std::size_t index = 0; index < first->exports.size(); ++index) {
            const ts::Export &was = first->exports[index], &now = again->exports[index];
            expect(now.address == was.address && now.file == was.file && now.name == was.name && now.data.json == was.data.json && now.made == was.made && now.called == was.called && now.problem == was.problem) << was.address;
            expect(std::ranges::equal(now.held, was.held, [](const ts::Held& one, const ts::Held& other) { return one.pointer == other.pointer && one.address == other.address; })) << was.address;
        }
        expect(std::ranges::equal(again->literals, first->literals, [](const ts::Literal& one, const ts::Literal& other) { return one.file == other.file && one.offset == other.offset; }));
        expect(fatal(again->knobs.size() == 1u && first->knobs.size() == 1u));
        expect(again->knobs[0].value == 1.5 && again->knobs[0].min == 0.5 && !again->knobs[0].max && again->knobs[0].line == first->knobs[0].line && again->knobs[0].column == first->knobs[0].column);
        for (std::size_t way = 0; way < first->calls.size(); ++way)
            expect(std::ranges::equal(again->calls[way], first->calls[way], [](const ts::CalledAt& one, const ts::CalledAt& other) { return one.function == other.function && one.at.file == other.at.file && one.at.line == other.at.line && one.at.column == other.at.column; }));
    };

    "what is not sure is not kept: a file written a moment ago, a text in a write's place, a kept file that is torn"_test = [] {
        Project project;
        const std::string text = "import { defineShape } from \"shape/define\";\nimport { side } from \"./side.ts\";\nexport default defineShape({ side });\n";
        const auto file = project.write("src/square.ts", text);
        const auto side = project.write("src/side.ts", "export const side = 1;\n", true);
        expect(ts::evaluate(file, options(true)).has_value() && project.files() == 0u) << "it may have been written after it was read";
        project.write("src/side.ts", "export const side = 1;\n");
        auto flying = options(true);
        flying.texts[side] = "export const side = 2;\n";
        const auto in_flight = ts::evaluate(file, flying);
        expect(in_flight.has_value() && in_flight->json.contains("2") && project.files() == 0u);
        expect(ts::evaluate(file, options(true)).has_value() && project.files() == 1u);
        const fs::path held = fs::directory_iterator(project.kept)->path();
        const auto whole = mcpplibs::os::fs::read(held).value_or("");
        for (const std::size_t size : {std::size_t{0}, std::size_t{7}, whole.size() / 2, whole.size() - 1}) {
            std::ofstream(held, std::ios::binary | std::ios::trunc) << whole.substr(0, size);
            expect(!ts::evaluate(file, options(false)).has_value()) << size;
        }
        std::string turned = whole;
        turned[turned.size() - 3] ^= 1;
        std::ofstream(held, std::ios::binary | std::ios::trunc) << turned;
        expect(!ts::evaluate(file, options(false)).has_value()) << "a byte turned";
        std::ofstream(held, std::ios::binary | std::ios::trunc) << whole;
        expect(ts::evaluate(file, options(false)).has_value());
    };
}};
