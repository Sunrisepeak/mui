// The workbench's layout (`workbench@1`): the design's example read from its declaration and written back the same
// twice; a person's laid over the project's; ids once in the whole layout; editors checked against those known.
import std;
import mstudio;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;

namespace {

const std::filesystem::path data = std::filesystem::path(__FILE__).parent_path() / "data";

}  // namespace

static UTest cases{"mstudio.layout", [] {
    "the example layout: a window of areas, a tab group, the canvas and its card; written back, read the same"_test = [] {
        const auto layout = mstudio::load_layout(data / "studio.workbench.xdef.ts");
        expect(layout.has_value()) << (layout ? std::string() : mstudio::to_text(layout.error()));
        if (!layout) return;
        const auto areas = mstudio::areas_of(*layout);
        expect(eq(areas.size(), std::size_t{4}));
        expect(areas[1]->id == "preview" && areas[1]->of == "bounce" && areas[3]->state == R"({"follows":"self"})");
        expect(layout->windows[0].root.sizes == std::vector<double>{1, 3, 1} && layout->canvas.zoom == 0.5);
        const std::string written = mstudio::write_layout(*layout);
        const auto again = mstudio::read_layout(written, "written");
        expect(again.has_value() && mstudio::write_layout(*again) == written) << written;
    };

    "a person's layout laid over the project's: members replaced, states laid over areas and cards"_test = [] {
        auto layout = mstudio::load_layout(data / "studio.workbench.xdef.ts");
        if (!layout) return;
        const mstudio::Layout mine = mstudio::overlay(*layout, {.home = "preview", .windows = {}, .canvas = {}, .states = {{"outline", R"({"expanded":["bounce"]})"}, {"bounce-card", R"({"time":0.5})"}}});
        expect(mine.home == "preview");
        expect(mstudio::areas_of(mine)[0]->state == R"({"expanded":["bounce"]})" && mine.canvas.cards[0].state == R"({"time":0.5})");
        expect(mstudio::areas_of(*layout)[0]->state.empty()) << "the project's own is untouched";
    };

    "an id twice, a split of one, a home nowhere, an editor nobody contributes: each at its place"_test = [] {
        const auto read = mstudio::read_layout(R"({"$format":"workbench@1","workbench":{"home":"nowhere","windows":[{"id":"main","root":{"split":"row","children":[{"area":"a","editor":"outline"}]}}],"canvas":{"cards":[{"id":"a","editor":"preview"}]}}})", "bad");
        expect(!read.has_value());
        if (read) return;
        const std::string said = mstudio::to_text(read.error());
        expect(said.contains("two children or more") && said.contains("`a` is taken") && said.contains("home is the canvas or an area's id")) << said;
        auto layout = mstudio::load_layout(data / "studio.workbench.xdef.ts");
        if (!layout) return;
        const std::vector<std::string> known{"outline", "preview", "properties"};
        const auto problems = mstudio::check_editors(*layout, known);
        expect(eq(problems.size(), std::size_t{1}) && problems[0].text.contains("`source`")) << mstudio::to_text(problems);
    };
}};
