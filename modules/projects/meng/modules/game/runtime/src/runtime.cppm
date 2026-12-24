// meng.runtime — a game running on its own (D-162).
//
// A game is the engine's: its state, its fixed steps, its rules. It runs
// without omui — a server, a thousand playtests, CI — and is a subject of the
// agent kernel (meng.agent) from its own data: its state is explicit and
// hashed, what a player is shown is a projection the game writes, an agent
// plays through the same actions a person does, held to a tier (how soon
// after what it saw, how often), and time is the game's steps: stepped,
// sought, branched ahead without touching what is played. A game offers
// seats — a player's slot and a character's alike — that participants take
// through the kernel's `sit`, at the game's pace (live, lockstep, turns).
//
//   struct Play {                                   // what a game gives (Playable)
//       using State = …; using Input = …;           // mlibs.simulation's Model
//       static void step(State&, const Input&);
//       static constexpr std::int32_t steps_per_second = 120;
//       static std::uint64_t checksum(const State&);           // the same play, the same number
//       static std::string   observe(const State&, bool full); // what a player is shown, as JSON
//       static void          play(Input&, const meng::Actions&);  // an agent player's actions into a step's input
//       static bool          over(const State&);
//       // optional (D-186) — what its controls mean, and tasks to begin with, in the game's own words:
//       static constexpr std::string_view about = "Catch the mark five times; walking is all there is";
//       static constexpr std::array<Control, 2> controls{{{"left", "walk left", .axis = 0, .toward = -1}, {"jump", "leave the ground", .button = 0}}};
//       static constexpr std::array<Move, 1>    jump_once{{{.hold = {"jump"}, .steps = 30}}};
//       static constexpr std::array<Task, 1>    tasks{{{"jump-once", "Jump and land", jump_once}}};
//   };
//   meng::runtime::Runtime<Play> game(initial);
//   meng::agent::Endpoint endpoint({.name = "breakout", .session = [&] {
//       return std::make_unique<meng::agent::SubjectSession>(std::vector<meng::agent::Subject*>{&game}); }});
//   → {"op":"world.observe"}  → {"op":"world.act","seen":120,"buttons":[0],"axis":[1]}  → {"op":"world.step","steps":12}
//   → {"op":"world.branch","steps":240,"axis":[-1]}     what would be, the game untouched
export module meng.runtime;

import std;
import openas;
import meng.agent.control;
import meng.agent;
import mlibs.json;
import mlibs.simulation;
import meng.input;
export import :catalog;  // the game's operations (world.ops.xdef.ts, ops-gen)

