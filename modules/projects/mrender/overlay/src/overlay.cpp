module mrender.overlay;

import std;
import mlibs.math;
import mlibs.geom;
import mrender.display;

namespace mrender::overlay {
namespace {

using mlibs::math::Vec4;

constexpr float near_w = 1e-4f;

Point screen_point(const Vec4& clip, Viewport viewport) noexcept {
    const float inverse = 1.0f / clip.w;
    return {(clip.x * inverse * 0.5f + 0.5f) * viewport.width, (0.5f - clip.y * inverse * 0.5f) * viewport.height};
}

Vec4 mixed(const Vec4& from, const Vec4& to, float share) noexcept {
    return {from.x + (to.x - from.x) * share, from.y + (to.y - from.y) * share, from.z + (to.z - from.z) * share,
            from.w + (to.w - from.w) * share};
}

// The segment's ends in clip space, cut where it crosses the camera's plane; false when none of it is in front.
bool clipped(const Mat4& both, Vec3 from, Vec3 to, Vec4& first, Vec4& second) noexcept {
    first = both * Vec4{from, 1.0f};
    second = both * Vec4{to, 1.0f};
    if (first.w < near_w && second.w < near_w) return false;
    if (first.w < near_w) first = mixed(first, second, (near_w - first.w) / (second.w - first.w));
    else if (second.w < near_w) second = mixed(first, second, (near_w - first.w) / (second.w - first.w));
    return true;
}

// Calls `visit(from, to, visible)` for each run of the segment (in the picture) that is, or is not, in front of what
// the depth holds; one run when there is no depth.
template <class Visit>
void runs(const Mat4& both, Viewport viewport, Vec3 from, Vec3 to, const Depth& depth, float trim, Visit&& visit) {
    Vec4 first, second;
    if (!clipped(both, from, to, first, second)) return;
    const Point start = screen_point(first, viewport), end = screen_point(second, viewport);
    if (depth.empty()) {
        visit(start, end, true);
        return;
    }
    const float length = std::sqrt((end.x - start.x) * (end.x - start.x) + (end.y - start.y) * (end.y - start.y));
    const int steps = std::clamp(static_cast<int>(std::ceil(length)), 1, 2048);
    const auto visible_in = [&](int step) {
        const float share = (static_cast<float>(step) + 0.5f) / static_cast<float>(steps);
        const Vec4 clip = mixed(first, second, share);
        return !depth.hides(screen_point(clip, viewport), clip.z / clip.w);
    };
    // A visible run ends a little short of where the surface hides it (`trim`: half the stroke's width and three
    // pixels — the sampling's step, the depth's own tolerance beside a silhouette, and the antialiasing), or the
    // stroke would lie over the pixels of what hides it.
    const auto emit = [&](float low, float high, bool visible, bool hidden_before, bool hidden_after) {
        Point at = screen_point(mixed(first, second, low), viewport), to = screen_point(mixed(first, second, high), viewport);
        if (visible && trim > 0) {
            const float dx = to.x - at.x, dy = to.y - at.y;
            const float size = std::sqrt(dx * dx + dy * dy);
            if (size > 4 * trim) {
                const float ux = dx / size * trim, uy = dy / size * trim;
                if (hidden_before) at = {at.x + ux, at.y + uy};
                if (hidden_after) to = {to.x - ux, to.y - uy};
            }
        }
        visit(at, to, visible);
    };
    int begin = 0;
    bool state = visible_in(0);
    for (int step = 1; step <= steps; ++step) {
        const bool now = step < steps ? visible_in(step) : !state;
        if (now == state) continue;
        const float low = static_cast<float>(begin) / static_cast<float>(steps), high = static_cast<float>(step) / static_cast<float>(steps);
        emit(low, high, state, begin > 0, step < steps);
        begin = step;
        state = now;
    }
}

Color with_alpha(Color colour, float factor) noexcept {
    colour.a *= factor;
    return colour;
}

Color mixed_with(Color colour, Color other, float share) noexcept {
    return {colour.r + (other.r - colour.r) * share, colour.g + (other.g - colour.g) * share, colour.b + (other.b - colour.b) * share,
            colour.a + (other.a - colour.a) * share};
}

void stroke(mrender::DisplayList& list, const mrender::Path& path, float width, bool round, const Color& colour) {
    if (path.empty() || colour.a <= 0) return;
    mrender::StrokeStyle style;
    style.width = width;
    style.cap = round ? mrender::LineCap::round : mrender::LineCap::butt;
    list.stroke_path(path, style, mrender::Paint::solid(colour));
}

Vec3 eye_of(const View& view) noexcept {
    const auto back = mlibs::math::inverse(view.view);
    return back ? mlibs::math::point(*back, {0, 0, 0}) : Vec3{};
}

float distance_to_segment(Point point, Point first, Point second) noexcept {
    const float dx = second.x - first.x, dy = second.y - first.y;
    const float length_squared = dx * dx + dy * dy;
    float along = length_squared > 0 ? ((point.x - first.x) * dx + (point.y - first.y) * dy) / length_squared : 0;
    along = std::clamp(along, 0.0f, 1.0f);
    const float cx = first.x + dx * along - point.x, cy = first.y + dy * along - point.y;
    return std::sqrt(cx * cx + cy * cy);
}

bool inside(std::span<const Point> quad, Point point) noexcept {
    bool positive = false, negative = false;
    for (std::size_t index = 0; index < quad.size(); ++index) {
        const Point a = quad[index], b = quad[(index + 1) % quad.size()];
        const float side = (b.x - a.x) * (point.y - a.y) - (b.y - a.y) * (point.x - a.x);
        positive = positive || side > 0;
        negative = negative || side < 0;
    }
    return !(positive && negative);
}

}  // namespace

std::string_view text(Handle handle) noexcept {
    switch (handle) {
        case Handle::none: return "none";
        case Handle::x: return "x";
        case Handle::y: return "y";
        case Handle::z: return "z";
        case Handle::xy: return "xy";
        case Handle::yz: return "yz";
        case Handle::zx: return "zx";
        case Handle::free: return "free";
    }
    return "none";
}
std::string_view text(Tool tool) noexcept {
    switch (tool) {
        case Tool::translate: return "translate";
        case Tool::rotate: return "rotate";
        case Tool::scale: return "scale";
    }
    return "translate";
}

Screen project(const View& view, Viewport viewport, Vec3 world) noexcept {
    const Vec4 clip = view.projection * (view.view * Vec4{world, 1.0f});
    Screen out;
    if (clip.w < near_w) return out;
    out.ahead = true;
    out.at = screen_point(clip, viewport);
    out.depth = clip.z / clip.w;
    return out;
}

float world_length(const View& view, Viewport viewport, Vec3 world, float pixels) noexcept {
    // The camera's right is the first row of the view's rotation.
    const Vec3 right{view.view.at(0, 0), view.view.at(1, 0), view.view.at(2, 0)};
    const Screen middle = project(view, viewport, world), beside = project(view, viewport, world + right);
    if (!middle.ahead || !beside.ahead) return 0;
    const float dx = beside.at.x - middle.at.x, dy = beside.at.y - middle.at.y;
    const float span = std::sqrt(dx * dx + dy * dy);
    return span > 0 ? pixels / span : 0;
}

std::optional<mlibs::geom::Ray> pointer_ray(const View& view, Viewport viewport, Point pixel) noexcept {
    if (!(viewport.width > 0) || !(viewport.height > 0)) return std::nullopt;
    const auto unproject = mlibs::math::inverse(view.projection), camera = mlibs::math::inverse(view.view);
    if (!unproject || !camera) return std::nullopt;
    // A place of the pixel's line as the eye has it, the eye at 0: the way there is the ray's, whatever the depth. Not the way
    // between two places in the world, which where the near end is a millionth of the way lose each other's figures.
    const Vec3 there = mlibs::math::point(*unproject, {pixel.x / viewport.width * 2.0f - 1.0f, 1.0f - pixel.y / viewport.height * 2.0f, 0.5f});
    const bool from_eye = view.projection.at(2, 3) != 0;  // a perspective's; without one every pixel looks straight ahead from its own place
    const Vec3 ahead = from_eye ? mlibs::math::normalized(there.z > 0 ? -there : there) : Vec3{0, 0, -1};
    const Vec3 along = mlibs::math::normalized(mlibs::math::direction(*camera, ahead));
    if (along == Vec3{} || !std::isfinite(along.x) || !std::isfinite(along.y) || !std::isfinite(along.z)) return std::nullopt;
    return mlibs::geom::Ray{mlibs::math::point(*camera, from_eye ? Vec3{} : Vec3{there.x, there.y, 0}), along};
}

bool Depth::hides(Point pixel, float z) const noexcept {
    if (values.empty() || width <= 0 || height <= 0) return false;
    const int x = static_cast<int>(std::floor(pixel.x)), y = static_cast<int>(std::floor(pixel.y));
    if (x < 0 || y < 0 || x >= width || y >= height) return false;
    const auto at = [&](int column, int row) {
        column = std::clamp(column, 0, width - 1);
        row = std::clamp(row, 0, height - 1);
        return values[static_cast<std::size_t>(row) * static_cast<std::size_t>(width) + static_cast<std::size_t>(column)];
    };
    const float here = at(x, y);
    // Nothing drawn there (the far end), and the point not past it: nothing is nearer, whatever the neighbours' slope.
    if (!reversed ? (here >= 1.0f && z <= 1.0f) : (here <= 0.0f && z >= 0.0f)) return false;
    // How much the surface's depth changes in a pixel there: a line on the surface is within it, whatever the slant.
    const float slope = std::max(std::max(std::abs(at(x + 1, y) - here), std::abs(at(x - 1, y) - here)),
                                 std::max(std::abs(at(x, y + 1) - here), std::abs(at(x, y - 1) - here)));
    if (!reversed) return z > here + slope + tolerance * (1.0f - here) + 1e-6f;
    return z < here - slope - tolerance * here;  // (a share of it: far off, a reversed depth is all but 0)
}

void line(mrender::DisplayList& list, const View& view, Viewport viewport, Vec3 from, Vec3 to, const LineStyle& style,
          const Depth& depth) {
    const Mat4 both = view.projection * view.view;
    mrender::Path seen, hidden;
    runs(both, viewport, from, to, depth, style.width * 0.5f + 3.0f, [&](Point first, Point second, bool visible) {
        mrender::Path& path = visible ? seen : hidden;
        path.move_to(first).line_to(second);
    });
    stroke(list, seen, style.width, style.round, style.colour);
    if (style.behind > 0) stroke(list, hidden, style.width, style.round, with_alpha(style.colour, style.behind));
}

namespace {

// What a grid's line is, by its place from the middle: its number in the world says it.
Color colour_of(const Grid& grid, std::int64_t number, bool second) noexcept {
    if (number == 0) return second ? grid.axis_second : grid.axis_first;
    if (grid.major_every <= 0 || number % grid.major_every != 0) return grid.minor;
    return number % (static_cast<std::int64_t>(grid.major_every) * grid.major_every) == 0 ? grid.strong : grid.major;
}

}  // namespace

Grid grid_about(double away, mlibs::math::Vec3d about, mlibs::math::Vec3d from) {
    Grid out;
    const double scale = mlibs::math::det::log(std::max(away, 1e-12) / 4.0) / mlibs::math::det::log(10.0), decade = std::floor(scale);
    double tens = 1;
    for (int count = 0; count < static_cast<int>(std::abs(decade)); ++count) tens *= 10;
    const double cell = decade < 0 ? 1 / tens : tens;
    const auto through = static_cast<float>(scale - decade);  // 0 as the decade begins, 1 as the next one does
    out.spacing = static_cast<float>(cell);
    out.major_every = 10;
    out.at = {std::llround(about.x / cell), std::llround(about.z / cell)};
    out.origin = mlibs::math::narrowed(mlibs::math::Vec3d{static_cast<double>(out.at[0]) * cell, 0, static_cast<double>(out.at[1]) * cell} - from);
    out.reach = static_cast<float>(12 * away);
    out.half_cells = static_cast<int>(std::ceil(12 * away / cell));
    const float fine = out.minor.a, stronger = out.major.a;
    const auto between = [&](const Color& one, const Color& other, float share) {
        return Color{one.r + (other.r - one.r) * share, one.g + (other.g - one.g) * share, one.b + (other.b - one.b) * share, one.a + (other.a - one.a) * share};
    };
    const Color minor = out.minor, major = out.major;
    out.minor.a = fine * (1 - through);
    out.major = between(major, minor, through);
    out.strong = major;
    out.strong.a = stronger;
    return out;
}

void grid(mrender::DisplayList& list, const View& view, Viewport viewport, const Grid& grid, const Depth& depth) {
    if (!(grid.spacing > 0) || grid.half_cells < 1) return;
    const Vec3 up = mlibs::math::normalized(grid.up);
    if (up == Vec3{}) return;
    const Vec3 reference = std::abs(up.x) < 0.9f ? Vec3{1, 0, 0} : Vec3{0, 0, 1};
    const Vec3 first = mlibs::math::normalized(reference - up * mlibs::math::dot(up, reference));
    const Vec3 second = mlibs::math::cross(first, up);
    const float extent = static_cast<float>(grid.half_cells) * grid.spacing;
    const float reach = grid.reach > 0 ? grid.reach : 2 * extent;
    const Mat4 both = view.projection * view.view;
    const Vec3 eye = eye_of(view);
    constexpr int pieces = 8;
    list.begin_node(grid_node);
    for (int direction = 0; direction < 2; ++direction) {
        for (int index = -grid.half_cells; index <= grid.half_cells; ++index) {
            const Vec3 along = direction == 0 ? first : second, across = direction == 0 ? second : first;
            const Vec3 base = grid.origin + across * (static_cast<float>(index) * grid.spacing);
            const Color colour = colour_of(grid, index + grid.at[direction == 0 ? 1 : 0], direction == 1);
            for (int piece = 0; piece < pieces; ++piece) {
                const float low = -extent + 2 * extent * static_cast<float>(piece) / pieces;
                const float high = -extent + 2 * extent * static_cast<float>(piece + 1) / pieces;
                const Vec3 start = base + along * low, stop = base + along * high;
                const Vec3 middle = (start + stop) * 0.5f;
                const float away = mlibs::math::length(middle - eye);
                const float fade = std::clamp(1.0f - away / reach, 0.0f, 1.0f);
                if (fade <= 0.01f) continue;
                mrender::Path seen;
                runs(both, viewport, start, stop, depth, grid.width * 0.5f + 3.0f, [&](Point from, Point to, bool visible) {
                    if (visible) seen.move_to(from).line_to(to);
                });
                stroke(list, seen, grid.width, false, with_alpha(colour, fade));
            }
        }
    }
    list.end_node();
}

// ---- the grid as pixels --------------------------------------------------------------------------------------------

namespace {

float row_dot(const Mat4& matrix, int row, float x, float y, float z, float w) noexcept {
    return matrix.at(0, row) * x + matrix.at(1, row) * y + matrix.at(2, row) * z + matrix.at(3, row) * w;
}

// The ground under a pixel: where its ray meets the plane (`ok`: it does, in front of the eye), the place there in
// cells along the two in-plane axes, and the point itself.
struct Ground {
    bool  ok = false;
    float u = 0, v = 0;
    Vec3  point;
};

struct GroundView {
    Mat4  unproject, camera, both;
    Vec3  eye, origin, first, second, up;
    float spacing = 1, width = 0, height = 0;
};

// The way the pixel's ray goes in the world: the point of its line in the eye's space (the eye is the origin there, so
// the point is the way), turned to look down −z, then to the world's axes (as the device's shader does).
Vec3 way_of(const GroundView& at, float x, float y) noexcept {
    const float wx = row_dot(at.unproject, 0, x, y, 0.5f, 1.0f), wy = row_dot(at.unproject, 1, x, y, 0.5f, 1.0f), wz = row_dot(at.unproject, 2, x, y, 0.5f, 1.0f), ww = row_dot(at.unproject, 3, x, y, 0.5f, 1.0f);
    Vec3 inside{wx / ww, wy / ww, wz / ww};
    if (inside.z > 0) inside = -inside;
    const Vec3 normal = mlibs::math::normalized(inside);
    return {at.camera.at(0, 0) * normal.x + at.camera.at(1, 0) * normal.y + at.camera.at(2, 0) * normal.z,
            at.camera.at(0, 1) * normal.x + at.camera.at(1, 1) * normal.y + at.camera.at(2, 1) * normal.z,
            at.camera.at(0, 2) * normal.x + at.camera.at(1, 2) * normal.y + at.camera.at(2, 2) * normal.z};
}

Ground ground_at(const GroundView& at, float pixel_x, float pixel_y) noexcept {
    const float x = pixel_x / at.width * 2.0f - 1.0f, y = 1.0f - pixel_y / at.height * 2.0f;
    const Vec3 along = way_of(at, x, y);
    const float across = mlibs::math::dot(along, at.up);
    if (!(std::abs(across) > 1e-6f)) return {};
    const float reach = mlibs::math::dot(at.origin - at.eye, at.up) / across;
    if (!(reach > 0) || !std::isfinite(reach)) return {};
    const Vec3 point = at.eye + along * reach, relative = point - at.origin;
    return {true, mlibs::math::dot(relative, at.first) / at.spacing, mlibs::math::dot(relative, at.second) / at.spacing, point};
}

}  // namespace

void paint_grid(std::span<std::uint8_t> rgba, int width, int height, const View& view, const Grid& grid, const Depth& depth) {
    if (width <= 0 || height <= 0 || rgba.size() < static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4) return;
    if (!(grid.spacing > 0) || grid.half_cells < 1) return;
    const Vec3 up = mlibs::math::normalized(grid.up);
    if (up == Vec3{}) return;
    const auto unproject = mlibs::math::inverse(view.projection);
    const auto camera = mlibs::math::inverse(view.view);
    if (!unproject || !camera) return;
    const Vec3 reference = std::abs(up.x) < 0.9f ? Vec3{1, 0, 0} : Vec3{0, 0, 1};
    const Vec3 first = mlibs::math::normalized(reference - up * mlibs::math::dot(up, reference));
    const Vec3 second = mlibs::math::cross(first, up);
    const float extent = static_cast<float>(grid.half_cells) * grid.spacing;
    const float reach = grid.reach > 0 ? grid.reach : 2 * extent;
    const GroundView at{*unproject, *camera, view.projection * view.view, eye_of(view), grid.origin, first, second, up, grid.spacing, static_cast<float>(width), static_cast<float>(height)};
    const float half = static_cast<float>(grid.half_cells);
    // One direction's cover and colour at a pixel: the distance in pixels to the nearest line along `place`, a line `width` across.
    struct Layer {
        float cover = 0;
        Color colour;
    };
    const auto layer = [&](float place, float step, float other, bool second_direction) {
        Layer out;
        const float index = std::round(place);
        if (std::abs(index) > half || std::abs(other) > half) return out;
        const float pixels = std::abs(place - index) / std::max(step, 1e-9f);
        out.cover = std::clamp(grid.width * 0.5f + 0.5f - pixels, 0.0f, 1.0f);
        out.colour = colour_of(grid, static_cast<std::int64_t>(index) + grid.at[second_direction ? 0 : 1], second_direction);
        return out;
    };
    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) {
            const float centre_x = static_cast<float>(column) + 0.5f, centre_y = static_cast<float>(row) + 0.5f;
            const Ground here = ground_at(at, centre_x, centre_y);
            if (!here.ok || std::abs(here.u) > half + 1 || std::abs(here.v) > half + 1) continue;
            const float fade = std::clamp(1.0f - mlibs::math::length(here.point - at.eye) / reach, 0.0f, 1.0f);
            if (fade <= 0.01f) continue;
            const Ground right = ground_at(at, centre_x + 1.0f, centre_y), below = ground_at(at, centre_x, centre_y + 1.0f);
            if (!right.ok || !below.ok) continue;
            // Direction 0's lines lie along the first axis at whole values of the second coordinate; direction 1's the other way.
            const float step_u = std::abs(right.u - here.u) + std::abs(below.u - here.u), step_v = std::abs(right.v - here.v) + std::abs(below.v - here.v);
            const Layer along_first = layer(here.v, step_v, here.u, false), along_second = layer(here.u, step_u, here.v, true);
            if (along_first.cover <= 0 && along_second.cover <= 0) continue;
            if (!depth.empty()) {
                const float clip_w = row_dot(at.both, 3, here.point.x, here.point.y, here.point.z, 1.0f);
                if (clip_w > 0 && depth.hides({centre_x, centre_y}, row_dot(at.both, 2, here.point.x, here.point.y, here.point.z, 1.0f) / clip_w)) continue;
            }
            // Over, in the order the list draws them: the first direction, then the second.
            const float alpha_first = along_first.colour.a * fade * along_first.cover, alpha_second = along_second.colour.a * fade * along_second.cover;
            const float red = along_second.colour.r * alpha_second + along_first.colour.r * alpha_first * (1.0f - alpha_second);
            const float green = along_second.colour.g * alpha_second + along_first.colour.g * alpha_first * (1.0f - alpha_second);
            const float blue = along_second.colour.b * alpha_second + along_first.colour.b * alpha_first * (1.0f - alpha_second);
            const float alpha = alpha_second + alpha_first * (1.0f - alpha_second);
            std::uint8_t* pixel = rgba.data() + (static_cast<std::size_t>(row) * static_cast<std::size_t>(width) + static_cast<std::size_t>(column)) * 4;
            const float under = 1.0f - alpha;
            pixel[0] = static_cast<std::uint8_t>(std::clamp(std::lround(red * 255.0f + static_cast<float>(pixel[0]) * under), 0l, 255l));
            pixel[1] = static_cast<std::uint8_t>(std::clamp(std::lround(green * 255.0f + static_cast<float>(pixel[1]) * under), 0l, 255l));
            pixel[2] = static_cast<std::uint8_t>(std::clamp(std::lround(blue * 255.0f + static_cast<float>(pixel[2]) * under), 0l, 255l));
        }
    }
}

