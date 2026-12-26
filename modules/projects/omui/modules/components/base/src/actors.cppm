// omui.ui.base:actors — who else acts here, and what each did (agent
// connect §3.2): the person's agent link and the journal's actions of other
// actors, newest last. Each record is a node of the semantic tree (an item,
// `<id>/<entry>`); the last its history holds is taken back from here; the
// one hovered or focused points out the node it acted on.
export module omui.ui.base:actors;

import std;
import omui.core;
import omui.view;
import meng.agent;
import :parts;
import :acts_shown;
import :actor_log_contract;
import :agent_presence_contract;

namespace omui {

// What of the journal says who is here, read forward from where it was read last: the journal only grows, so a
// participant's pointer moving reads nothing again, with ten thousand acts in it as with a hundred.
struct JournalRead {
    struct Act {
        std::uint64_t id = 0;
        std::string   path, action;
        int           exit_code = 0;
        double        at = 0;
    };
    struct One {
        std::string      actor;       // "agent:ada"
        double           latest = 0;  // when they last acted
        std::vector<Act> runs;        // their newest acts, newest last: of several in a row on one node, the last
    };
    std::size_t      read = 0;  // entries read
    std::uint64_t    last = 0;  // the id of the last one read
    std::string      except;    // what is inside this path is not counted
    std::vector<One> who;       // in the order they first acted
    void to(std::span<const ActionEntry> journal, std::string_view without);
};

}  // namespace omui

export namespace omui {

class ActorLog : public ActorLogContract<ActorLog> {
public:
    static constexpr bool focusable = true;

    void mounted();
    void prop_changed(ActorLogProp p);
    Size measure(MeasureContext& m, std::optional<float> width, std::optional<float> height, mlibs::layout::Available aw, mlibs::layout::Available ah);
    void paint(PaintContext& ctx) const;
    void paint_over(PaintContext& ctx) const;
    bool on_event(EventContext& ctx, const InputEvent& e);
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;
    [[nodiscard]] std::vector<spec::SemanticNode> virtual_items(std::string_view path) const;
    [[nodiscard]] std::optional<spec::SemanticNode> virtual_item(std::string_view path, std::string_view key) const;
    ActResult act_item(ActContext& ctx, std::string_view key, std::string_view action);

    ActResult next(ActContext& ctx);
    ActResult previous(ActContext& ctx);

    // The records it shows, oldest first (the newest `limit` of its actors').
    [[nodiscard]] std::vector<const ActionEntry*> records() const;
    // Its words: the phrase's own, or the language's the application gave.
    [[nodiscard]] std::string phrase(std::string_view key) const;
    // What its first line says now; empty: no line (no link to speak of).
    [[nodiscard]] std::string status() const;
    // A record in words, as its row and its node say it.
    [[nodiscard]] std::string said(const ActionEntry& e) const;

private:
    ActResult undo(std::uint64_t entry, const Actor* actor);
    void point(int row);
    [[nodiscard]] spec::SemanticNode item(std::string_view path, const ActionEntry& e) const;