export namespace meng::runtime {

template <class G>
concept Playable = mlibs::simulation::Model<G> &&
                   requires(const typename G::State& state, typename G::Input& input, const meng::Actions& actions, bool full) {
                       { G::steps_per_second } -> std::convertible_to<std::int32_t>;
                       { G::checksum(state) } -> std::convertible_to<std::uint64_t>;
                       { G::observe(state, full) } -> std::convertible_to<std::string>;
                       { G::play(input, actions) };
                       { G::over(state) } -> std::convertible_to<bool>;
                   };

// What a control means (D-186): a button, an axis pushed one way, or the pointer, by the name a player knows it
// by. Without it a request's `buttons: [0]` is a number an agent has to try to learn; with it `world.state` lists
// the controls, each with the `world.act` that holds it, and `find` answers "jump".
struct Control {
    std::string_view name;      // "jump", "left": lower-case words joined by hyphens
    std::string_view summary;   // what it does in the game
    int              button = -1;      // a button's index (0 … 31) …
    int              axis = -1;        // … or an axis (0 … 3)
    int              toward = 0;       //     pushed this way (−1 or 1)
    bool             pointer = false;  // … or the pointer: a place in the game's area
};
// One move of a task: controls held, by name (none: let go of everything), for so many steps.
struct Move {
    std::array<std::string_view, 4> hold{};
    std::int32_t                    steps = 1;
    std::array<double, 2>           pointer{0.5, 0.5};  // where the pointer is, when a pointer control is held
};
// A task to begin with, said by the game: what it gets done, and the moves that do it. The runtime writes each
// move as the requests that play it (`world.act`, `world.step`) and ends with `world.observe`; it is listed by
// `describe` before the runtime's own tasks, found by intent, and run as written by the contract suite.
struct Task {
    std::string_view      name;     // "catch-the-mark"
    std::string_view      summary;
    std::span<const Move> moves;
};

// What the game is, in its own words: what the player is for, how it is scored, how it ends — the rules a player
// is told before playing (`static constexpr std::string_view about`). `describe` says it before what the runtime is.
template <class G>
concept SaysAbout = requires {
    { G::about } -> std::convertible_to<std::string_view>;
};
template <class G>
concept SaysControls = requires {
    { G::controls } -> std::convertible_to<std::span<const Control>>;
};
template <class G>
concept SaysTasks = SaysControls<G> && requires {
    { G::tasks } -> std::convertible_to<std::span<const Task>>;
};

// Whether what a game says of itself holds together: each control is one thing with a name of its own, and
// each move holds controls the game has. Checked when the game is compiled (Runtime's static_assert).
[[nodiscard]] constexpr bool told_well(std::span<const Control> controls, std::span<const Task> tasks) noexcept {
    const auto named = [](std::string_view name) {
        if (name.empty() || name.front() == '-' || name.back() == '-') return false;
        for (const char letter : name)
            if (!(letter >= 'a' && letter <= 'z') && !(letter >= '0' && letter <= '9') && letter != '-') return false;
        return true;
    };
    for (std::size_t index = 0; index < controls.size(); ++index) {
        const Control& control = controls[index];
        if (!named(control.name) || control.summary.empty()) return false;
        const int kinds = (control.button >= 0 ? 1 : 0) + (control.axis >= 0 ? 1 : 0) + (control.pointer ? 1 : 0);
        if (kinds != 1 || control.button > 31 || control.axis > 3) return false;
        if (control.axis >= 0 && control.toward != -1 && control.toward != 1) return false;
        for (std::size_t other = 0; other < index; ++other)
            if (controls[other].name == control.name) return false;
    }
    for (std::size_t index = 0; index < tasks.size(); ++index) {
        const Task& task = tasks[index];
        if (!named(task.name) || task.summary.empty() || task.moves.empty()) return false;
        for (std::size_t other = 0; other < index; ++other)
            if (tasks[other].name == task.name) return false;
        for (const Move& move : task.moves) {
            if (move.steps < 1) return false;
            for (const std::string_view held : move.hold) {
                if (held.empty()) continue;
                bool known = false;
                for (const Control& control : controls) known = known || control.name == held;
                if (!known) return false;
            }
        }
    }
    return true;
}

// The members of a `world.act` that holds these controls: `"buttons":[0],"axis":[0,1]` (nothing held: empty).
[[nodiscard]] inline std::string held_as_written(std::span<const Control> controls, std::span<const std::string_view> hold, std::array<double, 2> pointer) {
    std::string buttons;
    std::array<int, 4> axes{};
    int highest = -1;
    bool pointed = false;
    for (const std::string_view held : hold)
        for (const Control& control : controls) {
            if (held.empty() || control.name != held) continue;
            if (control.button >= 0) buttons += std::format("{}{}", buttons.empty() ? "" : ",", control.button);
            if (control.axis >= 0) axes[static_cast<std::size_t>(control.axis)] = control.toward, highest = std::max(highest, control.axis);
            pointed = pointed || control.pointer;
        }
    std::string out;
    const auto member = [&](std::string text) { out += std::format("{}{}", out.empty() ? "" : ",", text); };
    if (!buttons.empty()) member(std::format("\"buttons\":[{}]", buttons));
    if (highest >= 0) {
        std::string values;
        for (int index = 0; index <= highest; ++index) values += std::format("{}{}", index ? "," : "", axes[static_cast<std::size_t>(index)]);
        member(std::format("\"axis\":[{}]", values));
    }
    if (pointed) member(std::format("\"pointer\":[{},{}]", pointer[0], pointer[1]));
    return out;
}

// A seat a game offers (D-395; the world plan §4.2): its place (`at`, a word: "player", "guard"), what its sitter
// sees (`player`: what a person is shown, by its tier; `senses`: what the one it drives perceives, G::sense), its
// tier, and who may sit (actor patterns: `*`, `agent:*`, `person:*`, or one actor). A participant sits through the
// kernel's `sit` and acts from the seat; a non-player character and a player are seated the same way. A game that
// says none offers one seat, `player`, open to anyone, on the runtime's tier.
struct SeatSpec {
    std::string_view at;
    std::string_view view = "player";
    meng::PlayTier tier{.name = "human", .reaction_steps = 12, .actions_per_second = 10, .full_view = false};
    std::array<std::string_view, 4> who{"*"};
};
// A game that plays seats by their index: each seat's actions into a step's input. It says its seats as data
// (SaysSeats), or the one who runs it does (`Options::seats`: a document's, known when it is read).
template <class G>
concept PlaysSeats = requires(typename G::Input& input, const meng::Actions& actions) { G::play(input, std::size_t{}, actions); };
template <class G>
concept SaysSeats = PlaysSeats<G> && requires {
    { G::seats } -> std::convertible_to<std::span<const SeatSpec>>;
};
// What the one behind a seat perceives (the view `senses`), as JSON.
template <class G>
concept Senses = requires(const typename G::State& state) {
    { G::sense(state, std::size_t{}) } -> std::convertible_to<std::string>;
};

// Who steps the game: its owner's loop (a host's clock, a server's), or the
// agent that plays it (nothing moves between its requests: a playtest, a test).
enum class Stepping : std::uint8_t { owner, agent };

// Who plays the first seat: the agent's lane gives each step its actions, or
// the step's input is played as its owner gives it — a person at a window, a
// recording played again, an owner that lets an agent in through `lane()` by
// its own rules.
enum class Seat : std::uint8_t { agent, owner };

struct Options {
    meng::PlayTier tier{.name = "human", .reaction_steps = 12, .actions_per_second = 10, .full_view = false};
    Stepping          stepping = Stepping::agent;
    Seat              seat = Seat::agent;
    std::int64_t      keep = 3600;        // steps of history kept, to seek within
    std::int64_t      most_steps = 3600;  // the most one request steps or branches ahead
    // Whether the game waits for its seated participants: `live` never; `lockstep` until every occupied seat has
    // acted for the step (tests, evaluations, training); `turns` for the seat whose turn it is.
    meng::agent::Pace pace = meng::agent::Pace::live;
    // The seats of a game that plays seats by index but says none itself (a document's): their words outlive
    // the runtime.
    std::vector<SeatSpec> seats;
    // Keep every step's input since the first: what plays this game again anywhere, bit for bit
    // (`recorded()`). Off: only the `keep` steps a seek needs.
    bool              record = false;
};

template <Playable G>
class Runtime final : public meng::agent::Subject {
public:
    using State = typename G::State;
    using Input = typename G::Input;

