// mlibs.simulation — the fixed-step simulation and its timeline: the stepping
// substrate every simulation runs on (D-133). It holds no solver: physics is
// meng.dynamics, cellular rules meng.cellular, a game its own model.
//
//     mlibs::simulation::Clock clock(120);                        // steps a second
//     for (int n = clock.advance(now); n > 0; --n) timeline.step(input);
//     draw(timeline.state(), clock.alpha());          // between the last step and the next
//
//     timeline.seek(timeline.frame() - 240);          // two seconds back, exactly
//     timeline.step(other);                           // and on from there: a new branch
//
// A model has copyable owned State, a plain-data Input and
// `static void step(State&, const Input&)`: no external effects; the next frame is a function of
// the frame and the input, so a frame is reached again by replaying the
// inputs after a snapshot, and the result has the same semantic values.
// State copies must own their mutable storage. Snapshot banks are populated
// from the initial state, so fixed-shape containers reuse capacity thereafter.
export module mlibs.simulation.api;

import std;
import mlibs.trace;
import mlibs.log;

export namespace mlibs::simulation {

// The steps due on a clock of its own. `advance(now)` (seconds, any clock)
// answers how many steps to take now: at most `catch_up` (a stall longer
// than that is not owed afterwards); `scale` runs it slower or faster (0.5:
// slow motion); `alpha` is how far toward the next step the clock is, for
// drawing between two states.
class Clock {
public:
    explicit Clock(double steps_per_second = 120, std::int32_t catch_up = 8) noexcept;
    [[nodiscard]] std::int32_t advance(double now) noexcept;
    [[nodiscard]] double alpha() const noexcept { return owed_; }
    [[nodiscard]] double step() const noexcept { return step_; }  // seconds a step lasts
    void reset(double now) noexcept;
    double scale = 1;

private:
    double       step_;
    std::int32_t catch_up_;
    double       last_ = 0;
    bool         initialized_ = false;
    double       owed_ = 0;   // steps owed, fractional
};

// A world that is not a value itself — a native engine's, held behind a pointer (Jolt's bodies, Detour's crowd,
// a lattice with its bodies) — made one: a copy is the world's own `branch()` (the whole world, bit for bit), so a
// game's state holds it and a timeline keeps it (a Model's state) with no aliasing between copies. `branch()` gives
// `std::expected` of the world, or of a pointer to it. Empty: made so, or a copy whose branch failed.
template <class World>
    requires requires(const World& world) { world.branch(); }
class Branching {
public:
    Branching() noexcept = default;
    explicit Branching(World world) : world_(std::make_unique<World>(std::move(world))) {}
    explicit Branching(std::unique_ptr<World> world) noexcept : world_(std::move(world)) {}
    Branching(const Branching& other) { copy(other); }
    Branching& operator=(const Branching& other) {
        if (this != &other) copy(other);
        return *this;
    }
    Branching(Branching&&) noexcept = default;
    Branching& operator=(Branching&&) noexcept = default;
    ~Branching() = default;
    [[nodiscard]] explicit operator bool() const noexcept { return world_ != nullptr; }
    [[nodiscard]] World& operator*() const noexcept { return *world_; }
    [[nodiscard]] World* operator->() const noexcept { return world_.get(); }

private:
    void copy(const Branching& other) {
        world_.reset();
        if (!other.world_) return;
        auto branch = other.world_->branch();
        if (!branch) return;
        if constexpr (requires { std::unique_ptr<World>(std::move(*branch)); }) world_ = std::move(*branch);
        else world_ = std::make_unique<World>(std::move(*branch));
    }
    std::unique_ptr<World> world_;
};

template <class G>
concept Model = std::copy_constructible<typename G::State> && std::is_copy_assignable_v<typename G::State> &&
               std::is_trivially_copyable_v<typename G::Input> &&
               std::is_default_constructible_v<typename G::Input> &&
               requires(typename G::State& s, const typename G::Input& in) { G::step(s, in); };

// A model's frames: the state now, a snapshot every `every` frames and the
// input of every frame for the last `keep` frames. Any frame in
// [earliest(), frame()] is reached exactly by `seek`; stepping on from one
// forgets the inputs after it (a new branch).
template <Model G>
class Timeline {
public:
    using State = typename G::State;
    using Input = typename G::Input;

