// mstudio:workbench — the workbench as a subject (the design 2026-12-20 §8, §11.2, the plan's S4): its layout — windows
// of areas, the canvas and its cards —, each participant's selection, the plugins and the settings, changed only by
// the operations of its catalog (`workbench.*`, workbench.ops.xdef.ts), whoever sends them: a person's gesture in the
// workbench's window is the same request an agent sends. Every change answers with `undo`, the request that takes it
// back; the layout is also sources (`studio.workbench.xdef.json`), so a design's history keeps it with the domains'.
//
// It draws nothing: the window that shows it, and its editors, are omui's (modules/editors, the `mstudio` command).
export module mstudio:workbench;

import std;
import meng.agent;
import meng.agent.control;
import :plugin;
import :layout;
import :host;
import meng.agent.control;

export namespace mstudio {

// What governs the agents at this workbench (the design 2026-12-20 §13.4–§13.6): the access deciding their
// requests, each agent's own level, what waits for a person's answer, who holds which place, the books of facts,
// changes and annotations, and the clock claims run on. A host gives the ones its sessions use (omui's runtime: `kernel_books`).
// The roles here (role@1, the plan 2026-12-21's PL3): those defined, by name, and which participant has which — a
// person's to give. What a host's sessions take each participant's role from (`of`).
struct Roles {
    std::map<std::string, std::shared_ptr<const meng::agent::Role>, std::less<>> defined;
    std::map<std::string, std::string, std::less<>> held;  // a participant (short form) → a role's name
    [[nodiscard]] std::shared_ptr<const meng::agent::Role> of(const openas::Actor& actor) const {
        const auto has = held.find(openas::short_form(actor));
        if (has == held.end()) return nullptr;
        const auto role = defined.find(has->second);
        return role == defined.end() ? nullptr : role->second;
    }
};

struct Governance {
    std::shared_ptr<meng::agent::control::Access> access;
    std::shared_ptr<meng::agent::control::Levels> levels;
    std::shared_ptr<meng::agent::Approvals> approvals;
    std::shared_ptr<meng::agent::Claims> claims;
    std::shared_ptr<meng::agent::Facts> facts;
    std::shared_ptr<meng::agent::Changes> changes;
    std::shared_ptr<meng::agent::Annotations> annotations;
    // Where each participant points, types and selects (D-419): the workbench keeps none of its own beside it. None
    // given: the workbench's own book, which its sessions share.
    std::shared_ptr<meng::agent::Presence> presence;
    // What each participant did (meng.agent:acts, D-434), in the same way: one book for every session here.
    std::shared_ptr<meng::agent::Acts> acts;
    std::function<double()> clock;
    std::shared_ptr<Roles> roles;
    // The person at the window is bounded by `access` too: where what they ask is not theirs to have asked — a record played
    // again, which says it was (else their own hands are free, whatever they let others do).
    bool binds_person = false;
};

// What of a project's files is not yet where they last, and why a write of them failed ("" none did).
struct Unsaved {
    std::size_t files = 0;
    std::string why;
    bool operator==(const Unsaved&) const = default;
};
// How a project's files are kept, as the program that opened it says: where they last ("disk", or a page's own store:
// "opfs"), what is not there yet, and writing it now.
struct Keeping {
    std::string where = "disk";
    std::function<Unsaved()> unsaved;
    std::function<void()> save;
};

// What a window knows and the workbench does not: how it runs — its frames, its picture, what draws it, a JSON object —
// and what the participants say they are doing, the newest last.
struct WindowStatus {
    struct Doing {
        std::string participant, words, at;  // `at`: the place they said it of, where they named one
        double since = 0;                    // on the workbench's clock
        bool under_way = false;              // about to; else done
    };
    std::string runs;
    std::vector<Doing> doing;
};

// Where a participant looks: the area in front of them ("" the canvas) and the canvas's view as they see it.
struct View {
    std::string area;
    double x = 0, y = 0, zoom = 1;
};

// An editor type the workbench knows: its id, the kinds of data it opens, whose it is (empty: built in), and whether it
// shows what is chosen where no place is named: put where another editor was, it follows the choice, not that one's place.
struct EditorType {
    std::string id;
    std::vector<std::string> opens;
    std::string plugin;
    bool follows = false;
    std::string layout{};  // a designer's own interface (EditorContribution::layout); empty: none is entered
    double share = 0.5;    // of the area it is opened beside, how much it takes: a list or a panel less than half
};

// What is wrong with a table of acts (D-436), at its pointer in the table, as whoever draws acts reads one (omui's
// `put_acts`): the workbench draws nothing, so its own `participants.acts` is held to the reader given it.
struct ActsFault {
    std::string pointer, message, hint;
};

class Workbench final : public meng::agent::Subject {
public:
    // Over a project's layout (what `workbench.layout.reset` goes back to) and the host of its plugins (kept by
    // reference: it outlives the workbench).
    Workbench(Layout project, PluginHost& plugins);
    ~Workbench() override;
    Workbench(const Workbench&) = delete;
    Workbench& operator=(const Workbench&) = delete;

