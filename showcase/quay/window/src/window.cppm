// Quay in a window (the FPS slice design, F5): the harbour shown in an interface, played with keys and the mouse.
//
//   return omui::run(quay::window::app({.record = "session.quay"}), options);
//
// The component `Harbour` is the game's window (`meng.ui.game`): the same `quay::Standalone` a headless program
// holds, stepped on the interface's clock at 60 a second with the person's input — W A S D to walk, the mouse to
// look (a press keeps the pointer to the world; Escape lets it go), the left button to fire, Space to jump, E to
// work the beacon (or a fuse box), Shift to run; or a gamepad: the left stick walks, the right stick looks, the right
// trigger (or R1) fires, A jumps, X works, the left stick pressed runs. The picture is drawn each frame on the host's
// device (`quay::picture::OnDevice`) and shown as it is; a host that draws on the CPU is shown the reference's
// pixels. Each step's events are heard (`quay::Sound`: sounds in a place, at the watchkeeper's ears). Every step's
// input is recorded: the recording played by the game with no window (`meng::runtime::replayed<quay::Play>`,
// `quay-play replay`) gives the same bits.
export module showcase.quay.window;

import std;
export import omui;
export import meng.ui.game;
export import showcase.quay;
export import showcase.quay.picture;
export import showcase.quay.sound;

export namespace quay::window {

// What the interface shows beside the world, kept by the harbour as it steps.
struct Hud {
    omui::Signal<std::string> health = omui::signal(std::string()), rounds = omui::signal(std::string()), tide = omui::signal(std::string()),
                              said = omui::signal(std::string("Click the harbour to look about; W A S D, Space, E, Shift, the left button — or a gamepad"));
};

// The harbour as the window shows it: drawn on the host's device where there is one, else by the reference.
class Picture {
public:
    explicit Picture(picture::Picture drawn) : drawn_(std::move(drawn)) {}

    meng::ui::PictureShape shape{.label = "the harbour", .width = 960, .height = 540, .look = true};

    // The watchkeeper's and the wardens' places before a step, blended toward the state's own in the frames after it.
    void keep(const State& state) { picture::keep(state, before_); }
    [[nodiscard]] std::optional<mrender::raster::ImageView> draw(const State& state, double alpha);
    [[nodiscard]] bool draw(const State& state, const meng::ui::Frame& frame);
    [[nodiscard]] std::optional<mlibs::rhi::Texture> texture() const { return on_device_ ? std::optional(on_device_->colour()) : std::nullopt; }
    void leave() { on_device_.reset(); }

private:
    [[nodiscard]] picture::Between between(double alpha) const { return {alpha < 1 ? &before_ : nullptr, static_cast<float>(alpha)}; }

    picture::Picture                 drawn_;
    std::optional<picture::OnDevice> on_device_;
    mlibs::rhi::CommandList          list_;
    picture::Poses                   before_;
};

// Quay, as its window plays it.
struct Rules {
    using Play = quay::Play;
    static constexpr std::string_view name = "quay-harbour";
    static constexpr meng::ui::LookRates look_rates{.turn = 2.6, .look = 1.8, .per_pixel = 0.0022};  // the sim's rates
    [[nodiscard]] static mlibs::input::Bindings bindings();
    [[nodiscard]] static std::expected<std::unique_ptr<Picture>, std::string> picture(const State& state, std::string_view heading);
    [[nodiscard]] static std::expected<Sound, std::string> sound(const State& state) { return Sound::make(state); }
    static void after(const State& state);
};

using Harbour = meng::ui::GameWindow<Rules>;

// The application: the harbour, and under it the watchkeeper's health, rounds and the tide. The heading: empty, the
// harbour; `level second-night`, the second night (`quay::Play::begin`).
[[nodiscard]] omui::AppSpec app(meng::ui::GameOptions options = {});
// The HUD the harbour keeps (one window a process).
[[nodiscard]] const std::shared_ptr<Hud>& hud();

}  // namespace quay::window
