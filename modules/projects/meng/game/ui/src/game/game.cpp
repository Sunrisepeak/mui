module meng.ui.game;

import std;

namespace meng::ui {

namespace {

constexpr std::int32_t sound_lead = 2048;  // frames the output is kept ahead (43 ms at 48 kHz): a frame's wait and some

std::int16_t axis_of(double value) { return static_cast<std::int16_t>(std::lround(std::clamp(value, -1.0, 1.0) * 32767)); }

}  // namespace

void MouseLook::give(omui::Point moved, const LookRates& rates, double steps_per_second, Actions& actions) noexcept {
    const double stick_turn = static_cast<double>(actions.axes[2]) / 32767.0, stick_look = static_cast<double>(actions.axes[3]) / 32767.0;
    turning_ += static_cast<double>(moved.x) * rates.per_pixel, looking_ -= static_cast<double>(moved.y) * rates.per_pixel;
    const double most_turn = rates.turn / steps_per_second, most_look = rates.look / steps_per_second;
    actions.axes[2] = axis_of(turning_ / most_turn + stick_turn), actions.axes[3] = axis_of(looking_ / most_look + stick_look);
    // What the axes give the mouse's look, as the game reads them back.
    turning_ -= (static_cast<double>(actions.axes[2]) / 32767.0 - stick_turn) * most_turn;
    looking_ -= (static_cast<double>(actions.axes[3]) / 32767.0 - stick_look) * most_look;
}

std::expected<void, std::string> Output::open(audio::Mixer& mixer, Hearing hearing) {
    close();
    feed_ = std::make_unique<audio::Feed>(mixer.rate());
    feed_->fill(mixer, sound_lead);
    auto opened = audio::Device::open(*feed_, {.null = hearing == Hearing::silent});
    if (!opened) return std::unexpected(opened.error());
    device_.emplace(std::move(*opened));
    return {};
}

void Output::fill(audio::Mixer& mixer) noexcept {
    if (device_) feed_->fill(mixer, sound_lead);
}

}  // namespace meng::ui
