// mstudio.editors — Meng Studio's generic editors and the workbench's window (the design 2026-12-20 §7, §8).
//
// An editor is a view of omui over the design service's facets: it reads a domain as an agent does — `tree`, `props`,
// `preview`, `at` — and changes it only by the requests of the catalogs, through the person's session, so what a
// person does here is a request on record that an agent could have sent (one write path, D-343). The window lays
// the workbench's layout out: splits as rows and columns, tab groups with their tabs, each area its editor's view.
//
//     mstudio::PluginHost plugins;
//     mstudio::Workbench workbench(mstudio::editors::first_layout({.document = "bounce"}), plugins);
//     mstudio::editors::add_editors(workbench);
//     mstudio::editors::Studio studio(workbench, {&documents});      // a designed subject: hanim's documents
//     omui::AppSpec spec{.title = "Meng Studio", .view = [&] { return mstudio::editors::window(studio); }};
//     spec.setup = [&](omui::Runtime& runtime) { mstudio::editors::attach(studio, runtime); };
export module mstudio.editors;

export import :pictures;
import std;
export import omui.view;
export import mstudio;
import meng.agent;
import mlibs.json;
export import meng.agent.remote;
import omui.ui.base;
import mlibs.rhi;
import mrender.raster;
import openas;

namespace mstudio::editors {

// How others' work is shown in the window (shown.cpp): the theme's motions of acts with the tables laid over them, and
// the presence layer turned to the person's settings. Only what differs from what it last laid is set.
class ActsLayers {
public:
    void into(omui::Runtime* runtime, std::filesystem::path project);
    // True when what it shows changed.
    bool lay(Workbench& workbench);
    // Whether nothing of the others is drawn: the layer as it is — turned by the person's setting, or by who films the
    // window —, else, where there is none, the setting.
    [[nodiscard]] bool off(const Workbench& workbench) const;
    [[nodiscard]] const std::vector<std::string>& left_out() const noexcept { return left_out_; }

private:
    void lay_tables(Workbench& workbench);
    void turn_layer(Workbench& workbench);

    omui::Runtime* runtime_ = nullptr;
    std::filesystem::path project_;
    // The motions under the tables (the theme's own, by its name), those another put over them since, and the ones
    // last set.
    std::string name_;
    std::map<std::string, omui::ActMotion, std::less<>> under_, over_, laid_;
    omui::TravelStyle under_travel_, laid_travel_;
    std::optional<omui::TravelStyle> over_travel_;
    std::string tables_;  // the tables laid last, as one text
    // A project's data module evaluated, by its file, until its text changes.
    struct Read {
        std::string source;
        std::expected<std::string, std::string> json;
    };
    std::map<std::string, Read, std::less<>> read_;
    std::vector<std::string> left_out_;
    // The layer turned, and what to.
    omui::NodeId node_{};
    std::string shown_;
    double pace_ = 1;
};

}  // namespace mstudio::editors

