module showcase.swarm.window;

import std;

namespace swarm::window {

namespace {

using omui::Key;

}  // namespace

mlibs::input::Bindings Rules::bindings() {
    mlibs::input::Bindings made;
    for (const Key left : {Key::a, Key::left}) made.key(left, mlibs::input::Axis{0, -1});
    for (const Key right : {Key::d, Key::right}) made.key(right, mlibs::input::Axis{0, 1});
    for (const Key up : {Key::w, Key::up}) made.key(up, mlibs::input::Axis{1, -1});
    for (const Key down : {Key::s, Key::down}) made.key(down, mlibs::input::Axis{1, 1});
    made.key(Key::space, mlibs::input::Button{shoot_button});
    made.mouse(mlibs::input::MouseButton::left, mlibs::input::Button{shoot_button});
    // A gamepad: the left stick (or the d-pad) moves, A or the right trigger shoots where the gun points.
    using omui::GamepadAxis, omui::GamepadButton;
    made.pad_axis(GamepadAxis::left_x, mlibs::input::Axis{0, 1});
    made.pad_axis(GamepadAxis::left_y, mlibs::input::Axis{1, 1});
    made.pad_button(GamepadButton::dpad_left, mlibs::input::Axis{0, -1});
    made.pad_button(GamepadButton::dpad_right, mlibs::input::Axis{0, 1});
    made.pad_button(GamepadButton::dpad_up, mlibs::input::Axis{1, -1});
    made.pad_button(GamepadButton::dpad_down, mlibs::input::Axis{1, 1});
    made.pad_button(GamepadButton::south, mlibs::input::Button{shoot_button});
    made.pad_button(GamepadButton::right_trigger, mlibs::input::Button{shoot_button});
    return made;
}

std::expected<std::unique_ptr<Picture>, std::string> Rules::picture(const State&, std::string_view) { return std::make_unique<Picture>(); }

std::optional<mrender::raster::ImageView> Picture::draw(const State& state, double) {
    list_.clear();
    picture::draw(state, list_, {0, 0, static_cast<float>(frame_.width()), static_cast<float>(frame_.height())});
    (void)renderer_.render(list_, frame_, {});
    return frame_.view();
}

void Rules::after(const State& state) {
    const auto& shown = hud();
    shown->lives.set(std::format("Lives {}", std::max(0, state.lives)));
    shown->score.set(std::format("Score {}", state.score));
    shown->wave.set(state.wave == 0 ? std::string("The first wave comes from the east") : std::format("Wave {} from the {}", state.wave, swarm::name(state.from)));
    if (over(state)) shown->said.set(std::format("The swarm got through: {} points, wave {}", state.score, state.wave));
}

const std::shared_ptr<Hud>& hud() {
    static const std::shared_ptr<Hud> made = std::make_shared<Hud>();
    return made;
}

omui::AppSpec app(meng::ui::GameOptions options) {
    if (options.heading.empty()) options.heading = "seed 1";
    return meng::ui::game_app<Rules>(
        omui::AppSpec{.id = "org.openmui.swarm", .title = "Swarm", .size = {980, 600}, .theme = omui::Theme::dark_theme()}, std::move(options),
        [](omui::Element arena) {
            arena.id = "arena";
            const auto& shown = hud();
            const omui::Color light = omui::Color::hex(0xe6ecff);
            // The window's ground is the arena's floor, under the HUD too, whatever the theme.
            return omui::column({.id = "swarm", .gap = 0, .grow = 1, .background = omui::Color::hex(0x0b1020)},
                                {std::move(arena), omui::row({.id = "hud", .padding = 10, .gap = 24.0f},
                                                             {omui::text({.id = "hud.lives", .text = shown->lives, .style = "body", .color = light}),
                                                              omui::text({.id = "hud.score", .text = shown->score, .style = "body", .color = light}),
                                                              omui::text({.id = "hud.wave", .text = shown->wave, .style = "body", .color = light}),
                                                              omui::text({.id = "hud.said", .text = shown->said, .style = "caption", .color = omui::Color::hex(0xaab4d4)})})});
        });
}

}  // namespace swarm::window