    mutable parts::Label                  status_, empty_;
    mutable std::vector<parts::Label>     times_, texts_, undos_;
    mutable std::vector<Rect>             rows_, undo_at_;  // where each record, and its Undo, was last painted
    mutable std::vector<std::uint64_t>    shown_;           // their entries, in that order
    int                                   hover_ = -1;
    std::size_t                           focus_ = 0;
    bool                                  pointing_ = false;
};

// An actor's colour: the theme's `agent` for the first, then hues apart from it, each readable on light and dark.
[[nodiscard]] Color agent_ink(const Theme& theme, std::size_t hue);

// ── Participants' marks (D-419) ──
// Where another participant points, what they have selected, what they hold and where they type, as marks in the
// coordinates of what draws them, or at an address of any subject (a document's object, a timeline's step, an asset)
// beside what shows it. How each looks is the theme's (`Theme::mark`, by participant, role and part), so an
// application changes it without a line of drawing; one that draws its own reads the same model.
enum class MarkKind : std::uint8_t { pointer, selection, claim, focus };
struct ParticipantMark {
    MarkKind    kind = MarkKind::pointer;
    std::string participant;  // "agent:ada"
    std::string role;         // as the application gave it ("": none)
    std::size_t hue = 0;      // its colour (agent_ink): the order it came in
    Rect        box;          // a frame's; a pointer's: without a size the point it points at, with one the thing it is at
    std::string address;      // where, in its subject
    std::string subject;      // which subject ("ui": the address is a node's path)
    std::string property;     // held: one property of it ("" all of it)
    bool        subtree = false;  // held: the address and everything inside it
    std::string doing;        // what they are doing there (a claim's intent), as its label says it
    double      rested = 0;   // seconds since it last moved
    bool        named = true;  // its name beside it: a drawer names each participant once
    bool        framed = false;  // a pointer at a whole thing one of its own frames is round: no corners round it again
    friend bool operator==(const ParticipantMark&, const ParticipantMark&) noexcept;  // defaulted in actors.cpp: GCC 16.1
};
// Where a target is shown in the window: the node its address names (at the point, where the place says one), else the
// largest of the nodes that show it (Element::shows). None: not shown now.
[[nodiscard]] std::optional<Rect> place_shown(const Services& services, const meng::agent::Target& target, const meng::agent::Place* place = nullptr);
// A mark in words: "ada points here · drag", "helper holds fill · a warmer roof", "ada has this selected".
[[nodiscard]] std::string mark_said(const ParticipantMark& mark);
// The theme's part for a mark's kind: "pointer", "selection", "claim", "focus".
[[nodiscard]] std::string_view mark_part(MarkKind kind) noexcept;
// Draws one mark (nothing where its part is hidden): a pointer's figure at its point — a dot once it has rested —, or
// corners round the thing it is at; a frame round what is selected, held or typed into. Where it is `named`, its name on
// the side of it — above, below, right, left, in that order — that lies within what is painted on (`ctx.size`) and covers
// no control, nothing of `avoid` (the page's text) and none of the names in `taken`, where it is then added; else the
// side that covers least. `look`: as a recipe has it now (a frame half drawn, a mark fading).
void paint_mark(PaintContext& ctx, const ParticipantMark& mark, parts::Label& label, std::vector<Rect>* taken = nullptr, std::span<const Rect> avoid = {},
                const hanim::RecipePose& look = {});
// The marks of one address beside what shows it: a dot a participant in its ink, filled where it holds the place, a
// ring where it only has it selected, the first one's words after them, "+N" for the rest; its label says every mark
// (what agents and screen readers read). No marks: an empty element.
[[nodiscard]] Element presence_marks(std::vector<ParticipantMark> marks, std::string id = {});
// Everyone else's than `self`'s: each one's pointer, selection and focus from the presence book at `now` (its clock),
// and what they hold, each where `place` shows it. Their colours are the book's numbers: the same wherever they are drawn.
[[nodiscard]] std::vector<ParticipantMark> participant_marks(const meng::agent::Presence& book, std::span<const meng::agent::Claim> claims, std::string_view self, double now,
                                                             const MarkPlace& place);

// ── Who is at work here, drawn over the application (D-160, D-419) ──
// One participant, as a model every skin draws — the framework's (AgentPresence), another's (skin "none") — and tests
// and agents read the same: where they are (the presence book's pointer; a note's node while they have pointed at
// nothing; the node of their newest action where the book has nothing of them), the steps before it (the journal,
// oldest first), what they ask or say, and their marks in window coordinates.
struct PresenceStep {
    std::string path, action;
    Rect        bounds;  // window coordinates; empty: the node is not there now
    double      at = 0;
};
struct AgentPresenceState {
    std::string                  actor;  // empty: none of these actors is here
    std::string                  role;   // the role they have here ("": none)
    std::optional<PresenceStep>  now;
    std::vector<PresenceStep>    trail;
    bool                         asking = false;  // its last request waits for the person's answer
    bool                         taken_over = false;  // the person has taken over from every agent (S-14)
    std::optional<AgentNote>     note;  // what it says it is about to do, or hands back with (openas §4.4, §5.3)
    std::vector<meng::agent::Claim> claims;  // the parts it holds while it designs them (D-160)
    std::vector<ParticipantMark> marks;  // what it holds, has selected, types into and points at
    std::size_t                  hue = 0;  // its colour: the order it came in (0: the theme's `agent`)
};
// The one that acted last (with no action, the last at work) of the participants whose names begin with `actors` (never the person at this window), up to
// `trail` steps before where it is; what is inside `except` (the presence's own subtree, a log's records) left out.
[[nodiscard]] AgentPresenceState agent_presence_state(const Services& services, std::string_view actors = {}, std::size_t trail = 3,
                                                      std::string_view except = {});
// Every one of them (D-160: several agents designing together), in the order they came in; at most `limit`, the latest
// at work.
[[nodiscard]] std::vector<AgentPresenceState> agent_presence_states(const Services& services, std::string_view actors = {}, std::size_t trail = 3,
                                                                    std::string_view except = {}, std::size_t limit = 6);
// Where a window's host mounts the presence over the application (omui's AppSpec::agent_presence, D-160): what
// else shows an agent at work (a replay) leaves its own out when one is there.
inline constexpr std::string_view agent_presence_slot = "omui.presence";

class AgentPresence : public AgentPresenceContract<AgentPresence> {
public:
    // The window's own, over its content and every dialog, menu and drag, whenever they come.
    static constexpr bool overlay = true;
    [[nodiscard]] Placement placement() const { return {.side = Placement::Side::center, .offset = 0, .light_dismiss = false, .window = true}; }

