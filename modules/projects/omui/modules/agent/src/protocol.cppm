// openmui.agent:protocol — openmui.tree@0.1 as JSON lines (spec §9, plan §11).
//
// One request per line, answered by envelope records, one per line, the last
// a `result` (openas §5):
//
//   → {"op":"find","q":{"role":"button","name":"Delete*"}}
//   ← {"kind":"data","data":{"nodes":[...]}}
//   ← {"kind":"result","exitCode":0}
//
// A request may carry "re": any JSON value, repeated in each of its records,
// so a client can have several in flight. Operations: describe, snapshot,
// changes, find, act, invoke (an application verb), wait, capture, and —
// when the application allows it — input. An answer's result also says what the
// person did since that participant's last request (`person`, D-472). The protocol is transport-free: the
// endpoint feeds it lines from local IPC; tests and the MCP bridge feed it
// directly. It runs on the thread that owns the runtime.
export module omui.agent:protocol;

import std;
import omui.core;
import omui.view;
import omui.semantic;
import mrender.vector;
import mlibs.image;
import mlibs.error;

export namespace omui::agent {

inline constexpr std::string_view interface_name = "openmui.tree@0.1";

// Why the agent's endpoint, a client or a picture's hash fails (mlibs.error). A capture's failures are the view's
// (ViewFailure); a task's work fails as a verb does (Failure).
enum class AgentError : std::uint8_t { cannot_listen, cannot_connect, bad_picture };
[[nodiscard]] constexpr mlibs::error::Description describe(AgentError error) noexcept {
    using Kind = mlibs::error::Kind;
    switch (error) {
        case AgentError::cannot_listen: return {"omui.agent.cannot-listen", Kind::failed, "the endpoint could not listen", "the address is taken or not allowed: serve on another (`--serve ADDRESS`) or stop what holds it"};
        case AgentError::cannot_connect: return {"omui.agent.cannot-connect", Kind::not_found, "no endpoint answered", "start the application with its endpoint (`omui dev`, or `--serve`), then connect to the address it prints"};
        case AgentError::bad_picture: return {"omui.agent.bad-picture", Kind::invalid_argument, "not a PNG", "send a PNG (its bytes, base64 where the request is JSON)"};
    }
    return {"omui.agent.?", Kind::internal};
}
using AgentFailure = mlibs::error::Error<AgentError>;

// Pixels of a region, as PNG bytes (hosts that render provide it).
using CaptureFn = std::function<std::expected<std::vector<std::uint8_t>, ViewFailure>(Rect window)>;

// The same region as a picture of vectors: SVG with every node's drawing
// marked by its path (data-node), and where pixels stand in for what SVG
// cannot say (an effect, a conic paint), each island and why.
struct VectorIsland {
    std::string why;
    Rect        bounds;
};
struct VectorCapture {
    std::string               svg;
    std::vector<VectorIsland> islands;
};
using CaptureSvgFn = std::function<std::expected<VectorCapture, ViewFailure>(Rect window)>;

// What every rendering host gives as its CaptureSvgFn: the runtime's current
// display list as SVG over `region` (logical pixels), each node named by its
// path, islands drawn at `scale` device pixels per logical one.
[[nodiscard]] std::expected<VectorCapture, ViewFailure> vector_capture(const Runtime& runtime, const mrender::Resources& resources, Rect region,
                                                                       float scale, std::optional<Color> background);

// What a replay (W12) must end as: the semantic tree's hash (its snapshot,
// bounds and all) and the pixels' (decoded RGBA: a PNG's encoding aside).
[[nodiscard]] std::string tree_hash(semantic::Tree& tree);
[[nodiscard]] std::expected<std::string, AgentFailure> pixels_hash(std::span<const std::uint8_t> png);

// One window of the process, as an endpoint tells of the process's windows (`describe`'s `windows`).
struct WindowInfo {
    std::string name;      // the window's name (empty: the first window)
    std::string endpoint;  // the endpoint its agent surface is served at: ask it for that window's tree
    std::string title;
    std::string parent;    // the endpoint of the window it is a child of ("" none)
    bool        focused = false;
};

struct ProtocolOptions {
    std::string app;              // the application id, for `describe`
    // The window this endpoint is of, where the process shows several (`describe`'s `window`: its name, empty for the
    // first), and the process's windows (`describe`'s `windows`): a window's tree is asked of its own endpoint.
    std::string window;
    std::function<std::vector<WindowInfo>()> windows;
    std::string default_actor = "agent:anonymous";  // when a request names none
    double      default_timeout = 5.0;               // seconds, for `wait`
    CaptureFn   capture;
    CaptureSvgFn capture_svg;  // `capture` with format "svg"; none: PNG only
    // The node whose drawing a pixel (logical coordinates) shows, from the
    // renderer's object ids — `drew` (Part 2 §4.1, B); none: the host cannot say.
    std::function<NodeId(Point)> pixel_owner;
    // Requests come over the bus (an endpoint, another process): a person's
    // own action is refused to them whatever actor they name (S-10). False
    // only for the program's own requests through this handler (the C ABI
    // its language bindings call).
    bool        remote = true;
    // Input as a person's devices give it — pointer, wheel, keys, text —
    // delivered by the host a frame at a time (`input`, `take_input`). What
    // it performs is the agent's and decided as its requests are
    // (Runtime::set_input_actor: the person's own actions refused, the cap,
    // the grants, the answers). The hosts offer it unless the application
    // or the person turns it off (AppSpec::agent_input, --no-agent-input);
    // the protocol alone, without a host to deliver it, does not.
    bool        input = false;
    // Only the trusted host supplies a session handle or its narrowing
    // limits. Request JSON (including dev/person fields) cannot create one.
    // With none, the first request opens a session for the Runtime binding.
    std::shared_ptr<const AgentSession> session;
    AgentRestrictions session_limits;
};

// A frame's worth of an agent's input, who gives it (the actions it
// performs are theirs: Runtime::set_input_actor) and from whose devices — its
// own virtual ones, or the system's (D-419).
struct AgentInput {
    std::vector<InputEvent> events;
    Actor                   actor;
    std::shared_ptr<const AgentSession> session;
    InputFrom               from = InputFrom::virtual_devices;
};

class Protocol {
public:
    using Reply = std::function<void(std::string_view line)>;

