// mstudio:plugin_files — the files of a project's own plugins among the project's sources: the subject `plugin`, one of
// the project's domains. A plugin's manifest, its words, its states' samples, its code and cases are edited by
// `project.edit` with everything else, in one history and in the record of the work.
//
//   sources    every text of the plugins found inside the project, at its path in it (`plugins/notes/notes.plugin.xdef.ts`),
//              but those another domain has (`held`: the views). Put in by writing the files and reloading the plugins they
//              are of; what does not load is put back and refused. A plugin that runs gets no effect it did not have: that
//              is a person's to agree to
//   structure  the files in their folders
//
// `PluginDesign` is one plugin by itself, with a catalog and a history of its own (`mstudio plugin dev`).
export module mstudio:plugin_files;

import std;
import openas;
import meng.agent;
import :host;

export namespace mstudio {

class PluginFiles final : public meng::agent::Carded<meng::agent::DesignSubject> {
public:
    // Those of `host` inside `project`; `held`: the endings of the files other domains have. `host` outlives it.
    PluginFiles(PluginHost& host, std::filesystem::path project, std::vector<std::string> held);
    ~PluginFiles() override;
    PluginFiles(const PluginFiles&) = delete;
    PluginFiles& operator=(const PluginFiles&) = delete;

    // Whose the changes put in from now on are: who edits a plugin is its author (`PluginHost::edited`). `elsewhere`: they
    // come from another machine — a participant who joined, the authority this project follows (then nobody here is named).
    // A plugin that runs here and is changed so stops, and waits for the person here to enable it: agreeing to it was
    // agreeing to it as they, or who works beside them, made it.
    void by(const std::optional<openas::Actor>& actor, bool elsewhere = false);

    [[nodiscard]] std::uint64_t state_hash() const override;
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;
    [[nodiscard]] meng::agent::Facets facets() const noexcept override;
    [[nodiscard]] meng::agent::Sources* sources() noexcept override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::vector<meng::agent::NodeKind> kinds() const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace mstudio

// What is one for both ways to edit a plugin's files.
namespace mstudio::plugin_files {

using Texts = std::map<std::string, std::string>;

// What kind of source a file is, by its name: "manifest", "catalog", "cases", "view", "code", "file"; and all of them.
[[nodiscard]] std::string kind_of(std::string_view path);
[[nodiscard]] std::vector<meng::agent::NodeKind> kinds(std::string_view written_by, std::string_view remove);
// A path a plugin's file may have: inside its directory, none of its parts hidden or climbing out.
[[nodiscard]] bool inside(std::string_view path);
// Every file under `root` but what is hidden, built (`target`) or fetched (`node_modules`), by its path inside it.
[[nodiscard]] Texts read(const std::filesystem::path& root);
// The files under `root` written as `wanted` says, of those there are `now` (one it lacks taken out): the paths changed.
std::vector<std::string> write(const std::filesystem::path& root, const Texts& wanted, const Texts& now);
// What is directly inside `address` of files by their paths, folders after files. None: nothing is there.
[[nodiscard]] std::optional<std::vector<meng::agent::DesignNode>> children(const Texts& texts, std::string_view address);
// A file's `text`, written by `write`; what is no text by its size (`bytes`). None: it is a folder (no properties), or nothing is there.
[[nodiscard]] std::optional<std::vector<meng::agent::DesignProperty>> properties(const Texts& texts, std::string_view address, std::string write);

}  // namespace mstudio::plugin_files