    explicit Runtime(const State& initial, Options options = {})
        : options_(std::move(options)), timeline_(initial, options_.keep), gate_(options_.pace) {
        if constexpr (SaysSeats<G>) {
            for (const SeatSpec& spec : G::seats) seats_.push_back({spec, meng::AgentLane(spec.tier, G::steps_per_second), {}});
        } else if constexpr (PlaysSeats<G>) {
            for (const SeatSpec& spec : options_.seats) seats_.push_back({spec, meng::AgentLane(spec.tier, G::steps_per_second), {}});
        }
        if (seats_.empty())
            seats_.push_back({SeatSpec{.at = "player", .view = "player", .tier = options_.tier}, meng::AgentLane(options_.tier, G::steps_per_second), {}});
        if (options_.record) first_.emplace(initial);
    }

    // One step: the owner's input for it; where the agents have the seats, each seat's actions of this step put in.
    void step(Input input = {}) {
        const std::int64_t at = timeline_.frame();
        if (options_.seat == Seat::agent) play_seats(input, seats_, at);
        if (options_.record) {
            recorded_.resize(static_cast<std::size_t>(at));  // a step after a seek back: what followed is another branch's
            recorded_.push_back(input);
        }
        timeline_.step(input);
        gate_.stepped(static_cast<std::uint64_t>(at));
        if (stepped_) stepped_(timeline_.state());
    }
    // Whether the pace lets the game take its next step (an owner's loop asks before `step`): live always; lockstep
    // when every occupied seat has acted for it; turns when the seat whose turn it is has.
    [[nodiscard]] bool ready() const { return gate_.ready(static_cast<std::uint64_t>(timeline_.frame())); }
    [[nodiscard]] meng::agent::Pace pace() const noexcept { return gate_.pace(); }
    void set_pace(meng::agent::Pace pace) noexcept { gate_.set_pace(pace); }
    // Every seat's actions by the step they take effect at, who gave each, in the order they came.
    [[nodiscard]] const meng::agent::Inputs& inputs() const noexcept { return inputs_; }
    // Who is told what the game's time did: after each step, and after it went back to a frame (a seek, its
    // owner's or a request's). What keeps something beside the game that follows its time — a world's record
    // of causes — is told here; the game knows nothing of it. A step run ahead on a copy (world.branch) tells no one.
    void tell(std::function<void(const State&)> stepped, std::function<void(const State&)> rewound) {
        stepped_ = std::move(stepped), rewound_ = std::move(rewound);
    }
    [[nodiscard]] const State& state() const noexcept { return timeline_.state(); }
    [[nodiscard]] std::int64_t frame() const noexcept { return timeline_.frame(); }
    [[nodiscard]] bool over() const { return G::over(timeline_.state()); }
    // The first seat's tier (the one seat of a game that says none).
    [[nodiscard]] const meng::PlayTier& tier() const noexcept { return seats_.front().lane.tier(); }

    // ── the owner's own way in (a host's loop, a game's rules for rewinding) ──
    // The history: its frames kept (`earliest()` … `latest()`), each step's input while kept.
    [[nodiscard]] const mlibs::simulation::Timeline<G>& timeline() const noexcept { return timeline_; }
    // Back to a frame kept (false, and nothing changes, outside it). What was played after it stays reachable
    // until `branch()` or the next step.
    bool seek(std::int64_t frame) {
        if (!timeline_.seek(frame)) return false;
        if (rewound_) rewound_(timeline_.state());
        return true;
    }
    // From here on is a new branch: what was played after this frame is forgotten.
    void branch() noexcept {
        timeline_.branch();
        if (options_.record) recorded_.resize(static_cast<std::size_t>(timeline_.frame()));
    }
    // The first seat's lane: an owner that seats the agent by its own rules submits and takes here.
    [[nodiscard]] meng::AgentLane& lane() noexcept { return seats_.front().lane; }
    // Every step's input since the first, on this branch (with `Options::record`): played on a game begun
    // from the same state with `Seat::owner`, the same bits.
    [[nodiscard]] std::span<const Input> recorded() const noexcept { return recorded_; }

    // ── the game as a subject ─────────────────────────────────────────────
    [[nodiscard]] std::string_view name() const noexcept override { return "world"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "meng.world@0.1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override {
        return {.observation = true, .control = true, .time = true, .causes = false, .preview = true, .history = false};
    }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return catalog; }
    [[nodiscard]] std::string_view listing() const noexcept override { return meng::runtime::listing; }
    // What a game hosted here is, and the tasks to begin with: the game's own first (G::tasks, each move
    // written as the requests that play it), then the runtime's. What is returned stays valid while the game does.
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override {
        const std::span<const Task> own = said_tasks();
        const std::string_view rules = said_about();
        if (own.empty() && rules.empty()) return meng::runtime::guide;
        // What the game says is static: written once, so what an earlier call returned still views it.
        if (told_) return {about_, tasks_};
        told_ = true;
        about_ = rules.empty() ? std::string(meng::runtime::guide.about) : std::format("{} — {}", rules, meng::runtime::guide.about);
        step_texts_.clear();
        std::vector<std::size_t> counts;
        for (const Task& task : own) {
            const std::size_t before = step_texts_.size();
            for (const Move& move : task.moves) {
                const std::string held = held_as_written(said_controls(), move.hold, move.pointer);
                step_texts_.push_back(held.empty() ? std::string(R"({"op":"world.act"})") : std::format("{{\"op\":\"world.act\",{}}}", held));
                step_texts_.push_back(std::format("{{\"op\":\"world.step\",\"steps\":{}}}", move.steps));
            }
            step_texts_.emplace_back(R"({"op":"world.observe"})");
            counts.push_back(step_texts_.size() - before);
        }
        steps_.assign(step_texts_.begin(), step_texts_.end());
        tasks_.clear();
        std::size_t first = 0;
        for (std::size_t index = 0; index < own.size(); ++index) {
            tasks_.push_back({own[index].name, own[index].summary, std::span<const std::string_view>(steps_).subspan(first, counts[index])});
            first += counts[index];
        }
        tasks_.append_range(meng::runtime::guide.tasks);
        return {about_, tasks_};
    }
    // What the game names, for `find`: its controls, each with the request that holds it.
    [[nodiscard]] std::vector<meng::agent::Term> terms() const override {
        std::vector<meng::agent::Term> out;
        for (const Control& control : said_controls()) {
            // And what it is — a button, an axis, the pointer — for one who asks what the buttons mean.
            const std::string what = control.button >= 0 ? std::format("button {}", control.button)
                                     : control.axis >= 0 ? std::format("axis {} pushed {}", control.axis, control.toward)
                                                         : std::string("the pointer");
            out.push_back({"control", std::string(control.name), std::format("{} — a control of the game: {}", control.summary, what),
                           std::format("{{\"op\":\"world.act\",{}}}", held_alone(control))});
        }
        return out;
    }
    [[nodiscard]] std::uint64_t state_hash() const override { return G::checksum(timeline_.state()); }

