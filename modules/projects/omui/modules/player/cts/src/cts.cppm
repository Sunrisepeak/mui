// omui.player.cts — the designer slot as cases (D-294; repository split §3.3). A program has a designer by linking
// one (omui::player::provide_designer); whichever it is, a player in development mode with it answers the design
// verbs over the player's sources, and the suite holds it to what the runtime promises of them:
//
//     designer.sources         the scripts, each with the text it runs
//     designer.edit.frame      an edit is on screen within one frame of its answer (edit to pixel, AG2's bar)
//     designer.discard         a discarded edit leaves the file and the picture as they were
//     designer.commit          a committed edit is the file's text, and is not run twice
//     designer.refusal         a text that does not run is refused with its way out, what ran before still on screen
//
// The suite knows no host and no language: the designer's owner hands it a probe — how the application is made in a
// directory holding its one script, and three texts of that script.
//
//     namespace slot = omui::player::cts;
//     slot::declare({.make = make_app, .first = …, .second = …, .broken = …}, {.subject = "mstudio.designer"});
//
// A program with no designer of its own (omui's tests) links the stand-in: `provide_stand_in()` makes it the
// program's designer — the four verbs the cases use, over the player's sources and nothing more.
export module omui.player.cts;

import std;
export import mlibs.cts;
export import omui.player;
import omui.core;
import omui.view;

export namespace omui::player::cts {

// The contract the cases check, and its version.
inline constexpr std::string_view contract = "omui.player.designer@1";

// The application a case runs: in development mode, the program's designer linked.
class Application {
public:
    virtual ~Application() = default;
    [[nodiscard]] virtual Runtime& runtime() = 0;
    [[nodiscard]] virtual Player& player() = 0;
    // Its scripts done and nothing moving.
    virtual void settle() = 0;
    // One frame stepped and drawn.
    virtual void frame() = 0;
    // The picture as last drawn: its bytes, the same for the same picture.
    [[nodiscard]] virtual std::vector<std::uint8_t> picture() = 0;
};

struct Probe {
    // The application made over `dir`, which holds `script` with `first` as its text.
    std::function<std::unique_ptr<Application>(const std::filesystem::path& dir)> make;
    std::string script = "app.ts";  // its path from the manifest's directory, as design.sources names it
    // Two texts that run and are drawn differently, and one that does not run.
    std::string first, second, broken;
};

// Every case against the probe's application: mtest's conformance cases `<subject>/designer.<case>`.
void declare(const Probe& probe, mlibs::cts::Against who, std::source_location at = std::source_location::current());

// The stand-in becomes this program's designer: design.sources, design.edit, design.commit and design.discard over
// the player's sources (what a program's tests link where it has no designer of its own).
void provide_stand_in() noexcept;

}  // namespace omui::player::cts