export namespace mstudio::editors {


// A moment of a document in vectors, where its domain can give them: drawn by the window's own renderer on its device,
// no picture read back (D-184). Its display list is at the document's own size and valid until the domain is asked again.
struct Drawing {
    const mrender::DisplayList* list = nullptr;  // the plane (over the world, where there is one); none: it is in the world's picture
    double width = 0, height = 0;
    mrender::Color background;
    bool sharp = false;  // drawn for speed while it changes: asked again once it stands (the whole is owed)
    // A 3D world under the plane — or, of what is seen through its look, all there is — drawn on the window's device onto a
    // colour target (rgba8, sampled) of the size given, at the same moment: shown as it is, nothing read back. Where the
    // window draws on no device, the domain's picture is shown instead. None: the list is all.
    std::function<std::expected<void, std::string>(mlibs::rhi::Device& device, mlibs::rhi::Texture onto, std::uint32_t width, std::uint32_t height)> world;
};
using Drawer = std::function<std::expected<Drawing, std::string>(std::string_view of, double time)>;

class Playing;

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
        bool later = false;  // not answered yet: a service's answer comes when it comes, and what it changed shows then
        std::string data, code, text;
        std::string next;    // the ways out of a refusal, a JSON array of {why, request}
    };
    // A request as the person sends it: decided and recorded as an agent's. After a change, the signals below are
    // read again. A view reads by it too: a reading that finds nothing is on record only where it is one they wrote
    // (`written`: the console, a command).
    // `later`: told the answer that was not there yet when this returned, when it comes.
    Reply ask(std::string_view request, bool written = false, std::function<void(const Reply&)> later = {});
    // The same asked as another participant — a palette command an agent ran: decided by its own level and role, and
    // recorded as its own, never as the person's.
    Reply ask_as(const openas::Actor& by, std::string_view request);
    // A reading for a view, asked each time the view is made: as `ask`; where the answer comes later — a subject on another
    // machine — the last one it gave, and the view, which follows `answered`, is made again with the new one when it comes.
    Reply look(std::string_view request);
    omui::Signal<std::uint64_t> answered = omui::signal<std::uint64_t>(0);

    // What an area's view keeps while the area is open — a form half filled, a console's answers and its trace, a reply
    // being typed: one `Kept` for each area and the editor in it, made the first time it is asked for. A view is made
    // anew when the layout changes; this is the same object each time, and it goes when the area is closed.
    template <class Kept>
    [[nodiscard]] std::shared_ptr<Kept> kept(const Area& area) {
        std::shared_ptr<void>& held = keeping(std::format("{}/{}", area.id, area.editor));
        if (!held) held = std::make_shared<Kept>();
        return std::static_pointer_cast<Kept>(held);
    }

    [[nodiscard]] Workbench& workbench() noexcept;
    // The session the person's requests go through, and the subjects it holds (the workbench first).
    [[nodiscard]] meng::agent::SubjectSession& session() noexcept;
    // The workbench and the domains: what the application serves agents beside its interface.
    [[nodiscard]] std::vector<meng::agent::Subject*> subjects() const;
    // Those, and the ones held beside them (add_subject): every subject the person's requests reach.
    [[nodiscard]] std::vector<meng::agent::Subject*> held() const;
    // A subject the person's session holds beside them, served with them (a workspace's authority when the workbench
    // is shared: its `authority.*`); taken out again.
    void add_subject(meng::agent::Subject* subject);
    void remove_subject(meng::agent::Subject* subject);
    // The books an application's runtime keeps for its sessions (what was asked, what changed, who holds which
    // place) and its clock: the person's session uses them from now on, so agents read what the person did and a
    // person's gesture holds a property against their writes (`attach` gives the runtime's).
    void share(const Governance& governance);
    // A designed subject's sources, by name, as their texts are now (none: it keeps none). `subject`: which, here and
    // below ("" the window's, `domain()`).
    [[nodiscard]] std::map<std::string, std::string> sources(std::string_view subject = {});
    // The subject that keeps a source, by the source's name (none: empty).
    [[nodiscard]] std::string keeper_of(std::string_view source);
    // The subject whose sources a subject's design is written in: its own, or — of one that keeps none, as a project's
    // films, which are written in its modules — the one that keeps them.
    [[nodiscard]] std::string written_in(std::string_view subject);
    // Where the node at `address` is written in its sources (none: it cannot say).
    [[nodiscard]] std::optional<meng::agent::SourcePlace> place_of(std::string_view address, std::string_view subject = {});
    // The book of changes' place now (0: none kept).
    [[nodiscard]] std::uint64_t changes_seen() const;
    // Lines of a source marked: from the first to the last, from 1; whose colour (a participant's, as their presence is
    // drawn; -1 the person's own, or no one's).
    struct Lines {
        std::int64_t from = 0, to = 0, hue = -1;
    };
    // What was changed of a source (`view/plugins/bar/ui/bar.view.xdef.ts`) after `seen`, each edit's lines where they are
    // now and its author's colour; `whole`, all that differs, in the colour of who changed last, where the book says no lines.
    [[nodiscard]] std::vector<Lines> lines_since(std::uint64_t seen, std::string_view source, Lines whole);
    // `run` after `wait` seconds on the window's clock; nothing where no window serves this studio.
    void after(double wait, std::function<void()> run);
    // The designed subjects here that have a structure, by name, in order (D-447): what an area can show the documents of.
    [[nodiscard]] std::vector<std::string> designs() const;
    // The window's: the one its person chose something in last, until they do the first there is ("" none).
    [[nodiscard]] std::string domain() const;
    // An area's: the one it names; none named, the first that has what it shows; of nothing in particular, the window's.
    [[nodiscard]] std::string domain(const Area& area) const;
    // An area's, followed: what reads it is made again as that subject changes, and as the area comes to be of another.
    [[nodiscard]] std::string reads(const Area& area);
    // What the person has chosen in a subject, followed ("" the window's; another than the window's: nothing).
    [[nodiscard]] std::vector<std::string> chosen(std::string_view subject = {});
    // An editor by its button: opened at the window's right; there already, closed, or shown where it is behind a tab.
    Reply open_editor(std::string_view editor);
    // The editor that floats over the canvas, where the canvas is all there is (none: ""): opened there, and closed, by
    // `open_editor`; it is no area until it is pinned as one.
    omui::Signal<std::string> floating = omui::signal(std::string());
    // A document of a subject shown here, as one edit of the layout: the nearest around `at` that is drawn, in the area in
    // front that previews (else the first that does; none: one opened), and in every area that showed what it did. What
    // has no picture but lasts (a record of work): on a timeline, the same way.
    Reply show(std::string_view subject, std::string_view at);
    // A subject's state now (its structure and properties, meng.agent's `read_state`). Error: it has no structure.
    [[nodiscard]] std::expected<meng::agent::DesignState, std::string> snapshot(std::string_view subject = {});
    // The state the history compares with: now. Until marked, the state when the history first asked.
    void mark(std::string_view subject = {});
    // What differs between the state marked and now, by address (meng.agent's `diff`, what the facet `diff` answers).
    [[nodiscard]] std::vector<meng::agent::DesignChange> since_mark(std::string_view subject = {});
    // Keyed properties written back as the person (the editor `keys`, a plugin view's `studio.keys`): `rows` as a dope
    // sheet or a curve editor hands them out ({ id, keys: [{ at, value, ease? }] } on the document's time), `places` the
    // rows as they were read, each saying where it is written ({ id, at: the node, property, offset: where the node's
    // time starts, keys }). Each row whose keys differ from its place's is written by its property's request, its keys
    // on the node's own time ([[seconds, value], [seconds, value, ease], …]), in one transaction when more than one is
    // (one batch, one undo); the places' holds then let go. Answers how many it wrote, or the first refusal.
    std::expected<std::size_t, std::string> write_keys(std::string_view subject, const omui::Value& rows, const omui::Value& places);
    // The places' properties held from others while a gesture is under way (each a claim of a gesture's length).
    void hold_keys(std::string_view subject, const omui::Value& places);
    // The person, as openas writes an actor ("person:you").
    [[nodiscard]] std::string person() const;
    // A document's picture at a moment and scale, RGBA8: read in the process from the subject's design — the pixels
    // the request `preview` answers as base64 — and kept while the subject's state, the moment and the scale are the
    // same. One not drawn yet (`meng::agent::Picture::pending`: the last one drawn, or nothing) is not kept, sets
    // `*pending`, and the views ask again at the next frame.
    // `sizes_only`: nobody looks (a run made to learn where things are): each is a blank of its size, nothing drawn.
    bool sizes_only = false;
    [[nodiscard]] std::expected<std::shared_ptr<const mrender::raster::Surface>, std::string> picture(std::string_view of, double time, double scale,
                                                                                                     std::string_view subject = {}, bool* pending = nullptr);
    // A document's picture as a view (`view`: an area's id, a thumbnail's) shows it. Where the subject's are drawn apart
    // (`draws_apart`) it is the last one drawn for the view, whatever it is asked, and the one asked when it is there: first,
    // of a moment on its way (`moving`: played) or one that takes long, a quick one — no larger than is drawn in a moment,
    // without a shutter's blur —, then, once what is asked has stood, the whole one. Played at so many frames a second
    // (`rate`), the frames after it are drawn before they are asked. Elsewhere it is `picture`'s, whole.
    struct Shown {
        std::shared_ptr<const mrender::raster::Surface> surface;  // none: nothing is drawn yet
        bool whole = false;                                       // as it is asked; else another follows (`settled` tells)
    };
    [[nodiscard]] std::expected<Shown, std::string> shown(std::string_view view, std::string_view of, double time, double scale, std::string_view subject = {}, bool moving = false, double rate = 0);
    // How large a document's picture is at scale 1, said without drawing it where its subject says so. None: it is known
    // once one is drawn.
    [[nodiscard]] std::optional<meng::agent::Design::Extent> extent(std::string_view of, double time, std::string_view subject = {});
    // The same, only where its subject says so: nothing is drawn to know it.
    [[nodiscard]] std::optional<meng::agent::Design::Extent> said_extent(std::string_view of, std::string_view subject = {});
    // How long a document lasts, in seconds, as it says itself (0: it does not, or no time passes in it).
    [[nodiscard]] double lasts(std::string_view of, std::string_view subject = {});
    // Where a document's nodes are in its picture at a moment (the facet `space`), for a view. Of a subject drawn apart
    // those that take long are found there, once the moment has stood (`boxes_found` tells).
    [[nodiscard]] std::vector<meng::agent::DesignBox> boxes(std::string_view view, std::string_view of, double time, std::string_view subject = {});
    // The subjects whose pictures a live window has drawn on a thread of their own, by what `make` gives, called there once.
    // Where every frame is a function of what is asked — a film, a picture of the window, a test — they are drawn where
    // they are asked. `kept`: a directory the last picture of each view is kept in, shown at once when the window is opened
    // again on the same thing (empty: none is).
    void draws_apart(std::vector<std::string> subjects, std::function<std::unique_ptr<PictureSource>()> make, std::filesystem::path kept = {});
    // Whether a subject's are, here and now.
    [[nodiscard]] bool apart(std::string_view subject = {}) const;
    // The image in a window's store an area draws its picture from: one an area, updated in place when the picture
    // changes (what an editor of a plugin draws a picture with, too).
    [[nodiscard]] mrender::ImageRef image(std::string_view area, mrender::ImageStore& store, const std::shared_ptr<const mrender::raster::Surface>& picture);
    // What a project with nothing to see yet offers on its canvas: something small written into it to begin with (error:
    // why not), what its manifest lacks for its code to be read, and the command an agent reaches this window by. Empty:
    // not offered.
    struct Beginning {
        std::function<std::expected<void, std::string>()> write;
        std::function<std::string()> missing;
        std::string command;
    } beginning;
    // The subject that comes first where the window lists or picks them: what the project starts from (empty: as given).
    void leads(std::string_view subject);
    // A domain that draws its moments in vectors: the preview draws those on the window's device instead of a picture.
    // `device_leaves`: the device it drew worlds on goes, and what it made there is destroyed now.
    void draws(std::string_view subject, Drawer drawer, std::function<void()> device_leaves = {});
    // Each of them told so.
    void device_leaves();
    // A subject's moment in vectors. Error: it gives none (the preview reads its picture instead), or why not.
    [[nodiscard]] std::expected<Drawing, std::string> drawing(std::string_view of, double time, std::string_view subject = {});

    // What the views follow, each told only when it changes: the layout (its snapshot without the areas' states), each
    // area's state by its id (a preview's moment: moved, only the views that show it are drawn again), the subject the
    // window designs (`domain()`), the person's selection in it and its state (its hash).
    omui::Signal<std::string> layout = omui::signal<std::string>("");
    omui::Signal<std::map<std::string, std::string>> states = omui::signal<std::map<std::string, std::string>>({});
    // A designer's own interface is shown in the canvas's place (`workbench.designer.enter`).
    omui::Signal<bool> in_designer = omui::signal(false);
    std::weak_ptr<Playing> entered;  // what plays the document it was entered at, where that has a length
    // The states of the documents that lie on a canvas and are no areas of the layout (the moment each is at): this
    // window's own, among `states` too.
    std::map<std::string, std::string> on_canvas;
    omui::Signal<std::string> designing = omui::signal<std::string>("");
    omui::Signal<std::vector<std::string>> selection = omui::signal<std::vector<std::string>>({});
    omui::Signal<std::uint64_t> state = omui::signal<std::uint64_t>(0);
    // Told once what was drawn for speed (`Drawing::sharp`, a picture read while the design changed) can be had whole.
    omui::Signal<std::uint64_t> settled = omui::signal<std::uint64_t>(0);
    omui::Signal<std::uint64_t> boxes_found = omui::signal<std::uint64_t>(0);
    // A document a preview plays (run mode) and the moment it is at: a time editor's playhead follows it while the
    // preview that plays it is there.
    struct Running {
        std::string subject, document;
        double time = 0;
        std::weak_ptr<const void> player;
        bool operator==(const Running& other) const { return subject == other.subject && document == other.document && time == other.time; }
    };
    omui::Signal<std::optional<Running>> running = omui::signal<std::optional<Running>>(std::nullopt);
    // What the person copied: the nodes' addresses in their subject (`Structure::copy`).
    struct Copied {
        std::string subject;
        std::vector<std::string> addresses;
    };
    std::optional<Copied> copied;
    // What the person typed into sources and has not kept, by the source's name: over which text of it, and why it was not
    // taken when it was to be kept. Theirs until then: no one else sees it, and it is there when the source is shown again.
    struct Typed {
        std::string subject, from, text, refused;
        bool operator==(const Typed&) const = default;
    };
    omui::Signal<std::map<std::string, Typed>> typed = omui::signal<std::map<std::string, Typed>>({});
    // The plugins' states and code, hashed together: what a plugin's view follows (enabled, disabled, reloaded).
    omui::Signal<std::uint64_t> plugins = omui::signal<std::uint64_t>(0);
    // Every domain's state, hashed together: what a view of all of them follows (the outline, the assets).
    omui::Signal<std::uint64_t> domains = omui::signal<std::uint64_t>(0);
    // The agents' level and how many requests wait for the person ("" the workbench governs none).
    omui::Signal<std::string> policy = omui::signal<std::string>("");
    // What of the project is not saved yet (none: nothing told how its files are kept): the bar's dot.
    omui::Signal<std::optional<Unsaved>> unsaved = omui::signal<std::optional<Unsaved>>(std::nullopt);
    // Whether what is not saved has stood a second, or cannot be saved: only then does the bar say it (a write
    // takes a moment, and its coming and going is no news).
    omui::Signal<bool> unsaved_stands = omui::signal(false);
    // Whether a live window draws on the CPU, some seconds after it opened: no graphics device was found, and the bar
    // says so.
    omui::Signal<bool> on_cpu = omui::signal(false);
    // How this window follows a project shared elsewhere (`Following::link`), as the bar's card of the project says it ("" it follows none).
    omui::Signal<std::string> followed = omui::signal<std::string>("");
    // Who else is where (the design 2026-12-20, O2): every other participant's selection and every claim held, by
    // address, each actor in the colour of the order it came in. What shows an address marks it (presence_at).
    omui::Signal<std::vector<omui::ParticipantMark>> presence = omui::signal<std::vector<omui::ParticipantMark>>({});
    // The book of annotations' revision (0 the workbench governs none): the annotations follow it, whoever wrote.
    omui::Signal<std::uint64_t> remarks = omui::signal<std::uint64_t>(0);
    // Who is here and what governs them, as one hash (0 none): the grants given and used, the approvals answered, and
    // the facts on record (a participant joining or leaving is one). The participants panel follows it.
    omui::Signal<std::uint64_t> governed = omui::signal<std::uint64_t>(0);
    // The marks of an address: at it, or holding a part around it (a claim of the part and everything inside).
    [[nodiscard]] std::vector<omui::ParticipantMark> presence_at(std::string_view address, std::string_view subject = {}) const;
    // The marks within what an area or card shows (`of`; "" all): at it or anywhere inside it.
    [[nodiscard]] std::vector<omui::ParticipantMark> presence_in(std::string_view of, std::string_view subject = {}) const;
    // Read them again: what changed elsewhere — an agent's request on another session — shows. A change the person
    // asks for here reads them at once; the application reads them a few times a second besides. A plugin's view
    // whose files changed (it was reloaded) is read again too, in place, its state kept. `operation`: what changed,
    // where known — a change of the workbench alone (`workbench.*`: its layout, an area's moment, a selection) reads
    // the workbench's signals, not the domains' states, which only a domain's change moves.
    void refresh(std::string_view operation = {});
    // From now on read again as anyone's change is published in the books shared (`share`), at the runtime's next frame:
    // many changes before it, one reading. The few readings a second remain, for what no change tells.
    void follow_changes(omui::Services& services);

    // The window's runtime, once it has one (`attach` gives it): what a plugin's view is made in, where the plugin's
    // operations are verbs its buttons invoke, and what serves the workbench, the domains and each active plugin's
    // subjects to the window's agents (a plugin's from when it activates until it stops). `unserve` takes them back.
    void serve(omui::Services& services);
    void unserve();
    [[nodiscard]] omui::Services* services() const noexcept;
    // How others' work is shown in the window `runtime` is (`attach` gives it, none once detached): over its theme's
    // motions of acts each active plugin's (`contributes.acts`), then the project's (`data/*.acts.xdef.ts` under
    // `project`), then the person's (`participants.acts`), and its presence layer turned to the person's
    // `participants.shown` and `participants.pace`; and the window looks as their `window.appearance` says. Read again
    // with everything else (`refresh`).
    void shows_in(omui::Runtime* runtime, std::filesystem::path project = {});
    // The window's clock, for books and sessions that may outlive it (a request still under way as the project
    // closes): once detached, the last moment it had.
    [[nodiscard]] std::function<double()> clock() const;
    // The person's keyboard given to a node of the window, where nothing has it.
    void keys_to(omui::NodeId node);
    // What of those tables is left out, and why, a line each.
    [[nodiscard]] const std::vector<std::string>& left_out_of_acts() const noexcept;
    // Who is shown how: bumped when that changes. The participants panel follows it.
    omui::Signal<std::uint64_t> presented = omui::signal<std::uint64_t>(0);
    // Who else is here, in the order they came (people.cpp): their colour is that number's, where they are the address
    // they point at, type in or chose last, `waiting` how many of their requests wait for the person.
    struct Person {
        std::string actor, name, at;
        std::size_t hue = 0, waiting = 0;
        bool operator==(const Person&) const = default;
    };
    omui::Signal<std::vector<Person>> people = omui::signal<std::vector<Person>>({});
    // Who set a node's properties last, one each, as the books have it (people.cpp): when on the window's clock, and what
    // for. The person's own are left out, and what was taken back since.
    struct Changed {
        std::string property, name, intent;
        std::size_t hue = 0;
        double at = 0;
    };
    [[nodiscard]] std::vector<Changed> changed_by_others(std::string_view address, std::string_view subject = {});
    // The window's clock in whole minutes: what says how long ago something was follows it.
    omui::Signal<std::int64_t> minute = omui::signal<std::int64_t>(0);
    // The one this window goes along with ("" none): the first preview shows the document they are at, as they go. The
    // person's taking a preview elsewhere ends it.
    omui::Signal<std::string> following = omui::signal<std::string>("");
    void follow(std::string_view actor);
    // Everything that can be done here as commands (commands.cpp; D-443): omui's command set of this name holds every
    // operation of the subjects held, asked as the person, and the window's own; its keymap, their keys. Made again as
    // plugins come and go. `finding`: whether the palette that finds them is open.
    [[nodiscard]] std::string command_set() const;
    omui::Signal<bool> finding = omui::signal(false);
    // What the window's foot tells the person of what they asked for last, for a moment, whatever gesture, key or command
    // asked: why it was not done, or what else changed with it (`more`: which). `say`: why it was not.
    struct Told {
        std::string text, more;
        bool refused = false;
        bool operator==(const Told&) const = default;
    };
    omui::Signal<Told> told = omui::signal(Told{});
    void tell(Told what);
    void say(std::string why) { tell({.text = std::move(why), .more = {}, .refused = true}); }
    // The workbench at a glance as `workbench.status` answers it (mstudio:status), what the window's bar reads: read again
    // (`read_status`) twice a second at most, told where it is another.
    omui::Signal<omui::Value> status = omui::signal<omui::Value>({});
    void read_status(double now);
    // What was said and marked here, kept beside the project (`.mstudio/reviews/book.json`): read as the window opens, and
    // written once it has stood between two looks, or `now`.
    void read_reviews(omui::Runtime& runtime, const std::filesystem::path& project);
    void keep_reviews(omui::Runtime& runtime, bool now);
    // Whether what was done last is no news any more, nobody being at it: the bar says what the window is about again. And
    // while someone is at something, for how many whole seconds (0: nobody is).
    omui::Signal<bool> quiet = omui::signal(true);
    // Whether how others' work is shown is turned off (`participants.shown`): then the bar says nothing of them either.
    omui::Signal<bool> alone = omui::signal(false);
    omui::Signal<std::int64_t> at_it_for = omui::signal<std::int64_t>(0);
    // Whether the person reviews what is in the window: the layer over it is there, its marks handed over at once.
    omui::Signal<bool> reviewing = omui::signal(false);
    // The bar a plugin puts over the window in place of the program's own (`plugin` "": the program's; the person's setting
    // `window.bar`), its view document read again as its files change. One that cannot stand there is not taken: what
    // stood stays, and `bar_wrong` says why ("": nothing is wrong).
    struct Bar {
        std::string plugin, file, document;
        bool operator==(const Bar&) const = default;
    };
    omui::Signal<Bar> bar_from = omui::signal(Bar{});
    omui::Signal<std::string> bar_wrong = omui::signal(std::string());
    // Whether every picture shown now is whole, and how long the slowest of them took (seconds).
    [[nodiscard]] std::pair<bool, double> pictured() const;
    // What the person may take back now, and do again, each said by what it changed ("": nothing): the bar's two arrows.
    struct Steps {
        std::string back, again;
        bool operator==(const Steps&) const = default;
    };
    omui::Signal<Steps> steps = omui::signal(Steps{});
    // ── What was missed while the person was away (catching_up.cpp; D-445) ──
    // Away is a minute of nothing from their devices, then something again. Where others changed something meanwhile,
    // the window's foot offers it; pressed, that stretch plays in the preview as a short film, and then the areas are as
    // they were. Everything it does is a request an agent can send too (`work.*`, `workbench.area.*`).
    struct Missed {
        enum class State : std::uint8_t { none, offered, playing, paused };
        State       state = State::none;
        std::size_t changes = 0;
        int         minutes = 0;  // away
        bool operator==(const Missed&) const = default;
    };
    omui::Signal<Missed> missed = omui::signal(Missed{});
    // It plays (or is paused): the areas are arranged for it, and put back after.
    [[nodiscard]] bool catching_up() const;
    // Back to now: what was open as it was, the passing cut taken away, what drew it ended.
    void stop_catching_up();
    // The moment the preview `area` is shown at while the stretch plays there (none: it does not).
    [[nodiscard]] std::optional<double> missed_moment(std::string_view area) const;
    omui::Signal<std::uint64_t> missed_step = omui::signal<std::uint64_t>(0);  // bumped as that moment moves
    struct Away;  // what catching_up.cpp keeps of it
    std::shared_ptr<Away> away;
    // The stretch's first picture, drawn while it was offered and kept as long as the offer stands (none: `of` at `time`
    // is not it): `picture` answers it at any scale, a film being drawn at its own size, so the press shows it with what
    // draws it not asked.
    [[nodiscard]] std::shared_ptr<const mrender::raster::Surface> missed_picture(std::string_view of, double time) const;
    // The area the person's pointer entered last ("": none yet): what a command of the window's own acts on.
    omui::Signal<std::string> in_front = omui::signal<std::string>("");
    [[nodiscard]] std::string front() const;
    // The rows of a model of the window's, in place of those it has (a plugin's bar lists them); no window yet: nothing.
    void put_rows(const std::string& model, std::vector<omui::Row> rows);
    // The view of an area whose editor type a script plugin contributes: the plugin's view document (`defineView`,
    // openmui's) as the window's elements, its buttons' verbs the plugin's operations — each sent as the person's
    // request through this studio's session. Read again, in place, when the plugin is reloaded. A view saying why
    // when there is none: no plugin contributes the type, it is not active, its view does not read.
    [[nodiscard]] omui::Element plugin_view(const Area& area);