    // ── its seats: the kernel's `seats`, `sit`, `leave` (D-395) ──
    [[nodiscard]] std::vector<meng::agent::SeatInfo> seats() const override {
        std::vector<meng::agent::SeatInfo> out;
        for (const Place& place : seats_) {
            meng::agent::SeatInfo info{std::string(place.spec.at), std::string(place.spec.view), std::string(place.spec.tier.name), {}};
            for (const std::string_view pattern : place.spec.who)
                if (!pattern.empty()) info.who.emplace_back(pattern);
            out.push_back(std::move(info));
        }
        return out;
    }
    void seated(std::string_view at, std::string_view actor, bool sitting) override {
        const auto place = std::ranges::find(seats_, at, [](const Place& one) { return one.spec.at; });
        if (place == seats_.end()) return;
        if (sitting) {
            place->sitter = actor, gate_.sat(at);
            return;
        }
        // Who stood up held nothing from then on: the seat's lane begins again.
        place->sitter.clear(), gate_.stood(at);
        place->lane = meng::AgentLane(place->spec.tier, G::steps_per_second);
    }

    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override {
        if (operation == "world.observe") return observe(request, answer);
        if (operation == "world.state") return answer.data(status());
        if (operation == "world.act") return act(request, answer);
        if (operation == "world.step") return play(request, answer);
        if (operation == "world.seek") return seek(request, answer);
        if (operation == "world.branch") return branch(request, answer);
        if (operation == "world.inputs") return inputs_request(request, answer);
        if (operation == "world.replay") return replay(request, answer);
    }

private:
    // A seat: what the game says of it, its lane of actions, and who sits in it (none: no one).
    struct Place {
        SeatSpec spec;
        meng::AgentLane lane;
        std::string sitter;
    };
    static void play_seats(Input& input, std::vector<Place>& seats, std::int64_t step) {
        for (std::size_t index = 0; index < seats.size(); ++index) {
            // Whether someone sits there, for a game whose entities play themselves while their seat is empty.
            if constexpr (requires { G::occupied(input, index, true); }) G::occupied(input, index, !seats[index].sitter.empty());
            const meng::Actions actions = seats[index].lane.take(step);
            if constexpr (PlaysSeats<G>) G::play(input, index, actions);
            else G::play(input, actions);
        }
    }
    // What the seat's sitter is shown: a person's view by its tier, or the senses of the one it drives.
    [[nodiscard]] static std::string seen_from(const State& state, const Place& place, std::size_t seat) {
        if (place.spec.view == "senses") {
            if constexpr (Senses<G>) return G::sense(state, seat);
            else return "null";
        }
        return G::observe(state, place.lane.tier().full_view);
    }
    // The view as the first seat has it; with `named`, the seat's own, saying which.
    [[nodiscard]] std::string view(const State& state, std::int64_t frame, std::size_t seat = 0, bool named = false) const {
        const Place& place = seats_[seat];
        return std::format("{{\"frame\":{},\"hash\":\"{:016x}\",\"over\":{},{}\"tier\":{},\"view\":{}}}", frame, G::checksum(state), G::over(state),
                           named ? std::format("\"seat\":{},", meng::agent::json_text(place.spec.at)) : std::string(),
                           meng::agent::json_text(place.lane.tier().name), seen_from(state, place, seat));
    }
    void observe(const meng::agent::Request& request, meng::agent::Answer& answer) const {
        if (!request["seat"]) return answer.data(view(timeline_.state(), timeline_.frame()));
        const auto seat = seat_named(request, answer);
        if (!seat) return;
        answer.data(view(timeline_.state(), timeline_.frame(), *seat, true));
    }
    // The seat a request names, or why not (answered).
    [[nodiscard]] std::optional<std::size_t> seat_named(const meng::agent::Request& request, meng::agent::Answer& answer) const {
        const std::string named(request["seat"].text().value_or(""));
        for (std::size_t index = 0; index < seats_.size(); ++index)
            if (seats_[index].spec.at == named) return index;
        std::string listed;
        for (const Place& place : seats_) listed += std::format("{}`{}`", listed.empty() ? "" : ", ", place.spec.at);
        answer.fail(openas::error_code::not_found, std::format("`{}` is no seat of this game (its seats: {})", named, listed), openas::exit_code::failed, seats_way());
        return std::nullopt;
    }
    [[nodiscard]] std::string seats_way() const {
        return std::format("[{}]", meng::agent::way_out("the seats and who sits in each", std::format(R"({{"op":"seats","subject":{}}})", meng::agent::json_text(name()))));
    }
    // The seat a request acts from: the one it names, which only its sitter acts from; or, naming none, the first,
    // which the session acts from while no one else sits in it.
    [[nodiscard]] std::optional<std::size_t> seat_acting(const meng::agent::Request& request, meng::agent::Answer& answer) const {
        const std::string actor = openas::format(request.actor);
        const auto sit = [&](std::string_view at) {
            return std::format("[{}]", meng::agent::way_out("sit in it first", std::format(R"({{"op":"sit","subject":{},"at":{}}})", meng::agent::json_text(name()),
                                                                                             meng::agent::json_text(at))));
        };
        if (!request["seat"]) {
            const Place& first = seats_.front();
            if (!first.sitter.empty() && first.sitter != actor)
                answer.fail(openas::error_code::refused, std::format("`{}` is taken by {}: act from a seat you sit in (`seat`)", first.spec.at, first.sitter),
                            openas::exit_code::failed, seats_way());
            else return 0;
            return std::nullopt;
        }
        const auto seat = seat_named(request, answer);
        if (!seat) return std::nullopt;
        if (seats_[*seat].sitter != actor) {
            answer.fail(openas::error_code::refused,
                        std::format("`{}` is played by whoever sits in it{}", seats_[*seat].spec.at,
                                    seats_[*seat].sitter.empty() ? std::string(": no one does yet") : std::format(" ({})", seats_[*seat].sitter)),
                        openas::exit_code::failed, sit(seats_[*seat].spec.at));
            return std::nullopt;
        }
        return seat;
    }
    [[nodiscard]] static constexpr std::string_view said_about() noexcept {
        if constexpr (SaysAbout<G>) return G::about;
        else return {};
    }
    [[nodiscard]] static constexpr std::span<const Control> said_controls() noexcept {
        if constexpr (SaysControls<G>) return G::controls;
        else return {};
    }
    [[nodiscard]] static constexpr std::span<const Task> said_tasks() noexcept {
        if constexpr (SaysTasks<G>) return G::tasks;
        else return {};
    }
    static_assert(told_well(said_controls(), said_tasks()),
                  "what the game says of itself does not hold together: a control is one of a button (0 … 31), an axis (0 … 3) pushed −1 or 1, or the "
                  "pointer, with a name of its own (lower-case words joined by hyphens) and a summary; a task has a name, a summary and moves, each "
                  "holding controls the game has, for one step or more");
    [[nodiscard]] static std::string held_alone(const Control& control) {
        const std::array<std::string_view, 1> hold{control.name};
        return held_as_written(said_controls(), hold, {0.5, 0.5});
    }
    // Where the game's time is; and, where the game says them, what its controls mean — each with the members
    // of the `world.act` that holds it.
    [[nodiscard]] std::string status() const {
        std::string out = std::format("{{\"frame\":{},\"hash\":\"{:016x}\",\"over\":{},\"earliest\":{},\"latest\":{}", timeline_.frame(),
                                      G::checksum(timeline_.state()), G::over(timeline_.state()), timeline_.earliest(), timeline_.latest());
        if (const std::span<const Control> controls = said_controls(); !controls.empty()) {
            out += ",\"controls\":[";
            for (std::size_t index = 0; index < controls.size(); ++index)
                out += std::format("{}{{\"name\":{},\"summary\":{},\"act\":{{{}}}}}", index ? "," : "", meng::agent::json_text(controls[index].name),
                                   meng::agent::json_text(controls[index].summary), held_alone(controls[index]));
            out += ']';
        }
        // Its pace and its seats: what each shows its sitter, the tier, and who sits there.
        out += std::format(R"(,"pace":{},"seats":[)", meng::agent::json_text(meng::agent::name_of(gate_.pace())));
        for (std::size_t index = 0; index < seats_.size(); ++index)
            out += std::format(R"({}{{"at":{},"view":{},"tier":{},"sitter":{}}})", index ? "," : "", meng::agent::json_text(seats_[index].spec.at),
                               meng::agent::json_text(seats_[index].spec.view), meng::agent::json_text(seats_[index].lane.tier().name),
                               seats_[index].sitter.empty() ? std::string("null") : meng::agent::json_text(seats_[index].sitter));
        return out + "]}";
    }
    // A player's actions as a request writes them: `buttons` held (their indices), `axis` (−1 … 1 each), `pointer` ([x, y], 0 … 1).
    [[nodiscard]] static std::expected<meng::Actions, std::string> actions_of(const meng::agent::Request& request) { return actions_of(request.document->root()); }
    [[nodiscard]] static std::expected<meng::Actions, std::string> actions_of(const mlibs::json::Node& request) {
        meng::Actions actions;
        for (const auto& button : request["buttons"].items()) {
            const auto index = button.integer();
            if (!index || *index < 0 || *index > 31) return std::unexpected(std::string("`buttons` are indices 0 … 31"));
            actions.held |= 1u << static_cast<unsigned>(*index);
        }
        const auto axes = request["axis"].items();
        if (axes.size() > actions.axes.size()) return std::unexpected(std::string("`axis` has at most four values"));
        for (std::size_t index = 0; index < axes.size(); ++index) {
            const auto value = axes[index].number();
            if (!value || !(*value >= -1 && *value <= 1)) return std::unexpected(std::string("an `axis` value is −1 … 1"));
            actions.axes[index] = static_cast<std::int16_t>(*value * 32767.0);
        }
        if (const auto pointer = request["pointer"]) {
            const auto at = pointer.items();
            const auto x = at.size() == 2 ? at[0].number() : std::nullopt;
            const auto y = at.size() == 2 ? at[1].number() : std::nullopt;
            if (!x || !y || !(*x >= 0 && *x <= 1 && *y >= 0 && *y <= 1)) return std::unexpected(std::string("`pointer` is [x, y], each 0 … 1"));
            actions.pointer_x = static_cast<std::int16_t>(*x * 32767.0);
            actions.pointer_y = static_cast<std::int16_t>(*y * 32767.0);
        }
        return actions;
    }

