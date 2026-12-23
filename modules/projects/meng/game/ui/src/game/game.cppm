// meng.ui.game — a game's window: the component that plays a game in an interface.
//
//     struct Yard {                       // the game, as its window plays it
//         using Play = yard::Play;        // meng.runtime's rules, with `begin(heading)`
//         static constexpr std::string_view name = "yard-field";
//         static mlibs::input::Bindings bindings();
//         std::expected<std::unique_ptr<Picture>, std::string> picture(const State&, std::string_view heading);
//         void after(const State&);       // its HUD
//     };
//     return omui::run(meng::ui::game_app<Yard>({.title = "Yard", .size = {960, 600}}, [](omui::Element world) {
//         world.id = "field";
//         return omui::column({}, {std::move(world), hud()});
//     }), options);
//
// The window holds the runtime a headless program holds (`meng::runtime::Runtime`), steps it on the interface's clock
// (`Pacer`), gives each step the person's keys, mouse and gamepad by the game's bindings (and, where the game looks
// about by the mouse, the hand's movement as two axes), shows the game's picture, plays its sounds, and records each
// step's input: written when the window closes, the recording played by the runtime alone (`meng::runtime::replayed`)
// gives the same bits.
//
// A picture draws a state: on the reference (`draw(state, alpha)`) and, where it has one, on the host's device
// (`draw(state, frame)` and `texture()`; `leave()` when the device goes). One that keeps what it needs of the step
// before (`keep(state)`) is drawn at every frame the display shows, `alpha` of the way from there to the state (1: the
// state's own); one that does not is drawn after the steps.
export module meng.ui.game;

import std;
export import omui.core;
export import omui.view;
export import meng.ui;
export import meng.input;
export import meng.runtime;
export import meng.audio;
export import meng.audio.device;
import mlibs.layout;
import mlibs.rhi;
import mrender.raster;

export namespace meng::ui {

// Where a game's sound goes.
enum class Hearing : std::uint8_t {
    speakers,  // the system's output
    silent,    // the null output: heard at real time, nothing sounds (tests, a machine with no output)
    none,      // not made at all
};

// A picture as the window shows it.
struct PictureShape {
    std::string label;                // what a person is told it is
    float       width = 0, height = 0;  // its size where the layout does not say
    bool        look = false;         // a press keeps the pointer to it: the world looked about by the mouse
    bool        cells = false;        // shown by the nearest pixel (a field of cells), not smoothed
};

// A frame to be drawn on the host's device: how far between the steps, the device, and the node's own pixels.
struct Frame {
    double              alpha = 1;
    mlibs::rhi::Device* device = nullptr;
    std::uint32_t       width = 0, height = 0;  // 0: not laid out yet
};

template <class P, class State>
concept GamePicture = requires(P& picture, const State& state, double alpha) {
    { picture.shape } -> std::convertible_to<const PictureShape&>;
    // The reference's pixels (premultiplied), kept until the next draw; none: nothing to show.
    { picture.draw(state, alpha) } -> std::convertible_to<std::optional<mrender::raster::ImageView>>;
};

// A picture with a path on the host's device.
template <class P, class State>
concept DevicePicture = GamePicture<P, State> && requires(P& picture, const State& state, const Frame& frame) {
    { picture.draw(state, frame) } -> std::same_as<bool>;  // false: not on this device, the reference draws it
    { picture.texture() } -> std::same_as<std::optional<mlibs::rhi::Texture>>;
    picture.leave();  // what was made on the device is destroyed
};

// What the mouse looks by: radians a second a full axis turns and looks (the game's), radians a logical pixel of the
// hand's movement.
struct LookRates {
    double turn = 0, look = 0, per_pixel = 0;
};

// The mouse's look as two axes of a step (2: turn, 3: look), on top of what a stick holds them at: at most a full
// axis a step, the rest kept for the steps after, so nothing is lost or given twice to rounding.
class MouseLook {
public:
    // `moved`: the hand's movement since the last step (logical pixels, x right, y down).
    void give(omui::Point moved, const LookRates& rates, double steps_per_second, Actions& actions) noexcept;

private:
    double turning_ = 0, looking_ = 0;  // radians not yet given to a step
};

// A game's mixer heard: an output kept a little ahead by the window.
class Output {
public:
    Output() = default;
    Output(const Output&) = delete;
    Output& operator=(const Output&) = delete;
    ~Output() { close(); }

    // Ahead of the output before it starts. Why not, where the system gives none.
    [[nodiscard]] std::expected<void, std::string> open(audio::Mixer& mixer, Hearing hearing);
    void fill(audio::Mixer& mixer) noexcept;
    void close() noexcept { device_.reset(), feed_.reset(); }  // the output's thread stops before what it drains goes
    [[nodiscard]] const audio::Device* device() const noexcept { return device_ ? &*device_ : nullptr; }
    [[nodiscard]] const audio::Feed* feed() const noexcept { return feed_.get(); }

private:
    std::unique_ptr<audio::Feed> feed_;
    std::optional<audio::Device> device_;  // after the feed it drains: it goes first
};

struct GameOptions {
    std::filesystem::path record;  // none: not written; else each step's input, when the window closes
    Hearing               hearing = Hearing::speakers;
    std::string           heading;  // what is played, as a recording's first line says it (`begin`); empty: the first
};

// What every game's window has: its node, its viewport, its input and its clock.
class GameView {
public:
    static constexpr bool focusable = true;
    static constexpr bool gamepads = true;  // takes gamepad input: the window starts its gamepads

