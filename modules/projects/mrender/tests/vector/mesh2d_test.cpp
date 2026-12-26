// A 2D textured mesh (DisplayList::draw_mesh; the plan's MR2): a picture bent by weighted bones, drawn by the CPU
// reference with no crack between its triangles at any pose, the node that drew each pixel answered by the object-id
// buffer (`frame.at`), and the same list the same pixels twice.
import std;
import mlibs.geom;
import mrender.raster;
import mrender.vector;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace render = mrender;
namespace raster = mrender::raster;
namespace geom = mlibs::geom;

namespace {

constexpr int W = 200, H = 160;
constexpr int columns = 7, rows = 10;  // vertices

struct Bent {
    std::vector<geom::Point>   uv, at;
    std::vector<std::uint16_t> tri;
    std::vector<geom::Point>   outline;  // the grid's boundary, in order
};

// A strip of 7 × 10 vertices over a 24 × 36 picture, hanging from its top; the bone below the elbow (row 4) turns
// about the elbow by `turn`, the bone above stays: each vertex's weight on the lower bone rises from 0 at row 3 to
// 1 at row 5 and its place is the weights' mix of the two bones' places (linear blend skinning, as hanim.skeleton
// makes it).
Bent bend(float turn, float x0) {
    Bent out;
    const geom::Point elbow{12, 16};
    for (int row = 0; row < rows; ++row)
        for (int column = 0; column < columns; ++column) {
            const geom::Point rest{static_cast<float>(column) * 4, static_cast<float>(row) * 4};
            const float weight = std::clamp((static_cast<float>(row) - 3) / 2, 0.0f, 1.0f);
            const float c = std::cos(turn), s = std::sin(turn);
            const geom::Point turned{elbow.x + (rest.x - elbow.x) * c - (rest.y - elbow.y) * s, elbow.y + (rest.x - elbow.x) * s + (rest.y - elbow.y) * c};
            const geom::Point mixed{rest.x * (1 - weight) + turned.x * weight, rest.y * (1 - weight) + turned.y * weight};
            out.uv.push_back(rest);
            out.at.push_back({x0 + mixed.x * 2, 10 + mixed.y * 2});
        }
    for (int row = 0; row + 1 < rows; ++row)
        for (int column = 0; column + 1 < columns; ++column) {
            const auto v = [&](int r, int c) { return static_cast<std::uint16_t>(r * columns + c); };
            // Each cell cut along the diagonal that turns with it.
            out.tri.insert(out.tri.end(), {v(row, column), v(row, column + 1), v(row + 1, column + 1), v(row, column), v(row + 1, column + 1), v(row + 1, column)});
        }
    for (int column = 0; column < columns; ++column) out.outline.push_back(out.at[static_cast<std::size_t>(column)]);
    for (int row = 1; row < rows; ++row) out.outline.push_back(out.at[static_cast<std::size_t>(row * columns + columns - 1)]);
    for (int column = columns - 2; column >= 0; --column) out.outline.push_back(out.at[static_cast<std::size_t>((rows - 1) * columns + column)]);
    for (int row = rows - 2; row > 0; --row) out.outline.push_back(out.at[static_cast<std::size_t>(row * columns)]);
    return out;
}

render::ImageRef white(render::ImageStore& images) {
    std::vector<raster::Rgba8> px(24 * 36, raster::Rgba8{255, 255, 255, 255});
    return images.add(24, 36, std::move(px));
}

}  // namespace

