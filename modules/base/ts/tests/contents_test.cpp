// A project's content (mlibs.ts:data, D-425): every content export of the entries and of every file they reach, in one
// run — each where it is defined, what it holds of the others, the files a change of which asks for them again.
import std;
import mcpplibs.mtest;
import mlibs.ts;

using namespace mcpplibs::mtest;
namespace ts = mlibs::ts;

namespace {

void write(const std::filesystem::path& file, std::string_view text) {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

// An owner's module, as a film's is: what it is given it holds as the very value, not a copy.
ts::DataOptions video(const std::filesystem::path& root) {
    ts::DataOptions options{.root = root};
    options.modules.push_back({"test/video", R"js(
const held = (one) => (one.kind === "animation" ? one.value : one);
export const animation = (value) => ({ kind: "animation", format: "animation@1", value });
export const film = ({ cut, ...said }) => ({ kind: "video", format: "video@1", value: { ...said,
  from: { cut: cut.map((one) => (one.kind ? { animation: held(one) } : { ...one, animation: held(one.animation) })) } } });
)js"});
    return options;
}

const ts::Export* at(const ts::Contents& contents, std::string_view address) {
    const auto found = std::ranges::find(contents.exports, address, &ts::Export::address);
    return found == contents.exports.end() ? nullptr : &*found;
}

std::string held_of(const ts::Export& one) {
    std::string out;
    for (const ts::Held& held : one.held) out += std::format("{} {};", held.pointer, held.address);
    return out;
}

}  // namespace

UTest cases{"mlibs.ts contents", [] {
    "every export of a project, each where it is defined, a held value by whose it is; each module run once"_test = [] {
        const auto root = temp_dir() / "film";
        write(root / "src" / "stage.ts", "export const sea = (): object => ({ id: \"sea\" });\nexport const BAR = 2;\n");
        write(root / "src" / "shots" / "walk.ts", R"ts(
import { animation } from "test/video";
import { sea } from "../stage";
const runs: number = ((globalThis as { runs?: number }).runs ?? 0) + 1;
(globalThis as { runs?: number }).runs = runs;
export const walk = animation({ world: { nodes: [sea()] }, runs });
)ts");
        write(root / "src" / "shots" / "fall.ts", "import { animation } from \"test/video\";\nconst fall = animation({ name: \"fall\" });\nexport const again = fall;\nexport default fall;\n");
        write(root / "src" / "shots" / "broken.ts", "import { animation } from \"test/video\";\nexport const broken = animation({ speed: 0 / 0 });\n");
        write(root / "src" / "film.ts", R"ts(
import { film } from "test/video";
import fall from "./shots/fall";
import { walk } from "./shots/walk";
import { BAR } from "./stage";
export { walk } from "./shots/walk";
export default film({ cut: [fall, { animation: walk, seconds: BAR }] });
export const teaser = film({ cut: [walk] });
import { broken } from "./shots/broken";
export const bad = film({ cut: [broken] });
export const notContent = [walk];
)ts");
        const std::array entries{root / "src" / "film.ts"};
        const auto read = ts::contents(entries, video(root));
        expect(read.has_value()) << (read ? std::string() : read.error().text());
        if (!read) return;
        std::string addresses;
        for (const ts::Export& one : read->exports) addresses += one.address + " ";
        expect(eq(addresses, std::string("src/film.ts src/film.ts#bad src/film.ts#teaser src/shots/broken.ts#broken src/shots/fall.ts src/shots/walk.ts#walk "))) << "a re-export is not listed again, nor another name of a default";
        const auto* film = at(*read, "src/film.ts");
        const auto* teaser = at(*read, "src/film.ts#teaser");
        const auto* walk = at(*read, "src/shots/walk.ts#walk");
        const auto* broken = at(*read, "src/shots/broken.ts#broken");
        if (!film || !teaser || !walk || !broken) return;
        expect(eq(held_of(*film), std::string("/from/cut/0/animation src/shots/fall.ts;/from/cut/1/animation src/shots/walk.ts#walk;")));
        expect(eq(held_of(*teaser), std::string("/from/cut/0/animation src/shots/walk.ts#walk;")));
        expect(eq(film->data.kind, std::string("video")));
        expect(film->data.json.contains(R"("animation":{"world":{"nodes":[{"id":"sea"}]},"runs":1},"seconds":2)")) << film->data.json;
        expect(eq(walk->data.json, std::string(R"({"world":{"nodes":[{"id":"sea"}]},"runs":1})"))) << "its module ran once";
        expect(walk->name == "walk" && walk->file == root / "src" / "shots" / "walk.ts");
        expect(broken->data.json.empty() && broken->problem.contains("/speed") && broken->problem.contains("NaN")) << broken->problem;
        const auto* bad = at(*read, "src/film.ts#bad");
        expect(bad && bad->data.json.empty() && bad->problem.starts_with("/from/cut/0/animation/speed:")) << (bad ? bad->problem : std::string());
        expect(bad && held_of(*bad) == "/from/cut/0/animation src/shots/broken.ts#broken;") << "what holds a problem has it, at its own pointer";
        expect(eq(read->files.size(), std::size_t{5}));
        expect(std::ranges::contains(read->files, root / "src" / "stage.ts")) << "a change of a helper asks again too";
    };

    "a knob: the value itself, told with its name, its bounds and where it is written; one name one place in a file"_test = [] {
        const auto root = temp_dir() / "knobs";
        write(root / "src" / "stage.ts", R"ts(
import { knob } from "mlibs/knob";
export const PACE: number = knob("pace", 1.15, { min: 0.5, max: 2 });
export const step = (): number => knob("step", 3);
)ts");
        write(root / "src" / "film.ts", R"ts(
import { animation } from "test/video";
import { knob } from "mlibs/knob";
import { PACE, step } from "./stage";
export default animation({ pace: PACE, steps: [step(), step()], lift: knob("lift", -2, { step: 0.5 }) });
)ts");
        const std::array entries{root / "src" / "film.ts"};
        const auto read = ts::contents(entries, video(root));
        expect(read.has_value()) << (read ? std::string() : read.error().text());
        if (!read) return;
        std::string knobs;
        for (const ts::Knob& one : read->knobs)
            knobs += std::format("{} {} [{} {} {}] {}:{};", one.name, one.value, one.min.value_or(-9), one.max.value_or(-9), one.step.value_or(-9), one.file, one.line);
        expect(eq(knobs, std::string("lift -2 [-9 -9 0.5] src/film.ts:5;pace 1.15 [0.5 2 -9] src/stage.ts:3;step 3 [-9 -9 -9] src/stage.ts:4;")));
        expect(at(*read, "src/film.ts") && at(*read, "src/film.ts")->data.json == R"({"pace":1.15,"steps":[3,3],"lift":-2})");
        const auto one = ts::evaluate(root / "src" / "film.ts", video(root));
        expect(one && one->json == R"({"pace":1.15,"steps":[3,3],"lift":-2})") << "one export's evaluation knows knob too";

        write(root / "src" / "stage.ts", "import { knob } from \"mlibs/knob\";\nexport const PACE = knob(\"pace\", 1);\nexport const step = () => knob(\"pace\", 2);\n");
        const auto twice = ts::contents(entries, video(root));
        expect(!twice && twice.error().text().contains("one name is one knob of a file")) << (twice ? std::string("read") : twice.error().text());
        write(root / "src" / "stage.ts", "import { knob } from \"mlibs/knob\";\nexport const PACE = knob(\"pace\", Number.NaN);\nexport const step = () => 1;\n");
        const auto nan = ts::contents(entries, video(root));
        expect(!nan && nan.error().text().contains("its value is a number")) << (nan ? std::string("read") : nan.error().text());
    };

    "a module that does not evaluate fails the whole, its place said; nothing outside the project is read"_test = [] {
        const auto root = temp_dir() / "bad";
        write(root / "in" / "src" / "film.ts", "import \"./shot\";\n");
        write(root / "in" / "src" / "shot.ts", "\nthrow new Error(\"no\");\n");
        const std::array entries{root / "in" / "src" / "film.ts"};
        const auto thrown = ts::contents(entries, video(root / "in"));
        expect(!thrown && thrown.error().text().contains("shot.ts:2:")) << (thrown ? std::string("read") : thrown.error().text());
        write(root / "beside.ts", "export const far = 1;\n");
        write(root / "in" / "src" / "shot.ts", "import \"../../beside\";\n");
        const auto outside = ts::contents(entries, video(root / "in"));
        expect(!outside && outside.error().text().contains("its own files")) << (outside ? std::string("read") : outside.error().text());
    };

    "a film of twelve shots: what one evaluation of the whole takes"_test = [] {
        const auto root = temp_dir() / "twelve";
        std::string film = "import { film } from \"test/video\";\n", cut;
        for (int shot = 0; shot < 12; ++shot) {
            write(root / "src" / std::format("shot{}.ts", shot),
                  std::format("import {{ animation }} from \"test/video\";\n"
                              "export const shot = animation({{ nodes: Array.from({{ length: 200 }}, (_, i) => ({{ id: `n{}-${{i}}`, at: [i, Math.sin(i), {}] }})) }});\n",
                              shot, shot));
            film += std::format("import {{ shot as s{} }} from \"./shot{}\";\n", shot, shot);
            cut += std::format("s{},", shot);
        }
        write(root / "src" / "film.ts", std::format("{}export default film({{ cut: [{}] }});\n", film, cut));
        const std::array entries{root / "src" / "film.ts"};
        const auto began = std::chrono::steady_clock::now();
        const auto read = ts::contents(entries, video(root));
        const auto took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
        expect(read && read->exports.size() == 13 && read->exports.front().held.size() == 12);
        const auto again = std::chrono::steady_clock::now();
        expect(ts::evaluate(root / "src" / "film.ts", video(root)).has_value());
        const auto alone = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - again).count();
        std::println("    contents of 12 shots, 200 nodes each: {:.1f} ms (the film alone: {:.1f} ms)", took, alone);
    };
}};
