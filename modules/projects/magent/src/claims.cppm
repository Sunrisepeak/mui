// meng.agent:claims — who holds which part of a subject while working on it (D-160; D-173: the kernel's, for
// any domain). A part is addressed by a path of words ("main/settings/notifications" in an interface,
// "materials/wood" or "laws/burns" in a definition of matter): the part itself, one property of it, or it and
// everything inside it. Claims stand together unless they meet; one that meets another's waits. A claim is a
// lease: it ends unless renewed. What a claim keeps others from doing — and that a person is never held — is
// the subject's to enforce where its operations are decided; this is the book.
export module meng.agent:claims;

import std;

export namespace meng::agent {

struct Claim {
    std::string part;             // the part's path
    std::string property;         // "": the part; a property's name: that alone
    bool        subtree = false;  // and everything inside the part
    std::string actor;            // who holds it ("agent:a;via=session:1")
    std::string intent;           // what it is doing there, as it said
    double      since = 0, until = 0;  // the lease, in seconds of the owner's clock
    double      first = 0;             // when it was first taken: renewals keep it
};

// What a claim asks for: the part, what for, and how long (renewed by asking again).
struct ClaimRequest {
    std::string part;
    std::string property;
    bool        subtree = false;
    std::string intent;
    double      seconds = 30;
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
    // part (itself, or the same property), or one's subtree holds the other's part. The same actor asking for
    // the same part again renews it (and says its intent anew). Error: the claim in the way — or, for a renewal
    // past `renew_limit` while another waits, the one waiting (its intent "waiting"), the claim let go.
    // Whoever is refused waits for the part for the seconds it asked.
    std::expected<Claim, Claim> claim(const ClaimRequest& request, std::string_view actor, double now);
    // Lets go of the part as `actor` holds it — or as anyone does, when `anyones` (a person's word). Whether
    // one was held.
    bool release(std::string_view part, std::string_view property, std::string_view actor, bool anyones = false);
    // Every claim let go: a person took over.
    void clear() noexcept { held_.clear(); }
    // The claims that hold at `now`, oldest first.
    [[nodiscard]] std::vector<Claim> held(double now) const;
    // The claim another than `actor` holds over a part at `now` — on the part itself or a property of it, or a
    // subtree around it — if one.
    [[nodiscard]] std::optional<Claim> over(std::string_view part, std::string_view actor, double now) const;
    [[nodiscard]] bool empty() const noexcept { return held_.empty(); }

    // Who waits for a part at `now` (refused, still within the seconds they asked), oldest first.
    [[nodiscard]] std::vector<Claim> waiting(double now) const;

private:
    std::vector<Claim> held_;     // oldest first; those whose lease ended are dropped as claims are made
    std::vector<Claim> waiting_;  // refused, waiting for the part until their `until`
};

}  // namespace meng::agent