private:
    [[nodiscard]] std::shared_ptr<void>& keeping(const std::string& key);
    Reply asked(meng::agent::SubjectSession& session, std::string_view request, bool written, std::function<void(const Reply&)> later = {});
    void answers(std::string_view request, const Reply& reply);  // what the window does with an answer: says it, reads again
    [[nodiscard]] omui::Element plugin_element(const Area& area);
    // `only`: the subjects whose states are read again, the others as they were read last (none: every one).
    void read_again(std::string_view operation, const std::set<std::string, std::less<>>* only);
    double status_read_ = -1;
    std::string status_said_;
    std::filesystem::path reviews_file_;  // where the book of remarks and reviews is kept ("": nowhere)
    std::uint64_t reviews_seen_ = 0, reviews_kept_ = 0;  // its revision at the last look, and as written
    void take_bar();  // the bar the person chose, as its plugin has it now

public:

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

// An editor type's view of one area (or card): what it shows comes from the area's `of` and state.
using EditorView = std::function<omui::Element(Studio& studio, const Area& area)>;

// The generic editor types, registered in the workbench as built-in editors, each opening what has the facet it
// reads: `outline` (`structure`: the project's designed subjects and their nodes, the person's selection marked; pressing
// one selects it, twice shows it),
// `preview` (`preview`: a document's picture at the area's moment; pressing a pixel selects the node that drew it),
// `properties` (`properties`: the area's node or the person's selection, each property edited the way its type is,
// and written by the request the facet gives for it), `curves` (`curves`: the same node's easings as curves, a
// gesture one write of its property), `keys` (`keys`: the keyed properties of the node or the selection on one
// dope sheet, a gesture one transaction), `viewport` (`world`: the nodes a world places in three dimensions, moved,
// turned and sized by their handles, a gesture one transaction), `timeline` (`time`: a document's spans on one scale and its
// moment, which moves the document's previews), `console` (`log`: a request typed and its answer, the book of facts,
// a trace), `operations` (`operations`: the domain's catalog, an operation a form
// sent as the person's request) and `source` (`sources`: the domain's sources as text, read only); `history` (what
// differs since a state marked, by address, from the structure and properties of the two states; the book of
// changes by batch, an agent's marked until a person reviews it; one's own last change taken back),
// `participants` (who is here, each agent's level, what waits for the person's answer, a stop for all), `plugins` (the
// plugins here, turned on and off; a program asked about first) and
// `activity` (the book of facts, each with the basis it was decided on).
void add_editors(Workbench& workbench);
// The components a plugin's view document may name, registered once: the base set and the editors' own widgets (the
// graph, dope sheet and curve editors, the 3D viewport). A window's studio registers them; a plugin's check does too.
void register_components();
// An editor type's view (a view saying it is missing, for a type without one).
[[nodiscard]] EditorView view_of(std::string_view editor);

