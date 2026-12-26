// mstudio:plugin_design — a plugin as a designed subject (the design 2026-12-20 §16's `plugin dev`, §13.8, the plan's
// P2): the subject `plugin`, whose sources are the plugin's own files — its manifest, its catalogs, its code, its
// views, its cases — and whose catalog (plugin.ops.xdef.ts) edits them and keeps their history.
//
//   sources    every file of its directory but what is hidden (`.mstudio/`, where its history is kept): put in by
//              writing the files and reloading the plugin, its state kept (the state is the plugin's own subject's
//              source, `<plugin>.state.json`, apart from these); a set of texts that does not load is put back and
//              refused, nothing changed
//   structure  each file a node at its path (`ui/notes.view.xdef.ts` inside `ui`), its kind the file's
//   properties a file's `text`, written by `plugin.edit` — the request an agent sends and an editor's field sends
//   history    the kernel's (meng.agent:history): commit, branch, switch, revert, diff, merge, tag
//
// Who edits it through this subject becomes its author (PluginHost::edited): a plugin an agent wrote in a dev session
// runs within that agent's level, whatever its manifest's `author` says.
export module mstudio:plugin_design;

import std;
import meng.agent;
import meng.agent.control;
import :host;
import :plugin_files;

export namespace mstudio {

class PluginDesign final : public meng::agent::DesignSubject {
public:
    // The plugin `name` that `host` holds (found in a directory), its history kept in `history` (none: the plugin's
    // `.mstudio/history`). Both outlive it. A history whose last commit an agent made makes that agent its author.
    PluginDesign(PluginHost& host, std::string name, std::filesystem::path history = {});
    ~PluginDesign() override;
    PluginDesign(const PluginDesign&) = delete;
    PluginDesign& operator=(const PluginDesign&) = delete;

    [[nodiscard]] std::string_view name() const noexcept override { return "plugin"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "mstudio.plugin.design@1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override;
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override;
    [[nodiscard]] std::string_view listing() const noexcept override;
    [[nodiscard]] std::uint64_t state_hash() const override;
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

    [[nodiscard]] meng::agent::Facets facets() const noexcept override;
    [[nodiscard]] meng::agent::Sources* sources() noexcept override;
    [[nodiscard]] std::optional<Place> place_of(const meng::agent::Request& request) const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::vector<meng::agent::NodeKind> kinds() const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;

    // The plugin it designs, and its history's directory.
    [[nodiscard]] const std::string& plugin() const noexcept;
    [[nodiscard]] const std::filesystem::path& history_directory() const noexcept;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace mstudio
