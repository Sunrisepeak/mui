import std;
import omui.core;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;

static UTest cases{"core.input", [] {

    "the platform's conventions: `Mod`, the names, what each asks"_test = [] {
        // `Mod` is the platform's: Command on Apple's, Control elsewhere.
        for (const auto platform : {omui::Platform::macos, omui::Platform::ios}) {
            omui::set_platform(platform);
            expect(omui::parse_chord("Mod+S")->mods == omui::Modifiers(omui::Modifier::meta)) << std::string(omui::name(platform));
        }
        for (const auto platform : {omui::Platform::windows, omui::Platform::android, omui::Platform::freedesktop}) {
            omui::set_platform(platform);
            expect(omui::parse_chord("Mod+S")->mods == omui::Modifiers(omui::Modifier::ctrl)) << std::string(omui::name(platform));
        }
        expect(omui::parse_platform("macOS") == omui::Platform::macos && omui::parse_platform("linux") == omui::Platform::freedesktop &&
               !omui::parse_platform("beos").has_value());
        expect(omui::conventions(omui::Platform::windows).context_on_release && omui::conventions(omui::Platform::macos).overscroll_bounce &&
               !omui::conventions(omui::Platform::android).overscroll_bounce);
    };

    "events round-trip through their JSON form"_test = [] {
        std::vector<omui::InputEvent> events{
            omui::PointerEvent{.kind = omui::PointerKind::down, .position = {10, 20}, .button = omui::MouseButton::left,
                               .buttons = 1, .mods = omui::Modifier::shift, .clicks = 2, .device = 2},
            omui::WheelEvent{.position = {1, 2}, .delta = {0, -40}, .precise = true},
            omui::KeyEvent{.kind = omui::KeyKind::down, .key = omui::Key::enter, .mods = omui::Modifier::ctrl, .repeat = true},
            omui::TextEvent{"你好", 2},
            omui::PreeditEvent{"ni", 0, 2, 2},
            omui::FocusEvent{false},
            omui::ResizeEvent{{800, 600}, 2.0f},
            omui::CloseRequestEvent{},
            omui::GamepadEvent{.kind = omui::GamepadKind::connected, .device = 3, .name = "Xbox Series X Controller"},
            omui::GamepadEvent{.kind = omui::GamepadKind::down, .device = 3, .button = omui::GamepadButton::right_shoulder},
            omui::GamepadEvent{.kind = omui::GamepadKind::up, .device = 3, .button = omui::GamepadButton::dpad_left},
            omui::GamepadEvent{.kind = omui::GamepadKind::axis, .device = 3, .axis = omui::GamepadAxis::left_y, .value = -0.5f},
            omui::GamepadEvent{.kind = omui::GamepadKind::disconnected, .device = 3},
            omui::FileDropEvent{.kind = omui::FileDropEvent::Kind::over, .position = {40, 60}, .files = {}},
            omui::FileDropEvent{.kind = omui::FileDropEvent::Kind::drop, .position = {40, 60}, .files = {"/home/ada/猫.png", "C:\\notes.txt"}},
            omui::FileDropEvent{.kind = omui::FileDropEvent::Kind::leave, .position = {0, 0}, .files = {}},
        };
        for (const auto& e : events) {
            auto v = omui::to_value(e);
            auto back = omui::event_from_value(v);
            expect(back.has_value()) << v.json();
            expect(eq(omui::to_value(*back).json(), v.json()));
        }
        expect(!omui::event_from_value(omui::Value("x")).has_value());
    };

    "a gamepad's JSON form"_test = [] {
        auto v = omui::to_value(omui::GamepadEvent{.kind = omui::GamepadKind::down, .device = 1, .button = omui::GamepadButton::south});
        expect(eq(v.get("type")->as_string(), std::string_view("gamepad")));
        expect(eq(v.get("button")->as_string(), std::string_view("south")));
        expect(eq(v.get("device")->as_int(), std::int64_t{1}));
        expect(!omui::event_from_value(*omui::parse_json(R"({"type":"gamepad","kind":"down","button":"A"})")).has_value());
        expect(!omui::event_from_value(*omui::parse_json(R"({"type":"gamepad","kind":"pressed"})")).has_value());
    };
}};
