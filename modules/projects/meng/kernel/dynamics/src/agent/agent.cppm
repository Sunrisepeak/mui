// meng.dynamics.agent — a soft body as a subject of the agent kernel
// (D-173, D-174): its state is the body the XPBD family steps; an agent reads
// where it is, how squashed, how fast and what it touches, pushes it, steps
// it, returns to a frame, and asks what would be — the same requests, the
// same bits.
//
//     dynamics::agent::Body body(*dynamics::SoftBody::ring(points, params, planes));
//     meng::agent::SubjectSession session({&body});
//     // → {"op":"body.push","kick":[0,-400]}   → {"op":"body.step","steps":30}   → {"op":"body.observe"}
//
// What it cannot do yet it says: why the body is where it is as a record of
// causes — who pushed it, which contact turned it — and from a particle back
// to what moved it come with the kernels' record of causes (the plan's
// T1.11); `body.contacts` says what the last step touched, which is not that.
export module meng.dynamics.agent;

import std;
import openas;
import meng.agent;
import meng.agent.control;
import mlibs.simulation;
import mlibs.json;
import mlibs.dynamics.xpbd;
export import :catalog;

export namespace meng::dynamics::agent {

struct Options {
    // What the owner holds on every step: the ledges it stands among, a pin. A request's push is added to it.
    mlibs::dynamics::BodyInput    input;
    std::int64_t keep = 3600;        // steps of history kept
    std::int64_t most_steps = 3600;  // a request's most
};

class Body final : public meng::agent::Subject {
public:
    explicit Body(const mlibs::dynamics::SoftBody& initial, Options options = {});

    // One step under what is held (the owner's own way in: the same step a request makes).
    void step();
    [[nodiscard]] const mlibs::dynamics::SoftBody& state() const noexcept { return timeline_.state(); }
    [[nodiscard]] std::int64_t frame() const noexcept { return timeline_.frame(); }

    // ── the body as a subject ─────────────────────────────────────────────
    [[nodiscard]] std::string_view name() const noexcept override { return "body"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "meng.dynamics.body@0.1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override {
        return {.observation = true, .budget = true, .control = true, .time = true, .causes = false, .provenance = false, .preview = true, .history = false};
    }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return catalog; }
    [[nodiscard]] std::string_view listing() const noexcept override { return meng::dynamics::agent::listing; }
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override { return meng::dynamics::agent::guide; }
    [[nodiscard]] std::uint64_t state_hash() const override { return hash_of(timeline_.state()); }
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

    [[nodiscard]] static std::uint64_t hash_of(const mlibs::dynamics::SoftBody& body) noexcept;

private:
    // What a request pushes with: a force and a walk held, a kick once.
    struct Push {
        double force_x = 0, force_y = 0, walk = 0, kick_x = 0, kick_y = 0;
    };
    [[nodiscard]] static std::expected<Push, std::string> push_of(const meng::agent::Request& request, Push held);
    [[nodiscard]] mlibs::dynamics::BodyInput input_of(const Push& push) const noexcept;
    [[nodiscard]] std::string observed(const mlibs::dynamics::SoftBody& body, std::int64_t frame, std::optional<std::int64_t> budget) const;
    [[nodiscard]] std::string status() const;

    Options                                    options_;
    mlibs::simulation::Timeline<mlibs::dynamics::SoftBodyModel> timeline_;
    Push                                       held_;
};

}  // namespace meng::dynamics::agent
