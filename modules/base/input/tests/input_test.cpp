import std;
import mlibs.input;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace input = mlibs::input;

static UTest cases{"mlibs.input", [] {
    "keys and chords"_test = [] {
        expect(input::parse_key("PageUp") == input::Key::page_up);
        expect(input::parse_key("pageup") == input::Key::page_up);
        expect(input::parse_key("Esc") == input::Key::escape);
        auto c = input::parse_chord("Ctrl+Shift+K");
        expect(c && c->key == input::Key::k && c->mods == (input::Modifier::ctrl | input::Modifier::shift));
        expect(eq(c->text(), std::string("Ctrl+Shift+K")));
        auto alt = input::parse_chords("Right|Up");
        expect(alt && alt->size() == 2 && (*alt)[1].key == input::Key::up);
        expect(!input::parse_chord("Hyper+K").has_value());
        expect(!input::parse_chords("Right|").has_value());
        // `Mod` is Control until whoever knows the platform says.
        expect(input::parse_chord("Mod+S")->mods == input::Modifiers(input::Modifier::ctrl));
        input::set_primary_modifier(input::Modifier::meta);
        expect(input::parse_chord("Mod+S")->mods == input::Modifiers(input::Modifier::meta));
        input::set_primary_modifier(input::Modifier::ctrl);
        expect(input::parse_gamepad_button("leftShoulder") == input::GamepadButton::left_shoulder);
        expect(input::parse_gamepad_axis("rightTrigger") == input::GamepadAxis::right_trigger);
    };

    "the gamepad reader: dead zones, triggers as buttons, nothing repeated, a device going releases"_test = [] {
        using input::GamepadAxis, input::GamepadButton, input::GamepadEvent, input::GamepadKind;
        input::GamepadReader r;
        std::vector<GamepadEvent> out;
        auto only = [&](std::size_t n) {
            expect(eq(out.size(), n));
            std::vector<GamepadEvent> got;
            got = out;
            out.clear();
            return got;
        };
        r.button(7, GamepadButton::south, true, out);  // not connected: nothing
        only(0);
        r.connect(7, "pad", out);
        r.connect(7, "pad", out);
        expect(only(1)[0].kind == GamepadKind::connected);
        r.button(7, GamepadButton::south, true, out);
        r.button(7, GamepadButton::south, true, out);
        expect(only(1)[0].button == GamepadButton::south);
        // Inside the stick's dead zone: still nothing; past it, stretched; a circle, not a square.
        r.axis(7, GamepadAxis::left_x, 0.2f, out);
        only(0);
        r.axis(7, GamepadAxis::left_x, 1.0f, out);
        auto x = only(1);
        expect(x[0].axis == GamepadAxis::left_x && x[0].value == 1.0f);
        r.axis(7, GamepadAxis::left_y, 0.05f, out);  // a little diagonal: x stays, y shows a little
        auto y = only(1);
        expect(y[0].axis == GamepadAxis::left_y && y[0].value > 0 && y[0].value < 0.2f) << std::format("{}", y[0].value);
        expect(eq(y[0].value * 256, std::round(y[0].value * 256)));  // steps of 1/256
        // A trigger past half is its button too; back below 0.4 lets it go.
        r.axis(7, GamepadAxis::right_trigger, 0.8f, out);
        auto t = only(2);
        expect(t[0].kind == GamepadKind::axis && t[1].kind == GamepadKind::down && t[1].button == GamepadButton::right_trigger);
        r.axis(7, GamepadAxis::right_trigger, 0.45f, out);
        expect(only(1)[0].kind == GamepadKind::axis);
        r.axis(7, GamepadAxis::right_trigger, 0.3f, out);
        expect(only(2)[1].kind == GamepadKind::up);
        // Going: the held button released, the stick at rest, then gone.
        r.disconnect(7, out);
        auto gone = only(5);  // south up; the stick's two axes and the trigger at rest; gone
        expect(gone[0].kind == GamepadKind::up && gone[0].button == GamepadButton::south);
        expect(gone[1].kind == GamepadKind::axis && gone[1].value == 0 && gone[2].kind == GamepadKind::axis);
        expect(gone[3].axis == GamepadAxis::right_trigger && gone[3].value == 0);
        expect(gone[4].kind == GamepadKind::disconnected);
        expect(!r.connected(7));
        // A polled device: its state at once, connected when new.
        std::array<bool, input::gamepad_buttons> held{};
        std::array<float, input::gamepad_axes> axes{};
        held[static_cast<std::size_t>(GamepadButton::dpad_up)] = true;
        r.update(9, "web", held, axes, out);
        auto polled = only(2);
        expect(polled[0].kind == GamepadKind::connected && polled[1].button == GamepadButton::dpad_up);
        r.update(9, "web", held, axes, out);
        only(0);
    };
}};