    explicit Timeline(const State& initial, std::int64_t keep = 3600, std::int64_t every = 60)
        : every_(std::max<std::int64_t>(1, every)),
          keep_(std::max<std::int64_t>(every_, keep)),
          snapshots_(static_cast<std::size_t>(keep_ / every_ + 2), initial),
          inputs_(static_cast<std::size_t>(keep_ + every_)),
          state_(initial) {
        snapshot();
        mlibs::log::Log{"simulation"}.debug("history prepared: {} snapshot slots, {} inputs", snapshots_.size(), inputs_.size());
    }

    // One frame on: its input recorded, a snapshot when one is due.
    void step(const Input& in) {
        mlibs::trace::Span span("simulation.step", "simulation");
        // A branch cannot resurrect snapshots/inputs evicted by its old future.
        first_ = earliest();
        inputs_[slot(frame_)] = in;
        G::step(state_, in);
        ++frame_;
        latest_ = frame_;
        if (frame_ % every_ == 0) snapshot();
    }
    [[nodiscard]] const State& state() const noexcept { return state_; }
    [[nodiscard]] std::int64_t frame() const noexcept { return frame_; }
    // The last frame played on this branch (frame() after a seek back is earlier).
    [[nodiscard]] std::int64_t latest() const noexcept { return latest_; }
    // The earliest frame `seek` reaches: a kept snapshot's.
    [[nodiscard]] std::int64_t earliest() const noexcept {
        const std::int64_t oldest = std::max<std::int64_t>(0, latest_ - keep_);
        return std::max(first_, (oldest + every_ - 1) / every_ * every_);
    }
    // The input played on frame `f` (to frame f + 1), while kept.
    [[nodiscard]] const Input& input(std::int64_t f) const noexcept { return inputs_[slot(f)]; }

    // To frame `f` of this branch: the snapshot at or before it, then its
    // inputs played again. False (nothing changes) outside [earliest(), latest()].
    bool seek(std::int64_t f) {
        mlibs::trace::Span span("simulation.seek", "simulation");
        if (f < earliest() || f > latest_) return false;
        const std::int64_t from = f / every_ * every_;
        state_ = snapshots_[static_cast<std::size_t>((from / every_) % static_cast<std::int64_t>(snapshots_.size()))];
        for (std::int64_t k = from; k < f; ++k) G::step(state_, inputs_[slot(k)]);
        frame_ = f;
        return true;
    }
    // Stepping from here on is a new branch: what was played after it is forgotten.
    void branch() noexcept { first_ = earliest(); latest_ = frame_; }

private:
    [[nodiscard]] std::size_t slot(std::int64_t f) const noexcept { return static_cast<std::size_t>(f % static_cast<std::int64_t>(inputs_.size())); }
    void snapshot() {
        snapshots_[static_cast<std::size_t>((frame_ / every_) % static_cast<std::int64_t>(snapshots_.size()))] = state_;
        if (frame_ == 0) first_ = 0;
    }

