// mstudio.designer:view_sources — view documents as a design's sources (D-160's L0; the interface's design adapter for
// a workspace, D-204): the `*.view.xdef.json` of a directory, beside another domain's sources in meng.agent's
// Workspace. An edit is read whole against the registered components before anything is written; what runs is each
// document in its canonical form (omui.viewdoc's format), hashed. Its contract is meng.agent.sources@1.
export module mstudio.designer:view_sources;

import std;
import meng.agent;
import meng.agent.documents;

export namespace mstudio::designer {

class ViewSources final : public meng::agent::Sources {
public:
    // The view documents of `directory` (each `<name>.view.xdef.json`: its own, and a project's in its `data/`).
    explicit ViewSources(std::filesystem::path directory);
    [[nodiscard]] std::map<std::string, std::string> texts() override;
    // Every document read first; an error in one refuses the edit, at its line and column, nothing written. Then
    // each that differs written, each no longer among them removed: {"changed":[…],"removed":[…]}.
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason reason) override;
    // What runs: each document in its canonical form, hashed (a document that does not read, said so).
    [[nodiscard]] std::string state() override;

private:
    meng::agent::documents::Folder folder_;
};

}  // namespace mstudio::designer
