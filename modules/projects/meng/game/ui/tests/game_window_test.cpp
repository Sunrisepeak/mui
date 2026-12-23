// A game's window (meng.ui.game) with no display: a dot walked by keys and turned by the mouse, its picture shown,
// its HUD told each step, and its recording played by the runtime alone to the same bits.
import std;
import mlibs.text.harfbuzz;
import omui.core;
import omui.view;
import omui.host.headless;
import meng.ui.game;
import mrender.raster;
import meng.agent;
import mlibs.input;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace omui;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection made = [] {
        mlibs::text::FontCollection collection{mlibs::text::harfbuzz::shaper()};
        (void)collection.add_defaults();
        return collection;
    }();
    return made;
}

struct Walk {
    std::int64_t across = 0, turned = 0, steps = 0;
    std::uint64_t seed = 0;
};
struct Pushed {
    meng::Actions player;
};
struct Dots {
    using State = Walk;
    using Input = Pushed;
    static constexpr std::int32_t steps_per_second = 60;
    static void step(Walk& state, const Pushed& input) {
        state.across += input.player.axes[0], state.turned += input.player.axes[2], ++state.steps;
    }
    static std::uint64_t checksum(const Walk& state) noexcept {
        return static_cast<std::uint64_t>(state.across * 31 + state.turned * 17 + state.steps) ^ state.seed;
    }
    static void play(Pushed& input, const meng::Actions& actions) { input.player = actions; }
    static bool over(const Walk&) noexcept { return false; }
    static std::string observe(const Walk& state, bool) { return std::format("{{\"across\":{}}}", state.across); }
    static std::expected<Walk, std::string> begin(std::string_view heading) {
        if (!heading.starts_with("seed ")) return std::unexpected(std::string("line 1: `seed N`"));
        Walk state;
        state.seed = static_cast<std::uint64_t>(heading.back() - '0');
        return state;
    }
};

// Its picture: one colour, kept between steps (so drawn at every frame).
struct Plain {
    meng::ui::PictureShape shape{.label = "the dots", .width = 64, .height = 36, .look = true};
    mrender::raster::Surface surface{64, 36};
    int kept = 0;
    double last = 0;
    void keep(const Walk&) { ++kept; }
    std::optional<mrender::raster::ImageView> draw(const Walk&, double alpha) {
        last = alpha;
        return surface.view();
    }
};

struct Field {
    using Play = Dots;
    static constexpr std::string_view name = "dots-field";
    static constexpr meng::ui::LookRates look_rates{.turn = 3, .look = 3, .per_pixel = 0.01};
    static mlibs::input::Bindings bindings() {
        mlibs::input::Bindings made;
        made.key(mlibs::input::Key::d, mlibs::input::Axis{0, 1});
        return made;
    }
    static std::expected<std::unique_ptr<Plain>, std::string> picture(const Walk&, std::string_view) { return std::make_unique<Plain>(); }
    std::int64_t told = 0;
    void after(const Walk& state) { told = state.steps; }
};

// An application as `omui::AppSpec` says one, what a game's window fills.
struct Spec {
    std::string                   id, title;
    std::function<View()>         view;
    std::function<void(Runtime&)> setup, teardown;
};

}  // namespace

UTest cases{"meng.ui.game", [] {
    "a game's window steps the game by the person's input, shows its picture, and records what the runtime alone plays to the same bits"_test = [] {
        HeadlessOptions options;
        options.level = HeadlessLevel::pixels;
        options.size = {320, 200};
        options.fonts = &fonts();
        Headless host(options);
        const Spec spec = meng::ui::game_app<Field>(Spec{.id = "test.dots", .title = "Dots"}, {.hearing = meng::ui::Hearing::none, .heading = "seed 7"},
                                                    [](Element world) {
                                                        world.id = "field";
                                                        return column({}, {std::move(world)});
                                                    });
        spec.setup(host.runtime());
        host.mount("main", spec.view());
        host.step();
        const auto* window = meng::ui::window_of<Field>(host.runtime());
        expect(fatal(window != nullptr && window->game() != nullptr && window->picture() != nullptr));
        host.click(host.runtime().bounds(host.runtime().find("main/field")).center());
        host.step({KeyEvent{.kind = KeyKind::down, .key = Key::d}});
        for (int frame = 0; frame < 30; ++frame) host.move_by({2, 0}), host.step();
        host.step({KeyEvent{.kind = KeyKind::up, .key = Key::d}});
        for (int frame = 0; frame < 30; ++frame) host.step();
        const Walk& played = window->game()->state();
        expect(gt(played.across, 0)) << "d walks";
        // 60 pixels of the hand at 0.01 radians each are 0.6 radians, and a full axis turns 0.05 radians a step:
        // every bit of it is given out, none twice.
        expect(lt(std::abs(static_cast<double>(played.turned) / 32767.0 * 0.05 - 0.6), 1e-4)) << "the mouse's look is all given: " << played.turned;
        expect(eq(window->rules().told, played.steps) && eq(static_cast<std::int64_t>(window->picture()->kept), played.steps)) << "the HUD told and the step before kept";

        const std::string lines = window->recorded();
        expect(lines.starts_with("seed 7\n")) << lines.substr(0, 20);
        const auto alone = meng::runtime::replayed<Dots>(lines);
        expect(fatal(alone.has_value())) << (alone ? "" : alone.error());
        expect(eq(alone->steps, played.steps) && eq(Dots::checksum(*alone), Dots::checksum(played)));
    };
}};
