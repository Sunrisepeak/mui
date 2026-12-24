// meng.agent:claims — who holds which part of a subject while working on it (D-160; D-173: the kernel's, for
// any domain). A part is addressed by a path of words ("main/settings/notifications" in an interface,
// "materials/wood" or "laws/burns" in a definition of matter): the part itself, one property of it, or it and
// everything inside it. Claims stand together unless they meet; one that meets another's waits. A claim is a
// lease: it ends unless renewed. A claim may hold a part's stretch of time or area alone (its reach, the plan
// 2026-12-21's MK1): two on the same part stand together when their reaches do not overlap — two agents on one track,
// one before a moment and one after it; two on one layer, one on each half. What a claim keeps others from doing —
// and that a person is never held — is the subject's to enforce where its operations are decided; this is the book.
export module meng.agent:claims;

import std;

export namespace meng::agent {

// How far within a part a claim holds or a write reaches: a stretch of its time and an area of its space, each in the
// part's own units. None of either: all of it.
struct Reach {
    std::optional<std::array<double, 2>> span;    // seconds [start, end); start = end: one moment
    std::optional<std::array<double, 4>> region;  // x, y, width, height; a width or height of 0: a line or a point
    [[nodiscard]] bool operator==(const Reach& other) const noexcept { return span == other.span && region == other.region; }
};
// Whether two reaches share a moment and a point: spans when both have one, regions when both have one (a moment or a
// point inside the other's, or on its start edge, is shared; a stretch's end is not).
[[nodiscard]] bool overlap(const Reach& one, const Reach& other) noexcept;
// A reach read from a request's `span` ([start, end]) and `region` ([x, y, width, height]): none where it has neither.
// Error: one given that is not finite numbers of that count, a span that ends before it starts, a negative size.
[[nodiscard]] std::expected<Reach, std::string> read_reach(std::optional<std::vector<double>> span, std::optional<std::vector<double>> region);
// The reach as JSON members after a comma (`,"span":[…],"region":[…]`), or nothing.
[[nodiscard]] std::string reach_members(const Reach& reach);

// What a claim holds (D-395): an edit's part while one works on it (the edit mode), or a seat — a place in a running
// world (an entity, a player's slot) that one participant at a time plays from (the play mode). A seat is the whole
// part, meets only another seat on it, and is kept as long as it is renewed: a player is not made to stand up
// because another waits. Edits and seats never meet: a seat does not hold the design, an edit does not hold play.
// A review's hold (D-482; meng.agent:annotations) is what a mark keeps others off: the part and all inside it, for
// whom the mark's state says, until it says otherwise — it neither ends nor is renewed — and an edit meets it.
// Where one is working (D-488): what an edit or an intent marks as its maker's, for a while after its last act there.
// It is seen by all and meets nothing: no one is refused for it.
enum class ClaimKind : std::uint8_t { edit, seat, review, work };

struct Claim {
    std::string part;             // the part's path
    std::string property;         // "": the part; a property's name: that alone
    bool        subtree = false;  // and everything inside the part
    std::string actor;            // who holds it ("agent:a;via=session:1")
    std::string intent;           // what it is doing there, as it said
    double      since = 0, until = 0;  // the lease, in seconds of the owner's clock
    double      first = 0;             // when it was first taken: renewals keep it
    Reach       reach;                 // a stretch of its time or an area alone; none: all of it
    ClaimKind   kind = ClaimKind::edit;
    std::uint64_t mark = 0;            // a review's hold: the mark (its annotation's id)
};

// What a claim asks for: the part, what for, and how long (renewed by asking again).
struct ClaimRequest {
    std::string part;
    std::string property;
    bool        subtree = false;
    std::string intent;
    double      seconds = 30;
    Reach       reach;
    ClaimKind   kind = ClaimKind::edit;
};

// `inner` is `outer` or inside it, by path ("main/a" holds "main/a/b", not "main/ab").
[[nodiscard]] bool within(std::string_view inner, std::string_view outer) noexcept;

class Claims {
public:
    // How long a claim is renewed while another waits for its part, counted from when it was first taken: past
    // this a renewal is refused and the claim let go, so no one holds a part for long while another waits (the
    // design 2026-12-20 §13.2; the plan's K5). Without a waiter, a claim is renewed as long as it is asked for.
    static constexpr double renew_limit = 30;
    // A gesture's lease (a drag, a knob turned): short, renewed as the hand moves, gone soon after it stops.
    static constexpr double gesture_seconds = 2;