    void act(const meng::agent::Request& request, meng::agent::Answer& answer) {
        auto actions = actions_of(request);
        if (!actions) return answer.fail(openas::error_code::invalid_argument, actions.error());
        const auto seat = seat_acting(request, answer);
        if (!seat) return;
        Place& place = seats_[*seat];
        // Under turns, the seat whose turn it is acts; the others wait for theirs.
        const auto next = static_cast<std::uint64_t>(timeline_.frame());
        if (!place.sitter.empty() && gate_.pace() == meng::agent::Pace::turns && gate_.turn(next) != std::optional<std::string>(place.spec.at))
            return answer.fail(openas::error_code::refused, std::format("step {} is `{}`'s turn", next, gate_.turn(next).value_or("no one's")));
        // The lane counts steps as they are played (the step that makes frame f + 1 is step f). A request arrives
        // between steps: the latest step played is frame − 1, and a view at frame f showed step f − 1.
        const std::int64_t seen = request["seen"].integer().value_or(timeline_.frame());
        auto due = place.lane.submit(timeline_.frame() - 1, seen - 1, *actions);
        if (!due) {
            if (due.error() == meng::AgentLane::Refusal::unseen)
                return answer.fail(openas::error_code::invalid_argument, std::format("`seen` is step {}, and step {} is the latest played", seen, timeline_.frame()));
            return answer.fail(openas::error_code::refused, std::format("more often than the `{}` tier allows ({} actions a second)", place.lane.tier().name,
                                                                         place.lane.tier().actions_per_second));
        }
        // A seated participant has acted for the step the pace waits on; every action is kept by the step it takes
        // effect at, with who gave it: what plays the game again without its participants.
        if (!place.sitter.empty()) (void)gate_.act(place.spec.at, static_cast<std::uint64_t>(*due), next);
        inputs_.record({.step = static_cast<std::uint64_t>(*due), .seat = std::string(place.spec.at), .actor = openas::format(request.actor), .action = written(*actions)});
        // The frame from which the state shows it: the step it is first held in, played.
        answer.data(std::format("{{\"effective\":{},\"frame\":{}}}", *due + 1, timeline_.frame()));
    }
    // Actions as a request writes them.
    [[nodiscard]] static std::string written(const meng::Actions& actions) {
        std::string buttons;
        for (unsigned index = 0; index < 32; ++index)
            if (actions.held & (1u << index)) buttons += std::format("{}{}", buttons.empty() ? "" : ",", index);
        return std::format(R"({{"buttons":[{}],"axis":[{},{},{},{}],"pointer":[{},{}]}})", buttons, actions.axes[0], actions.axes[1], actions.axes[2], actions.axes[3],
                           actions.pointer_x, actions.pointer_y);
    }

