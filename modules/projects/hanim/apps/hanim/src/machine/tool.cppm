// hanim.machine.tool — hanim's animation state machines (hanim.machine; `<name>.machine.xdef.json`, kind machine@1) as
// an agent's subject, `machine`: its catalog's operations (machine.ops.xdef.ts) — a machine checked, tried at a moment
// of its trial, changed at a JSON pointer. The `hanim` command serves it beside `document` and `timeline`.
//
// Over a directory it is also a designed subject (meng.agent.design@1): each machine's inputs, states (nested as the
// chart nests them), transitions, bindings and trial as nodes — `<m>/inputs/<name>`, `<m>/states/<name>/<child>…`,
// `<m>/transitions/<i>`, `<m>/bindings/<i>`, `<m>/trial/<i>` —, their properties typed and written by `machine.set`,
// the structure by `machine.insert`, `remove` and `move`, every edit read whole before it is written; a machine's
// time is its trial's: when each state is active (a span each time it is), each write a marker. A generic editor
// shows and edits it as it is.
export module hanim.machine.tool;

import std;
export import meng.agent;
export import :catalog;

export namespace hanim::machine::tool {

class Machines final : public meng::agent::DesignSubject, public meng::agent::Sources {
public:
    // Each request names its file: no design.
    Machines() = default;
    // The machines of `directory` (its own *.machine.xdef.json), designed; a request's relative file is its.
    explicit Machines(std::filesystem::path directory) : directory_(std::move(directory)) {}

    [[nodiscard]] std::string_view name() const noexcept override { return "machine"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "hanim.machine@1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return catalog; }
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override { return tool::guide; }
    [[nodiscard]] std::string_view listing() const noexcept override { return tool::listing; }
    // Its directory's texts hashed (none: its state is the files it is given).
    [[nodiscard]] std::uint64_t state_hash() const override;
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

    // The design (over a directory).
    [[nodiscard]] meng::agent::Design* design() noexcept override { return directory_.empty() ? nullptr : this; }
    [[nodiscard]] meng::agent::Facets facets() const noexcept override {
        return {.sources = true, .operations = true, .structure = true, .properties = true, .preview = false, .time = true};
    }
    [[nodiscard]] meng::agent::Sources* sources() noexcept override { return this; }
    [[nodiscard]] std::optional<Place> place_of(const meng::agent::Request& request) const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::vector<meng::agent::NodeKind> kinds() const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;
    [[nodiscard]] std::expected<meng::agent::DesignTime, std::string> time(std::string_view at) override;

    // Its sources: the machines' texts, by their file names; each read before any is written.
    [[nodiscard]] std::map<std::string, std::string> texts() override;
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason reason) override;
    [[nodiscard]] std::string state() override;

private:
    [[nodiscard]] std::filesystem::path file_of(std::string_view given) const;
    void change(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer);
    std::filesystem::path directory_;
};

}  // namespace hanim::machine::tool
