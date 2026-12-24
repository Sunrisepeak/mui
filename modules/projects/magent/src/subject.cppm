// meng.agent:subject — what an agent finds, observes and operates in a
// process (D-173): an interface, a world, an animation stage, a renderer's
// frame. Each gives, from its own data model, what it can of the six things
// an agent needs — state, observation, control, time, causes, identity and
// authority — and says what it cannot; it never pretends.
//
// A session over a process's subjects speaks one small protocol, whatever the
// subjects are:
//
//   → {"op":"subjects"}                               who is here, what each can do, its state's hash
//   → {"op":"describe","subject":"world"}             what it is, the tasks to begin with (each step a request to
//                                                     send as it is), and its operations briefly: name, effect, a line
//   → {"op":"describe","operation":"world.act"}       one of them whole: its parameters, cost, how it is undone, examples
//   → {"op":"describe","subject":"world","detail":"full"}   the whole catalog (its listing: <product>.ops.json)
//   → {"op":"find","q":"set something on fire"}       what answers an intent, across the subjects: operations, tasks,
//                                                     what a subject's content names — each with requests to send
//   → {"op":"log","since":12}                          what was asked here, as facts: every change, every failure (:facts)
//   → {"op":"acts","since":12,"of":"agent:ada"}        what each participant did, as acts (:acts); a person's as their place
//   → {"op":"tree","subject":"document"}               a designed subject's nodes; `props`, `time`, `preview`, `at` its other
//                                                     facets (meng.agent.design@1, :design), each decided as a reading
//   → {"op":"place","of":"w","at":"w/n","position":[0,1,0]}   a world's node placed: the requests its placement names,
//                                                     sent as the asker's, in one transaction
//   → {"op":"world.observe","re":7, …}                one of them — decided first (meng.agent.control, openas); with
//                                                     `"changes":true` its result says what it changed and the
//                                                     request that takes it back (who reaches it from elsewhere: :proxy)
//
// A program may carry catalogs of subjects it reaches elsewhere (a running application's `ui`, through `omui agent`):
// `subjects` lists them apart (`carried`), `describe` and `find` cover them with the command that reaches each
// (`through`), and a request of theirs runs nothing and answers that command.
//
// The session's own requests have no dot in their names; a subject's
// operations are addressed under it (`world.…`), so neither can take the
// other's name.
//
// What a subject can do is disclosed in tiers, so that finding out costs an
// agent as little as it needs: who is here; then names and a line each; then
// one operation, or all of them, whole. The operations are a catalog's
// (`<product>.ops.xdef.ts`, ops-gen): meng.agent.control's entries.
//   ← {"kind":"data","re":7,"data":{…}}
//   ← {"kind":"result","re":7,"exitCode":0}
//
// An operation the policy asks a person about ends in `needs-answer` (exit
// code 2) until the request carries the answer; one it refuses is `refused`
// and does not run. Nothing reaches a subject without that decision.
//
// A request takes a value from the answer before it: an argument written
// {"$last":"/playbacks/0/playback"} is that place (a JSON pointer) in the data
// the conversation's latest answer gave — a handle listed, an id found — put
// in before the request is decided. So a task is a line of requests sent as
// they are, each using what the one before answered, with no step in between
// where the agent copies a value across.
//
// An agent needs no more than this to begin (D-186): `subjects`, then
// `describe` — the guide is the catalog's own data (its doc, tasks and
// examples), and every error carries `next`, requests that lead out of it:
// the nearest names for one misspelt, the operation described and an example
// for one sent without what it needs, the same request with the answer for
// one a person is asked about.
export module meng.agent:subject;

import std;
import openas;
import meng.agent.control;
import mlibs.hash;
import :acts;
import :annotations;
import :catalog;
import :approvals;
import :changes;
import :claims;
import :design;
import :role;
import :endpoint;
import :envelope;
import :facts;
import :pace;
import :presence;