    void play(const meng::agent::Request& request, meng::agent::Answer& answer) {
        if (options_.stepping != Stepping::agent)
            return answer.fail(openas::error_code::refused, "this game is stepped by its owner's clock, not by requests");
        const std::int64_t steps = request["steps"].integer().value_or(1);
        if (steps < 1 || steps > options_.most_steps)
            return answer.fail(openas::error_code::invalid_argument, std::format("`steps` is 1 … {}", options_.most_steps));
        // What to read as the steps go by: a place in what the player is shown (`watch`, a JSON pointer into
        // the view), read every so many steps (`every`) and after the last — how a jump rises and lands, in
        // one request instead of a step and a look in turn (a cold start at a game sent 191 of those).
        const auto watch = request["watch"].text();
        const std::int64_t every = request["every"].integer().value_or(1);
        if (watch) {
            if (const auto refused = unwatchable(*watch, every, steps)) return answer.fail(refused->first, refused->second);
        } else if (request["every"]) {
            return answer.fail(openas::error_code::invalid_argument, "`every` goes with `watch`: what to read as the steps go by");
        }
        std::string watched;
        std::int64_t played = 0;
        bool waiting = false;
        for (; played < steps && !G::over(timeline_.state());) {
            // The pace: lockstep waits for every seated participant's action, turns for the one whose turn it is.
            if (!ready()) {
                waiting = true;
                break;
            }
            step();
            ++played;
            if (watch && (played % every == 0 || played == steps || G::over(timeline_.state())))
                watched += std::format("{}{{\"frame\":{},\"value\":{}}}", watched.empty() ? "" : ",", timeline_.frame(),
                                       read_of(timeline_.state(), *watch).value_or("null"));
        }
        answer.data(std::format("{{\"played\":{},\"frame\":{},\"hash\":\"{:016x}\",\"over\":{}{}{}}}", played, timeline_.frame(), G::checksum(timeline_.state()),
                                G::over(timeline_.state()), watch ? std::format(",\"watched\":[{}]", watched) : std::string(), waiting ? waiting_for() : std::string()));
    }
    // Whom the game waits for at its next step (`,"waiting":{…}`).
    [[nodiscard]] std::string waiting_for() const {
        const auto next = static_cast<std::uint64_t>(timeline_.frame());
        if (gate_.pace() == meng::agent::Pace::turns)
            return std::format(R"(,"waiting":{{"pace":"turns","step":{},"turn":{}}})", next, meng::agent::json_text(gate_.turn(next).value_or("")));
        std::string seated;
        for (const std::string& at : gate_.occupied()) seated += std::format("{}{}", seated.empty() ? "" : ",", meng::agent::json_text(at));
        return std::format(R"(,"waiting":{{"pace":"lockstep","step":{},"seated":[{}]}})", next, seated);
    }
    // What the player's tier is shown at a place of the view, as JSON (nothing when the view has no such place).
    [[nodiscard]] std::optional<std::string> read_of(const State& state, std::string_view pointer) const {
        const auto view = mlibs::json::Document::parse(G::observe(state, seats_.front().lane.tier().full_view), "view");
        if (!view) return std::nullopt;
        const mlibs::json::Node found = view->root().at(pointer);
        return found ? std::optional(found.dump()) : std::nullopt;
    }
    static constexpr std::int64_t most_watched = 600;  // readings one request answers
    // Why a place cannot be read over these steps (nothing when it can): asked before a step is played.
    [[nodiscard]] std::optional<std::pair<std::string_view, std::string>> unwatchable(std::string_view watch, std::int64_t every, std::int64_t steps) const {
        if (!watch.empty() && watch.front() != '/')
            return {{openas::error_code::invalid_argument, "`watch` is a JSON pointer into the view: \"/cat\", \"/cat/y\" (\"\" is the whole view)"}};
        if (every < 1) return {{openas::error_code::invalid_argument, "`every` is 1 or more steps"}};
        if ((steps + every - 1) / every > most_watched)
            return {{openas::error_code::invalid_argument, std::format("{} steps read every {} are more than {} readings: `every` at least {}", steps, every, most_watched,
                                                                       (steps + most_watched - 1) / most_watched)}};
        if (!read_of(timeline_.state(), watch))
            return {{openas::error_code::not_found, std::format("the view has nothing at `{}` (world.observe shows what it has)", watch)}};
        return std::nullopt;
    }

