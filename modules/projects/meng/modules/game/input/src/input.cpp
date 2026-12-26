module meng.input;

import std;

namespace meng {

namespace {

std::int16_t steps(double v) noexcept { return static_cast<std::int16_t>(std::lround(std::clamp(v, -1.0, 1.0) * 32767)); }

}  // namespace

void Sampler::button(std::int32_t index, bool down) {
    if (index < 0 || index >= 32) return;
    const std::uint32_t bit = 1u << index;
    if (down && !(held_ & bit)) held_ |= bit, pressed_ |= bit;
    if (!down && (held_ & bit)) held_ &= ~bit, released_ |= bit;
}

void Sampler::key(mlibs::input::Key pressed, bool down) {
    const bool was = std::ranges::find(keys_down_, pressed) != keys_down_.end();
    if (down == was) return;  // a key's repeat changes nothing
    if (down) keys_down_.push_back(pressed);
    else std::erase(keys_down_, pressed);
    for (const auto& k : b_.bound_keys())
        if (k.source == pressed) {
            if (k.button >= 0) button(k.button, down);
            if (k.axis >= 0 && k.axis < 4) {
                key_axes_[static_cast<std::size_t>(k.axis)] += down ? k.sign : -k.sign;
                if (down) px_ = py_ = -1;  // the last device used steers: the pointer gives way until it moves again
            }
        }
}

void Sampler::pad_button(mlibs::input::GamepadButton pushed, bool down) {
    const auto index = static_cast<std::size_t>(pushed);
    if (index >= mlibs::input::gamepad_buttons) return;
    const std::uint64_t bit = std::uint64_t{1} << index;
    if (down == ((pads_down_ & bit) != 0)) return;  // nothing changed
    pads_down_ = down ? pads_down_ | bit : pads_down_ & ~bit;
    for (const auto& p : b_.bound_pad_buttons())
        if (p.source == pushed) {
            if (p.button >= 0) button(p.button, down);
            if (p.axis >= 0 && p.axis < 4) {
                key_axes_[static_cast<std::size_t>(p.axis)] += down ? p.sign : -p.sign;
                if (down) px_ = py_ = -1;
            }
        }
}

void Sampler::mouse(mlibs::input::MouseButton pushed, bool down) {
    for (const auto& m : b_.bound_mice())
        if (m.source == pushed) this->button(m.button, down);
}

void Sampler::pad_axis(mlibs::input::GamepadAxis axis, double value) {
    if (const auto index = static_cast<std::size_t>(axis); index < pad_axes_.size()) pad_axes_[index] = value;
    if (std::abs(value) > 0.5) px_ = py_ = -1;  // a stick pushed steers, as a key does
}

void Sampler::pointer(double x, double y) {
    if (x < 0 || x > 1 || y < 0 || y > 1) {
        px_ = py_ = -1;
        return;
    }
    px_ = static_cast<std::int16_t>(std::lround(x * 32767));
    py_ = static_cast<std::int16_t>(std::lround(y * 32767));
}

void Sampler::wheel(std::int32_t notches) { wheel_ += notches; }

void Sampler::clear() {
    for (std::int32_t i = 0; i < 32; ++i) button(i, false);
    keys_down_.clear();
    pads_down_ = 0;
    key_axes_ = {};
    pad_axes_ = {};
}

Actions Sampler::sample() {
    Actions a{held_, pressed_, released_, {}, px_, py_, static_cast<std::int16_t>(std::clamp(wheel_, -32767, 32767)), 0};
    wheel_ = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        double v = std::clamp(key_axes_[i], -1, 1);
        for (const auto& p : b_.bound_pad_axes())
            if (const auto axis = static_cast<std::size_t>(p.source);
                p.axis == static_cast<std::int32_t>(i) && axis < pad_axes_.size() && std::abs(pad_axes_[axis]) > 0.15)  // a stick's dead zone
                v = pad_axes_[axis] * p.sign;
        if (const auto across = b_.bound_pointer_x(); across && across->index == static_cast<std::int32_t>(i) && px_ >= 0) v = (px_ / 32767.0) * 2 - 1;
        a.axes[i] = steps(v);
    }
    pressed_ = released_ = 0;
    return a;
}