// Each view by itself (what the window places in an area).
[[nodiscard]] omui::Element outline(Studio& studio, const Area& area);
// What plays a document at an area (playing.cpp; the plan 2026-12-21's ED8): the window's clock from the moment the area
// is at, looped over its length, one of the document's own frames at a time; the moment a slider an agent reads and
// moves; paused, the moment it stopped at becomes the area's (one request). `Studio::running` tells the moment meanwhile.
class Playing : public std::enable_shared_from_this<Playing> {
public:
    // `subject`: whose document it is; what says how long it is, is the area's. `on_canvas`: until someone goes to a
    // moment of it, it is seen well into it.
    Playing(Studio& studio, const Area& area, std::string subject, bool on_canvas = false);
    Playing(const Playing&) = delete;
    Playing& operator=(const Playing&) = delete;
    ~Playing();

    // The window whose clock it goes by, and the node drawn again at each frame (none: what reads `running` alone).
    void in(omui::Services& services, omui::NodeId node = {}) { services_ = &services, node_ = node; }
    [[nodiscard]] omui::Services* services() const noexcept { return services_; }
    [[nodiscard]] omui::NodeId node() const noexcept { return node_; }
    void start(double from);
    void stop();
    void toggle();
    void seek(double time);
    // The moment shown, and whether it goes on; the document's frames a second (0: as many as the window shows).
    [[nodiscard]] double moment() const;
    [[nodiscard]] double stands() const;  // where it stands while it does not play
    [[nodiscard]] bool on() const noexcept { return on_; }
    [[nodiscard]] double rate() const noexcept { return rate_; }
    // To its start, play or pause, to its end, the moment and the moment in words, in a row; `more` after them.
    [[nodiscard]] omui::Element strip(std::vector<omui::Element> more = {});

private:
    [[nodiscard]] double stated() const;  // the area's own moment
    [[nodiscard]] bool untouched() const;
    [[nodiscard]] double now() const;     // what is shown, followed
    void tick();

