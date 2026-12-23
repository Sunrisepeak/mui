// The ribbon: a line along points, as wide at each as said, round at its ends.
import std;
import mlibs.geom;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace geom = mlibs::geom;

namespace {

struct Place {
    double x = 0, y = 0;
};

// What a ribbon was given to: each call a line of words.
struct Said {
    std::vector<std::string> calls;
    Place first{}, last{};
    void move_to(Place to) { calls.push_back(std::format("M {} {}", to.x, to.y)), first = last = to; }
    void line_to(Place to) { calls.push_back(std::format("L {} {}", to.x, to.y)), last = to; }
    void cubic_to(Place, Place, Place to) { calls.push_back(std::format("C {} {}", to.x, to.y)), last = to; }
    void close() { calls.push_back("Z"); }
};

Said said(const std::vector<Place>& along, const std::vector<double>& halves) {
    Said out;
    geom::ribbon(std::span<const Place>(along), std::span<const double>(halves), out);
    return out;
}

}  // namespace

UTest cases{"geom.ribbon", [] {
    "a side out, round the end, the other side back, round: one closed contour that ends where it began"_test = [] {
        const Said out = said({{0, 0}, {10, 0}}, {2, 1});
        expect(out.calls == std::vector<std::string>{"M 0 2", "L 10 1", "C 11 0", "C 10 -1", "L 0 -2", "C -2 0", "C 0 2", "Z"}) << std::format("{}", out.calls);
    };

    "a half width of 0 at an end is a point there, not a cap"_test = [] {
        const Said out = said({{0, 0}, {10, 0}, {20, 0}}, {0, 3, 0});
        expect(out.calls == std::vector<std::string>{"M 0 0", "L 10 3", "L 20 0", "L 10 -3", "L 0 0", "Z"}) << std::format("{}", out.calls);
    };

    "points on one another are one, with the first's width; fewer than two points are nothing"_test = [] {
        const Said out = said({{0, 0}, {0.05, 0}, {10, 0}, {10, 0}}, {2, 9, 1, 9});
        expect(out.calls == said({{0, 0}, {10, 0}}, {2, 1}).calls) << std::format("{}", out.calls);
        expect(said({}, {}).calls.empty() && said({{1, 1}}, {2}).calls.empty() && said({{1, 1}, {1, 1.05}}, {2, 2}).calls.empty());
    };

    "a turn back has a side all the same, and a line of thousands of points is one contour"_test = [] {
        const Said back = said({{0, 0}, {5, 0}, {0, 0}}, {1, 1, 1});
        expect(back.calls.front() == "M 0 1" && back.calls.back() == "Z") << std::format("{}", back.calls);
        std::vector<Place> along;
        for (int index = 0; index < 3000; ++index) along.push_back({index * 1.0, 0});
        const Said out = said(along, std::vector<double>(along.size(), 1.0));
        expect(eq(out.calls.size(), std::size_t{2 * 2999 + 4 + 2})) << out.calls.size();
    };
}};
