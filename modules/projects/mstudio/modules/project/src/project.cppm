// mstudio.project — a project opened as Meng Studio's workbench: the domains built in over its directory, the plugins
// it has, its layout, and the workbench and studio a window draws. `mstudio open` is this in a window; the workbench's
// page is this in a page. A program names the domains it opens; each beside hanim's documents is a module of its own
// (`mstudio.project.worlds`, `.behaviors`, `.assets`, `.vector`, `.parts`, by feature; `.designers`, the workbench's own plugins), so a program carries those alone.
//
//     auto project = mstudio::Project::open({.directory = dir, .domains = {animation(), project_assets(), vector_operations()}});
//     spec.view  = [&] { return editors::window((*project)->studio()); };
//     spec.setup = [&](omui::Runtime& runtime) { (*project)->attach(runtime); };
export module mstudio.project;

import std;
export import mstudio;
export import mstudio.editors;
import openas;
import meng.agent;
import meng.agent.documents.code;
import meng.agent.remote;
import omui.view;
import mlibs.rhi;

export namespace mstudio {

// A domain built into a program: its manifest, and what serves it over a project's directory. `draws`: how the preview
// draws a subject of its on the window's own device, asked of what is served now (none: by the subject's picture).
struct Domain {
    Manifest manifest;
    std::function<std::unique_ptr<Plugin>(const std::filesystem::path& project)> make;
    struct Drawer {
        std::string subject;
        std::function<editors::Drawer(Plugin& served)> of;
        std::function<void(Plugin& served)> device_leaves;  // what it made on the window's device is destroyed now (none: nothing)
    };
    std::optional<Drawer> draws;
    // Its subjects whose pictures are of the project's files alone: a window has them drawn on a thread of their own, by the
    // domain made again there (`Opening::pictures`).
    std::vector<std::string> pictured;
    // Where it writes behind its answers: what is not written yet, and writing it now (none: what it answered is written).
    std::function<Unsaved(Plugin& served)> unsaved;
    std::function<void(Plugin& served)> save;
    // What it has under way in other processes, the newest last, as `workbench.status` tells it: a JSON object each
    // ({"name", "state", "seconds", "why"?}; none: it starts none).
    std::function<std::vector<std::string>(Plugin& served)> jobs;
    // Told the clock of the window that shows it, and that there is none (empty) once none does: what changed a moment ago
    // did so on that clock, in a film as at work (none: it tells no time).
    std::function<void(Plugin& served, std::function<double()> now)> clock;
};
// The manifest a built-in domain has: its name and version, designed (meng.agent.design@1), reading and reversible.
[[nodiscard]] Manifest domain_manifest(std::string name);
// hanim's documents, timelines, state machines and rigs: what the workbench's editors open. `draws_on`: what the pictures
// of its documents are drawn on where no window has a device for them (hanim::studio::Documents::draw_on; none: the CPU).
// `cuts`: what draws a project's timelines, whose clips are not hanim's to draw (`work::pictures`, a cut of recorded work;
// none: a timeline has no picture). `shared`: what the program's domains share of a project (`content`; none: its own).
// A project's shots as who holds them draws them (`animation`'s documents), each by its address at its own time: a
// film's moment borrows them (`content`).
struct Shots {
    // The shot's picture, `width` × `height`, covering it, what is over left off both sides (`asked`: what the film's
    // picture was asked with: its moment is on its way, it may be let go); none: not one it holds, or not of that shape.
    std::function<std::optional<std::expected<meng::agent::Picture, std::string>>(std::string_view shot, double time, std::uint32_t width, std::uint32_t height, const meng::agent::PreviewAsk& asked)> picture;
    // The shot in vectors, for the window's device; an error: it is drawn as its picture.
    std::function<std::expected<editors::Drawing, std::string>(std::string_view shot, double time)> drawing;
};
// What a program's domains share of a project: its code, evaluated and written once, and who draws its shots, by its
// directory (`meng::agent::documents::directory_of`).
struct Shared {
    meng::agent::documents::code::Projects code;
    std::map<std::filesystem::path, std::weak_ptr<const Shots>> shots;
};
struct TimelinePictures {
    // A moment as a picture, as hanim.timeline.tool asks it (its `Pictures`).
    std::function<std::expected<meng::agent::Picture, std::string>(std::string_view stem, std::string_view text, const meng::agent::PreviewAsk& ask)> draw;
    // Once a pump: what draws ends by its own rule, where it is no longer wanted.
    std::function<void()> look;
};
[[nodiscard]] Domain animation(std::function<mlibs::rhi::Device*()> draws_on = {}, std::function<TimelinePictures(const std::filesystem::path& project)> cuts = {},
                               std::shared_ptr<Shared> shared = {});

struct Opening {
    std::filesystem::path directory;
    std::string name;                                // what the window calls it (none: its directory's name)
    std::vector<Domain> domains;                     // each enabled, in order: the editors open the first's documents first
    std::vector<std::filesystem::path> plugins;      // directories of script plugins, each enabled (given by who opens it: their agreement)
    std::vector<std::string> installed;              // the plugins the project lists from .mstudio/plugins: enabled where this user agreed to them
    // What this user agreed to run (D-455): `mstudio::user_agreements()` for a program of theirs; empty: nothing kept,
    // so what a project lists is found and waits for a person.
    std::filesystem::path agreements;
    std::filesystem::path carried;                   // a directory of plugins that come with the program (`designers`), enabled; one of the same name found before is the person's, and kept
    std::string document;                            // what the preview opens on, `film` or in a subject of its name `timeline:film` (none: what it showed last, or the first there is)
    // Opened in panes — the outline, the preview over its timeline, the properties — not on the canvas (D-491); a document
    // asked for is always shown so. A layout the project keeps is as it is.
    bool panes = false;
    // Another's project followed (`mstudio join --window`, a page's `join`): the directory is this participant's copy of it,
    // its person the one invited. None: a project of its own, which may be shared (`share`).
    std::optional<editors::Following::Options> follows;
    // Who the person at the window is to the others (`person:ana`); none: "you".
    std::optional<openas::Actor> person;
    std::optional<Keeping> store;                    // what keeps the directory where the file system does not (a page's store); none: the disk
    std::function<void(std::string_view)> told;      // what is wrong and does not stop it: a plugin that does not load
    // The work of a session in a window recorded as it goes (.mstudio/work/<when>.requests.jsonl; D-438): the
    // requests that changed something, the files' hashes beside them. A person's own pointer is in it only once
    // they turn that on (D-148).
    bool record = true;
    bool record_pointer = false;
    // What another program saves in the project is shown at the window's next frame, whenever that is. Off where what is
    // seen is a function of what is asked (a film of work).
    bool watches = true;
    // The same domains made anew, sharing nothing with those above, called on the thread where a live window's pictures are
    // drawn (`Domain::pictured`): a picture that takes long holds up neither the window nor who works in it. None: each is
    // drawn where it is asked.
    std::function<std::vector<Domain>()> pictures;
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
    [[nodiscard]] const std::string& name() const noexcept;
    [[nodiscard]] PluginHost& plugins() noexcept;
    [[nodiscard]] Workbench& workbench() noexcept;
    [[nodiscard]] editors::Studio& studio() noexcept;