std::string to_text(std::span<const Actions> frames) {
    std::string s;
    for (const Actions& a : frames)
        s += std::format("{} {} {} {} {} {} {} {} {} {}\n", a.held, a.pressed, a.released, a.axes[0], a.axes[1], a.axes[2], a.axes[3], a.pointer_x, a.pointer_y,
                         a.wheel);
    return s;
}

namespace {

// The frames of `text`, its first line numbered `line + 1` in what is said of a bad one.
std::expected<std::vector<Actions>, std::string> frames_of(std::string_view text, std::size_t line) {
    std::vector<Actions> out;
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        const std::string_view l = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        ++line;
        if (l.empty()) continue;
        std::array<std::int64_t, 10> v{};
        std::size_t at = 0;
        for (std::size_t k = 0; k < v.size(); ++k) {
            while (at < l.size() && l[at] == ' ') ++at;
            const auto r = std::from_chars(l.data() + at, l.data() + l.size(), v[k]);
            if (r.ec != std::errc{}) return std::unexpected(std::format("line {}: ten numbers a frame", line));
            at = static_cast<std::size_t>(r.ptr - l.data());
        }
        Actions a;
        a.held = static_cast<std::uint32_t>(v[0]), a.pressed = static_cast<std::uint32_t>(v[1]), a.released = static_cast<std::uint32_t>(v[2]);
        for (std::size_t i = 0; i < 4; ++i) a.axes[i] = static_cast<std::int16_t>(v[3 + i]);
        a.pointer_x = static_cast<std::int16_t>(v[7]), a.pointer_y = static_cast<std::int16_t>(v[8]), a.wheel = static_cast<std::int16_t>(v[9]);
        out.push_back(a);
    }
    return out;
}

}  // namespace

std::expected<std::vector<Actions>, std::string> from_text(std::string_view text) { return frames_of(text, 0); }

std::string to_recording(std::string_view heading, std::span<const Actions> frames) {
    return heading.empty() ? to_text(frames) : std::format("{}\n{}", heading, to_text(frames));
}

std::expected<Recording, std::string> from_recording(std::string_view text) {
    Recording out;
    std::size_t skipped = 0;
    // A heading is a first line that begins with a letter (a frame begins with a number).
    if (!text.empty() && ((text.front() >= 'a' && text.front() <= 'z') || (text.front() >= 'A' && text.front() <= 'Z'))) {
        const std::size_t end = text.find('\n');
        out.heading = std::string(text.substr(0, end));
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        skipped = 1;
    }
    auto frames = frames_of(text, skipped);
    if (!frames) return std::unexpected(frames.error());
    out.frames = std::move(*frames);
    return out;
}


AgentLane::AgentLane(PlayTier tier, std::int32_t steps_per_second) : tier_(tier), steps_per_second_(std::max(1, steps_per_second)) {}

std::expected<std::int64_t, AgentLane::Refusal> AgentLane::submit(std::int64_t now, std::int64_t seen, Actions actions) {
    if (seen > now) return std::unexpected(Refusal::unseen);
    while (!accepted_.empty() && accepted_.front() <= now - steps_per_second_) accepted_.pop_front();
    if (tier_.actions_per_second > 0 && static_cast<std::int32_t>(accepted_.size()) >= tier_.actions_per_second)
        return std::unexpected(Refusal::too_often);
    accepted_.push_back(now);
    const std::int64_t due = std::max(seen + tier_.reaction_steps, now + 1);
    // Kept in step order; one submitted later for the same step follows it.
    auto at = std::ranges::upper_bound(queue_, due, {}, &Due::step);
    actions.pressed = actions.released = 0;
    queue_.insert(at, {due, actions});
    return due;
}

Actions AgentLane::take(std::int64_t step) {
    const std::uint32_t before = held_.held;
    while (!queue_.empty() && queue_.front().step <= step) {
        held_ = queue_.front().actions;
        queue_.pop_front();
    }
    Actions now = held_;
    now.pressed = now.held & ~before;
    now.released = before & ~now.held;
    return now;
}
}  // namespace meng
