// omui.core:event — input as the host delivers it (spec §6): the devices' events (mlibs.input's, the one input model)
// and the interface's own — the window's focus, size and close, files dragged over it — in one list.
//
// One frame's input is a list of these. They have a JSON form, which is how
// a headless host, the C ABI (OmuiFrameInput.events_json) and session
// recordings carry them: a recorded session replays the same events at the
// same clock times and produces the same tree.
export module omui.core:event;

import std;
import :base;
export import mlibs.input;

export namespace omui {

using mlibs::input::Chord;
using mlibs::input::GamepadAxis;
using mlibs::input::GamepadButton;
using mlibs::input::GamepadEvent;
using mlibs::input::GamepadKind;
using mlibs::input::GamepadReader;
using mlibs::input::gamepad_axes;
using mlibs::input::gamepad_buttons;
using mlibs::input::Key;
using mlibs::input::KeyEvent;
using mlibs::input::KeyKind;
using mlibs::input::Modifier;
using mlibs::input::Modifiers;
using mlibs::input::MouseButton;
using mlibs::input::name;
using mlibs::input::parse_chord;
using mlibs::input::parse_chords;
using mlibs::input::parse_gamepad_axis;
using mlibs::input::parse_gamepad_button;
using mlibs::input::parse_key;
using mlibs::input::PointerEvent;
using mlibs::input::PointerKind;
using mlibs::input::PointerType;
using mlibs::input::PreeditEvent;
using mlibs::input::primary_modifier;
using mlibs::input::TextEvent;
using mlibs::input::WheelEvent;

struct FocusEvent {
    bool gained = true;  // the window gained or lost keyboard focus
};

struct ResizeEvent {
    Size  size;           // logical pixels
    float scale = 1.0f;   // physical pixels per logical pixel
};

struct CloseRequestEvent {};

// Files the person drags from the system over the window: where they are while dragged
// (`over`, where the host's system says), let go over it (`drop`, with their paths), or
// taken away (`leave`). A host whose system tells it nothing sends only the drop.
struct FileDropEvent {
    enum class Kind : std::uint8_t { over, drop, leave };
    Kind                     kind = Kind::drop;
    Point                    position;
    std::vector<std::string> files;  // drop: their paths, UTF-8
};

using InputEvent = std::variant<PointerEvent, WheelEvent, KeyEvent, TextEvent, PreeditEvent, FocusEvent, ResizeEvent,
                                CloseRequestEvent, GamepadEvent, FileDropEvent>;

// {"type": "pointer", "kind": "down", "x": 10, "y": 20, "button": "left", …}
// {"type": "gamepad", "kind": "down", "device": 1, "button": "south"}
[[nodiscard]] Value to_value(const InputEvent& e);
[[nodiscard]] std::optional<InputEvent> event_from_value(const Value& v);

}  // namespace omui
