// mstudio.project.works — the work's record as a designed subject of the workbench (D-442), the subject `work`: a
// project's sessions (`.mstudio/work/<when>.requests.jsonl`) and lists (`<name>.requests.xdef.ts`), read as they are
// — the record, its participants, their acts in order — with nothing run; a first cut of one, how an act of it is
// shown, and its film. A cut is a timeline in the project (hanim's subject `timeline` designs it), the motions of its
// acts a table beside it (acts@1).
//
// The work is played by another process of the command (`mstudio serve`), never by the window: the program that opens
// the workbench says how one is started.
//
//     auto domain = mstudio::works([](const std::filesystem::path& project, const mstudio::work::Need& need) -> std::unique_ptr<meng::agent::Session> {
//         return std::make_unique<mstudio::Service>(…);  // `mstudio serve`
//     });
export module mstudio.project.works;

import std;
export import mstudio.project;
export import :catalog;
import hanim.timeline;
import meng.agent;
import meng.agent.control;

export namespace mstudio::work {

// What a process is needed for, so that its bounds are set from it: the picture it draws, in pixels, and the frames it
// steps before it answers.
struct Need {
    std::uint32_t width = 1152, height = 648;
    std::size_t   frames = 0;
};

// A process that plays a project's work: the command's operations, a request a line.
using Processes = std::function<std::unique_ptr<meng::agent::Session>(const std::filesystem::path& project, const Need& need)>;

// One act as a director reads it, before a participant's burst of them is made one happening: when it was asked and done,
// how long its motion takes to be seen, who, in which subject, why, where on the frame (none: not known), and when the
// window showed it (none: not measured).
struct Shown {
    double                               at = 0, ended = 0, seen = 0;
    std::string                          who, subject, words;
    std::vector<hanim::timeline::Region> regions;
    std::optional<hanim::timeline::Showing> shown{};
};
// The happenings of acts in the order of time: one participant's acts no further apart than half a second, at places no
// further apart than `reach` (frame pixels) — or, with no place known, in one subject —, are one, which says how many
// acts are in it (a long one is pressed and still watched, hanim.timeline's first_cut).
[[nodiscard]] std::vector<hanim::timeline::Happening> bursts(std::span<const Shown> acts, double reach);

class Works final : public meng::agent::Carded<meng::agent::DesignSubject> {
public:
    Works(std::filesystem::path project, Processes processes);
    ~Works() override;
    Works(const Works&) = delete;
    Works& operator=(const Works&) = delete;

    [[nodiscard]] std::uint64_t state_hash() const override;
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;
    // What the processes answered, taken in: an owner calls it each pump.
    void poll() override;
    // Whether an answer given later is still to come: a film.
    [[nodiscard]] bool owes() const;
    // The films it had made since it was opened, the newest last, as `workbench.status` tells a job: {"name", "state",
    // "seconds", "why"?}.
    [[nodiscard]] std::vector<std::string> jobs() const;

    // The design: a record → each participant → their acts (`<record>/<actor>/#<number>`); their properties; a row a
    // participant and a marker an act.
    [[nodiscard]] meng::agent::Facets facets() const noexcept override { return {.operations = true, .structure = true, .properties = true, .time = true}; }
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;
    [[nodiscard]] std::expected<meng::agent::DesignTime, std::string> time(std::string_view at) override;

    struct State;

private:
    std::unique_ptr<State> state_;
};

// A cut's picture for the timeline editor (`hanim.timeline.tool`'s slot): the timeline as `text` has it, at the moment
// asked, as the film has it there, at the cut's own size whatever scale is asked (who shows it fits it) — drawn by a
// process of its own, one asked at a time and the latest moment next. Answered at once with the latest picture there is,
// `pending` while the moment asked is not drawn yet. The process ends by itself at a pump (`look`) once the cut asked
// last is gone from the project or no moment has been asked for ten minutes (by `clock`, seconds; none: the machine's
// steady clock), and is started again when a picture is next asked. Error: a timeline whose track `work` names no record
// is not its to draw; or why the work could not be played.
using Pictures = TimelinePictures;
[[nodiscard]] Pictures pictures(std::filesystem::path project, Processes processes, std::function<double()> clock = {});

}  // namespace mstudio::work

export namespace mstudio {

// The domain: the subject `work` over a project, its films made by the processes given.
[[nodiscard]] Domain works(work::Processes processes);

}  // namespace mstudio