    // What it holds written to its files, before this returns.
    void save();
    // The record of the session under way (none: not attached, or not recorded).
    [[nodiscard]] std::filesystem::path record() const;

    // In a runtime: the book of facts kept with the project (.mstudio/facts.jsonl), the studio's operations served, the
    // project's roles (roles/<name>.role.xdef.json) defined as its person would define them. What is laid over the
    // project here — the layout as arranged, the settings — is written once it rests (.mstudio/workbench.json) and laid
    // over it again when it is opened.
    void attach(omui::Runtime& runtime);
    void detach(omui::Runtime& runtime);

    // Shared with other machines from now on (after `attach`): this window is the project's authority, what participants
    // ask served each frame, the plugins' subjects as they come and go. A project with no commit yet gets one, which
    // offline edits are made from. What it decides about keys — codes used, keys revoked — is kept with the project
    // (.mstudio/trust.json) and holds when it is shared again. Error: it cannot listen, or it follows another's.
    [[nodiscard]] std::expected<meng::agent::remote::Authority*, std::string> share(meng::agent::remote::AuthorityOptions options);
    // The project another shares that this one follows, once attached (none: it follows none).
    [[nodiscard]] editors::Following* following() noexcept;
    // Every domain's sources as one, and their history.
    [[nodiscard]] ProjectHistory& history() noexcept;

private:
    struct Impl;
    explicit Project(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

}  // namespace mstudio
