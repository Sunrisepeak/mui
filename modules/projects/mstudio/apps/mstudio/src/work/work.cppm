// mstudio.cli:work — work played again, and made into a film (the participants' motion design, §6 and §7; D-438 …
// D-440). What was asked of a project, by whom and when — a session's record, or a list written by hand: `requests@1`
// both — is asked again in the workbench on a copy of the project, in a window without a screen, on a clock of its own.
//
//   seen    a first run, nothing drawn: what was done, as acts, and where its places were once it was done
//   film    the work again as a cut says (hanim.timeline's `work`, `camera` and `captions`), a frame at a time: every
//           request at its moment, each act told before it is done, so that a pointer has come as the thing changes
//
// The picture is a function of the work, the cut and the look. How much of the participants is shown, by which motions,
// how large, may be another each time, whatever was shown while the work was done: a session worked with every motion off
// gives the same film as one worked with them on.
//
//     const auto work = work::read(file, project);
//     const auto seen = work::seen(*work, look, opens);
//     auto frames = work::film(*work, *seen, work::whole(*seen, look), look, 60, opens);
//     for (std::size_t frame = 0; frame < (*frames)->count(); ++frame) use(*(*frames)->frame(frame));
module mstudio.cli:work;

import std;
import meng.agent;
import mlibs.time;
import hanim.timeline;
import mrender.raster;
import omui.core;
import omui.view;
import mstudio.project;