// The ways out of a refusal as its `next`: those given that say something (the module's own, for its units).
namespace meng::agent {
// The host's clock, or the process's where it has none: seconds.
[[nodiscard]] double time_by(const std::function<double()>& clock);
[[nodiscard]] std::string ways(std::initializer_list<std::string> each);
}  // namespace meng::agent

export namespace meng::agent {

// What a subject gives beyond its state (which it has by being one).
struct Capabilities {
    bool observation = false;  // a designed projection of its state
    bool budget = false;       // … answered within a budget of bytes the request gives
    bool control = false;      // operations that change it
    bool time = false;         // steps, seeks, replays
    bool causes = false;       // why its state is what it is, and who made each change
    bool provenance = false;   // from what it puts out (a pixel, a sound, a value) back to what made it
    bool preview = false;      // a branch run ahead and compared, the state untouched
    bool history = false;      // commits, branches, what was undone
};

// Something of a subject's content an agent may be looking for besides its operations and tasks — a
// material, a law, a channel, a node: its kind, its name, a line of what it is, and a request that shows or uses it.
struct Term {
    std::string kind, name, text, request;
};

class Subject {
public:
    virtual ~Subject() = default;
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;            // "world"
    [[nodiscard]] virtual std::string_view interface_name() const noexcept = 0;  // what its operations speak: "meng.world@0.1"
    [[nodiscard]] virtual Capabilities capabilities() const noexcept = 0;
    // Its catalog (ops-gen's table): each operation by its whole name ("world.observe"), with its effect,
    // parameters, cost and how it is undone.
    [[nodiscard]] virtual std::span<const meng::agent::control::CatalogEntry> operations() const noexcept = 0;
    // The catalog's listing (<product>.ops.json: every operation with its input schema, the tiers), when it has one.
    [[nodiscard]] virtual std::string_view listing() const noexcept { return {}; }
    // What it tells an agent that knows nothing of it: what it is, and the tasks to begin with (its catalog's `guide`).
    [[nodiscard]] virtual meng::agent::control::Guide guide() const noexcept { return {}; }
    // What `find` looks through besides the catalog: what its content names. Asked when a `find` is, never a frame.
    [[nodiscard]] virtual std::vector<Term> terms() const { return {}; }
    // Where its own record of changes stands — the place the change just made has in it, as that record names it
    // (a field: `{"frame":12}`; a design: `{"commit":"3ad3…"}`; an interface: `{"id":5}`): a JSON object, asked
    // when a change's answer ends and kept with its fact (`at`), so the fact and what `explain` answers are
    // found from each other. Empty: it keeps no record of its own.
    [[nodiscard]] virtual std::string recorded_at() const { return {}; }
    // A hash of its whole state: the same state, the same hash. 0: it has none to give.
    [[nodiscard]] virtual std::uint64_t state_hash() const { return 0; }
    // One of its operations (its whole name), already decided: its data, then
    // its result (a result it does not give is `done`).
    virtual void operate(std::string_view operation, const Request& request, Answer& answer) = 0;
    // Once a pump, at the owner's safe point.
    virtual void poll() {}
    // Its design's facets (meng.agent.design@1), when it is designed: what `tree`, `props`, `time`, `preview` and `at`
    // answer. None: it is not.
    [[nodiscard]] virtual Design* design() noexcept { return nullptr; }
    // The seats it offers while it runs (D-395): places a participant sits in through the kernel's `sit` and plays
    // from. None: it offers none.
    [[nodiscard]] virtual std::vector<SeatInfo> seats() const { return {}; }
    // A seat taken (`sitting`) or left — by `sit` and `leave`, or a lease that ended — at the owner's safe point.
    virtual void seated(std::string_view at, std::string_view actor, bool sitting) {}
};

// A subject that is designed (D-160, D-338): its catalog, and the facets of meng.agent.design@1 beside it.
class DesignSubject : public Subject, public Design {
public:
    [[nodiscard]] Design* design() noexcept override { return this; }
};

// What a subject says of itself that stays: what it is called and speaks, what it can, and its catalog (ops-gen's).
struct Card {
    std::string_view                                    name, interface_name;
    Capabilities                                        capabilities;
    std::span<const meng::agent::control::CatalogEntry> operations;
    std::string_view                                    listing = {};
    meng::agent::control::Guide                         guide = {};
};

// A subject (or a designed one: `Base`) that says its card.
template <class Base = Subject>
class Carded : public Base {
public:
    explicit Carded(const Card& card) : card_(card) {}
    [[nodiscard]] std::string_view name() const noexcept override { return card_.name; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return card_.interface_name; }
    [[nodiscard]] Capabilities capabilities() const noexcept override { return card_.capabilities; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return card_.operations; }
    [[nodiscard]] std::string_view listing() const noexcept override { return card_.listing; }
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override { return card_.guide; }

private:
    Card card_;
};

// What a subject stepped in frames keeps of its past, and how far one request goes.
struct StepLimits {
    std::int64_t keep = 3600;        // steps of history kept
    std::int64_t every = 60;         // a checkpoint every this many steps
    std::int64_t most_steps = 3600;  // a request's most
};

// Where a subject over its world's history is in its frames: of its `history_` (mlibs.simulation's Rewind), the frame
// now and the earliest one still kept. The subject names this its friend.
struct Rewound {
    template <class Self>
    [[nodiscard]] std::int64_t frame(this const Self& self) noexcept {
        return self.history_.frame();
    }
    template <class Self>
    [[nodiscard]] std::int64_t earliest(this const Self& self) noexcept {
        return self.history_.earliest();
    }
};

// What a world stepped in frames can: observed within a budget, changed, stepped and sought, a branch run ahead.
[[nodiscard]] constexpr Capabilities stepped_world(bool causes = false) noexcept {
    return {.observation = true, .budget = true, .control = true, .time = true, .causes = causes, .provenance = false, .preview = true, .history = false};
}

// A catalog alone, as a subject that runs nothing: what a program carries of a subject it reaches elsewhere — a
// running application's interface (`ui`), reached through a command. The catalog's entries, guide and listing
// outlive it.
class CatalogSubject final : public Subject {
public:
    CatalogSubject(std::string_view name, std::string_view interface_name, std::span<const meng::agent::control::CatalogEntry> operations, meng::agent::control::Guide guide = {},
                   std::string_view listing = {})
        : name_(name), interface_(interface_name), operations_(operations), guide_(guide), listing_(listing) {}
    [[nodiscard]] std::string_view name() const noexcept override { return name_; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return interface_; }
    [[nodiscard]] Capabilities capabilities() const noexcept override { return {}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return operations_; }
    [[nodiscard]] std::string_view listing() const noexcept override { return listing_; }
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override { return guide_; }
    void operate(std::string_view operation, const Request& request, Answer& answer) override;

private:
    std::string_view                              name_, interface_;
    std::span<const meng::agent::control::CatalogEntry> operations_;
    meng::agent::control::Guide                         guide_;
    std::string_view                              listing_;
};

// A subject a session describes and finds but does not hold (G3), and the command that reaches it, the operation
// where `<operation>` is: "mstudio agent <operation> <app>".
struct Carried {
    Subject*    subject = nullptr;
    std::string through;
};

struct SessionOptions {
    // What the program carries beside its subjects: `subjects` lists them apart (`carried`, each with the command
    // that reaches it); `describe` and `find` cover their catalogs as the subjects'; a request of one of their
    // operations runs nothing and answers that command (`hint`) and the operation described (`next`).
    std::vector<Carried> carried;
    // Who decides. None: every declared operation runs — an owner's own tools and tests.
    std::shared_ptr<const meng::agent::control::Access>  access;
    std::shared_ptr<const meng::agent::control::Session> session;
    openas::Actor actor{openas::Kind::agent, {}, {}};
    // Where what is asked goes on record (norm 11). None: the session keeps a book of its own; a host that
    // gives every session the same one lets each read what the others did.
    std::shared_ptr<Facts> facts;
    // Where what changed goes, by address (meng.agent:changes). None: the session keeps a book of its own; a host
    // that gives every session the same one lets each read, and take back, what the others changed.
    std::shared_ptr<Changes> changes;
    // Remarks on places and their threads (meng.agent:annotations): `annotate`, `annotations`, `resolve`; each batch of
    // changes published moves, detaches or attaches them. None: the session keeps a book of its own.
    std::shared_ptr<Annotations> annotations;
    // Who holds which place while working on it (meng.agent:claims), and the clock its leases run on (seconds).
    // None: claims are not held here. A host gives its sessions the same book, so that a person's gesture holds a
    // property against an agent's write (refused, with when to try again) and a person's write takes an agent's
    // claim over (the design 2026-12-20 §13.2).
    std::shared_ptr<Claims> claims;
    std::function<double()> clock;
    // Where the participants are (meng.agent:presence): `presence`, `point` and `select`, and a request that names an
    // address moves its asker's pointer there. A host gives its sessions the same book, and writes a window's pointers
    // and focuses into it. None: the session keeps a book of its own.
    std::shared_ptr<Presence> presence;
    // What each participant did (meng.agent:acts, D-434): a request that names a place, changes something, points,
    // selects, claims, takes back or fails is an act of it, told before it runs and as it ends, where anyone is told.
    // A host gives its sessions the same book. None: a book of the session's own, which the session follows.
    std::shared_ptr<Acts> acts;
    // What brings a subject when an operation is asked that none here has (a plugin activated by the operations it
    // declares): the subjects it brought, among which the operation is looked for again. None: not found.
    std::function<std::vector<Subject*>(std::string_view operation)> wake;
    // Requests that ask a person first, waiting for an answer without blocking (meng.agent:approvals). None: such a
    // request is answered needs-answer, to be sent again with the person's answer.
    std::shared_ptr<Approvals> approvals;
    // Each agent's own level (policy@1's `agents`), narrowing what the access allows it: shared with whoever sets
    // them (Meng Studio's workbench.policy.set). None: the access alone decides.
    std::shared_ptr<meng::agent::control::Levels> levels;
    // The role the participant has here (role@1): the subjects it asks, the most it works at, its review duties
    // (`changes` with `duties`); `role` answers it. None: no role, every subject.
    std::shared_ptr<const Role> role;
    // The conversation's latest data record, as it was sent: what `{"$last": pointer}` reads. None: the
    // session's own. A host that makes a session for each request of one connection gives them the same
    // one, so a request there takes a value from the answer before it as anywhere else.
    std::shared_ptr<std::string> last;
    // A person's command line: it runs what holds the terminal (a catalog's `terminal` operations); any other
    // session refuses those, saying the command to type.
    bool command_line = false;
    // How the book's head is signed for this session (a remote authority's identity): a JSON object `chain` answers
    // with the head. None: unsigned.
    std::function<std::string(const mlibs::hash::Head& head)> sign_head;
    // The session's `actor` is proven (a remote participant's key): a request cannot name another. Else a request's
    // `actor` is who asks, taken for what it says — a person only where the session's own is one (D-419) — and
    // never raises: what is asked in another's name is decided as the stricter of the two.
    bool proven = false;
    // Whoever asks here joined from elsewhere (a remote participant other than the workspace's owner). One who joined as a
    // person is a person — writes over an agent's claim, reviews — and not the one whose program this is: what is that
    // one's to decide (a level, a grant, a role, a plugin agreed to, an approval) is not theirs by asking, nor their "yes".
    bool joined = false;
    // The session asks on `actor`'s behalf, for another who acts (a plugin): it names nobody else, answers no
    // question, does nothing of the session's own that changes something (`undo`, `approve`, …) nor what is a person's
    // alone, and nothing above `acting.most`. `acting.by` empty: the session is its actor's own.
    Acting acting;
    // The role of whoever a request names, where that is not the session's own (`role` is its). None: `role` stands.
    std::function<std::shared_ptr<const Role>(const openas::Actor& actor)> role_of;
};

// What `find` found: an operation (its example, or its `describe`), a task (its steps), or a term of a subject's
// content (its request). `score`: whole numbers, the same on every machine.
struct Found {
    std::string              kind, subject, name, text;
    std::vector<std::string> requests;
    std::uint64_t            score = 0;
};
// What answers an intent — a few words, or a sentence — across the subjects, the best first; of equals, as the
// subjects list them. Words are matched as written (lowercase, without endings): no model, nothing learnt, the
// same answer everywhere. A word in a name weighs most, then in what it says, then in its parameters and
// keywords; a word few things have weighs more than one many have; what has more of the words wanted comes first.
[[nodiscard]] std::vector<Found> find(std::span<Subject* const> subjects, std::string_view query, std::size_t limit = 5);
// One thing to rank that is not a subject's (a tool server's listing): its name and what it says as `found`
// has them, `more` the rest (parameters, keywords).
struct Candidate {
    Found       found;
    std::string more;
};
// The same ranking over candidates given as they are: the same words, weights and order as `find`'s.
[[nodiscard]] std::vector<Found> rank(std::vector<Candidate> candidates, std::string_view query, std::size_t limit = 5);

// Whether a request is a session's own (`subjects`, `tree`, `undo`, …) and no subject's operation: what a host that speaks
// a protocol of its own beside this one gives its sessions.
[[nodiscard]] bool session_request(std::string_view op) noexcept;

// One connection's conversation with a process's subjects.
class SubjectSession final : public Session {
public:
    SubjectSession(std::vector<Subject*> subjects, SessionOptions options = {});
    void request(std::string_view line, const Reply& reply) override;
    // A request its sender signed (meng.agent.remote, MK4): the same, each fact it makes keeping `seal` — the
    // signature the authority checked, a JSON object — so an audit verifies who asked from the book alone.
    void request(std::string_view line, std::string_view seal, const Reply& reply);
    // What the program asks so as to show it: the same, but a reading that fails is nobody's doing — no fact, no act.
    // What is no reading is on record as ever.
    void look(std::string_view line, const Reply& reply);
    void poll() override;

private:
    void dispatch(std::string_view line, const Reply& reply);
    // The act the request under way makes (meng.agent:acts), shared with what it writes through requests of the
    // kernel's own and with what ends it later.
    struct Doing {
        std::shared_ptr<Acts>   book;
        std::shared_ptr<Presence> presence;  // whoever acts is here
        std::function<double()> clock;
        Act                     act;
        bool                    begun = false;
        bool                    worth = false;  // it names a place or does something: an act also when it is done
        bool                    fixed = false;  // its kind is the request's, whatever it changes (a point, an undo)
        bool                    made = false;   // … else its kind has been read off its first change
        bool                    placed = false;  // its places are known: what it sends may name whole files
        bool                    none = false;   // it is no act after all, done or refused
        [[nodiscard]] double now() const;
        void begin();
        void aim(std::string_view subject, std::string_view at);
        // What kind a change makes it: its own kind, `type` where a text is written.
        void changed(Subject* subject, std::string_view address, std::string_view property, std::string_view kind);
        // What a write changed, with the request that takes it back and the batch it was published as (0: none yet).
        void took(Subject& subject, const Answer::Noted& noted, std::uint64_t batch);
        void end(std::string_view code, std::string_view text);
    };
    // The act `request` is, begun where the request alone says enough; none: it is none, or nobody is told.
    [[nodiscard]] std::shared_ptr<Doing> act_of(const Request& request, std::string_view line) const;
    // A subject's operation found: where it reaches and whether it only reads.
    void aim_operation(Subject& subject, bool reads, const Request& request) const;
    // The place a request of a subject's names in it ("": none).
    [[nodiscard]] static std::string address_of(Subject& subject, const Request& request);
    // The subjects held, then those carried that no subject held is named as.
    [[nodiscard]] std::vector<Subject*> reachable() const;
    // The command that reaches a carried subject's operation; empty for a subject held.
    [[nodiscard]] std::string through(const Subject& subject, std::string_view operation) const;
    // `changes` and `undo`, the kernel's requests on the book of changes.
    void changes_request(const Request& request, Answer& answer);
    // `annotate`, `annotations`, `resolve`, and the review requests (subject_reviews.cpp).
    void annotations_request(const Request& request, Answer& answer);
    void review_request(const Request& request, Answer& answer);
    // What the review marks hold, said again to the claims after a mark changed.
    void hold_marks() const {
        if (options_.claims) options_.annotations->hold(*options_.claims);
    }
    // The mark a write names (`mark`), which its batch is recorded on: handed over, and — an agent's — one it took.
    // 0: it names none.
    struct Refused {
        std::string_view code;
        std::string      text, next;
    };
    [[nodiscard]] std::expected<std::uint64_t, Refused> mark_of(const Request& request) const;
    void presence_request(const Request& request, std::string_view line, Answer& answer);
    void acts_request(const Request& request, std::string_view line, Answer& answer);
    // Which of the people this session reads where they are and what they did (D-148): a person, and an agent in
    // development, everyone's; else those who agreed — a yes is about the one it was asked of. `asked` names one
    // of them alone ("": everyone). Empty: answered that it waits for their answer (`theirs` says what of theirs).
    using ReadsPerson = std::function<bool(std::string_view person)>;
    [[nodiscard]] ReadsPerson reads_people(const Request& request, std::string_view line, std::string_view subject, std::string_view asked,
                                           std::string_view theirs, Answer& answer) const;
    // Who asks, or the connection asking in another's name: an actor and its role.
    struct Asker {
        openas::Actor               actor;
        std::shared_ptr<const Role> role;
    };
    // Those whose limits bound what is asked: who asks, then the connection's own where it asks in another's name.
    [[nodiscard]] std::vector<Asker> askers() const;
    // The connection's own actor where it asks in another's name ("": it asks as itself) …
    [[nodiscard]] std::string spoken_through() const;
    // … and where that name could let it do more: not a person's, whom no name raises.
    [[nodiscard]] std::string via() const;
    // Who the record names beside the asker: the one acting for them, else the connection asking in their name.
    [[nodiscard]] std::string on_behalf() const;
    // The approval a request is sent again with: its own, else the one the request it is sent for came with (0: none).
    [[nodiscard]] std::uint64_t approval_of(const Request& request) const;
    // What the access, and each one's level and role, decide of an effect asked by `askers`: the strictest of
    // them. `also`: the grant another of them would run within too (0: none), spent with it.
    struct Verdict {
        meng::agent::control::Access::Decided decided;
        std::uint64_t                         also = 0;
    };
    struct Rules {
        std::shared_ptr<const meng::agent::control::Access>  access;
        std::shared_ptr<const meng::agent::control::Session> session;
        std::shared_ptr<meng::agent::control::Levels>        levels;
        std::shared_ptr<Changes>                             changes;
        std::shared_ptr<Approvals>                           approvals;
    };
    [[nodiscard]] Rules rules() const;
    [[nodiscard]] static Verdict verdict(const Rules& rules, std::span<const Asker> askers, std::string_view subject, std::string_view operation, openas::Effect effect,
                                         bool person, const std::optional<std::string>& place);
    // Moves the asker's pointer to the address a request of a subject's names, where it names one.
    void pointed_by(Subject& subject, const Request& request);
    void undo_request(const Request& request, Answer& answer);
    static void no_dry_run(std::string_view asked, Answer& answer);
    void redo_request(const Request& request, Answer& answer);
    // A change of another's since `batch` at a place it changed: refused, naming who and the way to it. False: none.
    bool refused_for_other(std::uint64_t batch, std::uint64_t since, std::string_view self, std::string_view lost, Answer& answer) const;
    // The requests a change's own way back is (a transaction's: several, in order).
    [[nodiscard]] static std::vector<std::string> requests_of(const std::string& undo);
    // `place`: a node of a world put at a place, turn and size (the facet `world`), written by the requests its
    // placement names, as this participant's, in one transaction.
    void place_request(const Request& request, Answer& answer);
    void claim_request(const Request& request, Answer& answer, bool release);
    void seat_request(const Request& request, Answer& answer);
    void tell_ended();
    [[nodiscard]] double now() const;
    [[nodiscard]] std::string who() const;
    // The place a request held here reaches (its subject by name, the request as sent): what bounds others' records.
    [[nodiscard]] std::optional<std::string> place_of(std::string_view subject, std::string_view line) const;
    // The ways out of a request refused by this session's places: what is at each of them in `subject`.
    [[nodiscard]] std::string ways_to_places(std::string_view subject) const;
    std::vector<Subject*>        subjects_;
    SessionOptions               options_;
    std::shared_ptr<std::string> last_;  // the latest data record of this conversation, as it was sent
    // What the requests sent in order are for: an `undo`'s take a batch of the book back (0: what a transaction held),
    // a `redo`'s do one again.
    struct Sending {
        std::optional<std::uint64_t> takes_back;
        bool                         again = false;
        bool                         whole = false;  // the first refused ends them
    };
    Sending                      sending_;
    std::string                  seal_;               // the request under way's signature, kept with its facts
    bool                         looking_ = false;    // the request under way is the program's own look
    std::shared_ptr<const Asker> through_;            // the connection's own, while it asks in another's name
    std::shared_ptr<Doing>       doing_;              // the act under way, if the request is one
    bool                         inner_ = false;      // sending a request for one under way: part of its act, none of its own
    std::uint64_t                approved_ = 0;       // `approval_of` a request sent for another one that had it
    std::shared_ptr<void>        follows_;            // this session's following of the book of acts
    std::shared_ptr<Pending>     open_;               // the transaction under way, if one
    // The transaction under way where it is the asker's own.
    [[nodiscard]] std::shared_ptr<Pending> mine() const;
    // `undo` and `redo` while it is under way: said, with the two ways out.
    [[nodiscard]] bool refused_inside_transaction(std::string_view asked, Answer& answer) const;
    // `begin`, `commit`, `discard`; `approvals`, `approve`.
    void transaction_request(const Request& request, Answer& answer);
    void end_transaction(Pending& pending, bool discard, Answer& answer) const;
    void approvals_request(const Request& request, Answer& answer);
    // `then` once none of this participant's writes is under way: what acts on them has them all.
    void after_writes(const Request& request, Answer& answer, void (SubjectSession::*then)(const Request&, Answer&));
    // The transaction's changes taken back, in reverse, but where another has written since. `then` is told how many.
    void roll_back(const Pending& pending, std::function<void(std::size_t taken)> then) const;
    // Requests of this session's own, sent as its participant one after another: each once the one before has ended,
    // at once or at the later safe point a subject elsewhere answers at (then the caller may be gone: they go on in a
    // copy of this session). `whole`: the first not done ends them. `then` is told how many were done and the first
    // error, with the session they were sent in.
    struct Sequence;
    using Sent = std::function<void(std::size_t done, const std::string& said, SubjectSession& session)>;
    void in_order(std::vector<std::string> lines, const Sending& how, Sent then) const;
};

// A conversation over lines (a pipe, a file, a terminal): each line of `in` a request, each record of its
// answer a line of `out`. What it answers: whether every request was done, and how many were sent.
//
// `kept` names a file holding the conversation so far: its requests are sent again first, in order, their
// answers not written; then the new ones are answered and added to it. A subject that is a function of what
// it was asked — a game stepped by the agent that plays it, the same requests the same bits — is thus the same
// subject in the next process: the file is the game, and a copy of it is a branch. A subject with a store of its
// own (a lab's directory) needs none. Fails, saying why, when the file cannot be read or written; a request
// is added to it before it is answered, so what the file holds is what the subject was asked.
struct Conversed {
    bool        done = true;  // no answer was an error (those sent again are not counted)
    std::size_t again = 0;    // requests sent again from the file
    std::size_t asked = 0;    // requests of `in`
};
[[nodiscard]] std::expected<Conversed, std::string> converse(Session& session, std::istream& in, std::ostream& out, const std::filesystem::path& kept = {});

}  // namespace meng::agent
