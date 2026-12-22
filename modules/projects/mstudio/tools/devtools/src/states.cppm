// mstudio.devtools.states: `check states` — the editors' widgets and the designers in a window, each in the five states
// a person meets it in (at rest, under the pointer, pressed, focused by the keyboard, dragged part of the way),
// driven at the window's agent endpoint (the person's pointer and keyboard are never touched) and captured there.
// A state fails when its picture is the one at rest (nobody could see it), and the keyboard's when no ring of the
// theme's `focus` colour came with it. What is checked is data (`editors.states.xdef.json`); this module reads it and
// compares pictures, the driving is states_drive.cpp, the widgets' own windows states_windows.cpp.
export module mstudio.devtools.states;

import std;
import mcpplibs.cmdline;
import mlibs.image;

export namespace mstudio::devtools::states {

// A place in the window: in the node whose id is `of` or ends with "/" + `of` (empty: the target's), at these
// fractions of its box.
struct Point {
    std::string of;
    double      across = 0.5, down = 0.5;
};

// One widget (or part of a designer) and what is done to it. A state a target has no way to be in says why instead.
struct Target {
    std::string                name;
    std::string                node;  // its id's end
    std::optional<Point>       hover, press, drag;
    std::array<double, 2>      by{};  // how far the drag goes, logical pixels
    bool                       focus = true;
    std::map<std::string, std::string> none;  // state → why it has none
};

// What brings a window to where its targets can be checked: a press there, or an agent's own request (a designer's
// verbs are its person's: what an agent chooses, it chooses by the plugin's operation).
struct Step {
    std::optional<Point> press;
    std::string          ask;  // a request, JSON
};

// A window and what is checked in it: the workbench on a project (`files` copied into it, the layout's one area an
// editor), or a widget's own window (`widget`).
struct Scene {
    std::string              id, title;
    std::string              widget;  // empty: the workbench
    std::vector<std::string> files;   // of the repository, copied into the project
    std::string              editor, of, state;  // the workbench's one area
    std::vector<Step>        setup;   // done, in order, before the states
    std::vector<Target>      targets;
    std::string              sheet;   // where its sheet is kept in the repository (empty: under target/ alone)
};

// The states every target is checked in, in the order they are reached and shown.
inline constexpr std::array<std::string_view, 5> names{"rest", "hover", "press", "drag", "focus"};

// The scenes of a states@1 document; or what is wrong with it, where.
[[nodiscard]] std::expected<std::vector<Scene>, std::string> read(std::string_view text);

// How a state's picture differs from the one at rest: pixels that changed, and of those the ones that moved towards
// the focus colour (a ring drawn over what was there).
struct Difference {
    std::size_t changed = 0, ring = 0;
    bool        same_size = true;
};
[[nodiscard]] Difference compare(const mlibs::image::Image& rest, const mlibs::image::Image& state, std::array<std::uint8_t, 3> focus);

// Why a state's picture fails, or nothing.
inline constexpr std::size_t seen_pixels = 12, ring_pixels = 40;
[[nodiscard]] std::optional<std::string> fault(std::string_view state, const Difference& difference);

// Pictures in rows (a target's states left to right) on one sheet, `gap` apart, no wider than `widest`.
[[nodiscard]] mlibs::image::Image sheet(std::span<const std::vector<mlibs::image::Image>> rows, int gap, int widest);

// How this program was started (`main`'s argv[0]): `check states` starts itself again for a widget's own window.
void started_as(std::string_view program);
[[nodiscard]] std::filesystem::path own_program();

[[nodiscard]] mcpplibs::cmdline::App command();
[[nodiscard]] mcpplibs::cmdline::App window_command();
int run(const mcpplibs::cmdline::ParsedArgs& given, const std::filesystem::path& root);
// A widget's own window, served at its endpoint until it is ended (what `check states` starts).
int window(const mcpplibs::cmdline::ParsedArgs& given);

}  // namespace mstudio::devtools::states
