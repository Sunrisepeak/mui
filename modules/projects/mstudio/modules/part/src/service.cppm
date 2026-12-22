// mstudio.part:service — the subject `part`: a project's `part@1` files, designed (meng.agent.design@1) by the catalog
// part.ops.xdef.ts. The documents are the one truth: what a part is — its sketches solved, its outline, its faces — is
// worked out from them, never kept beside them. A change is solved from the last answer before it is written; the places
// are written into the document only where solving from them alone would not reach that answer again.
export module mstudio.part:service;

import std;
export import meng.agent;
import meng.agent.control;
import :document;

namespace mstudio::part {
struct Files;  // the parts read (:state)
}  // namespace mstudio::part

export namespace mstudio::part {

class Parts final : public meng::agent::DesignSubject, public meng::agent::Sources {
public:
    explicit Parts(std::filesystem::path project);
    ~Parts() override;
    Parts(const Parts&) = delete;
    Parts& operator=(const Parts&) = delete;

    [[nodiscard]] std::string_view name() const noexcept override { return "part"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "mstudio.part@1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override;
    [[nodiscard]] std::string_view listing() const noexcept override;
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override;
    [[nodiscard]] std::vector<meng::agent::Term> terms() const override;
    [[nodiscard]] std::uint64_t state_hash() const override;
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

    [[nodiscard]] meng::agent::Facets facets() const noexcept override;
    [[nodiscard]] meng::agent::Sources* sources() noexcept override { return this; }
    [[nodiscard]] std::optional<Place> place_of(const meng::agent::Request& request) const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::vector<meng::agent::NodeKind> kinds() const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;
    [[nodiscard]] std::vector<std::string> formats() const override { return {"image/svg+xml"}; }
    [[nodiscard]] std::expected<meng::agent::Picture, std::string> preview(const meng::agent::PreviewAsk& ask) override;
    [[nodiscard]] std::expected<std::vector<std::string>, std::string> at(std::string_view of, double x, double y, double time) override;
    [[nodiscard]] std::expected<std::unique_ptr<meng::agent::Design>, std::string> version(const std::map<std::string, std::string>& texts) override;

    [[nodiscard]] std::map<std::string, std::string> texts() override;
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason reason) override;
    [[nodiscard]] std::string state() override;

private:
    explicit Parts(std::unique_ptr<Files> state);
    void refresh_for_reading();  // the files as they are on disk now
    std::unique_ptr<Files> state_;
};

}  // namespace mstudio::part