    Studio& studio_;
    Area area_;
    std::string subject_;
    bool on_canvas_;
    omui::Computed<double> length_;
    omui::Signal<double> clock_ = omui::signal<double>(0.0);
    omui::Signal<bool> playing_ = omui::signal<bool>(false);
    bool on_ = false;
    double from_ = 0, started_ = 0, ends_ = 0, rate_ = 0;
    double stated_ = 0;  // the area's moment as it was read last: moved meanwhile, it goes on from there
    omui::Services* services_ = nullptr;
    omui::NodeId node_{};
    std::uint64_t timer_ = 0;
};
// A document by itself, from edge to edge, as it lies on a canvas (preview.cpp): `near`, the canvas's zoom, which its
// picture is as sharp as; `stands`, whether its camera does; `playing`, what plays it, for the canvas to show.
[[nodiscard]] omui::Element document(Studio& studio, const Area& area, const omui::Signal<double>& near, const omui::Signal<bool>& stands, std::shared_ptr<Playing>& playing);
// The project on one infinite canvas (canvas.cpp, D-491): each document that has a picture, running, at its own size and
// under its name, laid out by what it is until someone moves it; and the layout's cards, each an editor. A name dragged
// moves what it names (one workbench.canvas.move, or place), the ground dragged and the wheel move the view (one
// workbench.canvas.view as it rests).
[[nodiscard]] omui::Element canvas(Studio& studio, const Area& area);
// What lies over the main window's ground (ground.cpp), the canvas or a designer's interface: the properties of what is
// chosen, an editor asked for, and what plays what is there (`playing`, followed; none: nothing has a length).
[[nodiscard]] omui::Element over_ground(Studio& studio, const std::string& id, std::function<std::shared_ptr<Playing>()> playing);
// The main window as the interface of the designer that was entered: its `areas`, and what lies over them.
[[nodiscard]] omui::Element designer_ground(Studio& studio, omui::Element areas);
[[nodiscard]] omui::Element preview(Studio& studio, const Area& area);
[[nodiscard]] omui::Element properties(Studio& studio, const Area& area);
// The curve editor (`curves`, curves.cpp): the node's easings — every property typed `ease` — a curve each, its
// Bézier handles dragged; one gesture is one write of the property, held while it is under way.
[[nodiscard]] omui::Element curves(Studio& studio, const Area& area);
// The dope sheet (`keys`, keys.cpp): the keyed properties — every property typed `keys` — of the area's node or of the
// person's selection, a row each on the document's time; keys chosen by a box, moved together, their times scaled;
// one gesture is one transaction of writes, its properties held while it is under way.
[[nodiscard]] omui::Element keys(Studio& studio, const Area& area);
// The 3D viewport (`viewport`, viewport.cpp): the nodes a world (the area's `of`) places in three dimensions, the
// design service's facet `world`, through omui.ui.viewport; a press on a pixel selects the node that drew it, a
// handle's drag writes its place, turn and size by their properties' requests in one transaction (one undo), the node
// held while the hand is down.
[[nodiscard]] omui::Element viewport(Studio& studio, const Area& area);
[[nodiscard]] omui::Element timeline(Studio& studio, const Area& area);
// The console (`console`, console.cpp): a request typed as an agent sends it, sent as the person, and its answer; the
// book of facts as `log` answers it, filtered by subject and to failures; a trace of the window recorded and summed.
[[nodiscard]] omui::Element console(Studio& studio, const Area& area);
// The log's facts as the console lists them, a line each in the order `log` gives them: `fact · by · operation subject → outcome`.
[[nodiscard]] std::vector<std::string> log_lines(Studio& studio, std::string_view subject, bool failed, std::size_t limit);
[[nodiscard]] omui::Element operations(Studio& studio, const Area& area);
[[nodiscard]] omui::Element source(Studio& studio, const Area& area);
[[nodiscard]] omui::Element history(Studio& studio, const Area& area);
// The commits (`commits`, commits.cpp): a domain's history of commits (meng.agent's history under its names: a catalog
// with `<p>.history` and `<p>.history.diff`) — its branches, the log of the one shown, a commit's changes against its
// first parent by source and line; a commit's state seen, a branch made there, a branch switched to, what runs
// committed — each the domain's own request, sent as the person; the branch and commit shown are the area's state.
[[nodiscard]] omui::Element commits(Studio& studio, const Area& area);
// The handlers of a row that stands for a node: the pointer over it is the person's pointer at the node (`point`), for
// the others to see; leaving it, they point at nothing.
[[nodiscard]] std::vector<std::pair<std::string, omui::Handler>> points_at(Studio& studio, std::string address, std::string subject = {});

