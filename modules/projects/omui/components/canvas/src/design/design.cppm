// omui.ui.canvas.design — a directory's canvas behaviours (`<name>.behavior.xdef.ts`, the kind behavior@1; D-399–D-401)
// as an agent's subject, `behavior` (CV1.9): its catalog's operations (behavior.ops.xdef.ts), and a designed subject
// (meng.agent.design@1) a generic editor and the state machine designer show and edit.
//
// Its nodes: `<file>/<behaviour>` with `vars/<name>`, `states/<name>/<child>…` (nested as the file nests them),
// `transitions/<i>` and `actions/<name>`. A transition is written inside its state, under its event; its index is its
// place among all of the behaviour's, in the file's order, and what an editor sees of it is `from` and `on` beside
// `to`, `when` and `do`, as a state machine's (hanim.machine.tool).
//
// A file is a data module: a change is spliced into the author's own text (meng.agent.documents), and compiled by the
// canvas (world::check_behaviors) before anything is written. A value the module computes — `` `${press} && …` `` — is
// not guessed at: the change is refused, naming where it is computed.
export module omui.ui.canvas.design;

import std;
export import meng.agent;
import meng.agent.documents;
export import :catalog;

export namespace omui::world::design {

class Behaviors final : public meng::agent::documents::Designed {
public:
    // The behaviours of `directory` (its own *.behavior.xdef.ts).
    explicit Behaviors(std::filesystem::path directory);

    // The directory's behaviours are this process's from here on: each file that compiles registered by its names
    // (world::load_behaviors), and again whenever this subject changes it — a canvas running one goes on with it from
    // its next event. Asked again (a host that watches the files), those changed since. Answers the names loaded.
    std::vector<std::string> load();

    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

    // The design.
    [[nodiscard]] meng::agent::Facets facets() const noexcept override {
        return {.sources = true, .operations = true, .structure = true, .properties = true, .preview = false, .time = false};
    }
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::vector<meng::agent::NodeKind> kinds() const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason) override;

private:
    void check(const meng::agent::Request& request, meng::agent::Answer& answer) const;

    // What `load` registered, by file, while its text is the same. None: this process does not run them.
    std::optional<meng::agent::documents::Kept<std::monostate>> loaded_;
};

}  // namespace omui::world::design