    // The part for `actor`, from `now` for the seconds asked (1 … 600). Two claims meet when they name the same
    // part (itself, or the same property), or one's subtree holds the other's part, and their reaches overlap. The
    // same actor asking for the same part and reach again renews it (and says its intent anew); another reach of it
    // is a claim beside. Error: the claim in the way — or, for a renewal
    // past `renew_limit` while another waits, the one waiting (its intent "waiting"), the claim let go.
    // Whoever is refused waits for the part for the seconds it asked.
    std::expected<Claim, Claim> claim(const ClaimRequest& request, std::string_view actor, double now);
    // Lets go of the part (an edit claim) as `actor` holds it, every reach of it — or as anyone does, when `anyones` (a person's
    // word). Whether one was held.
    bool release(std::string_view part, std::string_view property, std::string_view actor, bool anyones = false);
    // Stands up from the seat at `part` as `actor` sits in it — or as anyone does, when `anyones` (a person's word,
    // a game's rule). Whether one was held.
    bool leave(std::string_view part, std::string_view actor, bool anyones = false);
    // So many seconds went by that the owner's clock did not show — work played again with a wait pressed; less than 0:
    // the clock showed more —: every lease and every wait has as much less left.
    void passed(double seconds) noexcept;
    // Every claim let go: a person took over. A review's holds stand: they are the person's own.
    void clear() noexcept {
        std::erase_if(held_, [](const Claim& held) { return held.kind != ClaimKind::review; });
    }
    // The holds of reviews: exactly these, in place of those before (meng.agent:annotations says them).
    void hold_reviews(std::vector<Claim> holds);
    // The review hold over a part — on it, or a subtree around it — by another participant than `actor`, if one.
    [[nodiscard]] std::optional<Claim> reviewed(std::string_view part, std::string_view actor) const;
    // The claims that hold at `now`, oldest first.
    [[nodiscard]] std::vector<Claim> held(double now) const;
    // The edit claim, or review's hold, another than `actor` holds over a part at `now` — on the part itself or a
    // property of it, or a subtree around it — where it overlaps `reach`, if one.
    [[nodiscard]] std::optional<Claim> over(std::string_view part, std::string_view actor, double now, const Reach& reach = {}) const;
    // Who sits in the seat at `part` at `now`, if anyone.
    [[nodiscard]] std::optional<Claim> seated(std::string_view part, double now) const;
    // Every seat `actor` holds at `now` (a participant may hold several: a crowd of NPCs played by one program).
    [[nodiscard]] std::vector<Claim> seats_of(std::string_view actor, double now) const;
    // The seats whose lease ended (their sitters gone without `leave`) since this was last asked, each once: what a
    // session tells its subjects at a safe point.
    [[nodiscard]] std::vector<Claim> ended_seats(double now);
    [[nodiscard]] bool empty() const noexcept { return held_.empty(); }

    // Who waits for a part at `now` (refused, still within the seconds they asked), oldest first.
    [[nodiscard]] std::vector<Claim> waiting(double now) const;

private:
    std::vector<Claim> held_;     // oldest first; those whose lease ended are dropped as claims are made
    std::vector<Claim> waiting_;  // refused, waiting for the part until their `until`
    std::vector<Claim> ended_;    // seats whose lease ended, until `ended_seats` says so
};

}  // namespace meng::agent
