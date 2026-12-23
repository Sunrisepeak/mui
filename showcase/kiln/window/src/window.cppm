// Kiln in a window (the release plan's RC2.5): the cavern shown in an interface, played with keys, the mouse or
// a gamepad.
//
//   return omui::run(kiln::window::app({.record = "session.kiln"}), options);
//
// The component `Cavern` is the game's window (`meng.ui.game`): the same `kiln::Standalone` a headless program
// holds, stepped on the interface's clock at 60 a second with the person's input — A and D (or the arrows) walk, W
// or Space jumps (and swims up), the left button casts toward the pointer, the right button or Q chooses the next
// spell; or a gamepad: the left stick walks, A jumps, the right trigger casts the way she faces, Y chooses the next
// spell. The picture is Kiln's display list drawn on the CPU each frame and shown cell for cell; each step's events
// are heard (`kiln::Sound`). Every step's input is recorded: the recording played by the game with no window
// (`meng::runtime::replayed<kiln::Play>`) gives the same bits.
export module showcase.kiln.window;

import std;
export import omui;
export import meng.ui.game;
export import showcase.kiln;
export import showcase.kiln.picture;
export import showcase.kiln.sound;
export import mrender.raster;
export import mrender.vector;

export namespace kiln::window {

// What the interface shows beside the cavern, kept by the cavern as it steps.
struct Hud {
    omui::Signal<std::string> health = omui::signal(std::string()), mana = omui::signal(std::string()), spell = omui::signal(std::string()),
                              said = omui::signal(std::string("A D walk, W jumps, the left button casts toward the pointer, Q the next spell — or a gamepad"));
};

// The cavern as the window shows it: Kiln's display list drawn by the reference, 6 pixels a cell.
class Picture {
public:
    static constexpr int scale = 6;  // 768 × 384 for the first cavern

    [[nodiscard]] static std::expected<std::unique_ptr<Picture>, std::string> make(const Level& level);

    meng::ui::PictureShape shape{.label = "the cavern", .cells = true};

    // Mui's and the bolts' places before a step, blended toward the state's own in the frames after it.
    void keep(const State& state) { kiln::keep(state, before_); }
    [[nodiscard]] std::optional<mrender::raster::ImageView> draw(const State& state, double alpha);
    // The frame last drawn.
    [[nodiscard]] const mrender::raster::Surface& frame() const noexcept { return frame_; }

private:
    mrender::ImageStore          images_;
    std::optional<kiln::Picture> drawn_;
    mrender::DisplayList         list_;
    mrender::CpuRenderer         renderer_;
    mrender::raster::Surface     frame_{1, 1};
    Poses                        before_;
};

// Kiln, as its window plays it.
struct Rules {
    using Play = kiln::Play;
    static constexpr std::string_view name = "kiln-cavern";
    [[nodiscard]] static mlibs::input::Bindings bindings();
    [[nodiscard]] static std::expected<std::unique_ptr<Picture>, std::string> picture(const State& state, std::string_view heading);
    [[nodiscard]] static std::expected<Sound, std::string> sound(const State&) { return Sound::make(); }
    static void after(const State& state);
    static void failed(const std::string& why);
};

using Cavern = meng::ui::GameWindow<Rules>;

// The application: the cavern, and under it Mui's health, mana and spell. The heading: `level NAME`
// (`kiln::Play::begin`); empty, `level first`.
[[nodiscard]] omui::AppSpec app(meng::ui::GameOptions options = {});
// The HUD the cavern keeps (one window a process).
[[nodiscard]] const std::shared_ptr<Hud>& hud();

}  // namespace kiln::window
