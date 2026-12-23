// Native call authority shared by independently hosted engines and UI.
// Domain operations/payloads stay with their owner; no transport or UI types.
export module meng.agent.control;

import std;
export import openas;

export namespace meng::agent::control {

// The one language of operation patterns — a policy layer's operations, a grant's, a plugin's activation events:
// "*" every operation, a name itself, "prefix.*" those under a prefix, "*.suffix" those ending so.
[[nodiscard]] bool covers(std::string_view pattern, std::string_view name) noexcept;
// What a list of patterns lets in: an operation a pattern covers and no `!pattern` takes out. Exclusions alone let
// in all else; an empty list lets in none.
[[nodiscard]] bool lets_in(const std::vector<std::string>& patterns, std::string_view operation);

[[nodiscard]] std::optional<openas::Cap> parse_cap(std::string_view text) noexcept;
[[nodiscard]] std::string cap_name(const openas::Cap& cap);
enum class Mode : std::uint8_t { automatic, development, dual_user };
[[nodiscard]] std::optional<Mode> parse_mode(std::string_view text) noexcept;
[[nodiscard]] std::string_view mode_name(Mode mode) noexcept;
[[nodiscard]] Mode mode_for_profile(std::string_view profile) noexcept;

// Whether `place` is held by one of `places` (openas §5.6): equal to it, or under it word by word (`poster/sky`
// holds `poster/sky/sun`, not `poster/skyline`).
[[nodiscard]] bool holds(std::span<const std::string> places, std::string_view place) noexcept;

// A budget (openas §5.8, as a layer's): how many requests of its operations the layer lets run before it refuses
// them — every request (`*`), evaluations (`*.eval`), renders (`preview`, `*.render`).
struct Budget {
    std::vector<std::string> operations{"*"};
    std::uint32_t runs = 0;
    bool operator==(const Budget&) const = default;
};

// Missing values inherit. An empty operations list denies everything; exact names, `prefix.*`, `*.suffix` and `*`
// let operations in, and the same patterns after `!` take them out again (a list of exclusions alone lets in
// everything else). All layers intersect.
struct Restrictions {
    std::optional<openas::Cap> cap;
    std::optional<bool> enabled, input;
    std::optional<Mode> mode;
    std::optional<std::vector<std::string>> operations;
    // Operations a person is asked about first, whatever the cap lets run (a merge into the main line at `propose`):
    // decided `ask`, so a session with a book of approvals queues them and the agent goes on. A grant given for one
    // lets it run.
    std::optional<std::vector<std::string>> asks;
    // The places its requests may reach (openas §5.6): a request, a reading or a change, at none of them — or whose
    // place the system cannot tell — is refused, and so are others' records elsewhere. None: every place.
    std::optional<std::vector<std::string>> places;
    // Its end (openas §5.7): a request decided at or after it is refused.
    std::optional<std::chrono::sys_seconds> until;
    // What it lets run: each budget refuses its operations once it has let `runs` of them run.
    std::vector<Budget> budgets;
};
// A grant as one layer's restrictions — a session opened on an invitation: its operations, its effect as the cap,
// its places, its end and its budget, and nothing else. With the grant given too, what it covers runs unasked
// and what it does not is refused.
[[nodiscard]] Restrictions restrictions_of(const openas::Grant& grant);
struct Policy {
    Mode mode = Mode::dual_user;
    openas::Cap cap;
    bool enabled = true, input = true;
    std::string source = "explicit";
    Restrictions developer, user;
};
[[nodiscard]] Policy policy_for_profile(std::string_view profile, Mode requested = Mode::automatic);

// The four levels of what agents may do (the design 2026-12-20 §13.4, D-344). Each is a preset of the mechanisms
// above and adds no rule of its own; omui.config.ts's `agent` and Meng Studio use the same names.
//   observe  reading alone: structure, properties, previews, history, facts           effects up to read
//   propose  any reversible change in its own branches and stand-ins; a merge into
//            the main line waits for a person's approval                             up to reversible, merges asked
//   edit     reversible changes on the main line; irreversible and external ones
//            asked first                                                              dual-user
//   open     every declared capability; asking first is the agent's judgement
//            (D-155, D-345)                                                           development
enum class Level : std::uint8_t { observe, propose, edit, open };
[[nodiscard]] std::optional<Level> parse_level(std::string_view text) noexcept;
[[nodiscard]] std::string_view level_name(Level level) noexcept;
// The operations that merge into the main line when a project names none: any history's merge.
inline constexpr std::string_view default_merges = "*.history.merge";
// A level as one layer's restrictions (a session's, an agent's): it narrows what is above it and never widens it.
[[nodiscard]] Restrictions restrictions_of(Level level, std::span<const std::string> merges);
// A level as a host's policy: its mode, with the restrictions above as the user's layer.
[[nodiscard]] Policy policy_of(Level level, std::span<const std::string> merges);

// Trust earned by a record (the world plan §6, D-392's safety; optional, off unless a person turns it on). On, an
// agent's level in a subject is no longer the one set for it but one it earns there, between `floor` and that level —
// the ceiling stays the person's: each change of its that a person looked at and kept counts one, `promote` of them a
// level; each change of its taken back costs `undone`; each request of its a person refused costs a whole level.
struct Trust {
    bool on = false;
    Level floor = Level::propose;
    std::uint32_t promote = 20;
    std::uint32_t undone = 3;
};
// An agent's record in a subject: its changes a person looked at and kept, its changes taken back, its requests a
// person refused.
struct Record {
    std::uint64_t kept = 0, undone = 0, refused = 0;
};
// The level a record earns: the floor and a level for each `promote` its score reaches (kept, less `undone` for each
// taken back, less `promote` for each refused), at most `ceiling`; off, the ceiling itself. A ceiling under the floor
// is the ceiling.
[[nodiscard]] Level earned(const Trust& trust, Level ceiling, const Record& record) noexcept;

// `policy@1`, this package's kind: a project's or a person's levels — one for every agent, one for an agent named
// as openas writes an actor —, the operations that merge into the main line, and trust when it is on.
//     {"$format":"policy@1","policy":{"level":"edit","agents":{"agent:helper":"observe"},"merges":["*.history.merge"],
//                                      "trust":{"floor":"propose","promote":20,"undone":3}}}
struct Levels {
    Level level = Level::edit;
    std::map<std::string, Level, std::less<>> agents;
    std::vector<std::string> merges{std::string(default_merges)};
    Trust trust;
    // An actor's level: its own entry (by kind and name; a delegate by itself), else the one for every agent.
    [[nodiscard]] Level of(const openas::Actor& actor) const;
};
// Levels from their snapshot. Error: what is wrong, at its JSON pointer, with the words allowed.
[[nodiscard]] std::expected<Levels, std::string> read_levels(std::string_view snapshot);
// Their snapshot: the same levels, the same bytes.
[[nodiscard]] std::string write_levels(const Levels& levels);

// Borrowed operation filter for snapshots and serialization adapters. It
// performs no copies; effect ceilings and grants are evaluated by Access.
struct OperationPolicy {
    bool enabled = true, input = true, session_valid = true;
    std::span<const Restrictions> layers;
    [[nodiscard]] bool allows(std::string_view operation) const;
};
struct PolicyState {
    Mode mode = Mode::dual_user;
    openas::Cap cap;
    bool enabled = true, input = true;
    bool development_grant = false;
    bool session_valid = true;
    std::string source;
    std::array<Restrictions, 3> layers; // developer, user, session
    [[nodiscard]] bool allows(std::string_view operation) const;
    // Whether a layer asks a person first about the operation (Restrictions::asks), and which ("" none).
    [[nodiscard]] std::string_view asks(std::string_view operation) const;
    // Whether a layer names places (Restrictions::places), and whether every one that does holds `place` (none:
    // the system cannot tell, held by none).
    [[nodiscard]] bool bounded() const noexcept;
    [[nodiscard]] bool reaches(std::optional<std::string_view> place) const;
    // The places of the layers that name them, each once: where a request bounded by them may go.
    [[nodiscard]] std::vector<std::string> places() const;
};

class Session {
public:
    [[nodiscard]] openas::Actor attribute(const openas::Actor& requested) const;
    [[nodiscard]] std::string owner() const;
    // Metadata only: authority is rechecked against the issuer and epoch
    // by Access::decide. This flag cannot establish a live grant.
    [[nodiscard]] bool created_for_development() const noexcept { return development_; }
private:
    friend class Access;
    Session(std::weak_ptr<const void> issuer, std::uint64_t epoch, bool development,
            openas::Actor owner, Restrictions restrictions);
    std::weak_ptr<const void> issuer_;
    std::uint64_t epoch_ = 0;
    bool development_ = false;
    openas::Actor owner_;
    Restrictions restrictions_;
    mutable std::atomic<bool> active_{true};
    // What its budgets have let run, a count a budget; kept under its access's lock.
    mutable std::vector<std::uint32_t> spent_;
};

// A grant as it is given: its number (given in order from 1, never used again) and how many requests it has let
// run — or, an approval, how many questions it has answered (openas §5.8).
struct Given {
    openas::Grant grant;
    std::uint64_t number = 0;
    std::uint32_t ran = 0;
};

// Cold control path; thread-safe policy/session operations. No global access
// object and no per-frame/pixel/sample work. The host binds an instance.
class Access {
public:
    explicit Access(Policy policy = {});
    void set_cap(openas::Cap cap);
    [[nodiscard]] openas::Cap cap() const;
    void set_policy(Policy policy);
    [[nodiscard]] Policy policy() const;
    [[nodiscard]] PolicyState effective(const Session* session = nullptr) const;
    // Only trusted native hosts create sessions, never request payloads.
    [[nodiscard]] std::shared_ptr<const Session> open_session(Restrictions restrictions = {});
    [[nodiscard]] bool owns(const Session& session) const;
    bool revoke_session(const Session& session);
    // A grant given (by a present person, openas §5.4): its number.
    std::uint64_t give(openas::Grant grant);
    std::size_t revoke(const openas::Actor& actor);
    // One grant taken back, by its number: whether it was there.
    bool revoke(std::uint64_t number);
    void revoke_all();
    [[nodiscard]] std::vector<openas::Grant> grants() const;
    // The grants with their numbers and use.
    [[nodiscard]] std::vector<Given> given() const;
    // The clock grants' and layers' ends are read on (openas §5.7); the system's by default.
    void set_clock(std::function<std::chrono::sys_seconds()> clock);
    // That clock's time now: what an end given elsewhere (an invitation's) is read against.
    [[nodiscard]] std::chrono::sys_seconds now() const;
    // Evaluates a remote request; its actor is never observed as present.
    // Supply the transport/domain operation when different from name. An
    // empty operation falls back to name, never bypassing the restrictions.
    // `place`: the place the request reaches (openas §5.6), as its subject tells it; none: it cannot tell.
    [[nodiscard]] openas::Decision decide(std::string_view name, openas::Effect effect, bool person,
        const openas::Actor& actor, const Session* session = nullptr, std::string_view operation = {},
        std::optional<std::string_view> place = std::nullopt) const;
    // The same decision with its basis: what let it run, made it ask or refused it — the layer that left the
    // operation out, or its places, end or budget; the grant that covers it; or the cap and the mode. What the
    // book of facts keeps (D-346).
    struct Decided {
        openas::Decision decision = openas::Decision::refuse;
        std::string basis;
        std::uint64_t grant = 0;  // the grant it runs within, or the approval that answers it (its number); 0 none
    };
    [[nodiscard]] Decided decide_with_basis(std::string_view name, openas::Effect effect, bool person,
        const openas::Actor& actor, const Session* session = nullptr, std::string_view operation = {},
        std::optional<std::string_view> place = std::nullopt) const;
    // The approval by which `answering` answers, in the person's stead, the question a request of `asking` asked
    // (openas §5.9) — of `name`, its effect, at its place — under the system's cap; its basis names the approval.
    // None: no approval does (not within one, the person's own verb, above the cap, or the asker's own).
    [[nodiscard]] std::optional<Decided> approval_for(std::string_view name, openas::Effect effect, const openas::Actor& asking,
        const openas::Actor& answering, std::optional<std::string_view> place = std::nullopt) const;
    // A request let through to its subject, counted: against the grant it ran within and every budget of its
    // layers that covers `operation`. The use of grants and budgets is the access's bookkeeping, not its policy.
    void spend(std::string_view operation, const Decided& decided, const Session* session = nullptr) const;
    // An approval's answer, counted against it (openas §5.8).
    void spend(const Decided& answered) const;
private:
    [[nodiscard]] PolicyState effective_locked(const Session* session) const;
    [[nodiscard]] std::chrono::sys_seconds now_locked() const;
    mutable std::mutex mutex_;
    Policy policy_;
    mutable std::vector<Given> grants_;
    std::uint64_t grant_next_ = 0;
    std::shared_ptr<const void> identity_;
    std::uint64_t grant_epoch_ = 0, session_next_ = 0;
    // What the developer's and the user's budgets have let run (reset with the policy).
    mutable std::array<std::vector<std::uint32_t>, 2> spent_;
    std::function<std::chrono::sys_seconds()> clock_;
};

// Authority metadata only. Payloads, revisions, results and undo belong to
// the domain. Remote status and sessions are set by the trusted host.
struct Invocation {
    std::string answer;
    openas::Actor actor{openas::Kind::person, "user", {}};
    bool remote = false;
    bool dry_run = false;
    std::shared_ptr<const Access> access;
    std::shared_ptr<const Session> session;
    std::string operation;
};

// Adapters can retain their native Invocation/Actor representation while
// sharing binding and inheritance. Call supplies the fields above; its access
// supplies effective(), and its session supplies attribute().
template<class Call>
[[nodiscard]] const Call& bind_invocation(const Call& given, Call& copy,
    const decltype(Call::access)& access, std::type_identity_t<const Call*> parent = nullptr, std::string_view operation = {}) {
    const bool inherit = parent && parent->remote && !given.remote;
    const bool bind = access && given.access != access;
    const auto& source = inherit ? *parent : given;
    const auto* policy = access ? access.get() : source.access.get();
    const bool delegate = source.remote && source.session && policy &&
        policy->effective(source.session.get()).development_grant;
    const bool identify = source.remote && source.operation.empty() && !operation.empty();
    constexpr bool has_preview = requires(Call value) { value.dry_run = true; };
    const bool simulate = [&] {
        if constexpr(has_preview) return parent && parent->dry_run && !given.dry_run;
        else return false;
    }();
    if (!inherit && !bind && !delegate && !identify && !simulate) return given;
    copy = given;
    if constexpr(has_preview) if (simulate) copy.dry_run = true;
    if (inherit) {
        copy.actor = parent->actor;
        copy.remote = true;
        copy.access = parent->access;
        copy.session = parent->session;
        copy.operation = parent->operation;
    }
    if (access) copy.access = access;
    if (identify) copy.operation = std::string(operation);
    if (delegate) copy.actor = copy.session->attribute(copy.actor);
    return copy;
}

template<class Call> class Scope;
// Instance-owned and single-threaded. Deferred/worker tasks copy the call
// by value, enter a scope on their destination, then recheck live authority.
template<class Call> class Context {
public:
    [[nodiscard]] const Call* current() const noexcept { return calls_.empty() ? nullptr : calls_.back(); }
private:
    friend class Scope<Call>;
    std::vector<const Call*> calls_;
};
template<class Call> class Scope {
public:
    Scope(Context<Call>& context, const Call& call) : context_(context) { context_.calls_.push_back(&call); }
    ~Scope() { context_.calls_.pop_back(); }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
private:
    Context<Call>& context_;
};
using InvocationContext = Context<Invocation>;
using InvocationScope = Scope<Invocation>;

struct Operation {
    std::string_view name;
    openas::Effect effect = openas::Effect::read;
    bool person = false;
};
// An operation's catalog entry (convergence plan §10.3): a product's
// `<product>.ops.xdef.ts`, generated into its code by `ops-gen`, from
// which its CLI, MCP and openas bindings and its reference are made.
struct Parameter {
    std::string_view name, type, doc;  // type: bool integer number seconds string json, or a named kind ("playback")
    bool optional = false;
    // A closed set: the words it takes, a space between ("png svg"); empty, any value of its type. A word outside
    // it is refused before the subject is asked, with the set and the word meant.
    std::string_view values;
};
enum class Cost : std::uint8_t { instant, frame, bounded, heavy };
// A request that leads on from an answer, and why it does: a way out of an error, what to do after a change.
struct Way {
    std::string_view why;
    std::string_view request;  // a JSON object, as it is sent
};
struct CatalogEntry {
    Operation operation;
    std::string_view summary;
    std::span<const Parameter> parameters;
    std::string_view result;      // a type as parameters' (empty: nothing)
    Cost cost = Cost::instant;    // instant: no work; frame: a frame's; bounded: bounded by its inputs; heavy: may take long
    std::string_view undo;        // how its effect is undone (empty for a read)
    bool cancellable = false;     // it can be cancelled while it runs
    bool undoable = false;        // the host's history takes it back (undo, redo)
    bool delegated = false;       // its effect is what it runs (an action, a verb), decided there; `operation.effect` is the most
    // Requests of it as they are sent (a JSON object a line), the plainest first: what `describe` shows with
    // the operation, and what a refused or malformed request is answered with (D-186).
    std::span<const std::string_view> examples;
    // Words an intent may use for it that its summary does not ("fire" for a heat), a space between: `find` reads them.
    std::string_view keywords;
    // What to send next when it is done — the reading that shows what a change did: the session gives these with
    // the result (`next`, as an error gives its ways out), so an agent checks its work without knowing the catalog.
    std::span<const Way> next;
    // It holds a terminal or a window while it runs (a development session, a server): a person's command line runs
    // it; an agent's entries list it not, and a session that is not a command line refuses it, with the command to type.
    bool terminal = false;
    // Where it writes is not in its parameters: its subject tells every place (`Design::places_of`), for claims.
    bool places = false;
};
// A task to begin with: what it gets done, and the requests that do it, in order, each as it is sent; `doc`, when
// to do it and how to tell it worked — the practice a skill states, attached to the steps that carry it out.
struct Task {
    std::string_view name;     // "burn-a-plank"
    std::string_view summary;
    std::span<const std::string_view> steps;
    std::string_view doc;
};
// What must hold of a kind of request, and why (D-324): the operations it applies to, the checker that holds it
// (`lint <rule>`, or an operation that checks — `<product>/<operation>`, or the operation's own name when it is
// the subject's), and a request it refuses and one it takes, each as it is sent, when its checker is an operation.
// A practice no checker holds is not a rule: it is a task's `doc` or an operation's summary.
struct Rule {
    std::string_view name;     // "closed-set-words"
    std::string_view summary;
    std::string_view why;
    std::span<const std::string_view> applies;
    std::string_view check;
    std::string_view bad, good;
};
// What a catalog tells an agent that knows nothing of its subject (D-186): what the subject is, in a line, the
// tasks to begin with and the rules that hold. A catalog's data, as its operations are (`<product>.ops.xdef.ts`).
struct Guide {
    std::string_view about;
    std::span<const Task> tasks;
    std::span<const Rule> rules;
};
// Cold synchronous admission. Bind authority before authorization callbacks;
// keep this scope alive through domain execution and dependent output.
class OperationScope {
public:
    OperationScope(InvocationContext&, std::shared_ptr<const Access>, const Invocation&, Operation);
    OperationScope(const OperationScope&) = delete;
    OperationScope& operator=(const OperationScope&) = delete;
    [[nodiscard]] openas::Decision decision() const noexcept { return decision_; }
    [[nodiscard]] bool dry_run() const noexcept { return call_.dry_run; }
    [[nodiscard]] bool execute() const noexcept { return decision_==openas::Decision::run && !dry_run(); }
    [[nodiscard]] const Invocation& invocation() const & noexcept { return call_; }
    const Invocation& invocation() const && = delete;
private:
    Invocation call_;
    InvocationScope scope_;
    openas::Decision decision_ = openas::Decision::refuse;
};

} // namespace meng::agent::control
