// hanim.machine — animation state machines (D-358): a statechart (mlibs.statechart) whose states play what hanim
// plays — a program, a recipe, a clip, another machine, each named by a number the host resolves — and whose
// transitions hand one state to the next by an eased crossfade. A machine is a function of its input timeline: any
// kept instant is sought again exactly, the run and what each layer plays with it.
//
//     auto description = std::make_shared<hanim::machine::Description>();
//     description->chart = std::move(*chart);                         // mlibs::statechart::Builder's
//     description->plays = {std::nullopt, Play{.source = 0}, Play{.source = 1, .length = seconds{0.4}, .loop = false}};
//     description->blends = {Blend{.fade = seconds{0.25}}};
//     auto machine = hanim::machine::Machine::start(description);
//     machine->set(hovered, 1);
//     machine->advance(seconds{1.0 / 120});
//     for (const auto& s : machine->sources()) …                   // s.source at s.time, weighted s.weight
//
// Layers: each is a compound state (the chart's root when none is named) that crossfades its active child. A
// transition that exits and enters a layer's child adds an entry to that layer; a transition inside the child leaves
// it alone. The weights are nested crossfades — the entry k weighs w_k · Π_{j>k} (1 − w_j), w_j = ease((t − at_j) /
// fade_j) — so an interrupted fade blends on from the mix as it was going (continuous, and with an ease that starts
// flat, its rate too), and the whole is a function of the entries' instants and t alone.
export module hanim.machine;

import std;
import hanim.core;
import mlibs.time;
import mlibs.error;
export import mlibs.statechart;

export namespace hanim::machine {

namespace sc = mlibs::statechart;

// What a state plays: a source the host knows by number, at a speed; with a length, looped or held at its end.
struct Play {
    std::uint32_t          source = 0;
    double                 speed = 1;
    std::optional<seconds> length;
    bool                   loop = true;
};

// How a transition hands its layer's child to the next: a crossfade over `fade`, eased.
struct Blend {
    seconds fade{0.2};
    Ease    ease = ease::smoothstep;
};

struct Description {
    sc::Chart                        chart;
    std::vector<std::optional<Play>> plays;   // by state (its index); a state without one plays nothing itself
    std::vector<Blend>               blends;  // by transition (its index); one not given takes `blend`
    std::vector<sc::StateId>         layers;  // compound states, each crossfading its active child; the root when empty
    Blend                            blend;
};

enum class Errc : std::uint8_t { layer, table, blend };

constexpr mlibs::error::Description describe(Errc code) noexcept {
    using Kind = mlibs::error::Kind;
    switch (code) {
        case Errc::layer: return {"machine.layer", Kind::invalid_argument, "a layer that is not a compound state of the chart", "name compound states (with children, not parallel) as layers"};
        case Errc::table: return {"machine.table", Kind::invalid_argument, "more plays or blends than the chart has states or transitions", "give one per state and one per transition at most"};
        case Errc::blend: return {"machine.blend", Kind::invalid_argument, "a negative or not finite fade, or a play's speed or length not finite", "give a fade of 0 or more seconds, a finite speed and length"};
    }
    return {"machine.?", Kind::internal};
}

using Error = mlibs::error::Error<Errc>;

// A description held to its chart: refused with its way out.
[[nodiscard]] std::expected<void, Error> check(const Description& description);

// One source a layer plays at the present.
struct Source {
    std::uint16_t layer = 0;
    sc::StateId   state{};
    std::uint32_t source = 0;
    seconds       time{0};  // where in the source, its speed and length applied
    double        weight = 0;
};

class Machine {
public:
    // The most entries a layer keeps: beyond it the oldest goes (its weight to the one after it).
    static constexpr std::size_t most = 8;

    // A machine at instant 0 in its chart's initial configuration; refused when the description does not hold.
    [[nodiscard]] static std::expected<Machine, Error> start(std::shared_ptr<const Description> description, sc::Retention retention = {});

    // Writes at the present: what they take is played from this instant.
    std::expected<void, sc::Error> set(sc::InputId input, double value);
    std::expected<void, sc::Error> fire(sc::InputId trigger);
    std::expected<void, sc::Error> send(sc::EventId event);
    // Time on: the dwells that fall due taken at their own instants; nothing allocates.
    void advance(seconds by);
    // Any kept instant, before or after the present: the run, the layers and their sources as they were there.
    std::expected<void, sc::Error> seek(seconds at);

    [[nodiscard]] seconds now() const noexcept { return seconds{mlibs::time::to_seconds(now_)}; }
    [[nodiscard]] std::span<const Source> sources() const noexcept { return sources_; }
    [[nodiscard]] const sc::Run& run() const noexcept { return recording_.run(); }
    [[nodiscard]] const Description& description() const noexcept { return *description_; }
    // The run's state and every source's place and weight, as one number.
    [[nodiscard]] std::uint64_t digest() const noexcept;

private:
    struct Entry {
        sc::StateId state{};
        sc::Flicks  at = 0;
        sc::Flicks  fade = 0;
        Ease        ease{};
    };
    struct Layer {
        sc::StateId                state{};
        std::array<Entry, most>    entries{};
        std::uint8_t               count = 0;
    };
    struct Mark {
        sc::Flicks         at = 0;
        std::size_t        changes = 0;
        std::vector<Layer> layers;
    };

    Machine(std::shared_ptr<const Description> description, sc::Retention retention);
    void enter_initial();
    void take(std::span<const sc::Taken> taken);
    void sample();
    [[nodiscard]] double progress(const Entry& entry, sc::Flicks at) const noexcept;
    std::expected<void, sc::Error> written(std::expected<void, sc::Error> wrote);

    std::shared_ptr<const Description> description_;
    sc::Recording                      recording_;
    std::vector<Layer>                 layers_;
    std::vector<Source>                sources_;
    std::vector<Mark>                  marks_;
    sc::Flicks                         now_ = 0;
    std::size_t                        writes_ = 0;
};

}  // namespace hanim::machine
