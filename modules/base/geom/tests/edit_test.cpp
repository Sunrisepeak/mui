// mlibs.geom's path editing (ED9): anchors read from path data (a closed contour's return counted once, a quadratic as
// its cubic), an anchor inserted on the curve itself at several places, anchors and handles moved with the other
// handle mirrored, corners and smooth anchors, a pen's path, shapes, path data written and read back, and refusals.
import std;
import mlibs.geom;
import mcpplibs.mtest;

using namespace mlibs::geom;
using namespace mcpplibs::mtest;

namespace {

PathData parsed(std::string_view text) {
    auto path = parse_path_data(text);
    expect(fatal(path.has_value())) << text;
    return std::move(*path);
}
bool near(Point one, Point other, float within = 1e-4f) { return std::abs(one.x - other.x) <= within && std::abs(one.y - other.y) <= within; }
Point cubic_at(Point p0, Point p1, Point p2, Point p3, double t) {
    const double u = 1 - t;
    const auto mix = [&](float a, float b, float c, float d) { return static_cast<float>(u * u * u * a + 3 * u * u * t * b + 3 * u * t * t * c + t * t * t * d); };
    return {mix(p0.x, p1.x, p2.x, p3.x), mix(p0.y, p1.y, p2.y, p3.y)};
}

}  // namespace