// The annotations (`annotations`, annotations.cpp): remarks on places and their threads (meng.agent:annotations), each
// at its address with its remarks and who wrote them, a reply, a person's Resolve; a remark begun on the selected node.
[[nodiscard]] omui::Element annotations(Studio& studio, const Area& area);
[[nodiscard]] omui::Element participants(Studio& studio, const Area& area);
[[nodiscard]] omui::Element activity(Studio& studio, const Area& area);
// The plugins (`plugins`, plugins.cpp): each one here with its version, what it is, what it may do and its state; turned
// on, off and read again by a press. One that is a program, or that an agent wrote, says what it would run and starts
// at the person's yes alone.
[[nodiscard]] omui::Element plugins(Studio& studio, const Area& area);
// The asset browser (`assets`): the project's assets with their thumbnails, kind, licence and where each is used,
// searched by any of them; an asset not yet reviewed is marked reviewed by a person here (`asset.review`).
[[nodiscard]] omui::Element assets(Studio& studio, const Area& area);

// A layout a project starts with when it has none: the outline beside the preview of `document`, of `subject` where it
// says one (`Area::subject`); and, where asked for, the document's timeline under the preview and what is chosen in the
// properties at the other side. `title`: the window's, a project's name.
struct FirstLayout {
    std::string document, subject, title = "Meng Studio";
    bool timeline = false, properties = false;
};
[[nodiscard]] Layout first_layout(const FirstLayout& with);
// The layout a project opens in when it has none of its own (D-491): the whole of it on one infinite canvas.
[[nodiscard]] Layout canvas_layout(std::string title);
// The workbench's main window as a view: its splits as rows and columns, its tab groups with their tabs, each area
// its editor's view under a title. Laid out again after each change. `barred`: under its bar; not, where the bar is the
// window's own title bar (`bar`, an application's `AppSpec::bar`).
[[nodiscard]] omui::Element window(Studio& studio, bool barred = true);
// The bar over the window, its title bar and its state in one (bar.cpp; the window's design §8): the program's own, or a
// plugin's in its place (`Studio::bar_from`); who is here, what they may and how they are stopped is the program's in both.
[[nodiscard]] omui::Element bar(Studio& studio);
// Why a view document cannot stand as the bar ("": it can): it does not read, or asks for what is not given (`bar_given`).
[[nodiscard]] std::string bar_fault(std::string_view document, std::string_view file);
// One window of the layout as a view (WB1): its splits, tabs and areas, as `window` lays out the main one; an empty
// view saying so when the layout has no such window.
[[nodiscard]] omui::Element window_of(Studio& studio, std::string_view window);
// What opens and closes a host's windows beside its first (omui's `Windows`, a test's own runtimes): a window by its id
// and title, its runtime answered to mount the window's view in; and closed by id.
struct WindowsHost {
    std::function<std::expected<omui::Runtime*, std::string>(std::string_view window, std::string_view title)> open;
    std::function<void(std::string_view window)> close;
};
// The layout's windows beyond the main one followed by the host's (WB1): each opened with its view mounted (`window_of`)
// when the layout has it, closed when it does not any more — an area detached is in a window of its own, docked it is
// back, its id and state the same. Kept while it lives.
class FollowedWindows {
public:
    FollowedWindows(Studio& studio, WindowsHost host);
    ~FollowedWindows();
    FollowedWindows(const FollowedWindows&) = delete;
    FollowedWindows& operator=(const FollowedWindows&) = delete;
    // The windows open now, by id.
    [[nodiscard]] std::vector<std::string> open() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
// What the application does once its runtime exists (its setup): its endpoint serves agents the workbench and the
// domains beside the interface, each request decided by the application's access, and the signals are read four
// times a second, so what an agent changes shows. How others' work is shown is laid on it (`shows_in`; `project`:
// whose `data/*.acts.xdef.ts`). `detach` lets go (its teardown).
void attach(Studio& studio, omui::Runtime& runtime, const std::filesystem::path& project = {});
void detach(Studio& studio, omui::Runtime& runtime);

// The authority that shares the workbench with other machines (the plan 2026-12-21's CO1; meng.agent.remote): it
// serves the workbench and the domains, each participant's request decided by the workbench's access and kept in the
// person's books — a participant is one more here: in `workbench.participants`, its selection and claims marked, its
// changes taken back by itself. Its own subject (`authority.*`: who is here with each link's round trip, invitations,
// revocations) is held beside them in the person's session. What participants ask is served when its owner polls
// (`Authority::poll`: the window's, each frame). Error: the workbench governs no agents yet, or it cannot listen.
[[nodiscard]] std::expected<std::unique_ptr<meng::agent::remote::Authority>, std::string> authority_for(Studio& studio, meng::agent::remote::AuthorityOptions options);

// The other side of `authority_for`: a workbench that follows the project an authority shares (CO1). What is seen is here
// — the domains over a copy of the project's texts, drawn at once whatever the link — and what is decided is there: a
// change asked in this window, by its person, an agent or a plugin, shows at once and is sent on, the same request, to
// be decided, kept and signed by the authority; refused there, it is taken back here, saying why. What the others change
// is taken in as the authority tells it, and who is where is shown as in one window. Away from the authority the work
// goes on here; back, it is merged with what changed there meanwhile as each domain knows its structure, and where both
// changed one place it is offered as a branch (`offline/<who>/<when>`) for a person to merge.
//
//     Following following(studio, project_history, {.invitation = …, .code = …, .identity = …});
//     following.poll();   // each frame: nothing here waits
class Following {
public:
    struct Options {
        meng::agent::remote::Invitation invitation;
        std::string code;                   // the one-time code it came with, where it has one
        mlibs::crypto::SigningKey identity;  // who joins; the same key again is the same participant
        std::filesystem::path kept;         // where what was last agreed is kept, so that what is made in a window that closes while away is merged when it opens again
        std::function<void(std::string_view)> told;
        meng::agent::remote::Opens opens = {};  // what opens its connection (none: `ws://`, and in a page `wss://`)
    };
    // `project`: the domains' sources in this window as one, not served by the studio — there `project` is the authority's.
    // The studio's person is the one the invitation admits.
    Following(Studio& studio, ProjectHistory& project, Options options);
    ~Following();
    Following(const Following&) = delete;
    Following& operator=(const Following&) = delete;
    // At the owner's safe point, each frame.
    void poll();