    GameView() = default;
    GameView(const GameView&) = delete;
    GameView& operator=(const GameView&) = delete;

    omui::Size measure(omui::MeasureContext& ctx, std::optional<float> width, std::optional<float> height, mlibs::layout::Available across, mlibs::layout::Available down) {
        return view_.measure(ctx, width, height, across, down);
    }
    void paint(omui::PaintContext& ctx) const { view_.paint(ctx); }
    void semantics(omui::SemanticsContext& ctx, omui::spec::SemanticNode& node) const { view_.semantics(ctx, node); }
    [[nodiscard]] const Viewport& viewport() const noexcept { return view_; }
    // What the window hears through (none: not made, or no output opened), and the sounds begun so far.
    [[nodiscard]] const audio::Device* output() const noexcept { return output_.device(); }
    [[nodiscard]] const audio::Feed* feed() const noexcept { return output_.feed(); }
    [[nodiscard]] std::uint64_t sounds_begun() const noexcept { return sounds_begun_; }

protected:
    ~GameView() = default;

    omui::Services* services_ = nullptr;
    omui::NodeId    node_{};
    Viewport        view_;
    Pacer           pacer_;
    Output          output_;
    std::uint64_t   sounds_begun_ = 0;
};

// What a game's `sound` makes (nothing: the game is not heard).
template <class G, class State>
struct SoundOf {
    using type = std::monostate;
};
template <class G, class State>
    requires requires(G& game, const State& state) { game.sound(state); }
struct SoundOf<G, State> {
    using type = typename std::remove_cvref_t<decltype(std::declval<G&>().sound(std::declval<const State&>()))>::value_type;
};

template <class G>
class GameWindow : public GameView {
public:
    using Play = typename G::Play;
    using State = typename Play::State;
    using Runtime = meng::runtime::Runtime<Play>;
    using Sound = typename SoundOf<G, State>::type;
    using Picture = typename std::remove_cvref_t<decltype(*std::declval<G&>().picture(std::declval<const State&>(), std::string_view{}))>::element_type;
    static_assert(GamePicture<Picture, State>);
    static constexpr std::string_view name = G::name;
    static constexpr bool blends = requires(Picture& picture, const State& state) { picture.keep(state); };

    GameWindow() : sampler_(G::bindings()) {}
    ~GameWindow() {
        pacer_.stop();
        output_.close();
        view_.clear();
    }

    // How the next window of this game is made (one window a process).
    [[nodiscard]] static GameOptions& options() {
        static GameOptions made;
        return made;
    }

    void mount(omui::Services& services, omui::NodeId node) {
        services_ = &services, node_ = node;
        view_.mount(services, node);
        auto begun = Play::begin(options().heading);
        if (!begun) return failed(begun.error());
        game_.emplace(std::move(*begun), meng::runtime::Options{.stepping = meng::runtime::Stepping::owner, .seat = meng::runtime::Seat::owner, .keep = 600, .record = true});
        auto made = game_rules_.picture(game_->state(), std::string_view(options().heading));
        if (!made) return failed(made.error());
        picture_ = std::move(*made);
        show();
        if constexpr (requires { game_rules_.sound(game_->state()); })
            if (options().hearing != Hearing::none) hear();
        services.focus(node);
        draw(1);
        if constexpr (blends)
            // The steps at the game's rate, the picture at every frame the display shows (D-187).
            pacer_.start(services, Play::steps_per_second, [this](std::int32_t steps) { run(steps); }, [this](double alpha) { draw(alpha); });
        else
            pacer_.start(services, Play::steps_per_second, [this](std::int32_t steps) { run(steps), draw(1); });
    }

    bool on_event(omui::EventContext& ctx, const omui::InputEvent& event) {
        const bool looked = picture_ && picture_->shape.look && view_.on_event(ctx, event);
        const bool played = services_ && meng::ui::feed(sampler_, event, services_->bounds(node_));
        return looked || played;
    }

    void device_leaves() {  // drawn by the reference until there is a device again
        on_device_ = false;
        if constexpr (DevicePicture<Picture, State>)
            if (picture_) picture_->leave();
    }

    // The game as played so far (none before it is mounted, or where it could not be begun).
    [[nodiscard]] const Runtime* game() const noexcept { return game_ ? &*game_ : nullptr; }
    [[nodiscard]] const G& rules() const noexcept { return game_rules_; }
    [[nodiscard]] const Picture* picture() const noexcept { return picture_.get(); }
    // Whether the picture is drawn on the host's device and shown as it is (else: the reference's pixels).
    [[nodiscard]] bool drawn_on_device() const noexcept { return on_device_; }
    // What the game's events are heard with (none: not made, or not heard).
    [[nodiscard]] const Sound* sound() const noexcept { return sound_ ? &*sound_ : nullptr; }
    // What was played so far, as a recording.
    [[nodiscard]] std::string recorded() const { return game_ ? meng::runtime::recorded(*game_, options().heading) : std::string(); }

private:
    void failed(const std::string& why) {
        if constexpr (requires { game_rules_.failed(why); }) game_rules_.failed(why);
        else std::println(std::cerr, "{}: {}", name, why);
    }

