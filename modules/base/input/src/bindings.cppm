// mlibs.input:bindings — what each device input means: a key, a gamepad's button or axis, a mouse button or the
// pointer bound to an action — a button (by its index) or an axis. Who samples the actions (a game, frame by frame:
// meng.input) reads this table; the devices' events are the ones of :events.
export module mlibs.input:bindings;

import std;
import :keys;
import :events;

export namespace mlibs::input {

struct Button {
    std::int32_t index = 0;
};
struct Axis {
    std::int32_t index = 0;
    std::int32_t sign = 1;  // a key pushes the axis toward −1 or +1
};

// One input bound: to a button (`button` ≥ 0) or toward an axis (`axis` ≥ 0, `sign`).
template <class Source>
struct Bound {
    Source       source{};
    std::int32_t button = -1, axis = -1, sign = 0;
};

class Bindings {
public:
    void key(Key k, Button b) { keys_.push_back({k, b.index, -1, 0}); }
    void key(Key k, Axis a) { keys_.push_back({k, -1, a.index, a.sign}); }
    void pad_button(GamepadButton button, Button b) { pads_.push_back({button, b.index, -1, 0}); }
    void pad_button(GamepadButton button, Axis a) { pads_.push_back({button, -1, a.index, a.sign}); }  // a d-pad
    void pad_axis(GamepadAxis axis, Axis a) { axes_.push_back({axis, -1, a.index, a.sign}); }
    void mouse(MouseButton button, Button b) { mice_.push_back({button, b.index, -1, 0}); }
    void pointer_x(Axis a) { pointer_x_ = a; }  // where the pointer is, across

    // The table, for who samples it.
    [[nodiscard]] std::span<const Bound<Key>> bound_keys() const noexcept { return keys_; }
    [[nodiscard]] std::span<const Bound<GamepadButton>> bound_pad_buttons() const noexcept { return pads_; }
    [[nodiscard]] std::span<const Bound<GamepadAxis>> bound_pad_axes() const noexcept { return axes_; }
    [[nodiscard]] std::span<const Bound<MouseButton>> bound_mice() const noexcept { return mice_; }
    [[nodiscard]] std::optional<Axis> bound_pointer_x() const noexcept { return pointer_x_; }

private:
    std::vector<Bound<Key>>           keys_;
    std::vector<Bound<GamepadButton>> pads_;
    std::vector<Bound<GamepadAxis>>   axes_;
    std::vector<Bound<MouseButton>>   mice_;
    std::optional<Axis>               pointer_x_;
};

}  // namespace mlibs::input
