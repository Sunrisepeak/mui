module hanim.skeleton;

import std;
import mlibs.hash;
import mlibs.time;
import hanim.machine;

namespace hanim::skeleton {

namespace {

// Where a clip is `seconds` on from `time`: round again from the start when it loops (the laps through its end
// counted), held at its end when it does not.
struct Advanced {
    float         time = 0;
    std::uint32_t laps = 0;
};
Advanced advanced(float time, float seconds, float duration, bool loop) noexcept {
    if (!(duration > 0)) return {0, 0};
    float next = time + seconds;
    if (!loop) return {std::clamp(next, 0.0f, duration), 0};
    std::uint32_t laps = 0;
    if (next >= duration) {
        const float whole = std::floor(next / duration);
        laps = static_cast<std::uint32_t>(whole);
        next = std::fmod(next, duration);
    }
    if (next < 0) next = std::fmod(next, duration) + duration;
    return {next, laps};
}

void put_choice(Image& image, const Choice& choice) {
    image.put(choice.count);
    for (std::uint32_t index = 0; index < choice.count; ++index) image.put(choice.playing[index]);
}
bool take_choice(Reading& reading, Choice& choice) {
    if (!reading.take(choice.count) || choice.count > Choice::most) return false;
    for (std::uint32_t index = 0; index < choice.count; ++index)
        if (!reading.take(choice.playing[index])) return false;
    return true;
}

// Field by field: no padding in what is fingerprinted.
void put_pose(Image& image, std::span<const Transform> pose) {
    for (const Transform& joint : pose) image.put(joint.translation), image.put(joint.rotation), image.put(joint.scale);
}
bool take_pose(Reading& reading, std::span<Transform> pose) {
    for (Transform& joint : pose)
        if (!reading.take(joint.translation) || !reading.take(joint.rotation) || !reading.take(joint.scale)) return false;
    return true;
}

// ── a critically damped spring ───────────────────────────────────────────

constexpr float settles = 6.64f;  // of the spring's own time: what started at rest is within 1 % of where it goes

// Its exact step from any distance and speed: d(t) = (d + (v + d·y)·t)·e^(−y·t).
struct Decay {
    float left, pull, seconds;
    double exact;
    Decay(float pull_, float seconds_) noexcept : left(static_cast<float>(mlibs::math::det::exp(-static_cast<double>(pull_) * seconds_))), pull(pull_), seconds(seconds_), exact(mlibs::math::det::exp(-static_cast<double>(pull_) * seconds_)) {}
    void step(Vec3& distance, Vec3& speed) const noexcept {
        const Vec3 both = speed + distance * pull;
        distance = (distance + both * seconds) * left;
        speed = (speed - both * (pull * seconds)) * left;
    }
    // What the distance adds up to over the step (a speed left over: how far it takes).
    [[nodiscard]] Vec3 over(Vec3 distance, Vec3 speed) const noexcept {
        const Vec3 both = speed + distance * pull;
        const double y = pull, first = (1 - exact) / y, second = (1 - exact * (1 + y * seconds)) / (y * y);
        return distance * static_cast<float>(first) + both * static_cast<float>(second);
    }
};
// Too little to see: a hundredth of a millimetre, of a milliradian.
constexpr float nothing = 1e-5f;
bool still(Vec3 what) noexcept { return std::abs(what.x) < nothing && std::abs(what.y) < nothing && std::abs(what.z) < nothing; }

}  // namespace

// ── a pose gone over by its own inertia ──────────────────────────────────

void Inertia::start(std::span<const Transform> earlier, std::span<const Transform> shown, float gap, std::span<const Transform> next, std::span<const Transform> after, float step, float seconds) {
    apart_.resize(shown.size());
    running_ = seconds > 0;
    if (!running_) return;
    pull_ = settles / seconds;
    const bool moved = gap > 0, moves = step > 0;
    const float back = moves ? gap / step : 0.0f;  // the next pose's own step, taken back over the gap
    for (std::size_t joint = 0; joint < shown.size(); ++joint) {
        const Transform &was = earlier[joint], &here = shown[joint], &there = next[joint], &then = after[joint];
        Apart& apart = apart_[joint];
        const Quat turn = aligned(mlibs::math::normalized(here.rotation * conjugate(there.rotation)), Quat{});
        apart = {.moved = here.translation - there.translation, .turned = mlibs::math::log(turn), .scaled = here.scale - there.scale};
        if (!moved) {
            // Nothing is known of how it moved: it goes with what plays from here.
            continue;
        }
        // How far apart they were `gap` seconds ago, the next pose going as it goes now: the change since is the speed.
        const Vec3 half = moves ? mlibs::math::log(aligned(mlibs::math::normalized(then.rotation * conjugate(there.rotation)), Quat{})) * -back : Vec3{};
        const Quat before = mlibs::math::normalized(mlibs::math::exp(half) * there.rotation);
        const Vec3 moved_then = was.translation - (there.translation - (then.translation - there.translation) * back);
        const Vec3 scaled_then = was.scale - (there.scale - (then.scale - there.scale) * back);
        const Vec3 turned_then = mlibs::math::log(aligned(mlibs::math::normalized(was.rotation * conjugate(before)), turn));
        const float rate = 1 / gap;
        apart.moving = (apart.moved - moved_then) * rate, apart.turning = (apart.turned - turned_then) * rate, apart.scaling = (apart.scaled - scaled_then) * rate;
    }
}

void Inertia::advance(float seconds) noexcept {
    if (!running_ || !(seconds > 0)) return;
    const Decay decay(pull_, seconds);
    bool left = false;
    for (Apart& apart : apart_) {
        decay.step(apart.moved, apart.moving), decay.step(apart.turned, apart.turning), decay.step(apart.scaled, apart.scaling);
        left = left || !still(apart.moved) || !still(apart.turned) || !still(apart.scaled) || !still(apart.moving) || !still(apart.turning) || !still(apart.scaling);
    }
    running_ = left;
}

void Inertia::apply(std::span<Transform> pose) const noexcept {
    if (!running_) return;
    for (std::size_t joint = 0; joint < std::min(pose.size(), apart_.size()); ++joint) {
        const Apart& apart = apart_[joint];
        Transform& one = pose[joint];
        one = {.translation = one.translation + apart.moved, .rotation = mlibs::math::normalized(mlibs::math::exp(apart.turned) * one.rotation), .scale = one.scale + apart.scaled};
    }
}

void Inertia::save(Image& image) const {
    image.put(static_cast<std::uint8_t>(running_));
    if (!running_) return;
    image.put(pull_);
    for (const Apart& apart : apart_) image.put(apart);
}

bool Inertia::restore(Reading& reading, std::size_t joints) {
    std::uint8_t running = 0;
    if (!reading.take(running) || running > 1) return false;
    running_ = running == 1;
    if (!running_) return true;
    apart_.resize(joints);
    if (!reading.take(pull_)) return false;
    for (Apart& apart : apart_)
        if (!reading.take(apart)) return false;
    return true;
}

// ── the player ───────────────────────────────────────────────────────────

Player::Player(std::shared_ptr<const Rig> rig, bool inertial) : rig_(std::move(rig)), inertial_(inertial) {
    const std::size_t joints = rig_->skeleton.size();
    pose_.assign(rig_->skeleton.rest().begin(), rig_->skeleton.rest().end());
    scratch_.resize(joints), other_.resize(joints);
    weights_.resize(joints);
    model_.resize(joints), skin_.resize(joints);
    if (inertial_) shown_.resize(joints), earlier_.resize(joints);
    evaluate();
}

std::expected<void, Error> Player::layer(std::size_t index, const Layer& layer) {
    if (index >= layers) return std::unexpected(Error{std::format("layer {}: there are {} (0 … {})", index, layers, layers - 1)});
    if (layer.weight > 0 && layer.clip >= rig_->clips.size()) return std::unexpected(Error{std::format("no clip {}: the rig has {}", layer.clip, rig_->clips.size())});
    if (layer.mask && *layer.mask >= rig_->skeleton.size()) return std::unexpected(Error{std::format("no joint {}: the skeleton has {}", *layer.mask, rig_->skeleton.size())});
    if (!std::isfinite(layer.weight) || !std::isfinite(layer.speed) || !std::isfinite(layer.time)) return std::unexpected(Error{"a layer's weight, speed and time are numbers"});
    layers_[index] = layer;
    layers_[index].weight = std::clamp(layer.weight, 0.0f, 1.0f);
    prepare(index);
    evaluate();
    return {};
}

// What a layer needs that does not change while it plays: its mask, and for one that adds, its clip's first moment.
void Player::prepare(std::size_t index) {
    const Layer& layer = layers_[index];
    masks_[index] = layer.weight > 0 && layer.mask ? rig_->skeleton.mask(*layer.mask, 1.0f) : std::vector<float>{};
    references_[index].clear();
    if (layer.weight > 0 && layer.additive) {
        references_[index].resize(rig_->skeleton.size());
        sample(rig_->clips[layer.clip], rig_->skeleton, 0.0f, references_[index]);
    }
}

void Player::apply(const Choice& choice, float seconds) {
    chosen_ = choice;
    for (Layer& layer : layers_) {
        if (layer.weight <= 0) continue;
        const Clip& clip = rig_->clips[layer.clip];
        layer.time = advanced(layer.time, seconds * layer.speed, clip.duration, layer.loop).time;
    }
    // Root motion: each clip playing moves the character by what its root moved over the step, by its weight; one that
    // stays where it is (an idle) moves it by nothing, by its own.
    Motion moved;
    float total = 0;
    bool moves = false;
    for (std::uint32_t index = 0; index < choice.count; ++index) {
        const Playing& playing = choice.playing[index];
        if (playing.weight <= 0) continue;
        const Clip& clip = rig_->clips[playing.clip];
        const Motion step = motion(clip, rig_->skeleton, playing.before, playing.time, playing.laps);
        moves = moves || clip.root_motion.has_value();
        total += playing.weight;
        const float share = playing.weight / total;
        moved = {.moved = mlibs::math::mix(moved.moved, step.moved, share), .turned = mlibs::math::mix(moved.turned, step.turned, share)};
    }
    if (inertial_) {
        if (choice.inertial > 0 && kept_ > 0) {
            mixed(choice, &Playing::before, other_), mixed(choice, &Playing::time, pose_);
            inertia_.start(earlier_, shown_, kept_ > 1 ? gap_ : 0.0f, other_, pose_, seconds, choice.inertial);
            // The speed it went at, over the one it goes at now, slows down to nothing as the pose goes over.
            const Speed now = seconds > 0 ? Speed{moved.moved * (1 / seconds), mlibs::math::log(aligned(moved.turned, Quat{})) * (1 / seconds)} : Speed{};
            left_ = {went_.along - now.along, went_.turning - now.turning}, slowing_ = {};
            braking_ = settles / choice.inertial;
        }
        if (braking_ > 0 && seconds > 0) moved = carried(moved, seconds), moves = true;
        if (seconds > 0) {
            went_ = {moved.moved * (1 / seconds), mlibs::math::log(aligned(moved.turned, Quat{})) * (1 / seconds)};
            inertia_.advance(seconds);
            std::swap(earlier_, shown_);  // `evaluate` writes what is shown now
            gap_ = seconds, kept_ = std::min(kept_ + 1, 2u);
        }
    }
    if (moves) placed_ = placed_.then(moved);
    evaluate();
}

Motion Player::carried(const Motion& moved, float seconds) noexcept {
    const Decay decay(braking_, seconds);
    const Vec3 along = decay.over(left_.along, slowing_.along), turning = decay.over(left_.turning, slowing_.turning);
    decay.step(left_.along, slowing_.along), decay.step(left_.turning, slowing_.turning);
    if (still(left_.along) && still(left_.turning) && still(slowing_.along) && still(slowing_.turning)) braking_ = 0;
    return {.moved = moved.moved + along, .turned = mlibs::math::normalized(moved.turned * mlibs::math::exp(turning))};
}

// Each by its weight over the weights so far, in order.
void Player::mixed(const Choice& choice, float Playing::* at, std::span<Transform> out) {
    const Skeleton& skeleton = rig_->skeleton;
    float total = 0;
    bool any = false;
    for (std::uint32_t index = 0; index < choice.count; ++index) {
        const Playing& playing = choice.playing[index];
        if (playing.weight <= 0 || playing.clip >= rig_->clips.size()) continue;
        total += playing.weight;
        if (!any) {
            sample(rig_->clips[playing.clip], skeleton, playing.*at, out);
            any = true;
            continue;
        }
        sample(rig_->clips[playing.clip], skeleton, playing.*at, scratch_);
        blend(out, scratch_, playing.weight / total, out);
    }
    if (!any) std::ranges::copy(skeleton.rest(), out.begin());
}

void Player::evaluate() {
    const Skeleton& skeleton = rig_->skeleton;
    mixed(chosen_, &Playing::time, pose_);
    if (inertial_) {
        inertia_.apply(pose_);
        std::ranges::copy(pose_, shown_.begin());
    }
    for (std::size_t index = 0; index < layers; ++index) {
        const Layer& layer = layers_[index];
        if (layer.weight <= 0) continue;
        sample(rig_->clips[layer.clip], skeleton, layer.time, scratch_);
        const std::span<const float> mask = masks_[index];
        if (layer.additive) {
            difference(scratch_, references_[index], other_);
            add(pose_, other_, layer.weight, mask, pose_);
        } else if (!mask.empty()) {
            for (std::size_t joint = 0; joint < weights_.size(); ++joint) weights_[joint] = mask[joint] * layer.weight;
            blend(pose_, scratch_, weights_, pose_);
        } else {
            blend(pose_, scratch_, layer.weight, pose_);
        }
    }
    hanim::skeleton::model(skeleton, pose_, model_);
    hanim::skeleton::skin(skeleton, model_, skin_);
}

Mat4 Player::world(std::uint32_t joint) const noexcept {
    const Mat4 placed = mlibs::math::translation(placed_.moved) * mlibs::math::rotation(placed_.turned);
    return joint < model_.size() ? placed * model_[joint] : placed;
}

void Player::save(Image& image) const {
    for (const Layer& layer : layers_) {
        image.put(layer.clip), image.put(layer.weight), image.put(layer.speed), image.put(layer.loop), image.put(layer.additive);
        image.put(layer.mask.value_or(any_state)), image.put(layer.time);
    }
    put_choice(image, chosen_);
    image.put(placed_);
    if (!inertial_) return;
    image.put(kept_), image.put(gap_);
    put_pose(image, earlier_);  // the one shown is made again from what is here
    image.put(went_), image.put(left_), image.put(slowing_), image.put(braking_);
    inertia_.save(image);
}

bool Player::restore(Reading& reading) {
    for (Layer& layer : layers_) {
        std::uint32_t mask = any_state;
        if (!reading.take(layer.clip) || !reading.take(layer.weight) || !reading.take(layer.speed) || !reading.take(layer.loop) || !reading.take(layer.additive) ||
            !reading.take(mask) || !reading.take(layer.time))
            return false;
        layer.mask = mask == any_state ? std::nullopt : std::optional<std::uint32_t>(mask);
        if (layer.weight > 0 && (layer.clip >= rig_->clips.size() || (layer.mask && *layer.mask >= rig_->skeleton.size()))) return false;
    }
    if (!take_choice(reading, chosen_) || !reading.take(placed_)) return false;
    if (inertial_ && (!reading.take(kept_) || !reading.take(gap_) || !take_pose(reading, earlier_) || !reading.take(went_) || !reading.take(left_) || !reading.take(slowing_) || !reading.take(braking_) ||
                      !inertia_.restore(reading, rig_->skeleton.size())))
        return false;
    for (std::size_t index = 0; index < layers; ++index) prepare(index);
    for (std::uint32_t index = 0; index < chosen_.count; ++index)
        if (chosen_.playing[index].clip >= rig_->clips.size()) return false;
    evaluate();
    return true;
}

// ── the state machine ────────────────────────────────────────────────────

std::expected<void, Error> Machine::check(const Rig& rig) const {
    if (states.empty()) return std::unexpected(Error{"a machine has at least one state"});
    if (initial >= states.size()) return std::unexpected(Error{std::format("initial state {}: there are {}", initial, states.size())});
    for (std::size_t index = 0; index < states.size(); ++index) {
        if (states[index].space && *states[index].space >= spaces.size())
            return std::unexpected(Error{std::format("state {} ({}) plays blend space {}: there are {}", index, states[index].name, *states[index].space, spaces.size())});
        if (states[index].space && !(states[index].speed > 0)) return std::unexpected(Error{std::format("state {} ({}): a blend space's speed is above 0", index, states[index].name)});
        if (!states[index].space && states[index].clip >= rig.clips.size()) return std::unexpected(Error{std::format("state {} ({}) plays clip {}: the rig has {}", index, states[index].name, states[index].clip, rig.clips.size())});
        if (!std::isfinite(states[index].speed)) return std::unexpected(Error{std::format("state {} ({}): its speed is not a number", index, states[index].name)});
    }
    for (std::size_t index = 0; index < spaces.size(); ++index)
        for (const std::uint32_t parameter : {spaces[index].across, spaces[index].along.value_or(spaces[index].across)})
            if (parameter >= parameters.size())
                return std::unexpected(Error{std::format("blend space {} ({}) follows parameter {}: there are {}", index, spaces[index].name, parameter, parameters.size())});
    for (std::size_t index = 0; index < transitions.size(); ++index) {
        const Transition& transition = transitions[index];
        if ((transition.from != any_state && transition.from >= states.size()) || transition.to >= states.size())
            return std::unexpected(Error{std::format("transition {} names a state that is not there", index)});
        if (!(transition.fade >= 0)) return std::unexpected(Error{std::format("transition {}: a fade below 0", index)});
        for (const Condition& condition : transition.when)
            if (condition.kind != Condition::Kind::ended && condition.parameter >= parameters.size())
                return std::unexpected(Error{std::format("transition {} asks parameter {}: there are {}", index, condition.parameter, parameters.size())});
    }
    return {};
}

bool Machine::inertial() const noexcept { return std::ranges::any_of(transitions, &Transition::inertial); }

std::optional<std::uint32_t> Machine::state(std::string_view name) const noexcept {
    for (std::size_t index = 0; index < states.size(); ++index)
        if (states[index].name == name) return static_cast<std::uint32_t>(index);
    return std::nullopt;
}
std::optional<std::uint32_t> Machine::parameter(std::string_view name) const noexcept {
    for (std::size_t index = 0; index < parameters.size(); ++index)
        if (parameters[index] == name) return static_cast<std::uint32_t>(index);
    return std::nullopt;
}

// ── the machine on hanim's ───────────────────────────────────────────────
//
// The chart: the root holds one atomic state a machine state (`s<index>`), the first one named the initial; a
// parameter is a number input (`p<index>`); a transition is the chart's, one from each state it leaves (the ones that
// leave "any state": each, but into itself), in the order given, which is the order they are tried in; `ended` is the
// dwell of the clip's length at the state's speed. What is not a condition (`go`) is an event to each state
// (`go<index>`), with the fade the input `fade` has at that instant.

namespace sc = mlibs::statechart;
namespace hm = hanim::machine;

constexpr std::uint32_t not_a_machine_transition = 0xfffffffeu;

struct Compiled {
    std::shared_ptr<const hm::Description>  description;
    std::vector<std::uint32_t>              of_chart;  // a chart transition's machine transition (not_a_machine_transition: a `go`)
    std::vector<sc::InputId>                inputs;    // by parameter
    sc::InputId                             fade{};
    std::vector<sc::EventId>                go;        // by state
    std::vector<std::vector<std::uint32_t>> triggers;  // by machine transition: the parameters whose triggers it takes
    std::vector<Space>                      spaces;    // the machine's blend spaces
};

namespace {

constexpr sc::StateId chart_state(std::uint32_t state) noexcept { return sc::StateId{static_cast<std::uint16_t>(state + 1)}; }

// What a character keeps of its writes: the last two seconds, a checkpoint every 256 writes, no marks (it is never sought back).
sc::Retention retention() { return {.keep = sc::flicks(2.0), .every = 256}; }

}  // namespace

std::expected<std::shared_ptr<const Compiled>, Error> compile(const Machine& machine, const Rig& rig) {
    if (auto checked = machine.check(rig); !checked) return std::unexpected(checked.error());
    if (machine.states.size() > 60000 || machine.parameters.size() > 60000 || machine.transitions.size() > 4000)
        return std::unexpected(Error{"a machine with more than 60000 states or parameters, or 4000 transitions"});
    sc::Builder chart;
    auto made = std::make_shared<Compiled>();
    for (const BlendSpace& space : machine.spaces) {
        auto ready = Space::make(space, rig);
        if (!ready) return std::unexpected(ready.error());
        made->spaces.push_back(std::move(*ready));
    }
    for (std::size_t index = 0; index < machine.parameters.size(); ++index) made->inputs.push_back(chart.number(std::format("p{}", index)));
    made->fade = chart.number("fade", 0.2);
    for (std::size_t index = 0; index < machine.states.size(); ++index) {
        chart.state(std::format("s{}", index));
        made->go.push_back(chart.event(std::format("go{}", index)));
    }
    chart.initial(sc::root, chart_state(machine.initial));
    auto description = std::make_shared<hm::Description>();
    description->plays.resize(machine.states.size() + 1);
    for (std::size_t index = 0; index < machine.states.size(); ++index) {
        const State& state = machine.states[index];
        const float duration = state.space ? 0.0f : rig.clips[state.clip].duration;
        hm::Play play{.source = static_cast<std::uint32_t>(index), .speed = state.speed, .loop = state.loop};
        if (duration > 0) play.length = hanim::seconds{duration};
        description->plays[index + 1] = play;
    }
    made->triggers.resize(machine.transitions.size());
    for (std::size_t index = 0; index < machine.transitions.size(); ++index) {
        const Transition& transition = machine.transitions[index];
        for (const Condition& condition : transition.when)
            if (condition.kind == Condition::Kind::trigger) made->triggers[index].push_back(condition.parameter);
        for (std::uint32_t from = 0; from < machine.states.size(); ++from) {
            if (transition.from == any_state ? transition.to == from : transition.from != from) continue;
            sc::Transition built{.from = chart_state(from), .to = chart_state(transition.to)};
            for (const Condition& condition : transition.when) {
                if (condition.kind == Condition::Kind::ended) {
                    const State& state = machine.states[from];
                    if (state.space)
                        return std::unexpected(Error{std::format("transition {} waits for state {} to end: a blend space goes round and has no end; leave it by a parameter or a trigger", index, state.name)});
                    built.after = sc::flicks(rig.clips[state.clip].duration / std::max(1e-6f, std::abs(state.speed)));
                    continue;
                }
                const sc::InputId input = made->inputs[condition.parameter];
                sc::Condition one;
                switch (condition.kind) {
                    case Condition::Kind::above: one = sc::Condition::compare(input, sc::Compare::greater, condition.value); break;
                    case Condition::Kind::below: one = sc::Condition::compare(input, sc::Compare::less, condition.value); break;
                    default: one = sc::Condition::compare(input, sc::Compare::not_equal, 0.0); break;
                }
                built.when = built.when.always() ? std::move(one) : (std::move(built.when) && std::move(one));
            }
            chart.transition(built);
            made->of_chart.push_back(static_cast<std::uint32_t>(index));
            // An inertial one hands over at once: what is left of the pose before is the player's.
            description->blends.push_back({.fade = hanim::seconds{transition.inertial ? 0.0f : transition.fade}, .ease = transition.ease});
        }
    }
    // A cut to a state, from any other (and from itself: it starts again).
    for (std::uint32_t to = 0; to < machine.states.size(); ++to)
        for (const sc::StateId from : {sc::root, chart_state(to)}) {
            chart.transition({.from = from, .to = chart_state(to), .on = made->go[to]});
            made->of_chart.push_back(not_a_machine_transition);
            description->blends.push_back({.fade = hanim::seconds{0.2}, .fade_input = made->fade});
        }
    auto built = chart.build();
    if (!built) return std::unexpected(Error{built.error().text()});
    description->chart = std::move(*built);
    if (auto checked = hm::check(*description); !checked) return std::unexpected(Error{checked.error().text()});
    made->description = std::move(description);
    return made;
}

MachineStage::MachineStage(std::shared_ptr<const Machine> machine, std::shared_ptr<const Compiled> compiled) : machine_(std::move(machine)), compiled_(std::move(compiled)) {
    values_.assign(machine_->parameters.size(), 0.0f);
    if (!compiled_) return;
    auto started = hm::Machine::start(compiled_->description, retention(), false);
    if (!started) return;
    run_.emplace(std::move(*started));
    run_->reserve(64);
}

std::uint32_t MachineStage::current() const noexcept {
    const auto head = run_ ? run_->head() : std::nullopt;
    return head ? head->state.index - 1u : machine_->initial;
}

float MachineStage::played() const noexcept {
    const auto head = run_ ? run_->head() : std::nullopt;
    return head ? static_cast<float>(mlibs::time::to_seconds(run_->instant() - run_->run().entered(head->state))) : 0.0f;
}

float MachineStage::faded() const noexcept {
    const auto head = run_ ? run_->head() : std::nullopt;
    return head ? static_cast<float>(head->progress) : 1.0f;
}

void MachineStage::write(std::uint32_t parameter, float value) {
    values_[parameter] = value;
    if (run_ && run_->run().value(compiled_->inputs[parameter]) != static_cast<double>(value)) static_cast<void>(run_->set(compiled_->inputs[parameter], static_cast<double>(value)));
}

void MachineStage::took(std::uint64_t step) {
    // A trigger's condition cleared when its transition was taken: that write may take more, which clear theirs.
    for (int round = 0; round < 64; ++round) {
        std::array<std::uint32_t, 32> cleared{};
        std::size_t count = 0;
        const sc::Chart& chart = compiled_->description->chart;
        for (const sc::Taken& taken : run_->run().taken()) {
            const std::uint32_t which = compiled_->of_chart[taken.transition];
            if (which == not_a_machine_transition) continue;
            const sc::Transition& moved = chart.transitions()[taken.transition];
            last_ = {.transition = which, .from = moved.from.index - 1u, .to = moved.to.index - 1u, .step = step};
            if (machine_->transitions[which].inertial) cut_ = machine_->transitions[which].fade;
            for (const std::uint32_t parameter : compiled_->triggers[which])
                if (count < cleared.size()) cleared[count++] = parameter;
        }
        // The triggers a step consumed, cleared together: one write at its instant (whatever they take, taken once).
        std::array<sc::Write, 32> writes{};
        std::size_t changed = 0;
        for (std::size_t index = 0; index < count; ++index) {
            values_[cleared[index]] = 0.0f;
            const sc::InputId input = compiled_->inputs[cleared[index]];
            if (run_->run().value(input) != 0.0 && std::ranges::none_of(std::span(writes.data(), changed), [&](const sc::Write& one) { return one.input == input; }))
                writes[changed++] = {.input = input, .value = 0.0};
        }
        if (changed == 0) return;
        static_cast<void>(run_->apply(std::span<const sc::Write>(writes.data(), changed)));
    }
}

std::expected<void, Error> MachineStage::set(std::string_view parameter, float value) {
    const auto index = machine_->parameter(parameter);
    if (!index) return std::unexpected(Error{std::format("no parameter {}", parameter)});
    if (!std::isfinite(value)) return std::unexpected(Error{"a parameter's value is a number"});
    write(*index, value);
    if (run_) took(steps_ + 1);
    return {};
}

std::expected<void, Error> MachineStage::go(std::string_view state, float fade, bool inertial) {
    const auto index = machine_->state(state);
    if (!index) return std::unexpected(Error{std::format("no state {}", state)});
    if (!(fade >= 0) || !std::isfinite(fade)) return std::unexpected(Error{"a fade is 0 seconds or more"});
    if (inertial && !machine_->inertial()) return std::unexpected(Error{"an inertial change goes on from the poses last shown, and a character keeps them where a transition of its machine is inertial: make one so, or mix"});
    if (!run_) return {};
    last_ = {.transition = any_state, .from = current(), .to = *index, .step = steps_};
    if (inertial) cut_ = std::exchange(fade, 0.0f);
    if (run_->run().value(compiled_->fade) != static_cast<double>(fade)) static_cast<void>(run_->set(compiled_->fade, static_cast<double>(fade)));
    static_cast<void>(run_->send(compiled_->go[*index]));
    took(steps_);
    return {};
}

void MachineStage::advance(const Rig& rig, float step, Choice& choice) {
    if (!run_) return;
    ++steps_;
    run_->advance(hanim::seconds{step});
    took(steps_);
    choice.inertial = std::exchange(cut_, 0.0f);
    std::array<Seen, sources> now{};
    std::uint32_t count = 0;
    for (const hm::Source& source : run_->sources()) {
        if (count == sources) break;
        const State& state = machine_->states[source.source];
        const double elapsed = source.elapsed.count();
        const Seen* before = nullptr;
        for (std::uint32_t index = 0; index < seen_count_; ++index)
            if (seen_[index].state == source.source && seen_[index].entered == source.entered) before = &seen_[index];
        if (state.space) {
            now[count] = {.state = source.source, .entered = source.entered, .elapsed = elapsed};
            mixed(machine_->spaces[*state.space], compiled_->spaces[*state.space], before, state.speed, static_cast<float>(source.weight), now[count], choice);
            ++count;
            continue;
        }
        const float duration = rig.clips[state.clip].duration;
        const float time = duration > 0 ? static_cast<float>(source.time.count()) : 0.0f;
        std::uint32_t laps = 0;
        if (duration > 0 && state.loop) {
            const double lap_now = std::floor(elapsed / duration), lap_before = before ? std::floor(before->elapsed / duration) : 0.0;
            laps = lap_now > lap_before ? static_cast<std::uint32_t>(lap_now - lap_before) : 0u;
        }
        choice.push({.clip = state.clip, .time = time, .before = before ? before->time : 0.0f, .laps = laps, .weight = static_cast<float>(source.weight)});
        now[count++] = {.state = source.source, .entered = source.entered, .elapsed = elapsed, .time = time};
    }
    seen_ = now;
    seen_count_ = count;
}

void MachineStage::mixed(const BlendSpace& space, const Space& made, const Seen* before, double speed, float weight, Seen& now, Choice& choice) const {
    const mlibs::math::Vec2 asked{values_[space.across], space.along ? values_[*space.along] : 0.0f};
    const double since = now.elapsed - (before ? before->elapsed : 0.0);
    now.place = asked;
    if (before && space.settle > 0) {
        const auto left = static_cast<float>(mlibs::math::det::exp(-mlibs::math::det::ln2 * since / space.settle));
        now.place = {asked.x + (before->place.x - asked.x) * left, asked.y + (before->place.y - asked.y) * left};
    }
    const Space::Shares shares = made.at(now.place);
    const double from = before ? before->phase : 0.0, to = made.advanced(from, shares, since * speed);
    for (std::uint32_t index = 0; index < shares.count; ++index) {
        const std::uint32_t sample = shares.samples[index];
        const double duration = made.duration(sample), was = made.seconds(sample, from), is = made.seconds(sample, to);
        const double laps_before = std::floor(was / duration), laps = std::floor(is / duration);
        choice.push({.clip = space.samples[sample].clip,
                     .time = static_cast<float>(is - laps * duration),
                     .before = static_cast<float>(was - laps_before * duration),
                     .laps = static_cast<std::uint32_t>(laps - laps_before),
                     .weight = weight * shares.weights[index]});
    }
    now.phase = to - std::floor(to / made.round()) * made.round();
}

void MachineStage::save(Image& image) const {
    image.put(static_cast<std::uint32_t>(values_.size()));
    for (const float value : values_) image.put(value);
    image.put(steps_);
    image.put(last_.transition), image.put(last_.from), image.put(last_.to), image.put(last_.step);
    if (inertial()) image.put(cut_);
    image.put(seen_count_);
    // Field by field: no padding in what is fingerprinted.
    for (std::uint32_t index = 0; index < seen_count_; ++index) {
        const Seen& seen = seen_[index];
        image.put(seen.state), image.put(seen.entered), image.put(seen.elapsed), image.put(seen.time);
        if (machine_->states[seen.state].space) image.put(seen.phase), image.put(seen.place.x), image.put(seen.place.y);
    }
    image.put(static_cast<std::uint8_t>(run_.has_value()));
    if (!run_) return;
    const hm::Image taken = run_->image();
    image.put(taken.now);
    image.put(static_cast<std::uint32_t>(taken.run.active.size()));
    for (std::size_t index = 0; index < taken.run.active.size(); ++index) image.put(taken.run.active[index]), image.put(taken.run.entered[index]);
    image.put(static_cast<std::uint32_t>(taken.run.values.size()));
    for (const double value : taken.run.values) image.put(value);
    const auto& entries = taken.layers.front();
    image.put(static_cast<std::uint32_t>(entries.size()));
    for (const hm::Fade& entry : entries) image.put(entry.state.index), image.put(entry.at), image.put(entry.fade), image.put(entry.ease.kind), image.put(entry.ease.p);
}

bool MachineStage::restore(Reading& reading) {
    std::uint32_t parameters = 0;
    if (!reading.take(parameters) || parameters != machine_->parameters.size()) return false;
    for (float& value : values_)
        if (!reading.take(value)) return false;
    if (!reading.take(steps_) || !reading.take(last_.transition) || !reading.take(last_.from) || !reading.take(last_.to) || !reading.take(last_.step)) return false;
    if (inertial() && !reading.take(cut_)) return false;
    if (!reading.take(seen_count_) || seen_count_ > sources) return false;
    for (std::uint32_t index = 0; index < seen_count_; ++index) {
        Seen& seen = seen_[index];
        if (!reading.take(seen.state) || !reading.take(seen.entered) || !reading.take(seen.elapsed) || !reading.take(seen.time) || seen.state >= machine_->states.size()) return false;
        if (machine_->states[seen.state].space && (!reading.take(seen.phase) || !reading.take(seen.place.x) || !reading.take(seen.place.y) || !std::isfinite(seen.phase))) return false;
    }
    std::uint8_t has = 0;
    if (!reading.take(has) || has != static_cast<std::uint8_t>(run_.has_value())) return false;
    if (!run_) return true;
    const sc::Chart& chart = compiled_->description->chart;
    hm::Image image;
    std::uint32_t states = 0, inputs = 0, entries = 0;
    if (!reading.take(image.now) || !reading.take(states) || states != chart.states()) return false;
    image.run.now = image.now;
    image.run.active.resize(states), image.run.entered.resize(states);
    for (std::uint32_t index = 0; index < states; ++index)
        if (!reading.take(image.run.active[index]) || !reading.take(image.run.entered[index])) return false;
    if (!reading.take(inputs) || inputs != chart.inputs()) return false;
    image.run.values.resize(inputs);
    for (double& value : image.run.values)
        if (!reading.take(value)) return false;
    if (!reading.take(entries) || entries == 0 || entries > hm::Machine::most) return false;
    auto& layer = image.layers.emplace_back();
    for (std::uint32_t index = 0; index < entries; ++index) {
        hm::Fade entry;
        if (!reading.take(entry.state.index) || !reading.take(entry.at) || !reading.take(entry.fade) || !reading.take(entry.ease.kind) || !reading.take(entry.ease.p)) return false;
        if (entry.state.index == 0 || entry.state.index > machine_->states.size()) return false;
        layer.push_back(entry);
    }
    auto resumed = hm::Machine::resume(compiled_->description, image, retention(), false);
    if (!resumed) return false;
    run_.emplace(std::move(*resumed));
    run_->reserve(64);
    return true;
}

// ── a crowd ──────────────────────────────────────────────────────────────

Crowd::Crowd(std::shared_ptr<const Rig> rig, std::shared_ptr<const Machine> machine, float step, unsigned workers)
    : rig_(std::move(rig)), machine_(std::move(machine)), step_(step), workers_(workers) {
    if (auto made = compile(*machine_, *rig_)) compiled_ = std::move(*made);
    else refused_ = std::move(made.error());
}

std::uint32_t Crowd::add(const Motion& at) {
    characters_.emplace_back(rig_, MachineStage(machine_, compiled_));
    characters_.back().player.place(at);
    return static_cast<std::uint32_t>(characters_.size() - 1);
}

void Crowd::step() {
    step_all<MachineStage>(characters_, step_, workers_);
    ++steps_;
}

std::vector<std::uint8_t> Crowd::save() const {
    Image image;
    image.put(steps_);
    image.put(static_cast<std::uint32_t>(characters_.size()));
    for (const Character& character : characters_) character.save(image);
    return std::move(image.bytes);
}

std::expected<void, Error> Crowd::restore(std::span<const std::uint8_t> bytes) {
    Reading reading{bytes};
    std::uint64_t steps = 0;
    std::uint32_t count = 0;
    if (!reading.take(steps) || !reading.take(count) || count > (1u << 20)) return std::unexpected(Error{"not a crowd's image"});
    std::vector<Character> characters;
    characters.reserve(count);
    for (std::uint32_t index = 0; index < count; ++index) {
        characters.emplace_back(rig_, MachineStage(machine_, compiled_));
        if (!characters.back().restore(reading)) return std::unexpected(Error{std::format("character {}: not a character's image of this rig and machine", index)});
    }
    if (reading.at != bytes.size()) return std::unexpected(Error{"bytes past the crowd's image"});
    steps_ = steps;
    characters_ = std::move(characters);
    return {};
}

std::uint64_t Crowd::state_hash() const {
    mlibs::hash::Fnv1a hash;
    hash.bytes(std::span<const std::uint8_t>(save()));
    // What a renderer is given, too: every joint's skin matrix.
    for (const Character& character : characters_) hash.bytes(std::as_bytes(character.player.skin()));
    return hash.value();
}

}  // namespace hanim::skeleton
