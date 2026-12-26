// mstudio.vector — the vector operations of Meng Studio's workbench (the plan's ED9): the subject `vector`, whose
// operations (vector.ops.xdef.ts) compute shapes' outlines as SVG path data — shapes and a pen's path made, anchors
// read, moved, inserted, removed and made corners or smooth, paths combined and offset — over mlibs.geom (its path
// editing and its outlines). It holds no state and writes nothing: a vector tool (the plugin `vector.tools`) writes
// what it answers through a domain's property of type `path` (meng.agent.design@1), so the domain records and takes
// the change back, whichever domain the shape is in.
//
//     mstudio::vector::Paths paths;
//     meng::agent::SubjectSession session({&paths, &documents});
//     // → {"op":"vector.insert","d":"M0 0 C10 0 20 10 20 20","segment":0,"t":0.5}  → {"d":"M0 0 C5 0 …"}
export module mstudio.vector;

import std;
export import meng.agent;
export import :catalog;

export namespace mstudio::vector {

class Paths final : public meng::agent::Subject {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "vector"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "mstudio.vector@1"; }
    // Nothing of its own to observe or change: what it answers is a function of what it is asked.
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return catalog; }
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override { return vector::guide; }
    [[nodiscard]] std::string_view listing() const noexcept override { return vector::listing; }
    // Its state is its version: what it answers depends on nothing but what it is asked.
    [[nodiscard]] std::uint64_t state_hash() const override { return 0x6d7374'7665'6331ULL; }
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;
};

}  // namespace mstudio::vector