static UTest cases{"mesh2d", [] {
    "a bent strip leaves no crack at any pose: every pixel wholly inside its outline is drawn"_test = [] {
        render::ImageStore images;
        const render::ImageRef picture = white(images);
        render::CpuRenderer renderer;
        std::size_t inside_total = 0, holes_total = 0;
        for (const float turn : {0.0f, 0.3f, 0.7f, 1.2f, -0.9f, 2.1f}) {
            const Bent shape = bend(turn, 60);
            render::DisplayList mesh;
            mesh.draw_mesh(picture, shape.at, shape.uv, shape.tri, render::Sampling::nearest);
            raster::Surface drawn(W, H);
            renderer.render(mesh, drawn, {.images = &images}, {});
            render::DisplayList polygon;
            render::Path path;
            path.move_to(shape.outline.front());
            for (std::size_t index = 1; index < shape.outline.size(); ++index) path.line_to(shape.outline[index]);
            path.close();
            polygon.fill_path(path, render::FillRule::nonzero, render::Paint::solid(geom::Color::white()));
            raster::Surface whole(W, H);
            renderer.render(polygon, whole, {}, {});
            std::size_t inside = 0, holes = 0;
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x) {
                    if (whole.at(x, y).a != 255) continue;  // wholly inside the outline: a pixel the polygon covers entirely
                    ++inside;
                    if (drawn.at(x, y).a != 255) ++holes;
                }
            std::println("  turn {:5.2f}: {} pixels wholly inside, {} not wholly drawn", turn, inside, holes);
            expect(inside > 400);
            expect(eq(holes, std::size_t{0})) << "no crack at turn " << turn;
            inside_total += inside, holes_total += holes;
        }
        expect(eq(holes_total, std::size_t{0}) && inside_total > 3000);
    };

    "the object-id buffer names the mesh: its node wherever it is drawn, nothing elsewhere; and the same list twice is the same pixels"_test = [] {
        render::ImageStore images;
        const render::ImageRef picture = white(images);
        render::CpuRenderer renderer;
        const Bent shape = bend(0.7f, 20), other = bend(-0.5f, 110);
        render::DisplayList list;
        list.begin_node(7);
        list.draw_mesh(picture, shape.at, shape.uv, shape.tri);
        list.end_node();
        list.begin_node(9);
        list.draw_mesh(picture, other.at, other.uv, other.tri);
        list.end_node();
        raster::Surface first(W, H), second(W, H);
        renderer.render(list, first, {.images = &images}, {.object_ids = true});
        const std::vector<std::uint32_t> ids(renderer.object_ids().begin(), renderer.object_ids().end());
        renderer.render(list, second, {.images = &images}, {.object_ids = true});
        expect(first.hash() == second.hash()) << "the same list, the same bytes";
        std::size_t seven = 0, nine = 0, mismatched = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const std::uint32_t id = ids[static_cast<std::size_t>(y * W + x)];
                const bool opaque = first.at(x, y).a == 255, drawn = first.at(x, y).a != 0;
                seven += id == 7, nine += id == 9;
                if (opaque && id != 7 && id != 9) ++mismatched;     // a whole pixel of the mesh with no node
                if (!drawn && id != 0) ++mismatched;                // a node where nothing was drawn
                if (id == 7 && x > 100) ++mismatched;               // the one mesh's node in the other's place
                if (id == 9 && x < 100) ++mismatched;
            }
        std::println("  node 7 on {} pixels, node 9 on {}", seven, nine);
        expect(seven > 500 && nine > 500 && eq(mismatched, std::size_t{0}));
        expect(eq(renderer.object_at(40, 30, W), 7u) && eq(renderer.object_at(2, 2, W), 0u));
    };

    "the weights move the picture: at rest it is the picture, bent it is the same picture bent — its pixels along the strip are the picture's rows"_test = [] {
        render::ImageStore images;
        std::vector<raster::Rgba8> px(24 * 36);
        for (int y = 0; y < 36; ++y)
            for (int x = 0; x < 24; ++x) px[static_cast<std::size_t>(y * 24 + x)] = {static_cast<std::uint8_t>(x * 10), static_cast<std::uint8_t>(y * 7), 90, 255};
        const render::ImageRef picture = images.add(24, 36, std::move(px));
        render::CpuRenderer renderer;
        // At rest (turn 0) the strip is the picture at twice its size: a pixel of the strip is the picture's pixel at half the place.
        const Bent rest = bend(0, 60);
        render::DisplayList list;
        list.draw_mesh(picture, rest.at, rest.uv, rest.tri, render::Sampling::nearest);
        raster::Surface surface(W, H);
        renderer.render(list, surface, {.images = &images}, {});
        std::size_t checked = 0, off = 0;
        for (int y = 14; y < 70; y += 3)
            for (int x = 64; x < 104; x += 3) {
                const int u = (x - 60) / 2, v = (y - 10) / 2;
                if (u < 1 || u > 22 || v < 1 || v > 34) continue;
                const raster::Rgba8 got = surface.at(x, y);
                ++checked;
                if (std::abs(got.r - u * 10) > 14 || std::abs(got.g - v * 7) > 10) ++off;
            }
        expect(checked > 100 && eq(off, std::size_t{0})) << off << " of " << checked << " pixels are not the picture's";
        // Bent a quarter turn at the elbow, the part below it is the picture turned: its rows run across the strip.
        const Bent bent = bend(1.5707964f, 60);
        render::DisplayList turned;
        turned.draw_mesh(picture, bent.at, bent.uv, bent.tri, render::Sampling::nearest);
        raster::Surface other(W, H);
        renderer.render(turned, other, {.images = &images}, {});
        std::size_t drawn_below = 0;
        for (int y = 42; y < 80; ++y)
            for (int x = 4; x < 60; ++x) drawn_below += other.at(x, y).a == 255;
        expect(drawn_below > 200) << "the lower part swung to the left of the elbow";
    };
}};
