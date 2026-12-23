module showcase.kiln.window;

import std;

namespace kiln::window {

namespace {

using omui::Key;

}  // namespace

mlibs::input::Bindings Rules::bindings() {
    mlibs::input::Bindings made;
    for (const Key left : {Key::a, Key::left}) made.key(left, mlibs::input::Axis{0, -1});
    for (const Key right : {Key::d, Key::right}) made.key(right, mlibs::input::Axis{0, 1});
    for (const Key up : {Key::w, Key::up, Key::space}) made.key(up, mlibs::input::Button{jump_button});
    made.key(Key::q, mlibs::input::Button{next_spell_button});
    made.mouse(mlibs::input::MouseButton::left, mlibs::input::Button{cast_button});
    made.mouse(mlibs::input::MouseButton::right, mlibs::input::Button{next_spell_button});
    // A gamepad: the left stick (or the d-pad) walks, A jumps, the right trigger or R1 casts, Y the next spell.
    using omui::GamepadAxis, omui::GamepadButton;
    made.pad_axis(GamepadAxis::left_x, mlibs::input::Axis{0, 1});
    made.pad_button(GamepadButton::dpad_left, mlibs::input::Axis{0, -1});
    made.pad_button(GamepadButton::dpad_right, mlibs::input::Axis{0, 1});
    made.pad_button(GamepadButton::south, mlibs::input::Button{jump_button});
    made.pad_button(GamepadButton::right_trigger, mlibs::input::Button{cast_button});
    made.pad_button(GamepadButton::right_shoulder, mlibs::input::Button{cast_button});
    made.pad_button(GamepadButton::north, mlibs::input::Button{next_spell_button});
    return made;
}

std::expected<std::unique_ptr<Picture>, std::string> Picture::make(const Level& level) {
    auto made = std::make_unique<Picture>();
    auto drawn = kiln::Picture::make(made->images_, level);
    if (!drawn) return std::unexpected(drawn.error());
    made->drawn_.emplace(std::move(*drawn));
    std::uint32_t across = 0;
    for (const auto& row : level.rows) across = std::max(across, static_cast<std::uint32_t>(row.size()));
    made->frame_ = mrender::raster::Surface(static_cast<int>(across) * Picture::scale, static_cast<int>(level.rows.size()) * Picture::scale);
    made->shape.width = static_cast<float>(made->frame_.width()), made->shape.height = static_cast<float>(made->frame_.height());
    return made;
}

std::optional<mrender::raster::ImageView> Picture::draw(const State& state, double alpha) {
    drawn_->show(state, {alpha < 1 ? &before_ : nullptr, static_cast<float>(alpha)});
    list_.clear();
    drawn_->draw(list_, {0, 0, static_cast<float>(frame_.width()), static_cast<float>(frame_.height())});
    (void)renderer_.render(list_, frame_, {&images_, nullptr});
    return frame_.view();
}

std::expected<std::unique_ptr<Picture>, std::string> Rules::picture(const State&, std::string_view heading) {
    const auto found = level::named(heading.starts_with("level ") ? heading.substr(6) : std::string_view("first"));
    return Picture::make(found.value_or(level::first()));
}

void Rules::after(const State& state) {
    const auto& shown = hud();
    shown->health.set(std::format("Health {}", std::max(0, state.cat.health)));
    shown->mana.set(std::format("Mana {}", std::max(0, state.cat.mana)));
    shown->spell.set(state.cat.spell == Spell::bomb ? std::format("Bomb ({} left)", state.cat.bombs) : std::format("{}", spell_names[static_cast<std::size_t>(state.cat.spell)]));
    if (state.outcome != Outcome::playing) shown->said.set(state.outcome == Outcome::won ? "Out of the cavern" : "Mui is hurt too much");
}

void Rules::failed(const std::string& why) { hud()->said.set(std::format("The cavern could not be made: {}", why)); }

const std::shared_ptr<Hud>& hud() {
    static const std::shared_ptr<Hud> made = std::make_shared<Hud>();
    return made;
}

omui::AppSpec app(meng::ui::GameOptions options) {
    if (options.heading.empty()) options.heading = "level first";
    return meng::ui::game_app<Rules>(
        omui::AppSpec{.id = "org.openmui.kiln", .title = "Kiln", .size = {1100, 560}, .theme = omui::Theme::dark_theme()}, std::move(options),
        [](omui::Element cave) {
            cave.id = "cavern";
            const auto& shown = hud();
            const omui::Color light = omui::Color::hex(0xf2e6d8);
            return omui::column({.id = "kiln", .gap = 0},
                                {std::move(cave), omui::row({.id = "hud", .padding = 10, .gap = 24.0f},
                                                            {omui::text({.id = "hud.health", .text = shown->health, .style = "body", .color = light}),
                                                             omui::text({.id = "hud.mana", .text = shown->mana, .style = "body", .color = light}),
                                                             omui::text({.id = "hud.spell", .text = shown->spell, .style = "body", .color = light}),
                                                             omui::text({.id = "hud.said", .text = shown->said, .style = "caption", .color = omui::Color::hex(0xd9cbbb)})})});
        });
}

}  // namespace kiln::window
