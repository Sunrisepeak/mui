// mstudio.workspace — Live Design across domains (D-160, D-204; RC3.10's bar): one design whose sources are several
// domains', each through its own design adapter, mounted side by side in the agent kernel's Workspace under one
// history — an interface's view documents (mstudio.designer's ViewSources) beside an animation's documents
// (hanim.studio's DocumentSources). An edit to both is one change; a refusal in one leaves the other's files as they
// were. Its contract is the adapters' (mlibs.agent.sources@1), kept by the composition itself.
export module mstudio.workspace;

import std;
export import mlibs.agent;

export namespace mstudio::workspace {

// A design of an interface and its animation on disk: `<root>/ui/` (view documents) and `<root>/animation/`
// (animation documents), mounted as `ui` and `animation`.
class Design final : public mlibs::agent::Sources {
public:
    explicit Design(const std::filesystem::path& root);
    ~Design() override;
    Design(const Design&) = delete;
    Design& operator=(const Design&) = delete;

    [[nodiscard]] std::map<std::string, std::string> texts() override;
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason reason) override;
    [[nodiscard]] std::string state() override;

    [[nodiscard]] const std::filesystem::path& ui_directory() const noexcept;
    [[nodiscard]] const std::filesystem::path& animation_directory() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace mstudio::workspace
