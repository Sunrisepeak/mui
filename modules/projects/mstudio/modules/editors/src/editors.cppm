// mstudio.editors — Meng Studio's generic editors and the workbench's window (the design 2026-12-20 §7, §8).
//
// An editor is a view of omui over the design service's facets: it reads a domain as an agent does — `tree`, `props`,
// `preview`, `at` — and changes it only by the requests of the catalogs, through the person's session, so what a
// person does here is a request on record that an agent could have sent (one write path, D-343). The window lays
// the workbench's layout out: splits as rows and columns, tab groups with their tabs, each area its editor's view.
//
//     mstudio::PluginHost plugins;
//     mstudio::Workbench workbench(mstudio::editors::first_layout("bounce"), plugins);
//     mstudio::editors::add_editors(workbench);
//     mstudio::editors::Studio studio(workbench, {&documents});      // a designed subject: hanim's documents
//     omui::AppSpec spec{.title = "Meng Studio", .view = [&] { return mstudio::editors::window(studio); }};
//     spec.setup = [&](omui::Runtime& runtime) { mstudio::editors::attach(studio, runtime); };
export module mstudio.editors;

import std;
export import omui.view;
export import mstudio;
import meng.agent;
import mrender.raster;
import openas;

export namespace mstudio::editors {

// A designed domain's state as its facets answer it — each node by its address, its kind and its properties'
// values (JSON) — read in the process at the owner's safe point, as a picture is (Studio::picture).
struct Snapshot {
    struct Node {
        std::string kind;
        std::map<std::string, std::string> values;
    };
    std::map<std::string, Node> nodes;
};
// What differs between two states at one address: a node added or removed, its kind changed, or a property's value
// changed (`before` and `after` as JSON, "null" where it had none). In the order of the addresses, then properties.
struct Difference {
    enum class Kind : std::uint8_t { added, removed, retyped, changed };
    std::string address;
    Kind kind = Kind::changed;
    std::string property, before, after;
};
[[nodiscard]] std::vector<Difference> differences(const Snapshot& before, const Snapshot& after);

// What the window works through: the workbench and the domains it holds, and the person at the window, whose
// requests go through a session of their own (decided and recorded like an agent's).
class Studio {
public:
    Studio(Workbench& workbench, std::vector<meng::agent::Subject*> domains, openas::Actor person = {openas::Kind::person, "you", {}});
    ~Studio();
    Studio(const Studio&) = delete;
    Studio& operator=(const Studio&) = delete;

    // What one request answered: done or not, its data (JSON), or its error.
    struct Reply {
        bool done = false;
        std::string data, code, text;
    };
    // A request as the person sends it: decided and recorded as an agent's. After a change, the signals below are
    // read again.
    Reply ask(std::string_view request);

    [[nodiscard]] Workbench& workbench() noexcept;
    // The session the person's requests go through, and the subjects it holds (the workbench first).
    [[nodiscard]] meng::agent::SubjectSession& session() noexcept;
    // The workbench and the domains: what the application serves agents beside its interface.
    [[nodiscard]] std::vector<meng::agent::Subject*> subjects() const;
    // The books an application's runtime keeps for its sessions (what was asked, what changed, who holds which
    // place) and its clock: the person's session uses them from now on, so agents read what the person did and a
    // person's gesture holds a property against their writes (`attach` gives the runtime's).
    void share(const Governance& governance);
    // The designed domain's sources, by name, as their texts are now (none: it keeps none).
    [[nodiscard]] std::map<std::string, std::string> sources();
    // The designed subject the editors open: the first of the domains that is designed ("" none).
    [[nodiscard]] std::string domain() const;
    // The designed domain's state now (its structure and properties). Error: no domain here has a structure.
    [[nodiscard]] std::expected<Snapshot, std::string> snapshot();
    // The state the history compares with: now. Until marked, the state when the history first asked.
    void mark();
    // What differs between the state marked and now, by address (the history's differences).
    [[nodiscard]] std::vector<Difference> since_mark();
    // The person, as openas writes an actor ("person:you").
    [[nodiscard]] std::string person() const;
    // A document's picture at a moment and scale, RGBA8: read in the process from the domain's design — the pixels
    // the request `preview` answers as base64 — and kept while the domain's state, the moment and the scale are the
    // same.
    [[nodiscard]] std::expected<std::shared_ptr<const mrender::raster::Surface>, std::string> picture(std::string_view of, double time, double scale);
    // The image in a window's store an area draws its picture from: one an area, updated in place when the picture
    // changes (what an editor of a plugin draws a picture with, too).
    [[nodiscard]] mrender::ImageRef image(std::string_view area, mrender::ImageStore& store, const std::shared_ptr<const mrender::raster::Surface>& picture);

