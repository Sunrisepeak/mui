// meng.audition — a timeline's gain automation heard and seen, offline, as an agent's subject `audition`: its
// catalog's operation (audition.ops.xdef.ts), audition.automation. A composition of hanim.timeline, meng.audio and
// an omui view (D-204), reached through meng: `meng audition.automation curve.timeline.xdef.ts --track music
// --clip fade --out out/fade`.
export module meng.audition;

import std;
export import meng.agent;
export import :catalog;

export namespace meng::audition {

// The operation as a command writes it: one record out (the report), what a person reads to `err`; 0 done, 1
// failed, 2 a request that is not one.
int automation(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err);

class Audition final : public meng::agent::Subject {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "audition"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "meng.audition@1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return catalog; }
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override { return audition::guide; }
    [[nodiscard]] std::string_view listing() const noexcept override { return audition::listing; }
    [[nodiscard]] std::uint64_t state_hash() const override { return 0; }  // it keeps nothing between requests
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;
};

}  // namespace meng::audition