UTest cases{"geom.edit", [] {
    "anchors: a closed contour's return counted once, a quadratic as its cubic, contours numbered through the path"_test = [] {
        const PathData path = parsed("M0 0 L10 0 C15 0 20 5 20 10 L0 0 Z M30 0 Q40 0 40 10");
        const auto all = anchors(path.view());
        expect(fatal(eq(all.size(), 5u)));
        expect(eq(all[0].contour, 0u) && eq(all[3].contour, 1u)) << "two contours";
        expect(all[1].out.has_value() && all[2].in.has_value() && !all[2].out.has_value()) << "the cubic's handles on its ends";
        expect(near(*all[3].out, {30 + 20.0f / 3, 0}) && near(*all[4].in, {40, 10 - 20.0f / 3})) << "the quadratic's control two thirds along";
        expect(eq(segments(path.view()), 4u)) << "three in the closed contour, one in the open";
        // Written back: the same anchors.
        const auto again = anchors(parsed(format_path_data(path.view())).view());
        expect(eq(again.size(), all.size()));
    };

    "an anchor inserted on a cubic lies on it, and the two halves draw the same curve, at five places"_test = [] {
        const Point p0{0, 0}, p1{10, 0}, p2{20, 10}, p3{20, 20};
        const PathData path = parsed("M0 0 C10 0 20 10 20 20");
        for (const double t : {0.1, 0.3, 0.5, 0.7, 0.9}) {
            const auto split = insert_anchor(path.view(), 0, t);
            expect(fatal(split.has_value())) << (split ? "" : split.error());
            const auto all = anchors(split->view());
            expect(fatal(eq(all.size(), 3u)));
            expect(near(all[1].at, cubic_at(p0, p1, p2, p3, t))) << "on the curve at " << t;
            // Each half at its middle is the original at the middle of its stretch.
            const Point first = cubic_at(all[0].at, *all[0].out, *all[1].in, all[1].at, 0.5), second = cubic_at(all[1].at, *all[1].out, *all[2].in, all[2].at, 0.5);
            expect(near(first, cubic_at(p0, p1, p2, p3, t / 2)) && near(second, cubic_at(p0, p1, p2, p3, (1 + t) / 2))) << "the halves at " << t;
            expect(all[1].kind() != AnchorKind::corner) << "a split point is smooth";
        }
        const auto on_line = insert_anchor(parsed("M0 0 L10 0 L10 10 Z").view(), 2, 0.25);
        expect(fatal(on_line.has_value()));
        expect(eq(format_path_data(on_line->view()), std::string("M0 0 L10 0 L10 10 L7.5 7.5 Z"))) << "the closing segment split: " << format_path_data(on_line->view());
    };

    "an anchor moved carries its handles; a handle moved turns the other as asked"_test = [] {
        const PathData path = parsed("M0 0 C0 10 10 10 10 0 C10 -10 20 -10 20 0");
        const auto moved = move_anchor(path.view(), 1, {12, 3});
        expect(fatal(moved.has_value()));
        const auto after = anchors(moved->view());
        expect(near(after[1].at, {12, 3}) && near(*after[1].in, {12, 13}) && near(*after[1].out, {12, -7}));
        const auto turned = move_handle(path.view(), 1, Side::out, {14, -3}, Mirror::angle);
        expect(fatal(turned.has_value()));
        const auto one = anchors(turned->view())[1];
        expect(near(*one.out, {14, -3}) && one.kind() == AnchorKind::smooth) << "turned opposite, its length kept";
        expect(std::abs(std::hypot(one.in->x - 10, one.in->y - 0) - 10) < 1e-4f);
        const auto both = move_handle(path.view(), 1, Side::out, {14, -3}, Mirror::angle_and_length);
        expect(both.has_value() && anchors(both->view())[1].kind() == AnchorKind::symmetric);
        const auto alone = move_handle(path.view(), 1, Side::out, {14, -3}, Mirror::none);
        expect(alone.has_value() && near(*anchors(alone->view())[1].in, {10, 10})) << "the other left where it was";
        const auto ends = move_handle(path.view(), 0, Side::in, {1, 1});
        expect(!ends.has_value() && ends.error().contains("begins")) << "an open contour's first anchor has nothing before it";
    };

    "corners and smooth anchors; an anchor taken out joins its segments"_test = [] {
        const PathData square = parsed("M0 0 L10 0 L10 10 L0 10 Z");
        const auto smooth = set_anchor_kind(square.view(), 1, AnchorKind::smooth);
        expect(fatal(smooth.has_value()));
        const auto one = anchors(smooth->view())[1];
        expect(one.kind() == AnchorKind::symmetric) << "both neighbours ten away: a third of each, opposite";
        // Along the diagonal from (0, 0) to (10, 10), a third of ten each way.
        const float leg = 10.0f / 3 / std::sqrt(2.0f);
        expect(near(*one.in, {10 - leg, -leg}, 1e-3f) && near(*one.out, {10 + leg, leg}, 1e-3f)) << one.in->x << " " << one.in->y;
        const auto corner = set_anchor_kind(smooth->view(), 1, AnchorKind::corner);
        expect(fatal(corner.has_value()));
        expect(eq(format_path_data(corner->view()), std::string("M0 0 L10 0 L10 10 L0 10 Z"))) << "back to lines: " << format_path_data(corner->view());
        const auto removed = remove_anchor(square.view(), 2);
        expect(fatal(removed.has_value()));
        expect(eq(format_path_data(removed->view()), std::string("M0 0 L10 0 L0 10 Z")));
        const auto curve = remove_anchor(parsed("M0 0 C0 10 10 10 10 0 C10 -10 20 -10 20 0").view(), 1);
        expect(curve.has_value() && eq(format_path_data(curve->view()), std::string("M0 0 C0 10 20 -10 20 0"))) << "the outer handles kept";
        const auto two = remove_anchor(parsed("M0 0 L10 0").view(), 0);
        expect(!two.has_value() && two.error().contains("two anchors"));
    };

    "a pen's clicks and drags; shapes from their tops, clockwise; path data read back the same"_test = [] {
        const std::array<PenPoint, 3> clicks{PenPoint{{0, 0}, {}}, PenPoint{{10, 0}, Point{15, 5}}, PenPoint{{20, 20}, {}}};
        const auto drawn = pen(clicks);
        expect(fatal(drawn.has_value()));
        expect(eq(format_path_data(drawn->view()), std::string("M0 0 C0 0 5 -5 10 0 C15 5 20 20 20 20"))) << format_path_data(drawn->view());
        expect(anchors(drawn->view())[1].kind() == AnchorKind::symmetric) << "a drag makes a symmetric anchor";
        const auto closed = pen(clicks, true);
        expect(closed.has_value() && format_path_data(closed->view()).ends_with("Z"));
        expect(eq(format_path_data(rectangle_path({0, 0, 10, 5}).view()), std::string("M0 0 L10 0 L10 5 L0 5 Z")));
        const auto rounded = anchors(rectangle_path({0, 0, 20, 10}, 4).view());
        expect(eq(rounded.size(), 8u) && near(rounded[0].at, {4, 0}));
        const auto ellipse = anchors(ellipse_path({0, 0}, {10, 5}).view());
        expect(eq(ellipse.size(), 4u) && near(ellipse[0].at, {0, -5}) && near(ellipse[1].at, {10, 0}));
        for (const Anchor& one : ellipse) expect(one.kind() == AnchorKind::symmetric);
        const auto hexagon = polygon_path({0, 0}, 10, 6);
        expect(fatal(hexagon.has_value()));
        for (const Anchor& one : anchors(hexagon->view())) expect(std::abs(std::hypot(one.at.x, one.at.y) - 10) < 1e-4f);
        const auto star = star_path({0, 0}, 10, 4, 5);
        expect(fatal(star.has_value()));
        const auto points = anchors(star->view());
        expect(eq(points.size(), 10u) && near(points[0].at, {0, -10}) && std::abs(std::hypot(points[1].at.x, points[1].at.y) - 4) < 1e-4f);
        // Written and read back: the same points.
        const PathData curvy = parsed("M1.25 -3.5 C4 0.125 7.75 2 9 9 Q10 10 12.5 7 L0 0 Z");
        const PathData back = parsed(format_path_data(curvy.view()));
        expect(std::ranges::equal(back.points, curvy.points) && std::ranges::equal(back.verbs, curvy.verbs));
        expect(eq(format_path_data(parsed("M-0.0001 0").view()), std::string("M0 0"))) << "no negative zero";
        expect(eq(format_path_data(top_left_starts(parsed("M34 34 L-34 34 L-34 -34 L34 -34 Z M5 5 L6 6").view()).view()), std::string("M-34 -34 L34 -34 L34 34 L-34 34 Z M5 5 L6 6")))
            << "a closed contour from its top left, an open one as it was";
    };

    "refusals name what was asked"_test = [] {
        const PathData path = parsed("M0 0 L10 0 L10 10");
        const auto far = move_anchor(path.view(), 5, {0, 0});
        expect(!far.has_value() && far.error().contains("no anchor 5"));
        const auto outside = insert_anchor(path.view(), 0, 1.0);
        expect(!outside.has_value() && outside.error().contains("between 0 and 1"));
        expect(!insert_anchor(path.view(), 2, 0.5).has_value()) << "an open contour of three anchors has two segments";
        expect(!polygon_path({0, 0}, 10, 2).has_value() && !star_path({0, 0}, 0, 4, 5).has_value());
        expect(!pen({}).has_value());
    };
}};
