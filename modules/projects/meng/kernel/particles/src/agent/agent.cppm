// meng.particles.agent — a cloud of particles as a subject of the agent kernel (D-173, D-174): an agent reads
// what is in flight (where, of what, how hot) and what struck the world, finds those near a place, emits more,
// steps the cloud, returns to a frame and asks what would be — the same requests, the same bits.
//
//     particles::agent::Scene scene(std::move(*cloud), world);      // `world`: the owner's surfaces, kept alive by it
//     meng::agent::SubjectSession session({&scene});
//     // → {"op":"particles.emit","at":[0,1,0],"velocity":[0,3,0],"material":"iron","kelvin":1500,"count":20,"spread":1}
//     // → {"op":"particles.step","steps":60}   → {"op":"particles.observe"}
//
// Time: a cloud is a value, so its history is a copy every `every` steps and the emissions given since; a frame
// is reached again by the copy before it and the emissions played again — the same bits (the cloud's own
// determinism). An emission's spread is a number of (frame, its place among the frame's emissions, the
// particle's), so a branch and a replay spread it alike.
//
// What it cannot do yet it says: why a particle is as it is as a record of causes (which law cooled it, which
// strike turned it) comes with the kernels' record of causes (the plan's T1.11); `events` counts what the laws did.
export module meng.particles.agent;

import std;
import openas;
import meng.agent;
import meng.agent.control;
import mlibs.json;
import mlibs.simulation;
export import meng.particles;
export import :catalog;

export namespace meng::particles::agent {

struct Options {
    std::int64_t keep = 3600;        // steps of history kept
    std::int64_t every = 60;         // a copy of the cloud every this many steps
    std::int64_t most_steps = 3600;  // a request's most
};

class Scene final : public meng::agent::Subject {
public:
    // The cloud as it is (its steps are the first frame) among the owner's surfaces, which outlive the scene.
    Scene(Cloud cloud, std::span<const Surface> world, Options options = {});

    // One step with the emissions given for it (the owner's own way in: the same step a request makes).
    [[nodiscard]] std::expected<void, std::string> step();
    [[nodiscard]] const Cloud& cloud() const noexcept { return history_.world(); }
    [[nodiscard]] std::int64_t frame() const noexcept { return history_.frame(); }
    [[nodiscard]] std::int64_t earliest() const noexcept { return history_.earliest(); }

    // ── the cloud as a subject ────────────────────────────────────────
    [[nodiscard]] std::string_view name() const noexcept override { return "particles"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "meng.particles@0.1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override {
        return {.observation = true, .budget = true, .control = true, .time = true, .causes = false, .provenance = false, .preview = true, .history = false};
    }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return catalog; }
    [[nodiscard]] std::string_view listing() const noexcept override { return meng::particles::agent::listing; }
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override { return meng::particles::agent::guide; }
    [[nodiscard]] std::uint64_t state_hash() const override { return history_.world().fingerprint(); }
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

private:
    // An emission an agent gave, before the step from `frame`; `order` its place among that frame's.
    struct Emission {
        std::int64_t  frame = 0;
        std::uint32_t order = 0, count = 1;
        Spawn         spawn;
        float         spread = 0;
    };
    [[nodiscard]] std::string observed(const Cloud& cloud, std::optional<std::int64_t> budget) const;
    [[nodiscard]] std::string particle_json(const Cloud& cloud, std::size_t particle) const;
    [[nodiscard]] std::string status() const;

    // How the cloud is stepped and kept (mlibs.simulation's Rewind).
    struct Stepping {
        using World = Cloud;
        using Input = Emission;
        using Image = Cloud;
        std::span<const Surface> surfaces;
        std::vector<Spawn>       spawns;  // room a step reuses
        [[nodiscard]] std::int64_t frame(const World& world) const;
        [[nodiscard]] Image save(const World& world) const;
        bool restore(World& world, const Image& image) const;
        std::expected<void, std::string> advance(World& world, std::span<const Input> inputs);
    };

    Options                      options_;
    Stepping                     stepping_;  // for a branch's own frames
    mlibs::simulation::Rewind<Stepping> history_;
    std::optional<std::uint32_t> temperature_;
};

}  // namespace meng::particles::agent
