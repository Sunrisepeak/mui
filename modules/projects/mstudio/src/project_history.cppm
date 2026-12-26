// mstudio:project_history — a project's history (the plan 2026-12-21's CO1): the subject `project`, whose sources are
// those of every domain served, each under its subject's name, and whose catalog (project.ops.xdef.ts) puts several in
// at once and keeps their history — commits, branches, a merge each domain makes as it knows its structure (the
// kernel's Workspace and HistoryOperations).
//
//   sources    `document/welcome.animation.xdef.json`, `machine/door.machine.xdef.json`, …: a domain is a subject whose
//              design has a structure and sources. The workbench's layout is not among them: how a person arranged the
//              window is no part of what is made in it
//   a domain not served now (its plugin off, or not started yet) keeps its sources as the commit shown has them: a
//              commit holds them still, and an operation that would change them is refused, naming the domain
//   undo       the texts there were, put back only over those put in: a source another has changed since refuses it
export module mstudio:project_history;

import std;
import openas;
import meng.agent;
import meng.agent.control;

export namespace mstudio {

// The name of the cut a person looks at to catch up (the work editor's `work.cut`, D-445): a timeline of the project like
// any other while it is looked at, and no part of its sources — never in the history, so never in a session's record —,
// taken away when the project is opened.
inline constexpr std::string_view passing_cut = ".catch-up";

class ProjectHistory final : public meng::agent::DesignSubject {
public:
    // Over the subjects `served` answers at each request (those of the plugins active now), its history kept in
    // `directory` (a project's `.mstudio/history`).
    ProjectHistory(std::function<std::vector<meng::agent::Subject*>()> served, std::filesystem::path directory);
    ~ProjectHistory() override;
    ProjectHistory(const ProjectHistory&) = delete;
    ProjectHistory& operator=(const ProjectHistory&) = delete;

    [[nodiscard]] std::string_view name() const noexcept override { return "project"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "mstudio.project.history@1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override;
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override;
    [[nodiscard]] std::string_view listing() const noexcept override;
    // Another after each of its operations that changes something: a domain's state is the domain's to tell.
    [[nodiscard]] std::uint64_t state_hash() const override;
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

    // Told who asks before each of its operations: a domain whose sources have authors keeps whose the change is.
    void on_ask(std::function<void(const meng::agent::Request& request)> told);

    [[nodiscard]] meng::agent::Facets facets() const noexcept override;
    [[nodiscard]] meng::agent::Sources* sources() noexcept override;
    // The domains served now, by name: what its sources' paths begin with.
    [[nodiscard]] std::set<std::string, std::less<>> domains() const;
    [[nodiscard]] const std::filesystem::path& directory() const noexcept;
    // The branch it is on ("main" before the first commit).
    [[nodiscard]] std::string branch() const;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace mstudio
