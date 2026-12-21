// A pointer's ray put on a handle's axis and plane (mlibs.geom.api:handle; the foundation plan's ML17): where the
// ray is nearest the axis, where it crosses the plane — exact for cases whose answers are whole numbers — and what
// happens as the view lies along the axis or in the plane: a clear refusal at the limit, a finite answer up to it,
// never a NaN.
import std;
import mlibs.geom;
import mlibs.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace geom = mlibs::geom;
using mlibs::math::Vec3;

static UTest cases{"geom.handle", [] {

    "along X: a ray from above the axis lands where it comes down; the answer is the number it is"_test = [] {
        // From (3, 4, 0) straight down onto the X axis through the origin: nearest at x = 3, 4 away.
        const auto drag = geom::on_axis({{3, 4, 0}, {0, -1, 0}}, {0, 0, 0}, {1, 0, 0});
        expect(fatal(drag.has_value()));
        expect(eq(drag->along, 3.0) && eq(drag->ray, 4.0) && eq(drag->gap, 0.0) && eq(drag->sine, 1.0));
        expect(drag->point == Vec3{3, 0, 0});
        // The same from the side (the ray passes the axis 2 away, in front of it): the nearest is still at x = 3.
        const auto beside = geom::on_axis({{3, 0, 2}, {0, 0, -1}}, {0, 0, 0}, {1, 0, 0});
        expect(fatal(beside.has_value()));
        expect(eq(beside->along, 3.0) && eq(beside->ray, 2.0));
        // Along the axis from a place that is not the origin: measured from the handle's own origin, along its direction.
        const auto moved = geom::on_axis({{7, 1, 5}, {0, 0, -1}}, {2, 1, 0}, {1, 0, 0});
        expect(fatal(moved.has_value()));
        expect(eq(moved->along, 5.0) && eq(moved->gap, 0.0)) << moved->gap;
        // A reversed axis reads the other sign; a longer one the same, its direction is what counts.
        const auto back = geom::on_axis({{3, 4, 0}, {0, -1, 0}}, {0, 0, 0}, {-5, 0, 0});
        expect(fatal(back.has_value()));
        expect(eq(back->along, -3.0));
        // A ray that is not of length 1 is the same ray.
        const auto longer = geom::on_axis({{3, 4, 0}, {0, -10, 0}}, {0, 0, 0}, {1, 0, 0});
        expect(longer && eq(longer->along, 3.0) && eq(longer->ray, 4.0));
    };

    "the pointer slides along the axis as a ray tilted through a point of it: the arithmetic of a drag"_test = [] {
        // The camera at (0, 3, 10), the pointer on the X axis point (x, 0, 0) for x = -4 … 4: the nearest is that point.
        for (int x = -4; x <= 4; ++x) {
            const Vec3 target{static_cast<float>(x), 0, 0};
            const Vec3 from{0, 3, 10};
            const auto drag = geom::on_axis({from, target - from}, {0, 0, 0}, {1, 0, 0});
            expect(fatal(drag.has_value()));
            expect(near(drag->along, static_cast<double>(x), 1e-5)) << x << ' ' << drag->along;
            expect(drag->gap < 1e-5);
        }
        // The delta between two pointer positions is the distance the handle moves: 1.5 → 3.5 is 2.
        const Vec3 camera{0, 3, 10};
        const auto first = geom::on_axis({camera, Vec3{1.5f, 0, 0} - camera}, {0, 0, 0}, {1, 0, 0});
        const auto second = geom::on_axis({camera, Vec3{3.5f, 0, 0} - camera}, {0, 0, 0}, {1, 0, 0});
        expect(first && second && near(second->along - first->along, 2.0, 1e-5));
    };

    "in the XY plane: the crossing's coordinates along the two directions"_test = [] {
        const auto slide = geom::on_plane({{2, 3, 10}, {0, 0, -1}}, {0, 0, 0}, {1, 0, 0}, {0, 1, 0});
        expect(fatal(slide.has_value()));
        expect(eq(slide->first, 2.0) && eq(slide->second, 3.0) && eq(slide->ray, 10.0) && eq(slide->sine, 1.0));
        expect(slide->point == Vec3{2, 3, 0});
        // A plane through another point; directions of other lengths give coordinates in their own units.
        const auto shifted = geom::on_plane({{5, 5, 10}, {0, 0, -1}}, {1, 1, 4}, {2, 0, 0}, {0, 4, 0});
        expect(fatal(shifted.has_value()));
        expect(eq(shifted->first, 2.0) && eq(shifted->second, 1.0)) << shifted->first << ' ' << shifted->second;
        // Not at right angles: the coordinates are those of the sum a × first + b × second.
        const auto slanted = geom::on_plane({{3, 2, 10}, {0, 0, -1}}, {0, 0, 0}, {1, 0, 0}, {1, 1, 0});
        expect(fatal(slanted.has_value()));
        expect(near(slanted->first, 1.0, 1e-12) && near(slanted->second, 2.0, 1e-12));
        // A tilted ray: from the camera through (1, -2, 0).
        const Vec3 camera{0, 2, 8};
        const auto tilted = geom::on_plane({camera, Vec3{1, -2, 0} - camera}, {0, 0, 0}, {1, 0, 0}, {0, 1, 0});
        expect(fatal(tilted.has_value()));
        expect(near(tilted->first, 1.0, 1e-6) && near(tilted->second, -2.0, 1e-6));
    };

    "near parallel: a finite answer down to the limit, a refusal below it, never a NaN, and nothing jumps at it"_test = [] {
        // The view tilts toward the axis: the angle from 90° (across) to 0 (along). The answer for the pointer 1 along
        // the axis grows as the angle closes — and is refused when its sine is under the limit.
        const double limit = geom::least_sine;
        std::size_t answered = 0, refused = 0;
        for (int step = 0; step <= 60; ++step) {
            const double angle = (1.5707963267948966 * (60 - step)) / 60.0;  // 90° … 0
            // The ray from 10 units back along the axis' direction tilted by `angle` from the axis, passing the point (1, 0, 0).
            const double dx = std::cos(angle), dz = std::sin(angle);
            const Vec3 from{static_cast<float>(1 - 10 * dx), 0, static_cast<float>(-10 * dz)};
            const auto drag = geom::on_axis({from, {static_cast<float>(dx), 0, static_cast<float>(dz)}}, {0, 0, 0}, {1, 0, 0});
            if (drag) {
                ++answered;
                expect(std::isfinite(drag->along) && std::isfinite(drag->gap) && std::isfinite(drag->ray)) << angle;
                expect(drag->sine >= limit) << angle;
                expect(near(drag->along, 1.0, 1e-3 / std::max(drag->sine, 1e-3))) << angle << ' ' << drag->along;
            } else {
                ++refused;
                expect(drag.error() == geom::DragRefusal::parallel) << angle;
                expect(std::sin(angle) < limit * 1.1) << "refused only at the limit";
            }
        }
        expect(answered > 55 && refused >= 1) << answered << ' ' << refused;
        // Exactly along the axis, and exactly opposite: a refusal.
        const auto along = geom::on_axis({{-5, 0, 0}, {1, 0, 0}}, {0, 0, 0}, {1, 0, 0});
        expect(!along && along.error() == geom::DragRefusal::parallel);
        const auto against = geom::on_axis({{5, 1, 0}, {-1, 0, 0}}, {0, 0, 0}, {1, 0, 0});
        expect(!against && against.error() == geom::DragRefusal::parallel);
        // The same for a plane the view lies in.
        const auto flat = geom::on_plane({{0, 0, 5}, {1, 0, 0}}, {0, 0, 0}, {1, 0, 0}, {0, 1, 0});
        expect(!flat && flat.error() == geom::DragRefusal::parallel);
        const auto nearly = geom::on_plane({{0, 0, 5}, {1, 0, -0.0005f}}, {0, 0, 0}, {1, 0, 0}, {0, 1, 0});
        expect(!nearly && nearly.error() == geom::DragRefusal::parallel);
        const auto grazing = geom::on_plane({{0, 0, 5}, {1, 0, -0.05f}}, {0, 0, 0}, {1, 0, 0}, {0, 1, 0});
        expect(grazing.has_value() && std::isfinite(grazing->first) && near(grazing->first, 100.0, 1e-2)) << (grazing ? grazing->first : 0);
        // A limit of the caller's own.
        const auto strict = geom::on_plane({{0, 0, 5}, {1, 0, -0.05f}}, {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, 0.1);
        expect(!strict && strict.error() == geom::DragRefusal::parallel);
    };

    "behind the ray, degenerate, not finite: each refused with its reason"_test = [] {
        // The axis is behind the camera: the nearest point is at a negative distance along the ray.
        const auto behind = geom::on_axis({{0, 0, 5}, {0, 0, 1}}, {0, 0, 0}, {1, 0, 0});
        expect(!behind && behind.error() == geom::DragRefusal::behind);
        const auto plane_behind = geom::on_plane({{0, 0, 5}, {0, 0, 1}}, {0, 0, 0}, {1, 0, 0}, {0, 1, 0});
        expect(!plane_behind && plane_behind.error() == geom::DragRefusal::behind);
        expect(geom::on_axis({{0, 1, 0}, {0, 0, 0}}, {0, 0, 0}, {1, 0, 0}).error() == geom::DragRefusal::degenerate);
        expect(geom::on_axis({{0, 1, 0}, {0, -1, 0}}, {0, 0, 0}, {0, 0, 0}).error() == geom::DragRefusal::degenerate);
        expect(geom::on_plane({{0, 1, 0}, {0, -1, 0}}, {0, 0, 0}, {1, 0, 0}, {2, 0, 0}).error() == geom::DragRefusal::degenerate) << "two directions that are one";
        const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
        expect(geom::on_axis({{nan, 1, 0}, {0, -1, 0}}, {0, 0, 0}, {1, 0, 0}).error() == geom::DragRefusal::degenerate);
        expect(geom::on_axis({{0, 1, 0}, {0, -inf, 0}}, {0, 0, 0}, {1, 0, 0}).error() == geom::DragRefusal::degenerate);
        expect(geom::on_plane({{0, 1, 0}, {0, -1, 0}}, {nan, 0, 0}, {1, 0, 0}, {0, 0, 1}).error() == geom::DragRefusal::degenerate);
        expect(!geom::text(geom::DragRefusal::parallel).empty() && !geom::text(geom::DragRefusal::behind).empty() && !geom::text(geom::DragRefusal::degenerate).empty());
    };

    "the same ray gives the same bits: a drag through a thousand pointer positions is a function of them"_test = [] {
        std::vector<double> once, twice;
        for (int pass = 0; pass < 2; ++pass)
            for (int index = 0; index < 1000; ++index) {
                const float x = -5.0f + 10.0f * static_cast<float>(index) / 999.0f;
                const Vec3 camera{1, 4, 9}, target{x, 0.5f * x, 0};
                const auto axis = geom::on_axis({camera, target - camera}, {0, 0, 0}, {1, 0.5f, 0});
                const auto plane = geom::on_plane({camera, target - camera}, {0, 0, 0}, {1, 0, 0}, {0, 1, 0});
                (pass == 0 ? once : twice).push_back(axis ? axis->along : -1e30);
                (pass == 0 ? once : twice).push_back(plane ? plane->first : -1e30);
            }
        expect(once == twice);
        std::size_t finite = 0;
        for (const double value : once) finite += std::isfinite(value);
        expect(eq(finite, once.size()));
    };
}};
