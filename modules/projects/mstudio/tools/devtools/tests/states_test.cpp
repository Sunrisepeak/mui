// check states, without a window: the repository's list of states reads, a faulty one is refused saying where; a
// picture that is the one at rest fails, a focus with no ring of the theme's colour fails, a ring over a ground is
// found; a sheet holds its pictures in rows.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.image;
import mstudio.devtools.states;

using namespace mcpplibs::mtest;
namespace states = mstudio::devtools::states;

namespace {

constexpr std::array<std::uint8_t, 3> focus{0x63, 0x66, 0xf1};

// The repository: the nearest directory above this file with `.xlings.json` (as eval_test finds it).
std::filesystem::path root() {
    auto at = std::filesystem::path(std::source_location::current().file_name()).parent_path();
    while (at.has_parent_path() && at != at.parent_path() && !std::filesystem::exists(at / ".xlings.json")) at = at.parent_path();
    return at;
}

mlibs::image::Image ground(int width, int height, std::array<std::uint8_t, 3> colour) {
    mlibs::image::Image out{.width = width, .height = height, .alpha = mlibs::image::Alpha::straight, .rgba = {}};
    for (int pixel = 0; pixel < width * height; ++pixel) out.rgba.insert(out.rgba.end(), {colour[0], colour[1], colour[2], 255});
    return out;
}

void paint(mlibs::image::Image& image, int left, int top, int width, int height, std::array<std::uint8_t, 3> colour) {
    for (int y = top; y < top + height; ++y)
        for (int x = left; x < left + width; ++x)
            std::ranges::copy(colour, image.rgba.begin() + static_cast<std::ptrdiff_t>((static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) + static_cast<std::size_t>(x)) * 4));
}

}  // namespace

static UTest cases{"mstudio.devtools.states", [] {
    "the repository's list reads: every editor widget and designer, each target in every state or saying why not"_test = [] {
        const auto read = states::read(mcpplibs::os::fs::read(root() / "modules/projects/mstudio/tools/devtools/editors.states.xdef.json").value_or(""));
        expect(fatal(read.has_value())) << (read ? "" : read.error());
        std::set<std::string> widgets, designers;
        for (const states::Scene& scene : *read) (scene.widget.empty() ? designers : widgets).insert(scene.widget.empty() ? scene.editor : scene.widget);
        for (const std::string_view widget : {"curve", "graph", "dope_sheet", "timeline", "manipulator", "point_brush", "viewport"})
            expect(widgets.contains(std::string(widget))) << widget;
        for (const std::string_view designer : {"animation-timeline", "machine-designer", "formula-designer", "skeleton-designer", "scene-designer", "vector-tools"})
            expect(designers.contains(std::string(designer))) << designer;
    };

    "a list that leaves a state out without a reason, or drags nowhere, is refused"_test = [] {
        const auto one = [](std::string_view target) {
            return states::read(std::format(R"({{"$format":"states@1","scenes":[{{"id":"a","widget":"curve","targets":[{}]}}]}})", target));
        };
        expect(one(R"({"name":"w","node":"w","hover":{},"press":{},"drag":{},"by":[1,0]})").has_value());
        const auto missing = one(R"({"name":"w","node":"w","hover":{},"press":{}})");
        expect(!missing && missing.error().contains("`drag`")) << (missing ? "read" : missing.error());
        expect(one(R"({"name":"w","node":"w","hover":{},"press":{},"none":{"drag":"not dragged"}})").has_value());
        const auto still = one(R"({"name":"w","node":"w","hover":{},"press":{},"drag":{}})");
        expect(!still && still.error().contains("drags nowhere")) << (still ? "read" : still.error());
    };

    "a setup is presses and requests; anything else is refused"_test = [] {
        const auto with = [](std::string_view setup) {
            return states::read(std::format(R"({{"$format":"states@1","scenes":[{{"id":"a","widget":"curve","setup":[{}],"targets":[{}]}}]}})", setup,
                                            R"({"name":"w","node":"w","hover":{},"press":{},"drag":{},"by":[1,0]})"));
        };
        const auto read = with(R"({"of":"a/label"},{"ask":{"op":"designer.choose","at":"1"}})");
        expect(fatal(read.has_value())) << (read ? "" : read.error());
        const std::vector<states::Step>& setup = (*read)[0].setup;
        expect(eq(setup.size(), std::size_t{2}));
        expect(setup[0].press && setup[0].press->of == "a/label" && setup[1].ask.contains("designer.choose"));
        expect(!with("3").has_value());
    };

    "a state that looks like rest fails; a change is seen; a focus without a ring fails, a ring of the focus colour is found"_test = [] {
        const auto rest = ground(100, 60, {241, 245, 249});
        expect(states::fault("hover", states::compare(rest, rest, focus)).has_value());
        auto hovered = rest;
        paint(hovered, 10, 10, 20, 2, {226, 232, 240});
        const auto seen = states::compare(rest, hovered, focus);
        expect(eq(seen.changed, std::size_t{40})) << seen.changed;
        expect(!states::fault("hover", seen).has_value());
        expect(states::fault("focus", seen).has_value()) << "no ring";
        // A ring two wide in the focus colour at 0.55, as parts::focus_ring draws over the ground.
        auto focused = rest;
        std::array<std::uint8_t, 3> blended{};
        for (std::size_t channel = 0; channel < 3; ++channel)
            blended[channel] = static_cast<std::uint8_t>(std::lround(rest.rgba[channel] * 0.45 + focus[channel] * 0.55));
        paint(focused, 5, 5, 60, 2, blended);
        paint(focused, 5, 40, 60, 2, blended);
        const auto ringed = states::compare(rest, focused, focus);
        expect(eq(ringed.ring, std::size_t{240})) << ringed.ring;
        expect(!states::fault("focus", ringed).has_value());
        expect(states::fault("press", states::compare(rest, ground(90, 60, {241, 245, 249}), focus)).has_value()) << "a size changed";
    };

    "a sheet holds its pictures in rows, narrowed to its widest"_test = [] {
        const std::vector<std::vector<mlibs::image::Image>> rows{{ground(100, 40, {0, 0, 0}), ground(100, 40, {255, 255, 255})}, {ground(50, 20, {9, 9, 9})}};
        const auto whole = states::sheet(rows, 10, 1000);
        expect(whole.width == 230 && whole.height == 90) << whole.width << " x " << whole.height;
        expect(whole.rgba[static_cast<std::size_t>((10 * 230 + 10) * 4)] == 0);
        const auto narrow = states::sheet(rows, 10, 115);
        expect(narrow.width == 115 && narrow.height == 45) << narrow.width << " x " << narrow.height;
    };
}};
