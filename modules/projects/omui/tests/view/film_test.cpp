// A cut drawn frame by frame (omui.film's CutFrames) on a window of the test's own, which counts what is drawn: a later
// frame is come to by stepping and drawing only it, and is the same as come to one by one.
import std;
import omui.core;
import omui.view;
import omui.film;
import mrender.raster;
import hanim.timeline;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace omui;

namespace {

// What CutFrames asks of a window: its size and its picture, here one pixel holding how many times it was stepped.
struct Counting {
    struct Sized {
        [[nodiscard]] Size size() const { return {64, 36}; }
    };
    struct Refusal {
        [[nodiscard]] std::string text() const { return "no"; }
    };
    mrender::raster::Surface surface{1, 1};
    std::uint32_t steps = 0;
    int drawn = 0;
    Sized runtime() const { return {}; }
    const mrender::raster::Surface& pixels() {
        ++drawn;
        surface.row(0)[0] = {static_cast<std::uint8_t>(steps), 0, 0, 255};
        return surface;
    }
    std::expected<const mrender::raster::Surface*, Refusal> framed(Rect, const std::string&) { return &pixels(); }
};

hanim::timeline::Timeline two_seconds() {
    hanim::timeline::Timeline cut;
    cut.rate = {24, 1};
    cut.width = 64, cut.height = 36;
    cut.tracks.push_back({.name = "states", .kind = hanim::timeline::Kind::video, .clips = {{.name = "one", .source = "one", .length = cut.rate.frame_time(48)}}});
    return cut;
}

static UTest cases{"view.film", [] {
    "a later frame is stepped to and only it drawn, the same as come to one by one; an earlier one is refused"_test = [] {
        std::vector<double> at;
        const auto step = [](Counting& window, std::vector<double>* said) {
            return [&window, said](const hanim::timeline::Moment&, double seconds) -> std::expected<void, std::string> {
                ++window.steps;
                if (said) said->push_back(seconds);
                return {};
            };
        };
        Counting one_by_one, jumping;
        CutFrames every(one_by_one, two_seconds(), {30000, 1001}, "", step(one_by_one, nullptr));
        CutFrames some(jumping, two_seconds(), {30000, 1001}, "", step(jumping, &at));
        expect(eq(every.count(), std::size_t{60})) << "two seconds of 29.97 begin 60 frames";
        std::uint8_t fortieth = 0;
        for (std::size_t index = 0; index <= 40; ++index) {
            const auto picture = every.frame(index);
            expect(fatal(picture.has_value()));
            fortieth = (**picture).row(0)[0].r;
        }
        expect(fatal(some.frame(3).has_value()));
        const auto later = some.frame(40);
        expect(fatal(later.has_value()));
        expect(eq((**later).row(0)[0].r, fortieth) && eq(int(fortieth), 41));
        expect(eq(jumping.drawn, 2) && eq(one_by_one.drawn, 41)) << jumping.drawn << one_by_one.drawn;
        expect(eq(at.size(), std::size_t{41}) && at[40] == 40 * 1001.0 / 30000);
        const auto again = some.frame(40);
        expect(again && eq(jumping.drawn, 2)) << "the last again is its picture as it was";
        const auto back = some.frame(12);
        expect(!back && back.error().contains("onwards")) << (back ? "" : back.error());
        expect(!some.frame(60).has_value());
    };
}};

}  // namespace
