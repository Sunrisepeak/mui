// mstudio.project — a project opened as Meng Studio's workbench: the domains built in over its directory, the plugins
// it has, its layout, and the workbench and studio a window draws. `mstudio open` is this in a window; the workbench's
// page is this in a page. A program names the domains it opens; each beside hanim's documents is a module of its own
// (`mstudio.project.worlds`, `.behaviors`, `.assets`, `.vector`, by feature; `.designers`, the workbench's own plugins), so a program carries those alone.
//
//     auto project = mstudio::Project::open({.directory = dir, .domains = {animation(), project_assets(), vector_operations()}});
//     spec.view  = [&] { return editors::window((*project)->studio()); };
//     spec.setup = [&](omui::Runtime& runtime) { (*project)->attach(runtime); };
export module mstudio.project;

import std;
export import mstudio;
export import mstudio.editors;
import omui.view;

export namespace mstudio {

// A domain built into a program: its manifest, and what serves it over a project's directory. `draws`: how the preview
// draws a subject of its on the window's own device, asked of what is served now (none: by the subject's picture).
struct Domain {
    Manifest manifest;
    std::function<std::unique_ptr<Plugin>(const std::filesystem::path& project)> make;
    struct Drawer {
        std::string subject;
        std::function<editors::Drawer(Plugin& served)> of;
    };
    std::optional<Drawer> draws;
    // Where it writes behind its answers: what is not written yet, and writing it now (none: what it answered is written).
    std::function<Unsaved(Plugin& served)> unsaved;
    std::function<void(Plugin& served)> save;
};
// The manifest a built-in domain has: its name and version, designed (meng.agent.design@1), reading and reversible.
[[nodiscard]] Manifest domain_manifest(std::string name);
// hanim's documents, timelines, state machines and rigs: what the workbench's editors open.
[[nodiscard]] Domain animation();

struct Opening {
    std::filesystem::path directory;
    std::vector<Domain> domains;                     // each enabled, in order: the editors open the first's documents first
    std::vector<std::filesystem::path> plugins;      // directories of script plugins, each enabled
    std::vector<std::string> installed;              // the plugins in .mstudio/plugins enabled, by name
    std::filesystem::path carried;                   // a directory of plugins that come with the program (`designers`), enabled; one of the same name found before is the person's, and kept
    std::string document;                            // what the preview opens on (none: what it showed last, or the first there is)
    std::optional<Keeping> store;                    // what keeps the directory where the file system does not (a page's store); none: the disk
    std::function<void(std::string_view)> told;      // what is wrong and does not stop it: a plugin that does not load
};

// A project open. It stays where it is: the plugins, the workbench and the studio name each other.
class Project {
public:
    // Error: the directory is none, a domain does not start, the project's layout does not read.
    [[nodiscard]] static std::expected<std::unique_ptr<Project>, std::string> open(Opening opening);
    ~Project();
    Project(const Project&) = delete;
    Project& operator=(const Project&) = delete;

    [[nodiscard]] const std::filesystem::path& directory() const noexcept;
    [[nodiscard]] PluginHost& plugins() noexcept;
    [[nodiscard]] Workbench& workbench() noexcept;
    [[nodiscard]] editors::Studio& studio() noexcept;

    // In a runtime: the book of facts kept with the project (.mstudio/facts.jsonl), the studio's operations served, the
    // project's roles (roles/<name>.role.xdef.json) defined as its person would define them. What is laid over the
    // project here — the layout as arranged, the settings — is written once it rests (.mstudio/workbench.json) and laid
    // over it again when it is opened.
    void attach(omui::Runtime& runtime);
    void detach(omui::Runtime& runtime);

private:
    struct Impl;
    explicit Project(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

}  // namespace mstudio