    // The host of its plugins (what an editor of a plugin's type reads the plugin's view from).
    [[nodiscard]] PluginHost& plugins() noexcept;
    // A built-in editor type (the generic editors register theirs).
    void add_editor(EditorType type);
    // Built in, then the enabled plugins' contributions.
    [[nodiscard]] std::vector<EditorType> editors() const;
    [[nodiscard]] const Layout& layout() const noexcept;
    // The designer with an interface of its own that opens the node, or the nearest that holds it, and that one; none:
    // an empty editor. Error: no such subject or node.
    struct Designer {
        std::string editor, of;
    };
    [[nodiscard]] std::expected<Designer, std::string> designer_of(std::string_view subject, std::string_view of) const;
    // The main window shows a designer's own interface in the canvas's place (`workbench.designer.enter`).
    [[nodiscard]] bool in_designer() const;
    // An editor shown where the layout has none of it (a document on the canvas, as its designer shows it): what waits
    // for the kinds it opens activates, as for an area of it.
    void shows_editor(std::string_view editor);
    // The addresses a participant holds selected (an actor as openas writes it), as the presence book has them
    // (`select`).
    [[nodiscard]] std::vector<std::string> selection(std::string_view participant) const;
    // The subject they are in: that of the one selected last ("" none selected).
    [[nodiscard]] std::string selected_in(std::string_view participant) const;
    // Every participant's selection, by the participant (its short form): who is where.
    [[nodiscard]] std::map<std::string, std::vector<std::string>> selections() const;
    // Told after each change, with the operation that made it: what draws the workbench draws it again.
    void on_change(std::function<void(std::string_view operation)> told);
    // What governs the agents here: `workbench.policy.*`, `workbench.stop` and `workbench.participants` act on it.
    // Until given, the workbench governs nothing (those operations say so).
    void govern(Governance governance);
    [[nodiscard]] const Governance& governance() const noexcept;
    // How the project's files are kept: what `workbench.saved` and `workbench.save` answer from (until given, they say
    // that nothing told). None: not told.
    void keep(Keeping keeping);
    // Who reads a table of acts here (none given: a table is taken as an object).
    void reads_acts(std::function<std::vector<ActsFault>(std::string_view table)> reads);
    // How the project is shared: what `workbench.shared` answers, a JSON object (until given, it says that it is not).
    void sharing(std::function<std::string()> told);
    // What only the window that shows this workbench knows (mstudio:status answers it). Until told: none shows it.
    void window_tells(std::function<WindowStatus()> told);
    // What else is told of the project at a glance (mstudio:status), by the program that opened it: a member of the
    // status by its name — the branch it is on, what is under way in other processes — and what gives its JSON (none: it
    // is told no more).
    void status_tells(std::string member, std::function<std::string()> json);
    [[nodiscard]] std::vector<std::pair<std::string, std::string>> status_told() const;
    [[nodiscard]] std::optional<WindowStatus> window_status() const;
    [[nodiscard]] std::optional<Unsaved> unsaved() const;
    // What was laid over the project here — its layout as arranged, the settings set — as it stands now; and put back,
    // as a program does that opens the project again.
    [[nodiscard]] Personal personal() const;
    // A setting's value as it holds now — the one set, else its default — as JSON; "" where none is declared.
    [[nodiscard]] std::string setting(std::string_view name) const;
    void personalize(const Personal& personal);
    // The layout as a design's sources: `studio.workbench.xdef.json`.
    [[nodiscard]] meng::agent::Sources& sources() noexcept;

    [[nodiscard]] std::string_view name() const noexcept override { return "workbench"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return workbench_interface; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override;
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override;
    [[nodiscard]] std::string_view listing() const noexcept override;
    [[nodiscard]] std::uint64_t state_hash() const override;
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

// The layout's tree, changed (what the operations do, for any client that edits a layout).
namespace arrange {
enum class Side : std::uint8_t { tab, left, right, top, bottom };
[[nodiscard]] std::optional<Side> parse_side(std::string_view text) noexcept;
// `area` placed beside the area `beside`: with it as a tab, or split on a side, `share` of it (0 … 1). Error: no such area.
[[nodiscard]] std::expected<void, std::string> place(Layout& layout, std::string_view beside, Area area, Side side, double share = 0.5);
// The area `id` taken out (a tab group or a split left with one takes its place), its room the larger neighbour's.
// Error: no such area, or it is its window's last.
[[nodiscard]] std::expected<Area, std::string> take(Layout& layout, std::string_view id);
// The divider between two areas beside each other moved: `area`'s side takes `share` (0 to 1) of the room the two have
// together, every other as large as it was. `beside` "": the one after it in its split, else the one before. The share
// given: neither side less than a twentieth. Error: no such area, or no divider between them.
[[nodiscard]] std::expected<double, std::string> resize(Layout& layout, std::string_view area, std::string_view beside, double share);
}  // namespace arrange

}  // namespace mstudio