    enum class State : std::uint8_t { joining, here, away, refused };
    struct Link {
        State state = State::joining;
        std::string as;                    // who this window is there
        std::string why;                   // why it is away or refused, or the last change not taken
        std::string offered;               // the branch what was made while away is offered as ("" none)
        std::size_t waiting = 0;           // changes asked and not answered
        std::optional<double> round_trip;  // the link's, in milliseconds
    };
    [[nodiscard]] Link link() const;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};
[[nodiscard]] std::string_view name_of(Following::State state) noexcept;

// An address as an element id: each '/' a '.', each other character an id cannot have ('agent:helper') a '_'.
[[nodiscard]] std::string id_of(std::string_view address);

// The window's look: greys without a hue, dense (omui's `neutral` and `compact`), light or dark as asked ("light",
// "dark") or as the person prefers. What `attach` gives it.
[[nodiscard]] std::expected<void, std::string> set_appearance(omui::Runtime& runtime, std::string_view appearance = {});
// An editor type's name in the person's language (a plugin's: as its words call it, `editor.<id>`; else its type), its icon, and a kind of node's: names of the
// theme's icons.
[[nodiscard]] std::string editor_name(std::string_view editor);
[[nodiscard]] std::string editor_icon(std::string_view editor);
[[nodiscard]] std::string kind_icon(std::string_view kind);
// What a designed subject holds, in the person's language (one of a plugin's: its name), and its icon.
[[nodiscard]] std::string subject_name(std::string_view subject);
[[nodiscard]] std::string subject_icon(std::string_view subject);

// The editors' words in the person's language (words.cpp: a catalog in English, the source every key has, and one in
// Simplified Chinese; mlibs.i18n's MessageFormat 2): a message by its key under `studio.`, its arguments by name.
// `words` is read where it is made, so in a computation it is made again when the language changes; `spoken` is a
// source a property follows wherever it is bound. Both give the catalogs to omui's languages the first time.
[[nodiscard]] std::string words(std::string_view key, const omui::Value& args = {});
[[nodiscard]] omui::Source spoken(std::string key, std::vector<omui::TrArg> args = {});
void load_words();
// The words the workbench's plugins bring (`contributes.messages`, D-454), each below its plugin's name, given to omui's
// languages: once, and again where a plugin reloaded says otherwise.
void take_words(const PluginHost& plugins);
// Which language is spoken and with which words: what is drawn with words in it is drawn again where this is another.
[[nodiscard]] std::uint64_t words_state();
// What a plugin's words call an editor of its (empty: nothing).
[[nodiscard]] std::string plugin_editor_name(std::string_view editor);

}  // namespace mstudio::editors

