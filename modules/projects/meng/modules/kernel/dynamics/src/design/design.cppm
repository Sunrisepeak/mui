// meng.dynamics.design — a world's design service (the world plan §6; D-387–D-393): the world documents of a
// directory (`<name>.world.xdef.json`, or `.ts` evaluated to its snapshot) as a designed subject of the agent kernel
// (meng.agent.design@1). Each world is a tree of its settings and its entities; each property is typed and written
// where its value is written (mlibs.ts:source): a literal of the world's own text in place, a value another document
// gives (an instance's `$from`, a layer) set on the world's own instance or by an override with the entity's id
// (mlibs.xdef.compose). A change is built before it is written — what does not build is refused with why, nothing
// kept — and its undo gives the text back. Where each entity is at a moment is the world run to it (meng.dynamics.
// rigid3, fixed steps): the facet `world`.
//
//     meng::dynamics::design::Worlds worlds("levels");
//     meng::agent::SubjectSession session({&worlds});
//     → {"op":"world.set","node":"level/entities/crate","property":"at","value":[0,3,0]}
//     → {"op":"space","subject":"world","of":"level","time":1,"dimensions":3}
export module meng.dynamics.design;

import std;
import meng.agent;
import meng.agent.control;
export import :world;
export import :consequences;
export import :behavior;
export import :catalog;  // world.design.ops.xdef.ts, ops-gen

export namespace meng::dynamics::design {

class Worlds final : public meng::agent::DesignSubject, public meng::agent::Sources {
public:
    // The worlds of a directory (each `<name>.world.xdef.json` or `.ts` in it).
    explicit Worlds(std::filesystem::path directory);
    ~Worlds() override;
    Worlds(const Worlds&) = delete;
    Worlds& operator=(const Worlds&) = delete;

    // ── the subject ──
    [[nodiscard]] std::string_view name() const noexcept override { return "world"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "meng.world.design@1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override;
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return catalog; }
    [[nodiscard]] std::string_view listing() const noexcept override { return design::listing; }
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override { return design::guide; }
    [[nodiscard]] std::uint64_t state_hash() const override;
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

    // ── its design (meng.agent.design@1) ──
    [[nodiscard]] meng::agent::Facets facets() const noexcept override;
    // The assets the worlds' entities look like, each with the entities that use it (`assets`).
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignAsset>, std::string> assets() override;
    [[nodiscard]] meng::agent::Sources* sources() noexcept override { return this; }
    [[nodiscard]] std::optional<Place> place_of(const meng::agent::Request& request) const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::vector<meng::agent::NodeKind> kinds() const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;
    [[nodiscard]] std::expected<meng::agent::DesignTime, std::string> time(std::string_view at) override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignPlacement>, std::string> placements(std::string_view of, double time) override;
    [[nodiscard]] std::expected<std::unique_ptr<meng::agent::Design>, std::string> version(const std::map<std::string, std::string>& texts) override;

    // ── its sources: the world files, by name ──
    [[nodiscard]] std::map<std::string, std::string> texts() override;
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason reason) override;
    [[nodiscard]] std::string state() override;

    // A world composed and read (its name: `level` for `level.world.xdef.json`). Error: its problems, each at its
    // pointer.
    [[nodiscard]] std::expected<WorldSpec, std::vector<std::string>> world(std::string_view name);
    // A behaviour of the directory by its name (`patrol` for `patrol.system.xdef.json` or `.ts`), read and compiled.
    // Error: its problems, each said with where.
    [[nodiscard]] std::expected<Behavior, std::vector<std::string>> behavior(std::string_view name);

    struct Impl;

private:
    explicit Worlds(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

}  // namespace meng::dynamics::design