    void show() {
        const PictureShape& shape = picture_->shape;
        Viewport::Shown shown{.label = shape.label, .subject = &*game_, .width = shape.width, .height = shape.height, .pixels_stay = shape.cells, .look = shape.look};
        shown.pixels = [this] { return pixels_; };
        if constexpr (DevicePicture<Picture, State>)
            shown.texture = [this]() -> std::optional<mlibs::rhi::Texture> { return on_device_ ? picture_->texture() : std::nullopt; };
        view_.show(std::move(shown));
    }

    void hear() {
        auto made = game_rules_.sound(game_->state());
        if (!made) return std::println(std::cerr, "{}: no sound ({})", name, made.error());
        sound_ = std::move(*made);
        if (const auto opened = output_.open(sound_->mixer(), options().hearing); !opened) std::println(std::cerr, "{}: no sound ({})", name, opened.error());
    }

    void run(std::int32_t steps) {
        if (!game_) return;
        while (steps-- > 0 && !Play::over(game_->state())) {
            if constexpr (blends) picture_->keep(game_->state()), stepped_ = true;
            typename Play::Input input{};
            input.player = sampler_.sample();
            if constexpr (requires { G::look_rates; }) look_.give(view_.take_look(), G::look_rates, Play::steps_per_second, input.player);
            game_->step(input);
            if constexpr (heard) if (sound_) sounds_begun_ += static_cast<std::uint64_t>(sound_->hear(game_->state()));
        }
        if constexpr (heard) if (sound_) output_.fill(sound_->mixer());
        if constexpr (requires { game_rules_.after(game_->state()); }) game_rules_.after(game_->state());
    }

    void draw(double alpha) {
        if (!game_ || !picture_) return;
        const State& state = game_->state();
        // Between the step before and this one; the state's own where none was taken or the game is over (nothing moves).
        const double between = stepped_ && !Play::over(state) ? alpha : 1.0;
        on_device_ = false;
        if constexpr (DevicePicture<Picture, State>) {
            mlibs::rhi::Device* device = services_->device();
            if (device && device != refused_) {
                // The node's own pixels: no more drawn than are shown, none stretched.
                const omui::Rect box = services_->bounds(node_);
                const float scale = services_->pixel_scale();
                const bool shown = box.width > 0 && box.height > 0;  // none: not laid out yet, the size the picture has
                const auto pixels = [&](float length) { return shown ? static_cast<std::uint32_t>(std::max(1L, std::lround(length * scale))) : 0u; };
                on_device_ = picture_->draw(state, Frame{between, device, pixels(box.width), pixels(box.height)});
                if (!on_device_) refused_ = device;
            }
        }
        if (!on_device_) pixels_ = picture_->draw(state, between);
        view_.changed();
    }

    static constexpr bool heard = !std::same_as<Sound, std::monostate>;

    G                                        game_rules_;
    std::optional<Runtime>                   game_;
    Sampler                                  sampler_;
    MouseLook                                look_;
    std::unique_ptr<Picture>                 picture_;
    std::optional<mrender::raster::ImageView> pixels_;
    const mlibs::rhi::Device*                refused_ = nullptr;  // the device it could not be drawn on
    std::optional<Sound>                     sound_;
    bool                                     stepped_ = false, on_device_ = false;
};

// The window of a game the runtime shows, wherever in the interface it is (none: not mounted).
template <class G>
[[nodiscard]] const GameWindow<G>* window_of(omui::Runtime& runtime) {
    const GameWindow<G>* found = nullptr;
    runtime.walk([&](omui::NodeId node, int) {
        if (!found) found = runtime.component<GameWindow<G>>(node);
    });
    return found;
}

// The application a game is: `made` as the caller wrote it — `omui::AppSpec` or any type with its `view`, `setup` and
// `teardown` (so this library brings no application's world with it) — with the game's window in the interface `around`
// puts it in (the world element given it; its id the caller's), recording what was played when it closes.
template <class G, class Spec>
[[nodiscard]] Spec game_app(Spec made, GameOptions options, std::function<omui::Element(omui::Element world)> around) {
    GameWindow<G>::options() = options;
    made.setup = [](omui::Runtime&) { omui::register_type(omui::component_type<GameWindow<G>>()); };
    made.view = [around = std::move(around)] {
        omui::Element world;
        world.type = &omui::component_type<GameWindow<G>>();
        return around(std::move(world));
    };
    made.teardown = [record = std::move(options.record)](omui::Runtime& runtime) {
        if (record.empty()) return;
        const auto* window = window_of<G>(runtime);
        if (!window || !window->game()) return;
        std::ofstream file(record, std::ios::binary);
        file << window->recorded();
    };
    return made;
}

}  // namespace meng::ui