namespace mstudio::editors {
// The window's own measures, at the theme's density; no editor writes its own.
namespace measures {
constexpr float head = 28, tool = 24, tool_padding = 4, row = 24, gap = 6;
}
// A button as low as a bar's, `padding` at its sides.
[[nodiscard]] omui::Element low(omui::Element button, float height, float padding);
// It leaves where a row that folds has no room for all: the lowest first.
[[nodiscard]] omui::Element leaving(omui::Element what, int priority);
// A small button of an icon alone, `label` what it does.
[[nodiscard]] omui::Element tool(std::string id, std::string_view icon, omui::Source label, std::function<void()> pressed, omui::Prop<bool> disabled = false);
// A line said beside something: small, muted, never wrapped.
[[nodiscard]] omui::Element quiet_text(std::string id, omui::Prop<std::string> text);
// An editor's column under its head, made again when what it reads changes: `shown` fills it from the domain the area
// reads and what is chosen there.
[[nodiscard]] omui::Element read_column(Studio& studio, const Area& area, std::string_view editor,
                                        std::function<std::vector<omui::Element>(const std::string& domain, const std::vector<std::string>& selected)> shown);
// A line of muted caption an editor says where it has nothing to show, named `<editor>.<area>.<why>`.
[[nodiscard]] omui::Element told(std::string_view editor, std::string_view area, std::string_view why, std::string what);
// What the studio answers `request` with, parsed (`name`: what it is, for a problem); else why not, in words.
[[nodiscard]] std::expected<mlibs::json::Document, std::string> answered(Studio& studio, const std::string& request, std::string_view name);
// An area's title: its editor's name and what it shows.
[[nodiscard]] std::string title_of(const Area& area);
// An area under its head (heads.cpp): of a tab group the one in front, the group's tabs in the head (`group`); `main`,
// in the main window; `maximized`, over the whole of its window.
[[nodiscard]] omui::Element area_view(Studio& studio, const Area& area, const LayoutNode* group, bool main, bool maximized);
// What a window that shows a studio knows and its workbench does not (status.cpp): how it runs, what its participants say they are at.
[[nodiscard]] WindowStatus window_status(Studio& studio, const omui::Runtime& runtime);
// Who else is here (people.cpp), and who set a place's properties last.
[[nodiscard]] std::vector<Studio::Changed> changed_in(const Governance& rule, std::string_view self, std::string_view subject, std::string_view address);
[[nodiscard]] std::vector<Studio::Person> people_in(const Governance& rule, std::string_view self);
// The window going along with another: the first preview on the nearest document around what they are at that is drawn.
class Alongside {
public:
    void with(Studio& studio, std::string_view actor);  // "" no one
    void go(Studio& studio);                            // to where they are now
    // While it takes the preview along: no taking it elsewhere.
    [[nodiscard]] bool going() const noexcept { return going_; }

private:
    meng::agent::Target led_to_;
    bool going_ = false;
};
// What waits for the person, a row each with its answers.
[[nodiscard]] std::vector<omui::Element> waiting_rows(Studio& studio, const std::string& base);
// The studio's command set filled: every operation of the subjects it holds, and the window's own (commands.cpp).
void make_commands(Studio& studio);
// Each pump of a window: whether the person was away and is back, what they missed offered, and the film's step
// (catching_up.cpp). `missed_of`: the words and buttons for it.
void attend(Studio& studio, omui::Runtime& runtime);
[[nodiscard]] omui::Element missed_of(Studio& studio);
// The palette over the window that finds a command and asks for what it wants.
[[nodiscard]] omui::Element palette_of(Studio& studio);
// What is told for a moment, over the window's foot (bar.cpp).
[[nodiscard]] omui::Element notices(Studio& studio);
// Mui, the program's mark (figure.cpp): she looks where the person's pointer is, and sleeps when nobody has done anything
// for a minute, `busy` nobody being at work. `side`: her size, sixteen pixels of hers across it.
[[nodiscard]] omui::Element mui(std::string id, omui::Prop<bool> busy, float side);
// Whether a place is a node's, or inside it (views.cpp).
[[nodiscard]] bool holds(std::string_view node, std::string_view address);
// All that is the person's saved: what they typed into sources kept, a request each, then the project's files written
// (`workbench.save`). Refused: why the first was not taken (source.cpp).
Studio::Reply save(Studio& studio);
// An area's state with one member set to a JSON value ("" taken out), its others kept (timeline.cpp).
[[nodiscard]] std::string state_with(std::string_view state, std::string_view member, std::string_view json);
// An area's state (playing.cpp): read, an empty document where it has none; the one held for an area or a card; the
// moment it says; one member of it set, as a request the person sends (a document's on a canvas: this window's own).
[[nodiscard]] mlibs::json::Document read_state(std::string_view state);
[[nodiscard]] std::string held_state(const Studio& studio, std::string_view area);
[[nodiscard]] double time_in(std::string_view state);
void keep_state(Studio& studio, std::string_view area, std::string_view member, std::string_view json);
// A place of a source shown (`src/stage.ts:41`), its line marked: in the source area there is, else one opened at the
// window's foot (source.cpp).
void show_place(Studio& studio, std::string_view subject, std::string_view place);
// Several requests as one edit, in order: a transaction where there are more than one, taken back whole where one is
// refused; one not `needed` any more as its turn comes (by its index) is left out (views.cpp). The last one's answer,
// or the refusal's.
Studio::Reply together(Studio& studio, std::span<const std::string> requests, const std::function<bool(std::size_t)>& needed = {});

// The structure of a design changed by hand (structure.cpp): the requests its kinds give (`NodeKind`), filled in for
// what the person has chosen, so every domain's and every plugin's design is added to, taken out of and put in another
// order the same way.
struct Structural {
    struct Removal {
        std::string address, request;
    };
    std::vector<Removal> remove;      // what is chosen taken out, the last in the design first
    std::string insert;               // one put into what is chosen, or beside it
    std::string up, down;             // it one place up, or down, among those beside it
    bool duplicate = false;           // what is chosen copied beside itself, or remembered to be pasted
    bool paste = false;               // what was remembered put where one would be put in
};
// What can be done where the person is, read from the design now; a member empty (or false): not here.
[[nodiscard]] Structural structure_of(Studio& studio);
enum class Structure : std::uint8_t { insert, remove, up, down, duplicate, copy, paste };
// Done as the person: what was put in, copied or pasted is chosen then, what was taken out no more; `copy` remembers
// the chosen nodes' addresses (not their text) for `paste`, in this project. Refused: why.
Studio::Reply restructure(Studio& studio, Structure what);
// Where a dragged node is let go: before or after another, or into it.
enum class Where : std::uint8_t { before, into, after };
// Nodes of a subject put there as one edit, their places reckoned as they were before it: the requests their kinds give
// (`NodeKind::move`), in a transaction where they are several; what moved is chosen then. `onto` "": the subject's top.
// Refused (into itself, a place its kind or its subject does not take): why.
Studio::Reply move_to(Studio& studio, std::string_view subject, std::span<const std::string> addresses, std::string_view onto, Where where);
// What a change's answer has to say beside its doing (`also`, `copied_as_values`): empty, nothing.
[[nodiscard]] Studio::Told told_of(const Studio::Reply& reply);
}  // namespace mstudio::editors