    std::int64_t       every_, keep_;
    std::vector<State> snapshots_;
    std::vector<Input> inputs_;
    State              state_;
    std::int64_t       frame_ = 0, latest_ = 0, first_ = 0;
};

// A world that is not copied but saved and read back (closing design §19, R3), stepped with any number of inputs a
// frame: an image of it every `every` steps and the inputs since the earliest, so every frame in [earliest(),
// frame()] is reached again exactly. Going back and stepping on is a new branch: what came after is forgotten.
// `How` steps and keeps such a world (Saveable); its `Image` is bytes, or a copy where a copy is the cheap way.
template <class G>
concept Saveable = requires(G how, const G& kept, typename G::World& world, const typename G::World& read, const typename G::Image& image,
                         std::span<const typename G::Input> inputs) {
    { kept.frame(read) } -> std::convertible_to<std::int64_t>;  // the steps played
    { how.save(read) } -> std::same_as<typename G::Image>;
    { how.restore(world, image) } -> std::same_as<bool>;
    { how.advance(world, inputs) } -> std::same_as<std::expected<void, std::string>>;  // the inputs given, one step
};

// The Saveable of a world that counts its steps (`steps()`), saves and restores itself (`save()`, `restore(image)`)
// and takes each input before a step through `Give(world, input)`.
template <class W, class In, auto Give>
struct SavedByItself {
    using World = W;
    using Input = In;
    using Image = std::vector<std::uint8_t>;
    static constexpr bool never_refuses = true;  // `advance` has no failure: nothing need be kept against one
    [[nodiscard]] std::int64_t frame(const World& world) const { return static_cast<std::int64_t>(world.steps()); }
    [[nodiscard]] Image save(const World& world) const { return world.save(); }
    bool restore(World& world, const Image& image) const { return static_cast<bool>(world.restore(image)); }
    std::expected<void, std::string> advance(World& world, std::span<const Input> inputs) {
        for (const Input& input : inputs) (void)Give(world, input);
        world.step();
        return {};
    }
};

template <Saveable G>
class Rewind {
public:
    using World = typename G::World;
    using Input = typename G::Input;

    Rewind(G how, World world, std::int64_t keep = 3600, std::int64_t every = 60)
        : how_(std::move(how)), world_(std::move(world)), keep_(keep), every_(std::max<std::int64_t>(1, every)) {
        images_.emplace(frame(), how_.save(world_));
    }

    [[nodiscard]] World& world() noexcept { return world_; }
    [[nodiscard]] const World& world() const noexcept { return world_; }
    [[nodiscard]] std::int64_t frame() const { return how_.frame(world_); }
    // The last frame of this branch: `frame()`, a seek having forgotten what came after it (Timeline's word).
    [[nodiscard]] std::int64_t latest() const { return frame(); }
    // The earliest frame `seek` reaches: a kept image's.
    [[nodiscard]] std::int64_t earliest() const { return images_.empty() ? frame() : images_.begin()->first; }

    // For the next step.
    void queue(Input input) { queued_.push_back(std::move(input)); }
    [[nodiscard]] std::span<const Input> queued() const noexcept { return queued_; }
    // Already applied to the world at this frame: kept, so a replay gives it again.
    void given(Input input) {
        at_.push_back(frame());
        given_.push_back(std::move(input));
    }

    // One frame on, the queued inputs given first. A step that fails with inputs queued is as if it never was: the world
    // is as it was before it and nothing of them is recorded — a replay gives a frame its record, and what was refused
    // once would be refused again. (A `How` with `never_refuses` says its `advance` has no failure.)
    std::expected<void, std::string> step() {
        const std::int64_t from = frame();
        std::optional<typename G::Image> before;
        if constexpr (!requires { requires G::never_refuses; })
            if (!queued_.empty()) before = how_.save(world_);
        auto stepped = how_.advance(world_, std::span<const Input>(queued_));
        if (!stepped) {
            if (before) (void)how_.restore(world_, *before);
            queued_.clear();
            return stepped;
        }
        for (Input& input : queued_) {
            at_.push_back(from);
            given_.push_back(std::move(input));
        }
        queued_.clear();
        const std::int64_t now = frame();
        if (now % every_ == 0) images_.insert_or_assign(now, how_.save(world_));
        // What is older than the history kept goes, but the image a frame within it is reached from stays.
        while (images_.size() > 1 && std::next(images_.begin())->first <= now - keep_) images_.erase(images_.begin());
        const auto old = std::ranges::lower_bound(at_, earliest()) - at_.begin();
        at_.erase(at_.begin(), at_.begin() + old);
        given_.erase(given_.begin(), given_.begin() + old);
        return {};
    }

