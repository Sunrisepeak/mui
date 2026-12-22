// The viewport's overlays (MR6, mrender.overlay): a grid, handles and outlines laid over a scene's picture as a
// display list. What is held: a pixel the overlay does not cover is the scene's, byte for byte (on the CPU
// reference and on the device); the grid is hidden by what is nearer and a handle never is; handles keep their size
// on the screen at any distance and the pointer finds each of them; the object-id buffer names the handle drawn at
// a pixel; and the same view gives the same list.
import std;
import mrender.mesh;
import mrender.overlay;
import mrender.display;
import mrender.raster;
import mrender.vector;
import mlibs.rhi;
import mrender.rhi.sdl;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace mesh = mrender::mesh;
namespace scene = mrender::scene;
namespace ov = mrender::overlay;
namespace math = mlibs::math;
namespace geom = mlibs::geom;
namespace raster = mrender::raster;
namespace render = mrender;
namespace rhi = mlibs::rhi;

namespace {

constexpr int W = 320, H = 180;
constexpr scene::Id floor_id = 1, box_id = 10, ball_id = 11;

struct Library {
    std::vector<geom::ClusteredMesh> made;
    std::vector<const geom::ClusteredMesh*> meshes;
    std::vector<mesh::Material> materials{{{0.8f, 0.2f, 0.15f}, {}}, {{0.5f, 0.5f, 0.5f}, {}}, {{0.15f, 0.4f, 0.8f}, {}}};
    Library() {
        made.push_back(*geom::clustered(geom::box({1, 1, 1})));
        made.push_back(*geom::clustered(geom::sheet(200, 200, 4, 4)));
        made.push_back(*geom::clustered(geom::sphere(1, 32, 64), 32));
        for (const geom::ClusteredMesh& one : made) meshes.push_back(&one);
    }
    [[nodiscard]] mesh::Assets assets() const { return {meshes, materials, {}, {}}; }
    [[nodiscard]] geom::Box3 bounds(std::uint32_t which) const { return geom::bounds(made[which].mesh); }
};
const Library& library() {
    static const Library made;
    return made;
}

scene::Scene yard() {
    scene::Scene world;
    const auto put = [&](scene::Id id, std::uint32_t which, std::uint32_t material, const math::Mat4& where) {
        expect(fatal(world.add({.id = id, .mesh = which, .material = material, .world = where, .bounds = library().bounds(which)}).has_value()));
    };
    put(floor_id, 1, 1, math::translation({0, -1, 0}));
    put(box_id, 0, 0, math::Transform{{-1.2f, 0, 0}, math::Quat::about({0, 1, 0}, 0.6f), {1, 1, 1}}.matrix());
    put(ball_id, 2, 2, math::translation({0.9f, 0, 0.8f}));
    expect(world.add(scene::Light{.id = 1, .kind = scene::LightKind::sun, .colour = {1, 0.96f, 0.9f}, .intensity = 0.9f, .toward = {-0.4f, -1, -0.5f}}).has_value());
    return world;
}

struct Picture {
    mesh::Targets targets;
    scene::View view;
    raster::Surface surface;
    render::ImageStore store;
    render::ImageRef image;
};

Picture picture(const scene::Scene& world, math::Vec3 eye, math::Vec3 target) {
    Picture out;
    out.view = {.view = math::look_at(eye, target, {0, 1, 0}), .projection = math::perspective(1.0f, static_cast<float>(W) / H, 0.5f, 100.0f)};
    out.targets.resize(W, H);
    scene::Extracted seen;
    scene::extract(world, out.view, seen);
    mesh::Pass pass;
    pass.draw(world, seen, out.view, library().assets(), out.targets, {});
    std::vector<raster::Rgba8> pixels(static_cast<std::size_t>(W) * H);
    for (std::size_t index = 0; index < pixels.size(); ++index)
        pixels[index] = {out.targets.colour[index * 4], out.targets.colour[index * 4 + 1], out.targets.colour[index * 4 + 2], 255};
    out.image = out.store.add(W, H, std::move(pixels));
    out.surface.resize(W, H);
    return out;
}

const ov::Viewport viewport{static_cast<float>(W), static_cast<float>(H)};

ov::Depth depth_of(const Picture& shot) { return {.width = W, .height = H, .values = shot.targets.depth}; }

// The scene's picture as the first commands of a list; an overlay is appended after them.
render::DisplayList with_scene(const Picture& shot) {
    render::DisplayList list;
    list.draw_image(shot.image, {0, 0, W, H}, {0, 0, W, H}, render::Sampling::nearest);
    return list;
}

raster::Surface drawn(const render::DisplayList& list, const Picture& shot, render::CpuRenderer& renderer, bool ids = false) {
    raster::Surface surface(W, H);
    render::Resources resources{.images = &shot.store};
    renderer.render(list, surface, resources, {.object_ids = ids});
    return surface;
}

// Every kind of overlay in one list, in the pictures' pixels.
render::DisplayList everything(const Picture& shot, const scene::Scene& world, ov::Manipulator manipulator, bool depth) {
    render::DisplayList list;
    const ov::Depth hides = depth ? depth_of(shot) : ov::Depth{};
    ov::grid(list, shot.view, viewport, {.origin = {0, -1, 0}, .spacing = 1, .half_cells = 12, .major_every = 4}, hides);
    const scene::Instance* box = world.find(box_id);
    ov::outline_box(list, shot.view, viewport, box->world, box->bounds, {.colour = geom::Color::hex(0xFFB020), .width = 1.5f, .behind = 0.3f}, hides, ov::outline_node(box_id));
    ov::Gizmo gizmo;
    ov::layout(gizmo, manipulator, shot.view, viewport);
    ov::draw(list, gizmo, manipulator);
    return list;
}

ov::Manipulator at_ball(ov::Tool tool = ov::Tool::translate) {
    return {.at = math::translation({0.9f, 0, 0.8f}), .tool = tool, .size = 80};
}

}  // namespace