void outline_box(mrender::DisplayList& list, const View& view, Viewport viewport, const Mat4& world, const Box3& bounds,
                 const LineStyle& style, const Depth& depth, std::uint32_t node) {
    if (bounds.empty()) return;
    std::array<Vec3, 8> corners;
    for (std::size_t index = 0; index < 8; ++index)
        corners[index] = mlibs::math::point(world, {(index & 1) ? bounds.high.x : bounds.low.x, (index & 2) ? bounds.high.y : bounds.low.y,
                                                    (index & 4) ? bounds.high.z : bounds.low.z});
    if (node != 0) list.begin_node(node);
    for (std::size_t index = 0; index < 8; ++index)
        for (std::size_t bit = 1; bit < 8; bit <<= 1)
            if ((index & bit) == 0) line(list, view, viewport, corners[index], corners[index | bit], style, depth);
    if (node != 0) list.end_node();
}

void outline_mask(mrender::DisplayList& list, int width, int height, std::span<const std::uint8_t> mask, const Color& colour,
                  float stroke_width, std::uint32_t node, Window window) {
    if (width <= 0 || height <= 0 || mask.size() < static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) return;
    if (window.width <= 0 || window.height <= 0) window = {0, 0, width, height};
    // The window's rows and columns; an edge is between a pixel and its neighbour, so one more row and column close it.
    const int first_row = std::max(window.y, 0), last_row = std::min(window.y + window.height, height);
    const int first_column = std::max(window.x, 0), last_column = std::min(window.x + window.width, width);
    const auto marked = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < width && y < height && mask[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)] != 0;
    };
    mrender::Path path;
    // The edges between rows: where a pixel is in and the one above it is not, or the reverse.
    for (int row = first_row; row <= last_row; ++row) {
        int run = -1;
        for (int column = first_column; column <= last_column; ++column) {
            const bool edge = column < last_column && column < width && marked(column, row) != marked(column, row - 1);
            if (edge && run < 0) run = column;
            if (!edge && run >= 0) {
                path.move_to({static_cast<float>(run), static_cast<float>(row)}).line_to({static_cast<float>(column), static_cast<float>(row)});
                run = -1;
            }
        }
    }
    for (int column = first_column; column <= last_column; ++column) {
        int run = -1;
        for (int row = first_row; row <= last_row; ++row) {
            const bool edge = row < last_row && row < height && marked(column, row) != marked(column - 1, row);
            if (edge && run < 0) run = row;
            if (!edge && run >= 0) {
                path.move_to({static_cast<float>(column), static_cast<float>(run)}).line_to({static_cast<float>(column), static_cast<float>(row)});
                run = -1;
            }
        }
    }
    if (path.empty()) return;
    if (node != 0) list.begin_node(node);
    mrender::StrokeStyle style;
    style.width = stroke_width;
    style.cap = mrender::LineCap::square;
    list.stroke_path(path, style, mrender::Paint::solid(colour));
    if (node != 0) list.end_node();
}