namespace mstudio::cli::work {

struct Work {
    std::filesystem::path project;  // read, never written: a copy of it is worked on
    // What was asked, in the order of time; what is asked at 0 sets the window up, before the film begins. Of a record
    // too: the project's files as they were when it began, and what each step left in them.
    meng::agent::Requests record;
    std::filesystem::path texts;    // of a record: where its files' texts are kept, by their hashes
    // What of it was left out of the runs made of it, each request once (D-455): said in the answer.
    std::shared_ptr<std::set<std::string>> left_out = std::make_shared<std::set<std::string>>();
};

// The requests of a file: a list declared (`<name>.requests.xdef.ts`, or its snapshot), or a session's record
// (`.requests.jsonl`). Error: what is wrong, at its place.
[[nodiscard]] std::expected<Work, std::string> read(const std::filesystem::path& file, std::filesystem::path project);

// A project's files as they are now, by their names, sizes and times: a run of the same work on the same project comes to
// the same.
[[nodiscard]] std::uint64_t state_of(const std::filesystem::path& project);

// How the work is shown.
struct Look {
    omui::Size  window{1152, 648};  // logical pixels
    double      scale = 1;          // pixels a logical pixel
    std::string theme = "light", language = "en";  // the window's: the film's to choose, not the system's
    std::string shown = "full";     // how much of what participants do (omui's agent_presence: full, pointer, marks, off)
    double      pace = 1;           // how fast their motions are
    omui::Value acts;               // motions put over the theme's (omui's put_acts); null: the theme's
    // The tables a cut's track `acts` names, by the names there: a clip's is put over the others for the acts shown while
    // it lasts, one act alone by its number (`#12`).
    std::map<std::string, omui::Value, std::less<>> tables;
};

// The program's: what opens a project's copy — its domains and its plugins.
using Opens = std::function<Opening(const std::filesystem::path& copy)>;

// What a first run of the work came to.
struct Done {
    meng::agent::Act        act;        // `at`, `ended`: the work's time
    std::size_t             asked = 0;  // by which request
    // Where each of its places was, in the window: as it began, and once it was done (NaN: not shown).
    std::vector<omui::Rect> before, places;
    std::string             role;  // its participant's as it did it
};
struct Seen {
    std::vector<Done> acts;
    double            length = 0;  // to the last thing asked
};
// Error: a request that was refused or not answered, or that left a file otherwise than the record says, with its place
// and why: what did not happen is not shown.
[[nodiscard]] std::expected<Seen, std::string> seen(const Work& work, const Look& look, const Opens& opens);

// A first run taken only as far as it is asked, for a film of a stretch that begins before the whole run would be done:
// what was asked before `from` is applied with nothing stepped and is not among its acts.
class Seeing {
public:
    virtual ~Seeing() = default;
    // The run brought past this second of the work: `seen()` then holds every act asked before it.
    [[nodiscard]] virtual std::expected<void, std::string> until(double moment) = 0;
    [[nodiscard]] virtual const Seen& seen() const noexcept = 0;
};
[[nodiscard]] std::expected<std::unique_ptr<Seeing>, std::string> seeing(const Work& work, const Look& look, const Opens& opens, double from);

// The work whole, at its own pace, `after` seconds longer than the last thing asked: a cut of one clip.
[[nodiscard]] hanim::timeline::Timeline whole(const Seen& seen, const Look& look, double after = 1.5);
// What was done as a director reads it (hanim.timeline's first_cut): a burst of one participant's acts near one another
// as one happening, with where, why, and how long the theme's motions take to be seen.
[[nodiscard]] std::vector<hanim::timeline::Happening> happenings(const Seen& seen, const omui::Theme& theme, const Look& look);
// Its first cut: what happened at the record's pace and long enough to be seen and read, the stretches where nothing
// did pressed, the camera at what changed, the intents as captions.
[[nodiscard]] hanim::timeline::Timeline first(const Seen& seen, const omui::Theme& theme, const Look& look, const hanim::timeline::Direction& rules = {}, double after = 1.5);

// The theme with the acts a cut shows otherwise moved as its track `acts` says: each one seen while a clip of it lasts,
// under its own number in the theme's table. True when it put any.
[[nodiscard]] std::expected<bool, std::string> put_cut_acts(omui::Theme& theme, const hanim::timeline::Timeline& cut, const Look& look, const Seen& seen);

// What the acts sound like in a film (src/sounds/acts.ts, the names the theme's motions give them): the bank as meng.audio reads
// it.
[[nodiscard]] std::string_view act_bank();
// An act heard: the sound its motion names, at its moment in the film.
struct ActSound {
    double      at = 0;  // seconds into the film
    std::string sound;
    float       gain = 1, pan = 0;
};
// What a film of `seen` by `cut` is heard to do, in time: nothing where the cut skips the act or its motion names no sound;
// the same sound again within 80 ms is one; quieter where the camera is far, a little to the side of the picture it is on.
[[nodiscard]] std::vector<ActSound> act_sounds(const Seen& seen, const omui::Theme& theme, const hanim::timeline::Timeline& cut);

// A cut whose track `camera` has nothing on it: the camera follows what is done, worked out as it is played. A first
// cut made from the record alone is such a one.
[[nodiscard]] bool follows_camera(const hanim::timeline::Timeline& cut);

// A film of it at `rate`, a frame at a time, onwards: those passed over are stepped and not drawn, so a frame far ahead
// is the picture a film played there shows (a moment sought: its steps, its clock). `work` and `seen` stay
// with whoever asks for it; `seeing`, when `seen` is one's that goes on, is asked as far as the film tells ahead. A cut
// that follows (below) is framed on what was done as the places come to be known.
class Film {
public:
    virtual ~Film() = default;
    [[nodiscard]] virtual std::size_t count() const = 0;
    [[nodiscard]] virtual std::expected<const mrender::raster::Surface*, std::string> frame(std::size_t index) = 0;
};
[[nodiscard]] std::expected<std::unique_ptr<Film>, std::string> film(const Work& work, const Seen& seen, hanim::timeline::Timeline cut, const Look& look, mlibs::time::Rate rate, const Opens& opens,
                                                                   Seeing* seeing = nullptr);

// The graphics devices the commands drew on, closed: before the program ends, when the driver's own end has not come yet.
void close_devices();

}  // namespace mstudio::cli::work
