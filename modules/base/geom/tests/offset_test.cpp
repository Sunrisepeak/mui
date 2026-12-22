// mlibs.geom.offset: the joins, the ends, outward and inward, against closed forms; the same outline the same bytes.
import std;
import mlibs.geom;
import mlibs.geom.offset;
import mlibs.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace geom = mlibs::geom;
using geom::Ends, geom::Join;

namespace {

constexpr double pi = std::numbers::pi;

geom::PathData path(std::string_view text) { return *geom::parse_path_data(text); }
// What contours of lines enclose, by their winding.
double area(const geom::PathData& lines) {
    const auto region = geom::region_of(lines.view());
    return region ? geom::area(*region) : -1;
}
double moved(const geom::PathData& outline, double distance, Join join, Ends ends = Ends::closed) {
    const auto made = geom::offset(outline.view(), distance, {.join = join, .ends = ends});
    return made ? area(*made) : -1;
}

}  // namespace

static UTest cases{"mlibs.geom offset", [] {

    "a square, outward by each join and inward"_test = [] {
        const geom::PathData square = path("M0 0 H2 V2 H0 Z");
        expect(moved(square, 1, Join::miter) == 16) << "a square of 4";
        expect(moved(square, 1, Join::bevel) == 14) << "its corners cut";
        // Round joins are chords within the tolerance (1/64): an arc of length L loses less than L / 64.
        expect(std::abs(moved(square, 1, Join::round) - (4 + 8 + pi)) < 2 * pi / 64);
        expect(moved(square, -0.5, Join::miter) == 1);
        expect(moved(square, -1.5, Join::miter) == 0) << "past its middle: nothing";
        expect(moved(square, 0.5, Join::miter, Ends::joined) == 8) << "a band along it: 9 less 1";
    };

    "a line made a band, by each of its ends"_test = [] {
        const geom::PathData line = path("M0 0 H10");
        expect(moved(line, 1, Join::miter, Ends::butt) == 20);
        expect(moved(line, 1, Join::miter, Ends::square) == 24);
        expect(std::abs(moved(line, 1, Join::miter, Ends::round) - (20 + pi)) < 2 * pi / 64);
    };

    "a disc grown is the bigger disc; twice the same; what is refused"_test = [] {
        const geom::PathData disc = geom::path_of(geom::disc({0, 0}, 10));
        const auto grown = geom::offset(disc.view(), 2, {.join = Join::round}), again = geom::offset(disc.view(), 2, {.join = Join::round});
        expect(grown && again);
        if (!grown || !again) return;
        expect(std::abs(area(*grown) - pi * 144) < 2 * pi * 12 / 64) << area(*grown);
        expect(grown->verbs == again->verbs && grown->points == again->points);
        expect(!geom::offset(disc.view(), std::numeric_limits<double>::infinity()) && !geom::offset(disc.view(), 1, {.miter_limit = 0.5}) && !geom::offset(disc.view(), 1, {.grid = 0}));
    };
}};