    // To frame `target`: the image at or before it, then its frames played again. False (nothing changes) outside
    // [earliest(), frame()].
    bool seek(std::int64_t target) {
        if (target > frame() || target < earliest()) return false;
        const auto image = std::prev(images_.upper_bound(target));
        const auto now = how_.save(world_);  // what a replay that fails leaves
        if (!how_.restore(world_, image->second)) return false;
        for (std::int64_t at = image->first; at < target; ++at) {
            const auto [first, last] = std::ranges::equal_range(at_, at);
            if (!how_.advance(world_, std::span<const Input>(given_).subspan(static_cast<std::size_t>(first - at_.begin()), static_cast<std::size_t>(last - first)))) {
                (void)how_.restore(world_, now);
                return false;
            }
        }
        // What came after the frame (inputs given at it too) is another branch's.
        const auto kept = std::ranges::lower_bound(at_, target) - at_.begin();
        at_.erase(at_.begin() + kept, at_.end());
        given_.erase(given_.begin() + kept, given_.end());
        images_.erase(images_.upper_bound(target), images_.end());
        queued_.clear();
        return true;
    }

private:
    G                                                how_;
    World                                            world_;
    std::int64_t                                     keep_, every_;
    std::map<std::int64_t, typename G::Image>        images_;  // frame → the world's image there
    std::vector<std::int64_t>                        at_;      // each given input's frame, ascending
    std::vector<Input>                               given_;   // since the earliest image
    std::vector<Input>                               queued_;  // for the next step
};

// What a simulation promises (D-133 §4, contract 4): four axes, each a
// simulation, a scene or a solver family declares. Authoritative state — what
// a rollback or an agent's replay relies on — runs at `cross_platform` or
// `fixed_point` determinism on `cpu_reference`; a cosmetic effect may take
// any backend and no determinism.
enum class Fidelity : std::uint8_t { cosmetic, plausible, accurate };
enum class Determinism : std::uint8_t {
    none,            // may differ run to run (unordered GPU reductions)
    same_binary,     // the same build on the same machine: the same bits
    cross_platform,  // every platform, compiler and the Web: the same bits
    fixed_point      // integer arithmetic throughout
};
enum class Backend : std::uint8_t { cpu_reference, simd, gpu };
struct Tier {
    Fidelity    fidelity = Fidelity::plausible;
    Determinism determinism = Determinism::cross_platform;
    Backend     backend = Backend::cpu_reference;
    std::int32_t substeps = 1;  // within a step
    friend constexpr bool operator==(const Tier& a, const Tier& b) noexcept {
        return a.fidelity == b.fidelity && a.determinism == b.determinism && a.backend == b.backend && a.substeps == b.substeps;
    }
};
// A tier whose state a rollback or a replay may rely on.
[[nodiscard]] constexpr bool authoritative(const Tier& tier) noexcept {
    return (tier.determinism == Determinism::cross_platform || tier.determinism == Determinism::fixed_point) && tier.backend == Backend::cpu_reference;
}
[[nodiscard]] constexpr std::string_view name(Fidelity f) noexcept {
    switch (f) { case Fidelity::cosmetic: return "cosmetic"; case Fidelity::plausible: return "plausible"; case Fidelity::accurate: return "accurate"; }
    return "?";
}
[[nodiscard]] constexpr std::string_view name(Determinism d) noexcept {
    switch (d) {
        case Determinism::none: return "none";
        case Determinism::same_binary: return "same_binary";
        case Determinism::cross_platform: return "cross_platform";
        case Determinism::fixed_point: return "fixed_point";
    }
    return "?";
}
[[nodiscard]] constexpr std::string_view name(Backend b) noexcept {
    switch (b) { case Backend::cpu_reference: return "cpu_reference"; case Backend::simd: return "simd"; case Backend::gpu: return "gpu"; }
    return "?";
}

}  // namespace mlibs::simulation