    void seek(const meng::agent::Request& request, meng::agent::Answer& answer) {
        const auto frame = request["frame"].integer();
        if (!frame) return answer.fail(openas::error_code::invalid_argument, "`frame`: the step to return to");
        if (!seek(*frame))
            return answer.fail(openas::error_code::stale, std::format("step {} is outside the history kept ({} … {})", *frame, timeline_.earliest(), timeline_.latest()));
        branch();
        // What the players held belonged to the steps left behind, and so did their actions after it.
        for (Place& place : seats_) place.lane = meng::AgentLane(place.spec.tier, G::steps_per_second);
        if (*frame > 0) inputs_.cut_after(static_cast<std::uint64_t>(*frame - 1));  // step f makes frame f + 1: steps from f on are gone
        else inputs_ = {};
        answer.data(status());
    }

    // An episode's record: every seat's actions by the step they took effect at, with who gave each.
    void inputs_request(const meng::agent::Request& request, meng::agent::Answer& answer) const {
        const auto since = static_cast<std::uint64_t>(std::max<std::int64_t>(0, request["since"].integer().value_or(0)));
        const auto limit = static_cast<std::size_t>(std::clamp<std::int64_t>(request["limit"].integer().value_or(1000), 1, 100000));
        std::string listed;
        std::size_t count = 0;
        for (const meng::agent::Input& input : inputs_.all()) {
            if (input.step < since || count == limit) continue;
            listed += std::format("{}{{\"step\":{},\"seat\":{},\"actor\":{},\"action\":{}}}", count++ ? "," : "", input.step, meng::agent::json_text(input.seat),
                                  meng::agent::json_text(input.actor), input.action.empty() ? std::string("null") : input.action);
        }
        answer.data(std::format(R"({{"frame":{},"recorded":{},"inputs":[{}]}})", timeline_.frame(), options_.record, listed));
    }
    // The game played again through each step's recorded input, no one seated and no agent asked: from its first state
    // when its host keeps every step (`Options::record`), else from the earliest frame the history keeps — to a frame,
    // its hash, and at the frame it is at, whether it is the same bits.
    void replay(const meng::agent::Request& request, meng::agent::Answer& answer) const {
        const std::int64_t now = timeline_.frame();
        const std::int64_t from = first_ ? 0 : timeline_.earliest();
        const std::int64_t most = first_ ? static_cast<std::int64_t>(recorded_.size()) : timeline_.latest();
        const std::int64_t to = std::clamp<std::int64_t>(request["to"].integer().value_or(now), from, most);
        State replayed = first_ ? *first_ : [&] {
            auto copy = timeline_;
            (void)copy.seek(from);
            return copy.state();
        }();
        for (std::int64_t at = from; at < to; ++at) G::step(replayed, first_ ? recorded_[static_cast<std::size_t>(at)] : timeline_.input(at));
        const std::uint64_t hash = G::checksum(replayed);
        const std::string same = to == now ? (hash == G::checksum(timeline_.state()) ? "true" : "false") : "null";
        answer.data(std::format(R"({{"from":{},"frame":{},"hash":"{:016x}","same":{}}})", from, to, hash, same));
    }

