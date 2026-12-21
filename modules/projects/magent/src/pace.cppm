// meng.agent:pace — how a running world and the participants seated in it keep time (D-395; the world plan §4.2).
// A subject that runs offers seats (an entity, a player's slot): each says what its sitter sees, who may sit and its
// tier. A participant sits through the kernel's `sit` (a claim of the kind `seat`); its actions take effect at a step,
// never in the frame's path, and each is recorded by step, so the world plays again bit for bit without any sitter.
// When the world takes its next step is its pace: `live` (its own clock; an action that comes late takes effect at the
// next step, and is recorded so), `lockstep` (when every occupied seat has acted: tests, evaluations, training), or
// `turns` (the seat whose turn it is, the seats in the order they sat). Whatever the pace, a frame never waits.
//
//     agent::Gate gate(agent::Pace::lockstep);
//     gate.sat("world/guard");
//     auto at = gate.act("world/guard", 120, world.next());   // the step it takes effect at
//     if (gate.ready(world.next())) { world.step(inputs.at(world.next())); gate.stepped(world.next()); }
export module meng.agent:pace;

import std;

export namespace meng::agent {

enum class Pace : std::uint8_t { live, lockstep, turns };
[[nodiscard]] std::string_view name_of(Pace pace) noexcept;
[[nodiscard]] std::optional<Pace> pace_named(std::string_view name) noexcept;

// A seat a subject offers: where it is (an address of the subject), what its sitter sees (a view the subject names:
// `player`, `senses`), its tier's name, and who may sit (actor patterns: `*` anyone, `agent:*` any agent, `person:*`
// any person, or a whole actor).
struct SeatInfo {
    std::string at, view, tier;
    std::vector<std::string> who{"*"};
};
// Whether `actor` ("agent:a;via=session:1") may sit in the seat: one of its patterns names it.
[[nodiscard]] bool may_sit(const SeatInfo& seat, std::string_view actor) noexcept;

// An action from a seat, for a step: what plays the world again without its sitter.
struct Input {
    std::uint64_t step = 0;
    std::string seat, actor;
    std::string action;  // as JSON
};

// When a world takes its next step, by its pace and its occupied seats.
class Gate {
public:
    explicit Gate(Pace pace = Pace::live) : pace_(pace) {}

    [[nodiscard]] Pace pace() const noexcept { return pace_; }
    void set_pace(Pace pace) noexcept { pace_ = pace, acted_.clear(); }
    // A seat occupied, and left (its sitter stood up, or its lease ended).
    void sat(std::string_view seat);
    void stood(std::string_view seat);
    [[nodiscard]] std::span<const std::string> occupied() const noexcept { return occupied_; }

    // An action from `seat`; `next` is the step the world takes next. The step it takes effect at: live, the step
    // asked when it is still ahead, else `next`; lockstep and turns, `next` (the step waited on). Error: a seat not
    // occupied, or under turns one whose turn it is not.
    [[nodiscard]] std::expected<std::uint64_t, std::string> act(std::string_view seat, std::uint64_t asked, std::uint64_t next);
    // Whether the world may take step `next`: live always; lockstep when every occupied seat has acted for it; turns
    // when the seat whose turn it is has. No seat occupied: always (the world runs by its behaviours).
    [[nodiscard]] bool ready(std::uint64_t next) const;
    // Whose turn it is at `next` (turns): the occupied seats in the order they sat, one a step.
    [[nodiscard]] std::optional<std::string> turn(std::uint64_t next) const;
    // The world took step `next`: what it waited on starts again.
    void stepped(std::uint64_t next);

private:
    Pace pace_;
    std::vector<std::string> occupied_;  // in the order they sat
    std::vector<std::string> acted_;     // for the step waited on
};

// A running world's inputs by step, in the order they arrived within a step.
class Inputs {
public:
    void record(Input input);
    [[nodiscard]] std::vector<Input> at(std::uint64_t step) const;
    [[nodiscard]] std::span<const Input> all() const noexcept { return inputs_; }
    // What came after `step` forgotten (the world went back to it and goes on as another branch).
    void cut_after(std::uint64_t step);

private:
    std::vector<Input> inputs_;  // by step, arrival order within one
};

}  // namespace meng::agent
