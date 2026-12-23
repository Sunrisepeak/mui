// Swarm on screen (the release plan's RC2.13): the arena as a display list, and a window that shows it and is played.
//
//   mrender::DisplayList list;
//   swarm::picture::draw(game.state(), list, {0, 0, 960, 540});     // what the state looks like; changes nothing
//   return omui::run(swarm::window::app({.record = "session.swarm"}), options);
//
// The picture reads the state and nothing else: the arena, every enemy (its wave's colour) and bullet, the player
// with the gun's line toward `aim` (blinking while a touch costs nothing). The component `Arena` is the game's window
// (`meng.ui.game`): the same `swarm::Standalone` a headless program holds, stepped on the interface's clock at 120 a
// second with the person's input — W A S D (or the arrows) move, the pointer aims, the left button or Space shoots;
// or a gamepad: the left stick moves, A shoots. The picture is drawn on the CPU after the steps and shown cell for
// cell. Every step's input is recorded: the recording played by the game with no window
// (`meng::runtime::replayed<swarm::Play>`) gives the same bits.
export module showcase.swarm.window;

import std;
export import omui;
export import meng.ui.game;
export import showcase.swarm.headless;
export import mrender.raster;
export import mrender.vector;
export import mlibs.geom;

export namespace swarm::picture {

// The state as a display list in `dest` (the whole arena, stretched to it): appended to `list`.
void draw(const State& state, mrender::DisplayList& list, mlibs::geom::Rect dest);

}  // namespace swarm::picture

export namespace swarm::window {

// What the interface shows beside the arena, kept by the arena as it steps.
struct Hud {
    omui::Signal<std::string> lives = omui::signal(std::string()), score = omui::signal(std::string()), wave = omui::signal(std::string()),
                              said = omui::signal(std::string("W A S D move, the pointer aims, the left button or Space shoots — or a gamepad"));
};
// The arena as the window shows it: its display list drawn by the reference.
class Picture {
public:
    static constexpr int scale = 10;  // pixels a unit of the arena: 960 × 540

    meng::ui::PictureShape shape{.label = "the arena", .width = arena_width * scale, .height = arena_height * scale, .cells = true};

    [[nodiscard]] std::optional<mrender::raster::ImageView> draw(const State& state, double alpha);
    // The frame last drawn.
    [[nodiscard]] const mrender::raster::Surface& frame() const noexcept { return frame_; }

private:
    mrender::DisplayList     list_;
    mrender::CpuRenderer     renderer_;
    mrender::raster::Surface frame_{static_cast<int>(arena_width) * scale, static_cast<int>(arena_height) * scale};
};

// Swarm, as its window plays it.
struct Rules {
    using Play = swarm::Play;
    static constexpr std::string_view name = "swarm-arena";
    [[nodiscard]] static mlibs::input::Bindings bindings();
    [[nodiscard]] static std::expected<std::unique_ptr<Picture>, std::string> picture(const State& state, std::string_view heading);
    static void after(const State& state);
};

using Arena = meng::ui::GameWindow<Rules>;

// The application: the arena, and under it the lives, the score and the wave. The heading: `seed N`, which game
// (`swarm::Play::begin`); empty, `seed 1`.
[[nodiscard]] omui::AppSpec app(meng::ui::GameOptions options = {});
// The HUD the arena keeps (one window a process).
[[nodiscard]] const std::shared_ptr<Hud>& hud();

}  // namespace swarm::window