    void branch(const meng::agent::Request& request, meng::agent::Answer& answer) const {
        auto actions = actions_of(request);
        if (!actions) return answer.fail(openas::error_code::invalid_argument, actions.error());
        const std::int64_t steps = request["steps"].integer().value_or(1);
        if (steps < 1 || steps > options_.most_steps)
            return answer.fail(openas::error_code::invalid_argument, std::format("`steps` is 1 … {}", options_.most_steps));
        // What would be if the actions were given now from the seat: on a copy of the seats' lanes, so they take
        // effect as the tier's reaction allows and what is held until then is held — the future `world.act` and
        // `world.step` would play, not one a person could not have.
        const auto seat = seat_acting(request, answer);
        if (!seat) return;
        std::vector<Place> lanes = seats_;
        meng::AgentLane& lane = lanes[*seat].lane;
        if (!lane.submit(timeline_.frame() - 1, timeline_.frame() - 1, *actions))
            return answer.fail(openas::error_code::refused, std::format("more often than the `{}` tier allows ({} actions a second): the action itself would be refused",
                                                                         lane.tier().name, lane.tier().actions_per_second));
        // And what would follow it: `then`, each an action given so many steps after the branch begins (a
        // press and its release, a run and a jump) — what a player does next, tried with what it does first.
        struct Later {
            std::int64_t     after;
            meng::Actions actions;
        };
        std::vector<Later> then;
        for (const auto& one : request["then"].items()) {
            const auto after = one["after"].integer();
            if (!after || *after < 1 || *after >= steps || (!then.empty() && *after <= then.back().after))
                return answer.fail(openas::error_code::invalid_argument, "`then`: each with `after`, a step 1 … steps − 1 of the branch, later than the one before");
            auto later = actions_of(one);
            if (!later) return answer.fail(openas::error_code::invalid_argument, later.error());
            then.push_back({*after, *later});
        }
        // A place of the future's view read as its steps go by (`watch`, `every`: as world.step reads the game's).
        const auto watch = request["watch"].text();
        const std::int64_t every = request["every"].integer().value_or(1);
        if (watch) {
            if (const auto refused = unwatchable(*watch, every, steps)) return answer.fail(refused->first, refused->second);
        } else if (request["every"]) {
            return answer.fail(openas::error_code::invalid_argument, "`every` goes with `watch`: what to read as the steps go by");
        }
        std::string watched;
        State future = timeline_.state();  // a copy: the game is not touched
        std::int64_t played = 0;
        std::size_t next = 0;
        for (; played < steps && !G::over(future); ++played) {
            if (next < then.size() && then[next].after == played) {
                const std::int64_t latest = timeline_.frame() + played - 1;
                if (!lane.submit(latest, latest, then[next].actions))
                    return answer.fail(openas::error_code::refused, std::format("`then` at step {}: more often than the `{}` tier allows ({} actions a second)", played,
                                                                                 lane.tier().name, lane.tier().actions_per_second));
                ++next;
            }
            Input input{};
            // Whoever seats the agent for real (the runtime, or an owner by its own rules), what is asked is
            // what its actions would do: they are played here, with what the other seats hold.
            play_seats(input, lanes, timeline_.frame() + played);
            G::step(future, input);
            if (watch && ((played + 1) % every == 0 || played + 1 == steps || G::over(future)))
                watched += std::format("{}{{\"frame\":{},\"value\":{}}}", watched.empty() ? "" : ",", timeline_.frame() + played + 1,
                                       read_of(future, *watch).value_or("null"));
        }
        std::string seen = view(future, timeline_.frame() + played, *seat, request["seat"].is_string());
        if (watch) seen.insert(seen.size() - 1, std::format(",\"watched\":[{}]", watched));
        answer.data(seen);
    }

    Options                        options_;
    mlibs::simulation::Timeline<G> timeline_;
    std::function<void(const State&)> stepped_, rewound_;
    std::vector<Place>             seats_;
    meng::agent::Gate              gate_;
    meng::agent::Inputs            inputs_;
    std::vector<Input>             recorded_;
    std::optional<State>           first_;  // with Options::record: where a replay begins
    // The guide as last asked: the game's tasks as requests, and what views them.
    mutable bool                              told_ = false;
    mutable std::string                       about_;
    mutable std::vector<std::string>          step_texts_;
    mutable std::vector<std::string_view>     steps_;
    mutable std::vector<meng::agent::control::Task> tasks_;
};

// A game begun as a recording's heading says (`level first`, `seed 3`; empty: where its first is played).
template <class G>
concept BeginsFrom = Playable<G> && requires(std::string_view heading, typename G::Input& input) {
    { G::begin(heading) } -> std::same_as<std::expected<typename G::State, std::string>>;
    { input.player } -> std::same_as<meng::Actions&>;
};

// What was played, as a recording (meng.input's `to_recording`): `heading`, then each step's actions.
template <BeginsFrom G>
[[nodiscard]] std::string recorded(const Runtime<G>& game, std::string_view heading) {
    std::vector<meng::Actions> frames;
    for (const typename G::Input& step : game.recorded()) frames.push_back(step.player);
    return meng::to_recording(heading, frames);
}

// A recording played by the game's rules from where its heading says: the state after it, or why not.
template <BeginsFrom G>
[[nodiscard]] std::expected<typename G::State, std::string> replayed(std::string_view lines) {
    const auto recording = meng::from_recording(lines);
    if (!recording) return std::unexpected(recording.error());
    std::expected<typename G::State, std::string> state = G::begin(recording->heading);
    if (!state) return state;
    for (const meng::Actions& actions : recording->frames) {
        typename G::Input input{};
        input.player = actions;
        G::step(*state, input);
    }
    return state;
}

}  // namespace meng::runtime
