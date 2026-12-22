// mstudio.example.tables — a project's CSV tables as a designed subject (meng.agent.design@1): a table a node, its rows
// inside it, each row's cells its properties. Nothing here knows the workbench: the subject is served over a stream
// (main.cpp), and any editor over a design reads and writes it.
export module mstudio.example.tables;

import std;
import meng.agent;
import meng.agent.control;

export namespace mstudio::example {

class Tables final : public meng::agent::DesignSubject {
public:
    explicit Tables(std::filesystem::path directory) : directory_(std::move(directory)) {}

    [[nodiscard]] std::string_view name() const noexcept override { return "tables"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "mstudio.example.tables@1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override;
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override;
    [[nodiscard]] std::string_view listing() const noexcept override;
    [[nodiscard]] std::uint64_t state_hash() const override;
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

    [[nodiscard]] meng::agent::Facets facets() const noexcept override { return {.operations = true, .structure = true, .properties = true}; }
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::vector<meng::agent::NodeKind> kinds() const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;

private:
    std::filesystem::path directory_;
};

}  // namespace mstudio::example
