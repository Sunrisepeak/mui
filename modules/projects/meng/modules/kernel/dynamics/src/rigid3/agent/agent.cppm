// meng.dynamics.rigid3.agent — a 3D rigid world as a subject of the agent kernel (D-173, D-174): its state is
// the world the rigid3 family (Jolt under this package's contract) steps; an agent reads its bodies and what
// touched what, casts a ray or a shape into it, pushes a body, drives a joint's motor, walks and jumps a character,
// steps it, returns to a frame, and asks what would be — the same requests, the same bits.
//
//     dynamics::rigid3::agent::Scene scene(std::move(*world));
//     meng::agent::SubjectSession session({&scene});
//     // → {"op":"rigid3.push","body":1,"impulse":[0,400,0]}   → {"op":"rigid3.step","steps":30}   → {"op":"rigid3.observe"}
//
// Time: the world is not a value to copy every step, so its history is a checkpoint (the world's image) every
// `every` steps and the inputs given since (pushes, motors driven, characters walked and jumped); a frame is reached
// again by restoring the checkpoint before it and playing the inputs again — the same bits, as the family's
// contract says.
//
// What it cannot do yet it says: why a body is where it is as a record of causes — who pushed it, which contact
// turned it — and from a body's place back to what moved it come with the kernels' record of causes (the
// plan's T1.11); the contacts a step reports are what touched what, which is not that.
export module meng.dynamics.rigid3.agent;

import std;
import openas;
import meng.agent;
import meng.agent.control;
import mlibs.json;
import mlibs.simulation;
import meng.dynamics.rigid3;
export import :catalog;

export namespace meng::dynamics::rigid3::agent {

class Scene final : public meng::agent::Carded<>, public meng::agent::Rewound {
    friend struct meng::agent::Rewound;

public:
    // The world as it is: its step count is the first frame, the history's first checkpoint.
    explicit Scene(World world, meng::agent::StepLimits options = {});

    // One step with the inputs given for it (the owner's own way in: the same step a request makes).
    void step();
    [[nodiscard]] const World& world() const noexcept { return history_.world(); }

    // ── the world as a subject ────────────────────────────────────────
    [[nodiscard]] std::uint64_t state_hash() const override { return history_.world().state_hash(); }
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

private:
    // What an agent gives the world before a step: an impulse on a body, a joint's motor driven,
    // a character's walk or its jump.
    struct Input {
        enum class Kind : std::uint8_t { push, drive, walk, jump } kind = Kind::push;
        BodyId body;
        Vec impulse;
        std::optional<Vec> at;
        JointId joint;
        Motor::Mode mode = Motor::Mode::off;
        float target = 0;
        CharacterId character;
        Vec velocity;
        float speed = 0;
    };
    static void give(World& world, const Input& input);
    [[nodiscard]] std::string observed(const World& world, std::optional<std::int64_t> budget) const;
    [[nodiscard]] std::string status() const;

    // How the world is stepped and kept (mlibs.simulation's Rewind).
    using Stepping = mlibs::simulation::SavedByItself<meng::dynamics::rigid3::World, Input, &Scene::give>;

    meng::agent::StepLimits options_;
    mlibs::simulation::Rewind<Stepping> history_;
};

}  // namespace meng::dynamics::rigid3::agent
