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
import :actor_log_contract;
import :agent_presence_contract;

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

// Another actor at work here, as a model (the site plan §9.5): who, what it
// acts on now (its node's box in window coordinates), the steps before it
// (oldest first) and whether it waits for the person's answer. Every skin
// draws this — the framework's reticle (AgentPresence), the site's Mui — and
// tests and agents read the same.
struct PresenceStep {
    std::string path, action;
    Rect        bounds;  // window coordinates; empty: the node is not there now
    double      at = 0;
};
struct AgentPresenceState {
    std::string                 actor;  // empty: no one of these actors has acted
    std::optional<PresenceStep> now;
    std::vector<PresenceStep>   trail;
    bool                        asking = false;  // its last request waits for the person's answer
    bool                        taken_over = false;  // the person has taken over from every agent (S-14)
    std::optional<AgentNote>    note;  // what it says it is about to do, or hands back with (openas §4.4, §5.3)
    std::vector<meng::agent::Claim> claims;  // the parts it holds while it designs them (D-160)
    std::size_t                 hue = 0;  // its colour: the order it came in (0: the theme's `agent`)
};
// From the journal: the actors whose names begin with `actors`, the newest
// action theirs and up to `trail` before it on other nodes; what was done
// inside `except` (the presence's own subtree, a log's records) left out.
[[nodiscard]] AgentPresenceState agent_presence_state(const Services& services, std::string_view actors, std::size_t trail = 3,
                                                      std::string_view except = {});
// Every actor at work here at once (D-160: several agents designing together), each with its
// own steps, note and claims, in the order they came in (each one's `hue` that order, kept as
// others come and go); at most `limit`, the latest at work.
[[nodiscard]] std::vector<AgentPresenceState> agent_presence_states(const Services& services, std::string_view actors, std::size_t trail = 3,
                                                                    std::string_view except = {}, std::size_t limit = 6);
// Where a window's host mounts the presence over the application (omui's AppSpec::agent_presence, D-160): what
// else shows an agent at work (a replay) leaves its own out when one is there.
inline constexpr std::string_view agent_presence_slot = "omui.presence";

// An actor's colour: the theme's `agent` for the first, then hues apart from it, each readable on light and dark.
[[nodiscard]] Color agent_ink(const Theme& theme, std::size_t hue);

// Another participant at an address of any subject (D-160; the design 2026-12-20, O2): not only an interface node —
// a document's object (`bounce/objects/ball`), a timeline's step, an asset. What shows that address (an outline's
// row, a canvas's card, an editor's header) marks it, as the presence marks an interface node: in the actor's ink,
// filled where it holds the place (a claim, what for said), a ring where it only has it selected.
struct PresenceMark {
    std::string actor;     // "agent:helper", as openas writes it
    std::string address;   // where
    std::string property;  // held: one property of it ("" all of it)
    std::string intent;    // what for, as the claim says ("" not said)
    bool        holds = false;
    bool        subtree = false;  // held: the address and everything inside it
    std::size_t hue = 0;   // its colour (agent_ink): the order it came in
    friend bool operator==(const PresenceMark&, const PresenceMark&) = default;
};
// A mark in words: "helper holds value · tuning", "helper is here".
[[nodiscard]] std::string mark_text(const PresenceMark& mark);
// The marks of one address beside what shows it: a dot an actor in its ink (drawn with the theme in force), the
// first one's words after them, "+N" for the rest; its label says every mark (what agents and screen readers read).
// No marks: an empty element.
[[nodiscard]] Element presence_marks(std::vector<PresenceMark> marks, std::string id = {});

// ── Participants' marks (D-419) ──
// Where another participant points, what they have selected, what they hold and where they type, as marks in the
// coordinates of what draws them. How each looks is the theme's (`Theme::mark`, by participant, role and part), so an
// application changes it without a line of drawing; one that draws its own reads the same model.
enum class MarkKind : std::uint8_t { pointer, selection, claim, focus };
struct ParticipantMark {
    MarkKind    kind = MarkKind::pointer;
    std::string participant;  // "agent:ada"
    std::string role;         // as the application gave it ("": none)
    std::size_t hue = 0;      // its colour (agent_ink): the order it came in
    Rect        box;          // a frame's; a pointer's hot spot is at its origin, at its middle when it has no size
    std::string doing;        // what they are doing there, as its label says it
    double      rested = 0;   // seconds since it last moved
    friend bool operator==(const ParticipantMark&, const ParticipantMark&) noexcept;  // defaulted in actors.cpp: GCC 16.1
};
// A mark in words: "ada points here · drag", "ada has this selected".
[[nodiscard]] std::string mark_said(const ParticipantMark& mark);
// The theme's part for a mark's kind: "pointer", "selection", "claim", "focus".
[[nodiscard]] std::string_view mark_part(MarkKind kind) noexcept;
// Draws one mark (nothing where its part is hidden), its name by it and clear of the pointer's hot spot.
void paint_mark(PaintContext& ctx, const ParticipantMark& mark, parts::Label& label);
// Where a drawer shows a target, in its own coordinates; none: not shown there.
using MarkPlace = std::function<std::optional<Rect>(const meng::agent::Target& target, const meng::agent::Place* place)>;
// Everyone else's than `self`'s: each one's pointer, selection and focus from the presence book at `now` (its clock),
// and what they hold from the claims, each where `place` shows it. Colours go by the order participants came.
[[nodiscard]] std::vector<ParticipantMark> participant_marks(const meng::agent::Presence& book, const meng::agent::Claims* claims, std::string_view self, double now,
                                                             const MarkPlace& place);

class AgentPresence : public AgentPresenceContract<AgentPresence> {
public:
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

private:
    [[nodiscard]] std::string phrase(std::string_view key) const;
    [[nodiscard]] std::string said_of(const AgentPresenceState& now) const;
    void paint_one(PaintContext& ctx, const AgentPresenceState& now, std::vector<Rect>& placed) const;
    mutable parts::Label tag_, card_;
};

}  // namespace omui