    // What the views follow, each told only when it changes: the layout (its snapshot), the person's selection and
    // the designed domain's state (its hash).
    omui::Signal<std::string> layout = omui::signal<std::string>("");
    omui::Signal<std::vector<std::string>> selection = omui::signal<std::vector<std::string>>({});
    omui::Signal<std::uint64_t> state = omui::signal<std::uint64_t>(0);
    // The agents' level and how many requests wait for the person ("" the workbench governs none): the status bar's.
    omui::Signal<std::string> policy = omui::signal<std::string>("");
    // Read them again: what changed elsewhere — an agent's request on another session — shows. A change the person
    // asks for here reads them at once; the application reads them a few times a second besides.
    void refresh();

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

// An editor type's view of one area (or card): what it shows comes from the area's `of` and state.
using EditorView = std::function<omui::Element(Studio& studio, const Area& area)>;

// The generic editor types, registered in the workbench as built-in editors, each opening what has the facet it
// reads: `outline` (`structure`: a domain's nodes, the person's selection marked; pressing one selects it),
// `preview` (`preview`: a document's picture at the area's moment; pressing a pixel selects the node that drew it)
// `properties` (`properties`: the area's node or the person's selection, each property edited the way its type is,
// and written by the request the facet gives for it), `timeline` (`time`: a document's spans on one scale and its
// moment, which moves the document's previews), `operations` (`operations`: the domain's catalog, an operation a form
// sent as the person's request) and `source` (`sources`: the domain's sources as text, read only); `history` (what
// differs since a state marked, by address, from the structure and properties of the two states; the book of
// changes by batch, an agent's marked until a person reviews it; one's own last change taken back),
// `participants` (who is here, each agent's level, what waits for the person's answer, a stop for all) and
// `activity` (the book of facts, each with the basis it was decided on).
void add_editors(Workbench& workbench);
// An editor type's view (a view saying it is missing, for a type without one).
[[nodiscard]] EditorView view_of(std::string_view editor);

// Each view by itself (what the window places in an area).
[[nodiscard]] omui::Element outline(Studio& studio, const Area& area);
[[nodiscard]] omui::Element preview(Studio& studio, const Area& area);
[[nodiscard]] omui::Element properties(Studio& studio, const Area& area);
[[nodiscard]] omui::Element timeline(Studio& studio, const Area& area);
[[nodiscard]] omui::Element operations(Studio& studio, const Area& area);
[[nodiscard]] omui::Element source(Studio& studio, const Area& area);
[[nodiscard]] omui::Element history(Studio& studio, const Area& area);
[[nodiscard]] omui::Element participants(Studio& studio, const Area& area);
[[nodiscard]] omui::Element activity(Studio& studio, const Area& area);

// A layout a project starts with when it has none: the outline beside the preview of `document`.
[[nodiscard]] Layout first_layout(std::string_view document);
// The workbench's main window as a view: its splits as rows and columns, its tab groups with their tabs, each area
// its editor's view under a title. Laid out again after each change.
[[nodiscard]] omui::Element window(Studio& studio);
// What the application does once its runtime exists (its setup): its endpoint serves agents the workbench and the
// domains beside the interface, each request decided by the application's access, and the signals are read four
// times a second, so what an agent changes shows. `detach` lets go (its teardown).
void attach(Studio& studio, omui::Runtime& runtime);
void detach(Studio& studio, omui::Runtime& runtime);

// An address as an element id: each '/' a '.', each other character an id cannot have ('agent:helper') a '_'.
[[nodiscard]] std::string id_of(std::string_view address);

}  // namespace mstudio::editors