    Protocol(Runtime& runtime, ProtocolOptions options = {});
    // In the protocol's own source: what it holds (its waits, deliveries, reloads) is destroyed there, not
    // in every source that holds a protocol.
    ~Protocol();

    // Handles one request line; replies now, or (for `wait`) when the
    // condition holds or times out — see `poll`.
    void request(std::string_view line, const Reply& reply);
    // Checks pending waits; call after each frame.
    void poll();
    [[nodiscard]] std::size_t pending() const noexcept { return waits_.size() + deliveries_.size() + reloads_.size(); }
    // Of what is pending, what only frames move on: input queued or unanswered, a reload being sampled.
    [[nodiscard]] std::size_t queued() const noexcept { return deliveries_.size() + reloads_.size(); }
    // When the first of the waits watched is up; none watched, none.
    [[nodiscard]] std::optional<std::chrono::steady_clock::time_point> next_deadline() const noexcept;
    // The session its requests are decided in (opened with the first of them, or the host's own).
    [[nodiscard]] std::shared_ptr<const AgentSession> session() {
        ensure_session();
        return session_;
    }
    // What the result of `actor`'s answer says beside its exit code of what the person did since that participant
    // was last told (D-472): `person`, and `unanswered` — presses on what looks like a control and took nothing. Null:
    // nothing, or it is not for this session to be told (outside development, not before the person said yes; not
    // where they turned it off, the verb `agents.watch`).
    [[nodiscard]] Value told(std::string_view actor);
    // The next frame's events from `input` requests, oldest first: the host
    // takes one batch a frame (an empty batch is a frame with none); none
    // when nothing waits.
    [[nodiscard]] std::optional<AgentInput> take_input();
    // The same over several connections' protocols: one frame of one participant's, participants taking turns
    // (`turn`: whose went last), each one's requests in the order they came.
    [[nodiscard]] static std::optional<AgentInput> take_input(std::span<Protocol* const> protocols, std::string& turn);

private:
    // A wait answered: by what, and — a review — its marks.
    [[nodiscard]] Value waited(bool asked_by, bool holds, bool marked, std::string_view who);
    struct Wait {
        std::optional<semantic::Condition>    condition;       // none: the person alone
        bool                                  person = false;  // or what the person does, whichever comes first
        bool                                  review = false;  // or a review's marks that wait for who asks
        Value                                 re;
        std::chrono::steady_clock::time_point deadline;
        Reply                                 reply;
        Invocation                            call;
    };
    // An `input` request being delivered: its frames' events, what its
    // presses hit, and where the journal stood when it came.
    struct Delivery {
        Value                               re;
        Reply                               reply;
        Actor                               actor;
        std::deque<std::vector<InputEvent>> frames;
        std::size_t                         delivered = 0;
        std::size_t                         journal = 0;
        Value::List                         pressed;
        Invocation                          call;
        InputFrom                           from = InputFrom::virtual_devices;
        std::uint64_t                       order = 0;  // of all requests of this process: a participant's in turn
        std::vector<InputNotice>            told;       // what was refused of it, or taken from it
    };
    // A `reload` sampling the motion it started (W2): the time held, stepped a
    // sample a frame, each picture against the one before, until two in a row
    // are the same or the samples run out.
    struct Reload {
        Value               re;
        Reply               reply;
        Value               answer;   // the reloader's: what it reloaded, the semantic changes
        mlibs::image::Image before;   // the window before the reload
        mlibs::image::Image previous; // the last sample
        Value::List         samples;
        double              every = 1.0 / 30, at = 0;
        int                 left = 12, still = 0;
        bool                held = false;  // the protocol holds the time (the agent did not already)
        std::string         who;           // the participant who asked
    };
    [[nodiscard]] std::optional<AgentInput> take_frame(std::uint64_t order);  // the next frame of that request
    void ensure_session();
    void poll_reloads();
    [[nodiscard]] std::optional<Envelope> denied(const Invocation& call, Effect effect) const;
    // `who`: the participant the answer is to (its result says what the person did); "": no one.
    void send(const Reply& reply, const Envelope& envelope, const Value& re, std::string_view who = {});
    [[nodiscard]] bool person_watched() const;   // the person has not turned the telling off
    [[nodiscard]] bool may_read_person() const;  // and it is this session's to be told: development, or their yes
    Envelope handle(const Value& req, const Value& re, const Reply& reply, bool& deferred);

    Runtime&          runtime_;
    semantic::Tree    tree_;
    ProtocolOptions   options_;
    std::shared_ptr<const AgentSession> session_;
    std::shared_ptr<AgentAccess> session_binding_;
    const AgentAccess* session_access_ = nullptr;
    std::vector<Wait> waits_;
    std::deque<Delivery> deliveries_;
    std::string          turn_;  // whose frame went last
    std::vector<Reload> reloads_;
    bool person_records_ = false;  // the person said yes to reading their input (W12)
};

// The record lines of an envelope, each with "re" when it is not null; `beside`: members the result has as well.
[[nodiscard]] std::vector<std::string> lines(const Envelope& envelope, const Value& re = {}, const Value& beside = {});

}  // namespace omui::agent

namespace omui::agent {

// The person's verb `agents.watch` {on}: whether their agents are told what they do in this window (D-472), kept in
// the runtime's policy (its user layer takes `agents.watch` out of what agents may do). Registered once a runtime.
void offer_watch(Runtime& runtime);

}  // namespace omui::agent