// ---- the handles -------------------------------------------------------------------------------------------------

void layout(Gizmo& out, const Manipulator& manipulator, const View& view, Viewport viewport) {
    out.parts.clear();
    out.valid = false;
    out.origin = {manipulator.at.at(3, 0), manipulator.at.at(3, 1), manipulator.at.at(3, 2)};
    const Screen middle = project(view, viewport, out.origin);
    if (!middle.ahead) return;
    out.centre = middle.at;
    out.length = world_length(view, viewport, out.origin, manipulator.size);
    if (!(out.length > 0)) return;
    constexpr std::array<Vec3, 3> world_axes{Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}};
    for (std::size_t index = 0; index < 3; ++index) {
        out.axes[index] = world_axes[index];
        if (manipulator.local) {
            const Vec3 turned = mlibs::math::normalized(mlibs::math::direction(manipulator.at, world_axes[index]));
            if (!(turned == Vec3{})) out.axes[index] = turned;
        }
    }
    out.valid = true;
    const Vec3 eye = eye_of(view);
    const auto place = [&](Vec3 world, Point& into) {
        const Screen screen = project(view, viewport, world);
        into = screen.at;
        return screen.ahead;
    };
    const auto add = [&](Part&& part, bool whole) {
        if (whole) out.parts.push_back(std::move(part));
    };
    const float length = out.length;
    const auto handle_of_axis = [](std::size_t index) { return static_cast<Handle>(static_cast<int>(Handle::x) + static_cast<int>(index)); };
    constexpr float reach_in = 0.15f;
    if (manipulator.tool != Tool::rotate) {
        Part centre_part;
        centre_part.handle = Handle::free;
        centre_part.filled = centre_part.closed = true;
        centre_part.points = {{middle.at.x - 6, middle.at.y - 6}, {middle.at.x + 6, middle.at.y - 6}, {middle.at.x + 6, middle.at.y + 6}, {middle.at.x - 6, middle.at.y + 6}};
        add(std::move(centre_part), true);
    }
    if (manipulator.tool == Tool::translate) {
        for (std::size_t index = 0; index < 3; ++index) {
            const Vec3 a = out.axes[index], b = out.axes[(index + 1) % 3];
            // xy, yz, zx: the plane of axis `index` and the next.
            Part plane;
            plane.handle = static_cast<Handle>(static_cast<int>(Handle::xy) + static_cast<int>(index));
            plane.filled = plane.closed = true;
            plane.points.resize(4);
            const std::array<Vec3, 4> corners{out.origin + a * (0.3f * length) + b * (0.3f * length), out.origin + a * (0.6f * length) + b * (0.3f * length),
                                              out.origin + a * (0.6f * length) + b * (0.6f * length), out.origin + a * (0.3f * length) + b * (0.6f * length)};
            bool whole = true;
            for (std::size_t corner = 0; corner < 4; ++corner) whole = place(corners[corner], plane.points[corner]) && whole;
            // A plane seen edge-on is no handle: there is nothing of it to take hold of.
            float twice = 0;
            for (std::size_t corner = 0; corner < 4; ++corner) {
                const Point from = plane.points[corner], to = plane.points[(corner + 1) % 4];
                twice += from.x * to.y - to.x * from.y;
            }
            add(std::move(plane), whole && std::abs(twice) >= 32);
        }
    }
    if (manipulator.tool != Tool::rotate) {
        for (std::size_t index = 0; index < 3; ++index) {
            Part axis;
            axis.handle = handle_of_axis(index);
            axis.points.resize(2);
            const bool whole = place(out.origin + out.axes[index] * (reach_in * length), axis.points[0]) &&
                               place(out.origin + out.axes[index] * length, axis.points[1]);
            add(std::move(axis), whole);
        }
    } else {
        constexpr int around = 48;
        for (std::size_t index = 0; index < 3; ++index) {
            const Vec3 u = out.axes[(index + 1) % 3], v = out.axes[(index + 2) % 3];
            Part ring;
            ring.handle = handle_of_axis(index);
            ring.closed = true;
            ring.points.resize(around);
            ring.facing.resize(around);
            bool whole = true;
            for (int step = 0; step < around; ++step) {
                const double turn = 2.0 * std::numbers::pi * step / around;
                const float cosine = static_cast<float>(mlibs::math::det::cos(turn)), sine = static_cast<float>(mlibs::math::det::sin(turn));
                const Vec3 offset = (u * cosine + v * sine) * (0.85f * length);
                whole = place(out.origin + offset, ring.points[static_cast<std::size_t>(step)]) && whole;
                ring.facing[static_cast<std::size_t>(step)] = mlibs::math::dot(offset, eye - out.origin) >= 0 ? 1 : 0;
            }
            add(std::move(ring), whole);
        }
    }
}

