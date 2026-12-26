// oweb:tool — a site without opening a page, as an agent's subject, `site`: its catalog's operations
// (oweb.ops.xdef.ts) — site.build, site.routes, site.page. The `oweb` command is this subject behind the tool
// kernel's entries (meng.agent:host): `oweb site.build --site docs --out dist`, `oweb mcp`.
export module oweb:tool;

import std;
export import meng.agent;
export import oweb.shell;
import :catalog;

export namespace oweb {

class Sites final : public meng::agent::Subject {
public:
    // The sites as the shell's own page shows them; or with a view of one's own (SiteOptions::view) — a site whose
    // navigation is its own builds with a program of its own, this subject behind the same entries.
    Sites() = default;
    explicit Sites(shell::View view) : view_(std::move(view)) {}
    [[nodiscard]] std::string_view name() const noexcept override { return "site"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "oweb@1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return catalog; }
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override;
    [[nodiscard]] std::string_view listing() const noexcept override { return oweb::listing; }
    [[nodiscard]] std::uint64_t state_hash() const override { return 0; }  // it keeps nothing between requests
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

private:
    shell::View view_;
};

}  // namespace oweb
