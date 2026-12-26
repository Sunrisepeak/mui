// meng.runtime.world — a world as one subject (the world plan §6; D-395; feature `world`): its documents designed
// (meng.dynamics.design: the facets, world.get, world.set …) and played from them (the runtime: seats, pace, tiers,
// world.observe, world.act, world.step, world.seek, world.branch), at the same addresses. `world.play` builds the
// world a document describes now and offers each entity's seat at the entity's address (`level/entities/hero`); a
// character's seat and a player's are sat the same way, through the kernel's `sit`. `world.stop` ends the play;
// the documents are designed throughout, and what is played is the document as it was when play began.
//
//     meng::runtime::World world("levels");
//     meng::agent::SubjectSession session({&world}, {.claims = claims});
//     → {"op":"world.play","node":"level"}
//     → {"op":"sit","subject":"world","at":"level/entities/hero"}
//     → {"op":"world.act","seat":"level/entities/hero","axis":[1,0]}   → {"op":"world.step","steps":30}
export module meng.runtime.world;

import std;
import meng.agent;
import meng.agent.control;
export import mlibs.delivery;
export import :catalog;  // world.play.ops.xdef.ts, ops-gen

export namespace meng::runtime {

class World final : public meng::agent::Subject {
public:
    // The worlds of a directory (each `<name>.world.xdef.json` or `.ts`), none played yet.
    explicit World(std::filesystem::path directory);
    ~World() override;
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    [[nodiscard]] std::string_view name() const noexcept override { return "world"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "meng.world@1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override;
    // The design's operations, the runtime's and these two, one catalog.
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override;
    [[nodiscard]] std::string_view listing() const noexcept override;
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override;
    [[nodiscard]] std::vector<meng::agent::Term> terms() const override;
    // The played world's when one is played, else the documents'.
    [[nodiscard]] std::uint64_t state_hash() const override;
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;
    void poll() override;
    [[nodiscard]] meng::agent::Design* design() noexcept override;
    [[nodiscard]] std::vector<meng::agent::SeatInfo> seats() const override;
    void seated(std::string_view at, std::string_view actor, bool sitting) override;

    // The world played (its name), none when none is.
    [[nodiscard]] std::optional<std::string> played() const;

    // Where each entity of the played world is `between` its last two steps (0: a step ago, 1: now) — what a picture
    // drawn at 120 frames a second between a world's 60 steps shows: places mixed straight, turns along the shortest
    // arc (hanim's values). Empty when nothing is played.
    struct Placed {
        std::string id;
        std::array<double, 3> at{0, 0, 0};
        std::array<double, 4> turn{0, 0, 0, 1};
    };
    [[nodiscard]] std::vector<Placed> placed(double between = 1) const;
    // What its entities look like is loaded through `resolver` when a world is played (between frames, never in one),
    // as `platform` takes it — a project's store while it is made, a release's pack after; none: looks are named and
    // not loaded. The resolver outlives the plays.
    void resolve_with(mlibs::delivery::Resolver* resolver, std::string platform = "linux");
    // A look the played world loaded, by its hash; none when it is not loaded.
    [[nodiscard]] std::optional<std::string_view> asset(std::string_view hash) const;
    // The particles the played world's emitters made, where they are now, and of what.
    struct Particle {
        std::array<double, 3> at{0, 0, 0};
        double size = 0;
        std::string material;
    };
    [[nodiscard]] std::vector<Particle> particles() const;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace meng::runtime