namespace {

Color tint(Handle handle) noexcept {
    switch (handle) {
        case Handle::x: case Handle::yz: return Color::hex(0xE5484D);
        case Handle::y: case Handle::zx: return Color::hex(0x46A758);
        case Handle::z: case Handle::xy: return Color::hex(0x3E63DD);
        default: return Color::hex(0xE6E6E6);
    }
}

Color shown(const Manipulator& manipulator, Handle handle) noexcept {
    Color colour = tint(handle);
    if (manipulator.hovered == handle) colour = mixed_with(colour, Color::white(), 0.4f);
    if (manipulator.active == handle) colour = Color::hex(0xFFD60A);
    return colour;
}

}  // namespace

void draw(mrender::DisplayList& list, const Gizmo& gizmo, const Manipulator& manipulator) {
    if (!gizmo.valid) return;
    for (const Part& part : gizmo.parts) {
        const bool lit = manipulator.hovered == part.handle || manipulator.active == part.handle;
        const Color colour = shown(manipulator, part.handle);
        const float width = lit ? 3.5f : 2.5f;
        list.begin_node(handle_node(part.handle));
        if (part.filled) {
            mrender::Path quad;
            quad.move_to(part.points[0]);
            for (std::size_t index = 1; index < part.points.size(); ++index) quad.line_to(part.points[index]);
            quad.close();
            list.fill_path(quad, mlibs::geom::FillRule::nonzero, mrender::Paint::solid(with_alpha(colour, lit ? 0.6f : 0.35f)));
            mrender::StrokeStyle outline;
            outline.width = 1;
            list.stroke_path(quad, outline, mrender::Paint::solid(with_alpha(colour, 0.9f)));
        } else if (part.closed) {
            mrender::Path near, far;
            const std::size_t count = part.points.size();
            for (std::size_t index = 0; index < count; ++index) {
                const std::size_t next = (index + 1) % count;
                mrender::Path& target = (part.facing[index] && part.facing[next]) ? near : far;
                target.move_to(part.points[index]).line_to(part.points[next]);
            }
            stroke(list, far, width, false, with_alpha(colour, 0.35f));
            stroke(list, near, width, false, colour);
        } else if (manipulator.tool == Tool::scale) {
            mrender::Path shaft;
            shaft.move_to(part.points[0]).line_to(part.points[1]);
            stroke(list, shaft, width, false, colour);
            list.fill_rect({part.points[1].x - 5, part.points[1].y - 5, 10, 10}, mrender::Paint::solid(colour));
        } else {
            const Point from = part.points[0], to = part.points[1];
            const float dx = to.x - from.x, dy = to.y - from.y;
            const float span = std::sqrt(dx * dx + dy * dy);
            if (span > 16) {
                const float ux = dx / span, uy = dy / span;
                const Point base{to.x - ux * 14, to.y - uy * 14};
                mrender::Path shaft;
                shaft.move_to(from).line_to(base);
                stroke(list, shaft, width, false, colour);
                mrender::Path head;
                head.move_to(to).line_to({base.x - uy * 5, base.y + ux * 5}).line_to({base.x + uy * 5, base.y - ux * 5}).close();
                list.fill_path(head, mlibs::geom::FillRule::nonzero, mrender::Paint::solid(colour));
            } else {
                mrender::Path shaft;
                shaft.move_to(from).line_to(to);
                stroke(list, shaft, width, false, colour);
            }
        }
        list.end_node();
    }
}

Handle pick(const Gizmo& gizmo, Point pointer, float reach) noexcept {
    if (!gizmo.valid) return Handle::none;
    Handle best = Handle::none;
    float nearest = reach;
    for (const Part& part : gizmo.parts) {
        float distance = std::numeric_limits<float>::max();
        if (part.filled) {
            if (inside(part.points, pointer)) distance = 0;
        } else {
            const std::size_t count = part.points.size();
            for (std::size_t index = 0; index + 1 < count + (part.closed ? 1 : 0); ++index)
                distance = std::min(distance, distance_to_segment(pointer, part.points[index], part.points[(index + 1) % count]));
        }
        if (distance < nearest || (best == Handle::none && distance <= nearest)) {
            nearest = distance;
            best = part.handle;
        }
    }
    return best;
}

}  // namespace mrender::overlay