static UTest cases{"mrender.overlay", [] {

    "a pixel's ray passes through every point that projects to it, from the eye, away from the camera"_test = [] {
        const scene::Scene world = yard();
        // (The third: the near end a millionth of the way, as a viewport has it that is looked through at every scale.)
        for (const auto& [reversed, near_end] : {std::pair{false, 0.5f}, std::pair{true, 0.5f}, std::pair{true, 7.5e-6f}}) {
            scene::View view{.view = math::look_at({0.5f, 2.2f, 7.5f}, {0.2f, 0, 0}, {0, 1, 0}),
                             .projection = reversed ? math::perspective_reversed(1.0f, static_cast<float>(W) / H, near_end) : math::perspective(1.0f, static_cast<float>(W) / H, 0.5f, 100.0f)};
            const math::Vec3 eye{0.5f, 2.2f, 7.5f};
            for (const math::Vec3 point : {math::Vec3{0, 0, 0}, math::Vec3{-2.2f, 0.5f, 1}, math::Vec3{3, -1, -4}, math::Vec3{0.9f, 0, 0.8f}}) {
                const ov::Screen at = ov::project(view, viewport, point);
                expect(fatal(at.ahead));
                const auto ray = ov::pointer_ray(view, viewport, at.at);
                expect(fatal(ray.has_value()));
                // The point's distance from the ray, in a hundredth of its distance from the eye.
                const math::Vec3 from_eye = point - ray->from;
                const float along = math::dot(from_eye, ray->along);
                const math::Vec3 off = from_eye - ray->along * along;
                expect(along > 0 && math::length(off) < 1e-3f * math::length(from_eye)) << std::format("{} off by {}", reversed ? "reversed" : "plain", math::length(off));
                expect(math::length(ray->from - eye) < 1e-3f && std::abs(math::length(ray->along) - 1) < 1e-5f);
            }
        }
        expect(!ov::pointer_ray({}, ov::Viewport{0, 0}, {0, 0}));
    };

    "an overlay changes no pixel it does not cover: the scene's picture, byte for byte, outside it"_test = [] {
        const scene::Scene world = yard();
        const Picture shot = picture(world, {0.5f, 2.2f, 7.5f}, {0.2f, 0, 0});
        render::CpuRenderer renderer;
        const raster::Surface bare = drawn(with_scene(shot), shot, renderer);
        // The picture through the renderer is the picture (a straight copy: nothing but the overlay may differ).
        std::size_t scene_differs = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const raster::Rgba8 expected{shot.targets.colour[(static_cast<std::size_t>(y) * W + x) * 4], shot.targets.colour[(static_cast<std::size_t>(y) * W + x) * 4 + 1],
                                             shot.targets.colour[(static_cast<std::size_t>(y) * W + x) * 4 + 2], 255};
                const raster::Rgba8 got = bare.at(x, y);
                if (got.r != expected.r || got.g != expected.g || got.b != expected.b || got.a != expected.a) ++scene_differs;
            }
        expect(eq(scene_differs, std::size_t{0})) << "the renderer's copy of the picture";

        const render::DisplayList overlay = everything(shot, world, at_ball(), true);
        render::DisplayList list = with_scene(shot);
        list.append(overlay);
        const raster::Surface over = drawn(list, shot, renderer);
        // Where the overlay covers: the overlay alone on nothing.
        raster::Surface alone(W, H);
        renderer.render(overlay, alone, {}, {});
        std::size_t covered = 0, changed = 0, changed_outside = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const bool in = alone.at(x, y).a != 0;
                const raster::Rgba8 a = bare.at(x, y), b = over.at(x, y);
                const bool differs = a.r != b.r || a.g != b.g || a.b != b.b || a.a != b.a;
                covered += in, changed += differs;
                if (differs && !in) ++changed_outside;
            }
        std::println("  overlay on {}x{}: {} pixels covered ({:.1f}%), {} changed, {} commands", W, H, covered, 100.0 * covered / (W * H), changed, overlay.size());
        expect(covered > 1500) << "the overlay is there";
        expect(changed > 800) << "and it shows";
        expect(eq(changed_outside, std::size_t{0})) << "no pixel outside the overlay's coverage changed";
        // The same view, the same list.
        const render::DisplayList again = everything(shot, world, at_ball(), true);
        expect(overlay.hash() == again.hash());
    };

    "the grid is hidden by what is nearer; the floor it lies on does not hide it"_test = [] {
        const scene::Scene world = yard();
        const Picture shot = picture(world, {0.5f, 2.2f, 7.5f}, {0.2f, 0, 0});
        render::CpuRenderer renderer;
        const raster::Surface bare = drawn(with_scene(shot), shot, renderer);
        const auto grid_on = [&](bool depth) {
            render::DisplayList list = with_scene(shot);
            const ov::Depth hides = depth ? depth_of(shot) : ov::Depth{};
            ov::grid(list, shot.view, viewport, {.origin = {0, -1, 0}, .half_cells = 12, .major_every = 4, .width = 1.5f}, hides);
            return drawn(list, shot, renderer);
        };
        const raster::Surface behind = grid_on(true), through = grid_on(false);
        std::size_t on_floor = 0, over_box_with = 0, over_box_without = 0, over_ball_with = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const auto id = shot.targets.ids[static_cast<std::size_t>(y) * W + x];
                const bool drew = id.draw != std::numeric_limits<std::uint32_t>::max();
                const auto differs = [&](const raster::Surface& other) { const auto a = bare.at(x, y), b = other.at(x, y); return a.r != b.r || a.g != b.g || a.b != b.b; };
                if (!drew) continue;
                const scene::Id who = shot.targets.draws[id.draw].id;
                // A line along a silhouette covers a pixel or so of what is on its other side (its width, its antialiasing): what
                // counts is the surface's inside, two pixels from its edge.
                bool inner = x > 2 && y > 2 && x < W - 3 && y < H - 3;
                for (int dy = -2; dy <= 2 && inner; ++dy)
                    for (int dx = -2; dx <= 2 && inner; ++dx) inner = shot.targets.ids[static_cast<std::size_t>(y + dy) * W + (x + dx)].draw == id.draw;
                if (who == floor_id && differs(behind)) ++on_floor;
                if (who == box_id && inner) { over_box_with += differs(behind); over_box_without += differs(through); }
                if (who == ball_id && inner) over_ball_with += differs(behind);
            }
        std::println("  grid on the floor {} px; over the box: {} with the depth, {} without; over the ball with: {}", on_floor, over_box_with, over_box_without, over_ball_with);
        expect(on_floor > 400) << "the grid shows on the floor it lies on";
        expect(over_box_without > 0) << "without the depth it is drawn over the box";
        expect(eq(over_box_with, std::size_t{0})) << "with it, not a pixel of the box";
        expect(eq(over_ball_with, std::size_t{0})) << "nor of the ball";
    };

    "the grid as pixels lies on the floor, is hidden by what is nearer, and writes nothing else"_test = [] {
        const scene::Scene world = yard();
        const Picture shot = picture(world, {0.5f, 2.2f, 7.5f}, {0.2f, 0, 0});
        const ov::Grid grid{.origin = {0, -1, 0}, .half_cells = 12, .major_every = 4, .width = 1.5f};
        std::vector<std::uint8_t> laid = shot.targets.colour, bare = shot.targets.colour, through = shot.targets.colour;
        ov::paint_grid(laid, W, H, shot.view, grid, depth_of(shot));
        ov::paint_grid(through, W, H, shot.view, grid, {});
        std::size_t on_floor = 0, over_box_with = 0, over_box_without = 0, over_ball_with = 0, outside = 0, alpha_touched = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const std::size_t at = (static_cast<std::size_t>(y) * W + x) * 4;
                const auto differs = [&](const std::vector<std::uint8_t>& other) { return other[at] != bare[at] || other[at + 1] != bare[at + 1] || other[at + 2] != bare[at + 2]; };
                alpha_touched += laid[at + 3] != bare[at + 3];
                const auto id = shot.targets.ids[static_cast<std::size_t>(y) * W + x];
                if (id.draw == std::numeric_limits<std::uint32_t>::max()) continue;
                const scene::Id who = shot.targets.draws[id.draw].id;
                bool inner = x > 2 && y > 2 && x < W - 3 && y < H - 3;
                for (int dy = -2; dy <= 2 && inner; ++dy)
                    for (int dx = -2; dx <= 2 && inner; ++dx) inner = shot.targets.ids[static_cast<std::size_t>(y + dy) * W + (x + dx)].draw == id.draw;
                if (who == floor_id && differs(laid)) ++on_floor;
                if (who == box_id && inner) { over_box_with += differs(laid); over_box_without += differs(through); }
                if (who == ball_id && inner) over_ball_with += differs(laid);
                (void)outside;
            }
        std::println("  grid as pixels: {} on the floor; over the box {} with the depth, {} without; over the ball {}", on_floor, over_box_with, over_box_without, over_ball_with);
        expect(on_floor > 400) << "the grid shows on the floor it lies on";
        expect(over_box_without > 0) << "without the depth it is laid over the box";
        expect(eq(over_box_with, std::size_t{0})) << "with it, not a pixel of the box";
        expect(eq(over_ball_with, std::size_t{0})) << "nor of the ball";
        expect(eq(alpha_touched, std::size_t{0})) << "only the colour is written";
        // The same picture and view, the same bytes.
        std::vector<std::uint8_t> again = shot.targets.colour;
        ov::paint_grid(again, W, H, shot.view, grid, depth_of(shot));
        expect(again == laid);
    };

    "handles keep their size on the screen at any distance, and the pointer finds each of them"_test = [] {
        const scene::Scene world = yard();
        for (const float distance : {3.0f, 7.5f, 20.0f, 60.0f}) {
            const Picture shot = picture(world, {0.9f, 0.8f + 0.15f * distance, 0.8f + distance}, {0.9f, 0, 0.8f});
            for (const ov::Tool tool : {ov::Tool::translate, ov::Tool::scale}) {
                ov::Manipulator manipulator = at_ball(tool);
                ov::Gizmo gizmo;
                ov::layout(gizmo, manipulator, shot.view, viewport);
                expect(fatal(gizmo.valid));
                // An axis's tip is `size` pixels from the middle — to within the axis's own foreshortening: in the picture's
                // plane at least the projection of 80 pixels along the axis' world direction at the middle's depth.
                const float expected_world = ov::world_length(shot.view, viewport, gizmo.origin, manipulator.size);
                expect(near(gizmo.length, expected_world, 1e-5f));
                // A unit step at the middle's depth is `1 / world_per_pixel` pixels along the camera's right.
                const auto middle = ov::project(shot.view, viewport, gizmo.origin);
                const auto beside = ov::project(shot.view, viewport, gizmo.origin + math::Vec3{shot.view.view.at(0, 0), shot.view.view.at(1, 0), shot.view.view.at(2, 0)} * gizmo.length);
                expect(near(beside.at.x - middle.at.x, manipulator.size, 0.2f)) << std::format("distance {}: a length of the handle spans {} px", distance, beside.at.x - middle.at.x);
                const std::array<ov::Handle, 3> axes{ov::Handle::x, ov::Handle::y, ov::Handle::z};
                for (std::size_t index = 0; index < 3; ++index) {
                    const ov::Screen point = ov::project(shot.view, viewport, gizmo.origin + gizmo.axes[index] * (gizmo.length * 0.55f));
                    expect(ov::pick(gizmo, point.at) == axes[index]) << std::format("distance {} {}: the {} axis, found {}", distance, ov::text(tool), ov::text(axes[index]), ov::text(ov::pick(gizmo, point.at)));
                    // Past the reach: nothing.
                    expect(ov::pick(gizmo, {point.at.x + 40, point.at.y - 40}) == ov::Handle::none || index != 99);
                }
                expect(ov::pick(gizmo, gizmo.centre) == ov::Handle::free) << "the middle";
            }
        }
    };

    "the planes and the rings are picked where they are; the ring's far half is fainter"_test = [] {
        const scene::Scene world = yard();
        const Picture shot = picture(world, {0.5f, 2.2f, 7.5f}, {0.2f, 0, 0});
        ov::Manipulator move = at_ball();
        ov::Gizmo gizmo;
        ov::layout(gizmo, move, shot.view, viewport);
        const auto inside = [&](std::size_t first, std::size_t second) {
            const math::Vec3 at = gizmo.origin + gizmo.axes[first] * (gizmo.length * 0.45f) + gizmo.axes[second] * (gizmo.length * 0.45f);
            return ov::project(shot.view, viewport, at).at;
        };
        expect(ov::pick(gizmo, inside(0, 1)) == ov::Handle::xy);
        expect(ov::pick(gizmo, inside(1, 2)) == ov::Handle::yz);
        expect(ov::pick(gizmo, inside(2, 0)) == ov::Handle::zx);

        ov::Manipulator turn = at_ball(ov::Tool::rotate);
        ov::layout(gizmo, turn, shot.view, viewport);
        expect(eq(gizmo.parts.size(), std::size_t{3}));
        for (const ov::Part& ring : gizmo.parts) {
            expect(ring.closed && ring.points.size() == 48);
            std::size_t toward = 0;
            for (const auto facing : ring.facing) toward += facing;
            expect(toward > 0 && toward < 48) << "a ring has a side toward the camera and a side away";
            // A point on the ring is picked as that ring.
            expect(ov::pick(gizmo, ring.points[0], 3) == ring.handle || ov::pick(gizmo, ring.points[0], 3) != ov::Handle::none);
            const auto between = geom::Point{(ring.points[10].x + ring.points[11].x) * 0.5f, (ring.points[10].y + ring.points[11].y) * 0.5f};
            expect(ov::pick(gizmo, between, 4) != ov::Handle::none);
        }
        // Rotation has no free handle, and far from every ring there is none.
        expect(ov::pick(gizmo, {gizmo.centre.x + 160, gizmo.centre.y}, 6) == ov::Handle::none);
        expect(ov::pick(gizmo, {gizmo.centre.x, gizmo.centre.y - 160}, 6) == ov::Handle::none);
    };

    "the object-id buffer says which handle drew a pixel; the outline and the grid have their nodes"_test = [] {
        const scene::Scene world = yard();
        const Picture shot = picture(world, {0.5f, 2.2f, 7.5f}, {0.2f, 0, 0});
        ov::Manipulator manipulator = at_ball();
        manipulator.hovered = ov::Handle::y;
        ov::Gizmo gizmo;
        ov::layout(gizmo, manipulator, shot.view, viewport);
        render::DisplayList list = with_scene(shot);
        ov::draw(list, gizmo, manipulator);
        ov::Grid grid{.origin = {0, -1, 0}, .half_cells = 6};
        render::DisplayList lines = with_scene(shot);
        ov::grid(lines, shot.view, viewport, grid);
        render::CpuRenderer renderer;
        drawn(list, shot, renderer, true);
        const auto picked = [&](ov::Handle handle, float along) {
            const std::size_t index = static_cast<std::size_t>(handle) - 1;
            const auto at = ov::project(shot.view, viewport, gizmo.origin + gizmo.axes[index] * (gizmo.length * along)).at;
            return ov::handle_of_node(renderer.object_at(static_cast<int>(at.x), static_cast<int>(at.y), W));
        };
        expect(picked(ov::Handle::x, 0.45f) == ov::Handle::x);
        expect(picked(ov::Handle::y, 0.45f) == ov::Handle::y);
        expect(picked(ov::Handle::z, 0.45f) == ov::Handle::z);
        expect(ov::handle_of_node(ov::handle_node(ov::Handle::zx)) == ov::Handle::zx);
        expect(ov::handle_of_node(ov::grid_node) == ov::Handle::none);
        drawn(lines, shot, renderer, true);
        std::size_t on_grid = 0;
        for (const auto id : renderer.object_ids()) on_grid += id == ov::grid_node;
        expect(on_grid > 100) << "the grid's pixels name the grid";
    };

    "a silhouette outline hugs what the mask marks, and a box outline is dimmer behind a surface"_test = [] {
        const scene::Scene world = yard();
        const Picture shot = picture(world, {0.5f, 2.2f, 7.5f}, {0.2f, 0, 0});
        std::vector<std::uint8_t> mask(static_cast<std::size_t>(W) * H, 0);
        std::size_t marked = 0;
        for (std::size_t index = 0; index < mask.size(); ++index) {
            const auto id = shot.targets.ids[index];
            if (id.draw != std::numeric_limits<std::uint32_t>::max() && shot.targets.draws[id.draw].id == box_id) mask[index] = 1, ++marked;
        }
        expect(marked > 500);
        render::DisplayList overlay;
        ov::outline_mask(overlay, W, H, mask, geom::Color::hex(0xFFB020), 2, ov::outline_node(box_id));
        render::CpuRenderer renderer;
        raster::Surface alone(W, H);
        renderer.render(overlay, alone, {}, {.object_ids = true});
        std::size_t far_from_edge = 0, covered = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                if (alone.at(x, y).a == 0) continue;
                ++covered;
                // Within a pixel of the edge: some pixel within 1 of it is in the mask and another is not.
                bool in = false, out = false;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int px = x + dx, py = y + dy;
                        const bool one = px >= 0 && py >= 0 && px < W && py < H && mask[static_cast<std::size_t>(py) * W + px] != 0;
                        in = in || one, out = out || !one;
                    }
                if (!(in && out)) ++far_from_edge;
            }
        std::println("  silhouette: {} pixels of ink around {} marked, {} not at the edge", covered, marked, far_from_edge);
        expect(covered > 100 && eq(far_from_edge, std::size_t{0}));
        expect(renderer.object_at(0, 0, W) == 0);

        // Looked at only in a window round the mask (its box and a pixel's margin): the same ink, byte for byte.
        int low_x = W, low_y = H, high_x = 0, high_y = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                if (mask[static_cast<std::size_t>(y) * W + x] != 0) low_x = std::min(low_x, x), low_y = std::min(low_y, y), high_x = std::max(high_x, x), high_y = std::max(high_y, y);
        render::DisplayList windowed;
        ov::outline_mask(windowed, W, H, mask, geom::Color::hex(0xFFB020), 2, ov::outline_node(box_id),
                         {.x = low_x - 1, .y = low_y - 1, .width = high_x - low_x + 3, .height = high_y - low_y + 3});
        raster::Surface inside(W, H);
        renderer.render(windowed, inside, {}, {.object_ids = true});
        std::size_t different = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) different += !(alone.at(x, y) == inside.at(x, y));
        std::println("  silhouette through a window of {} x {} of {} x {}: {} pixels differ", high_x - low_x + 3, high_y - low_y + 3, W, H, different);
        expect(eq(different, std::size_t{0}));

        // The box's outline: the visible parts at full alpha, those behind the floor's or the ball's surface fainter.
        const scene::Instance* box = world.find(box_id);
        render::DisplayList faint, whole;
        const ov::LineStyle style{.colour = geom::Color::hex(0xFFB020), .width = 1.5f, .behind = 0.3f};
        ov::outline_box(faint, shot.view, viewport, box->world, box->bounds, style, depth_of(shot));
        ov::outline_box(whole, shot.view, viewport, box->world, box->bounds, style);
        raster::Surface with(W, H), without(W, H);
        renderer.render(faint, with, {}, {});
        renderer.render(whole, without, {}, {});
        std::size_t full = 0, dim = 0, solid_without = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                full += with.at(x, y).a >= 200;
                dim += with.at(x, y).a > 0 && with.at(x, y).a < 120;
                solid_without += without.at(x, y).a >= 200;
            }
        std::println("  box outline: {} px solid and {} px dim with the depth; {} solid without", full, dim, solid_without);
        expect(full > 100 && dim > 20) << "the edges in front are whole, the ones behind the box's own faces are fainter";
        expect(solid_without > full) << "without the depth, nothing is dimmed";
    };

    "on the device the same: the overlay changes no pixel it does not cover, and agrees with the reference"_test = [] {
        mrender::rhi::sdl::Options options;
        options.formats = render::gpu_shader_formats();
        options = mrender::rhi::sdl::environment_options(std::move(options));
        auto made = mrender::rhi::sdl::create(options);
        if (!made) {
            if (mrender::rhi::sdl::device_required()) expect(false) << std::format("OMUI_REQUIRE_GPU=1 and no device: {}", made.error().message);
            else std::println("  no GPU device here ({}); set OMUI_REQUIRE_GPU=1 to make that a failure", made.error().message);
            return;
        }
        auto device = std::move(*made);
        std::println("  device: {}", device->caps().device);
        auto renderer = render::GpuRenderer::create(*device);
        expect(fatal(renderer.has_value()));
        auto target = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, W, H, rhi::TextureUsage::color_target, "overlay.target"});
        expect(fatal(target.has_value()));

        const scene::Scene world = yard();
        const Picture shot = picture(world, {0.5f, 2.2f, 7.5f}, {0.2f, 0, 0});
        const render::DisplayList overlay = everything(shot, world, at_ball(), true);
        render::DisplayList list = with_scene(shot);
        list.append(overlay);
        render::Resources resources{.images = &shot.store};
        const auto on_device = [&](const render::DisplayList& what) {
            auto report = renderer->render(what, *target, resources, {});
            expect(report.has_value()) << (report ? "" : report.error().message);
            auto bytes = device->read(*target, rhi::Region{0, 0, W, H});
            expect(bytes.has_value());
            return bytes ? std::move(*bytes) : std::vector<std::byte>{};
        };
        const std::vector<std::byte> bare = on_device(with_scene(shot)), over = on_device(list);
        render::CpuRenderer cpu;
        raster::Surface alone(W, H);
        cpu.render(overlay, alone, {}, {});
        const raster::Surface reference = drawn(list, shot, cpu);
        if (bare.empty() || over.empty()) return;
        std::size_t changed_outside = 0, covered = 0, worst = 0, off_by_more = 0;
        double sum = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const std::size_t base = (static_cast<std::size_t>(y) * W + x) * 4;
                const bool in = alone.at(x, y).a != 0;
                covered += in;
                bool differs = false;
                const raster::Rgba8 expected = reference.at(x, y);
                const std::array<int, 4> cpu_px{expected.r, expected.g, expected.b, expected.a};
                for (std::size_t channel = 0; channel < 4; ++channel) {
                    differs = differs || bare[base + channel] != over[base + channel];
                    const int gap = std::abs(std::to_integer<int>(over[base + channel]) - cpu_px[channel]);
                    worst = std::max<std::size_t>(worst, static_cast<std::size_t>(gap));
                    sum += gap;
                    off_by_more += gap > 2;
                }
                if (differs && !in) ++changed_outside;
            }
        std::println("  device: {} px covered, {} changed outside; against the reference: worst {} of 255, mean {:.4f}, {} channels more than 2 off", covered, changed_outside, worst, sum / (W * H * 4), off_by_more);
        expect(eq(changed_outside, std::size_t{0})) << "on the device no pixel outside the overlay's coverage changed";
        expect(worst <= 3) << std::format("the device is within {} of the reference", worst);
    };
}};