    ~AgentPresence();
    void mounted();
    void prop_changed(AgentPresenceProp p);
    Size measure(MeasureContext& m, std::optional<float> width, std::optional<float> height, mlibs::layout::Available aw, mlibs::layout::Available ah);
    void paint(PaintContext& ctx) const;
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;

    [[nodiscard]] AgentPresenceState state() const;
    // Each actor at work now (D-160), as drawn.
    [[nodiscard]] std::vector<AgentPresenceState> states() const;
    // What it says now: "guide activate …/save", "guide asks you", or nothing.
    [[nodiscard]] std::string said() const;

    // How much of what is done is shown now: as `shown` says, less where the person wants less motion.
    [[nodiscard]] ActsLevel level() const;

private:
    // One of them as drawn over time: their acts, where their name stands from the pointer, the frames drawn last and those
    // that have gone since.
    struct Shown {
        ActsShown                    acts;
        // Its name: shaped once, its place from the pointer, found as the pointer comes to be still and kept until it goes.
        parts::Label                 label;
        hanim::Travel                name;
        bool                         named = false;
        std::optional<std::pair<double, bool>> still;  // since when, and whether left to the corners
        hanim::Vec2                  stands;
        std::vector<ParticipantMark> frames, leaving;
        double                       left = 0;
        std::optional<std::pair<Rect, double>> cornered;  // the corners round the thing they are at or go to, since when
        // Of an act's words: where they stand, from where the pointer stood, found once; and their text, its colours apart.
        struct Words {
            std::uint64_t               act = 0;
            Point                       stands;
            std::string                 of;
            struct Part {
                std::optional<Color> colour;
                parts::Label         label;
                float                width = 0;
            };
            std::vector<Part>           parts;
            Size                        size;
        };
        std::vector<Words>           words;
        std::vector<std::pair<std::string, parts::Icon>> icons;  // those its pieces draw, by name
    };
    [[nodiscard]] std::string phrase(std::string_view key) const;
    [[nodiscard]] std::string said_of(const AgentPresenceState& now) const;
    // The book of acts followed, whichever the window has now.
    void follow() const;
    [[nodiscard]] MarkPlace place() const;  // in this overlay's coordinates
    // Its marks but those hidden by the theme and those of what something else covers.
    [[nodiscard]] std::vector<ParticipantMark> uncovered(const AgentPresenceState& now, const Theme& theme) const;
    // The page's words and its controls without parts, which names keep off: looked for by the first that needs them in a
    // frame, by none where every name has its place.
    struct Page {
        const AgentPresence&             of;
        std::optional<std::vector<Rect>> found;
        std::span<const Rect>            words();
    };
    // Everyone at work as the books have them: found again as one of them says something new, while where things are is
    // asked every frame.
    struct Known {
        std::array<std::uint64_t, 8>    of{};
        std::vector<AgentPresenceState> states;
    };
    const std::vector<AgentPresenceState>& known() const;
    void paint_still(PaintContext& ctx, const AgentPresenceState& now, std::vector<Rect>& taken, Page& page, double& again) const;  // `again`: when it is another
    void paint_moving(PaintContext& ctx, const AgentPresenceState& now, Shown& shown, const ActsSeen& seen, std::vector<Rect>& taken, Page& page, double& again) const;
    void paint_piece(PaintContext& ctx, const AgentPresenceState& now, Shown& shown, const PieceSeen& piece, std::vector<Rect>& taken) const;
    void paint_words(PaintContext& ctx, const AgentPresenceState& now, Shown& shown, const PieceSeen& piece, std::vector<Rect>& taken, Page& page) const;
    void paint_card(PaintContext& ctx, const AgentPresenceState& now, std::vector<Rect>& taken, std::size_t others, double time, double& again) const;
    // Drawn again at a time when nothing but time asks for it: a pointer that has rested long enough, an operation running.
    void again_at(double when) const;

    mutable parts::Label                 tag_, card_;
    mutable Known                        known_;
    mutable JournalRead                  journal_;
    mutable std::uint64_t                again_ = 0;  // the timer
    mutable std::map<std::string, Shown> shown_;      // by participant
    mutable meng::agent::Acts*           book_ = nullptr;
    mutable std::shared_ptr<void>        told_;
};

}  // namespace omui
