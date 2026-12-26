module showcase.quay.window;

import std;
import mlibs.rhi;
import mrender.raster;

namespace quay::window {

namespace {

using omui::Key;

constexpr int cpu_width = 320, cpu_height = 180;  // the reference's picture where the host has no device

}  // namespace

mlibs::input::Bindings Rules::bindings() {
    mlibs::input::Bindings made;
    made.key(Key::w, mlibs::input::Axis{1, 1});
    made.key(Key::s, mlibs::input::Axis{1, -1});
    made.key(Key::d, mlibs::input::Axis{0, 1});
    made.key(Key::a, mlibs::input::Axis{0, -1});
    made.key(Key::space, mlibs::input::Button{jump_button});
    made.key(Key::e, mlibs::input::Button{use_button});
    made.key(Key::shift, mlibs::input::Button{run_button});
    made.mouse(mlibs::input::MouseButton::left, mlibs::input::Button{fire_button});
    // A gamepad: the left stick walks (up is forward), the right stick looks — given with the mouse's look
    // (`look_rates`) — the right trigger or R1 fires, A jumps, X works the beacon or a fuse box, the left stick
    // pressed runs.
    using omui::GamepadAxis, omui::GamepadButton;
    made.pad_axis(GamepadAxis::left_x, mlibs::input::Axis{0, 1});
    made.pad_axis(GamepadAxis::left_y, mlibs::input::Axis{1, -1});
    made.pad_axis(GamepadAxis::right_x, mlibs::input::Axis{2, 1});
    made.pad_axis(GamepadAxis::right_y, mlibs::input::Axis{3, -1});
    made.pad_button(GamepadButton::right_trigger, mlibs::input::Button{fire_button});
    made.pad_button(GamepadButton::right_shoulder, mlibs::input::Button{fire_button});
    made.pad_button(GamepadButton::south, mlibs::input::Button{jump_button});
    made.pad_button(GamepadButton::west, mlibs::input::Button{use_button});
    made.pad_button(GamepadButton::left_stick, mlibs::input::Button{run_button});
    return made;
}

std::expected<std::unique_ptr<Picture>, std::string> Rules::picture(const State& state, std::string_view) {
    auto made = quay::picture::Picture::make(level::named(state.level).value_or(level::harbour()));
    if (!made) return std::unexpected(made.error());
    return std::make_unique<Picture>(std::move(*made));
}

std::optional<mrender::raster::ImageView> Picture::draw(const State& state, double alpha) {
    drawn_.draw(state, {.width = cpu_width, .height = cpu_height, .shadows = false}, between(alpha));
    if (drawn_.shown().empty()) return std::nullopt;
    return mrender::raster::ImageView{reinterpret_cast<const mrender::raster::Rgba8*>(drawn_.shown().data()), cpu_width, cpu_height, cpu_width};
}

bool Picture::draw(const State& state, const meng::ui::Frame& frame) {
    if (!on_device_) {
        auto made = picture::OnDevice::make(*frame.device, drawn_, 960, 540);  // sized to the node at each frame
        if (!made) return false;
        on_device_.emplace(std::move(*made));
    }
    if (frame.width > 0 && frame.height > 0 && (frame.width != on_device_->width() || frame.height != on_device_->height())) (void)on_device_->resize(frame.width, frame.height);
    drawn_.prepare(state, between(frame.alpha));
    list_.clear();
    if (on_device_->record(list_, drawn_) && frame.device->submit(list_)) on_device_->submitted();  // ahead of the host's frame on the same device
    return true;
}

void Rules::after(const State& state) {
    const auto& shown = hud();
    shown->health.set(std::format("Health {}", std::max(0, state.keeper.health)));
    shown->rounds.set(std::format("Rounds {}", state.keeper.rounds));
    shown->tide.set(std::format("Tide {:.0f} s", std::max(0.0f, state.tide)));
    if (state.outcome != Outcome::playing) shown->said.set(std::format("{} — {}", state.outcome == Outcome::won ? "Lit" : "Lost", state.why));
}

const std::shared_ptr<Hud>& hud() {
    static const std::shared_ptr<Hud> made = std::make_shared<Hud>();
    return made;
}

omui::AppSpec app(meng::ui::GameOptions options) {
    return meng::ui::game_app<Rules>(
        omui::AppSpec{.id = "org.openmui.quay", .title = "Quay", .size = {1280, 760}, .theme = omui::Theme::dark_theme()}, std::move(options),
        [](omui::Element world) {
            world.id = "harbour";
            const auto& shown = hud();
            const omui::Color light = omui::Color::hex(0xdfe4f2);
            return omui::column({.width = omui::Dim(mlibs::layout::pct(100)), .height = omui::Dim(mlibs::layout::pct(100)), .gap = 6.0f, .background = omui::Color::hex(0x05070d)},
                                {std::move(world),
                                 omui::row({.id = "hud", .padding = 10, .gap = 24.0f},
                                           {omui::text({.id = "hud.health", .text = shown->health, .style = "body", .color = light}),
                                            omui::text({.id = "hud.rounds", .text = shown->rounds, .style = "body", .color = light}),
                                            omui::text({.id = "hud.tide", .text = shown->tide, .style = "body", .color = light}),
                                            omui::text({.id = "hud.said", .text = shown->said, .style = "caption", .color = omui::Color::hex(0xc7cde0)})})});
        });
}

}  // namespace quay::window
