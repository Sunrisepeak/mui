module mlibs.input;

import std;

namespace mlibs::input {

namespace {

constexpr std::array<std::string_view, gamepad_buttons> pad_buttons{
    "south", "east", "west", "north", "back", "guide", "start", "leftStick", "rightStick", "leftShoulder", "rightShoulder",
    "leftTrigger", "rightTrigger", "dpadUp", "dpadDown", "dpadLeft", "dpadRight"};
constexpr std::array<std::string_view, gamepad_axes> pad_axes{"leftX", "leftY", "rightX", "rightY", "leftTrigger", "rightTrigger"};

template <std::size_t N>
std::optional<std::size_t> index_of(const std::array<std::string_view, N>& names, std::string_view s) {
    for (std::size_t i = 0; i < N; ++i)
        if (names[i] == s) return i;
    return std::nullopt;
}

}  // namespace

std::string_view name(GamepadButton b) noexcept {
    const auto i = static_cast<std::size_t>(b);
    return i < pad_buttons.size() ? pad_buttons[i] : std::string_view();
}

std::string_view name(GamepadAxis a) noexcept {
    const auto i = static_cast<std::size_t>(a);
    return i < pad_axes.size() ? pad_axes[i] : std::string_view();
}

std::optional<GamepadButton> parse_gamepad_button(std::string_view text) noexcept {
    if (auto i = index_of(pad_buttons, text)) return static_cast<GamepadButton>(*i);
    return std::nullopt;
}

std::optional<GamepadAxis> parse_gamepad_axis(std::string_view text) noexcept {
    if (auto i = index_of(pad_axes, text)) return static_cast<GamepadAxis>(*i);
    return std::nullopt;
}

// ── GamepadReader ──

namespace {

// Steps of 1/256: exact in binary, so a value survives its JSON form.
float quantise(float v) { return std::round(std::clamp(v, -1.0f, 1.0f) * 256.0f) / 256.0f; }

// A reading past the dead zone, stretched so the zone's edge is 0 and full is 1.
float past(float magnitude, float zone) { return magnitude <= zone ? 0.0f : std::min(1.0f, (magnitude - zone) / (1.0f - zone)); }

constexpr bool is_trigger(GamepadAxis a) { return a == GamepadAxis::left_trigger || a == GamepadAxis::right_trigger; }

}  // namespace

GamepadReader::Device* GamepadReader::find(std::uint32_t device) noexcept {
    for (Device& d : devices_)
        if (d.id == device) return &d;
    return nullptr;
}

bool GamepadReader::connected(std::uint32_t device) const noexcept {
    return std::ranges::any_of(devices_, [&](const Device& d) { return d.id == device; });
}

std::vector<std::uint32_t> GamepadReader::devices() const {
    std::vector<std::uint32_t> out;
    for (const Device& d : devices_) out.push_back(d.id);
    return out;
}

void GamepadReader::connect(std::uint32_t device, std::string_view name, GamepadSink out) {
    if (find(device)) return;
    devices_.push_back({.id = device});
    out.push_back(GamepadEvent{.kind = GamepadKind::connected, .device = device, .name = std::string(name)});
}

void GamepadReader::disconnect(std::uint32_t device, GamepadSink out) {
    Device* d = find(device);
    if (!d) return;
    for (std::size_t b = 0; b < gamepad_buttons; ++b)
        if (d->held[b]) out.push_back(GamepadEvent{.kind = GamepadKind::up, .device = device, .button = static_cast<GamepadButton>(b)});
    for (std::size_t a = 0; a < gamepad_axes; ++a)
        if (d->value[a] != 0) out.push_back(GamepadEvent{.kind = GamepadKind::axis, .device = device, .axis = static_cast<GamepadAxis>(a)});
    out.push_back(GamepadEvent{.kind = GamepadKind::disconnected, .device = device});
    std::erase_if(devices_, [&](const Device& x) { return x.id == device; });
}

void GamepadReader::button(std::uint32_t device, GamepadButton b, bool down, GamepadSink out) {
    Device* d = find(device);
    const auto i = static_cast<std::size_t>(b);
    if (!d || i >= gamepad_buttons || d->held[i] == down) return;
    d->held[i] = down;
    out.push_back(GamepadEvent{.kind = down ? GamepadKind::down : GamepadKind::up, .device = device, .button = b});
}

void GamepadReader::emit_axis(Device& d, GamepadAxis a, float v, GamepadSink out) {
    const auto i = static_cast<std::size_t>(a);
    v = quantise(v);
    if (d.value[i] == v) return;
    d.value[i] = v;
    out.push_back(GamepadEvent{.kind = GamepadKind::axis, .device = d.id, .axis = a, .value = v});
}

void GamepadReader::axis(std::uint32_t device, GamepadAxis a, float raw, GamepadSink out) {
    Device* d = find(device);
    const auto i = static_cast<std::size_t>(a);
    if (!d || i >= gamepad_axes || !std::isfinite(raw)) return;
    d->raw[i] = raw;
    if (is_trigger(a)) {
        const float v = past(std::clamp(raw, 0.0f, 1.0f), trigger_dead_zone);
        emit_axis(*d, a, v, out);
        // The trigger as a button, with a little hysteresis so a held half-pull does not chatter.
        const GamepadButton b = a == GamepadAxis::left_trigger ? GamepadButton::left_trigger : GamepadButton::right_trigger;
        const bool held = d->held[static_cast<std::size_t>(b)];
        if (!held && v >= trigger_press) button(device, b, true, out);
        else if (held && v < trigger_release) button(device, b, false, out);
        return;
    }
    // A stick: the dead zone is a circle, so a diagonal is as easy as a straight push.
    const std::size_t x = i & ~std::size_t{1}, y = x + 1;
    const float rx = std::clamp(d->raw[x], -1.0f, 1.0f), ry = std::clamp(d->raw[y], -1.0f, 1.0f);
    const float m = std::sqrt(rx * rx + ry * ry);
    const float k = m > 0 ? past(m, stick_dead_zone) / m : 0.0f;
    emit_axis(*d, static_cast<GamepadAxis>(x), rx * k, out);
    emit_axis(*d, static_cast<GamepadAxis>(y), ry * k, out);
}

void GamepadReader::update(std::uint32_t device, std::string_view name, const std::array<bool, gamepad_buttons>& buttons,
                           const std::array<float, gamepad_axes>& axes, GamepadSink out) {
    connect(device, name, out);
    for (std::size_t a = 0; a < gamepad_axes; ++a) axis(device, static_cast<GamepadAxis>(a), axes[a], out);
    for (std::size_t b = 0; b < gamepad_buttons; ++b) {
        const auto gb = static_cast<GamepadButton>(b);
        if (gb == GamepadButton::left_trigger || gb == GamepadButton::right_trigger) continue;  // the axes say
        button(device, gb, buttons[b], out);
    }
}

}  // namespace mlibs::input
