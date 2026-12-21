module mrender.raster.api;

import std;
import mlibs.geom;

namespace mrender::raster {

// ── paths ─────────────────────────────────────────────────────────────────

PathBuilder& PathBuilder::move_to(Point p) {
    verbs_.push_back(Verb::move);
    points_.push_back(p);
    return *this;
}
PathBuilder& PathBuilder::line_to(Point p) {
    verbs_.push_back(Verb::line);
    points_.push_back(p);
    return *this;
}
PathBuilder& PathBuilder::quad_to(Point c, Point p) {
    verbs_.push_back(Verb::quad);
    points_.push_back(c);
    points_.push_back(p);
    return *this;
}
PathBuilder& PathBuilder::cubic_to(Point c1, Point c2, Point p) {
    verbs_.push_back(Verb::cubic);
    points_.push_back(c1);
    points_.push_back(c2);
    points_.push_back(p);
    return *this;
}
PathBuilder& PathBuilder::close() {
    verbs_.push_back(Verb::close);
    return *this;
}
PathBuilder& PathBuilder::rect(const Rect& r) {
    return move_to({r.x, r.y}).line_to({r.right(), r.y}).line_to({r.right(), r.bottom()}).line_to({r.x, r.bottom()}).close();
}

// Shared geometry conversion; the rasterizer owns only coverage/stroking.
void flatten(PathData path,const Affine& m,Polygons& out,float tolerance) {
    mlibs::geom::flatten_path(path,m,out,tolerance);
}

// ── rasterising ───────────────────────────────────────────────────────────

namespace {

constexpr std::int32_t one = 256;  // subpixels per pixel

std::int32_t to_sub(float v) {
    constexpr float limit = 1e6f;
    if (!(v > -limit)) v = -limit;  // also NaN
    if (v > limit) v = limit;
    // ⌊v·256 + ½⌋ by truncation, one down where that rounded up (a negative fraction): floor's integer, without the
    // instruction sequence std::floor is on a baseline x86-64 (no SSE4.1). |v·256| ≤ 2.56e8 fits an int32.
    const double scaled = static_cast<double>(v) * one + 0.5;
    const auto truncated = static_cast<std::int32_t>(scaled);
    return truncated - (static_cast<double>(truncated) > scaled ? 1 : 0);
}

// floor(a / b) for b > 0, exact in 64 bits.
std::int64_t floor_div(std::int64_t a, std::int64_t b) {
    std::int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
    return q;
}

}  // namespace

// A cell adds into its row's accumulator and marks its column in the row's
// bits (Blend2D keeps its cells so): no list to walk, no sort; the sweep
// visits the marked columns alone, a word of 64 at a time, and leaves the
// cells and bits zero again. What lies right of the clip (the extra column)
// changes no visible pixel, so it is not kept.

void Rasterizer::scanline(std::int32_t ey, std::int32_t x1, std::int32_t fy1, std::int32_t x2, std::int32_t fy2) {
    if (fy1 == fy2 || ey < 0 || ey >= height_) return;
    // The row's cells and marks found once a row, not a cell at a time (the rasteriser's sizes are not read again
    // after each cell's write, which the compiler cannot tell does not change them).
    const std::int32_t width = width_;
    Cell* const row = cells_.data() + static_cast<std::size_t>(ey) * stride_;
    std::uint64_t* const marks = marked_.data() + static_cast<std::size_t>(ey) * static_cast<std::size_t>(words_);
    const auto put = [row, marks, width](std::int32_t ex, std::int32_t cover, std::int32_t area) {
        if (ex >= width) return;
        if (ex < 0) ex = 0;
        row[ex].cover += cover;
        row[ex].area += area;
        marks[ex >> 6] |= std::uint64_t{1} << (ex & 63);
    };
    std::int32_t ex1 = x1 >> 8, ex2 = x2 >> 8;
    std::int32_t fx1 = x1 & (one - 1), fx2 = x2 & (one - 1);
    if (ex1 == ex2) {
        put(ex1, fy2 - fy1, (fx1 + fx2) * (fy2 - fy1));
        return;
    }
    std::int64_t dx = static_cast<std::int64_t>(x2) - x1, dy = static_cast<std::int64_t>(fy2) - fy1;
    auto y_at = [&](std::int64_t x) { return static_cast<std::int32_t>(fy1 + floor_div((x - x1) * dy, dx)); };
    if (dx > 0) {
        std::int32_t y = y_at(static_cast<std::int64_t>(ex1 + 1) * one);
        put(ex1, y - fy1, (fx1 + one) * (y - fy1));
        for (std::int32_t ex = ex1 + 1; ex < ex2; ++ex) {
            std::int32_t yn = y_at(static_cast<std::int64_t>(ex + 1) * one);
            put(ex, yn - y, one * (yn - y));
            y = yn;
        }
        put(ex2, fy2 - y, fx2 * (fy2 - y));
    } else {
        // Leftwards, its cells given left to right (the row's list grows at
        // the end): the end's cell, the whole ones, the start's — each with
        // the crossings at its two sides, as walking from the start gives.
        std::int32_t y = y_at(static_cast<std::int64_t>(ex2 + 1) * one);  // at the end cell's right side
        put(ex2, fy2 - y, (fx2 + one) * (fy2 - y));
        for (std::int32_t ex = ex2 + 1; ex < ex1; ++ex) {
            const std::int32_t right = y_at(static_cast<std::int64_t>(ex + 1) * one);
            put(ex, y - right, one * (y - right));
            y = right;
        }
        put(ex1, y - fy1, fx1 * (y - fy1));
    }
}

std::int32_t dense_coverage_reference(std::int32_t* cells, std::int32_t count, bool even_odd, std::uint8_t* coverage) noexcept {
    std::int32_t winding = 0;
    for (std::int32_t index = 0; index < count; ++index) {
        winding += cells[2 * index];
        std::int32_t v = (winding << 9) - cells[2 * index + 1];
        cells[2 * index] = cells[2 * index + 1] = 0;
        if (v < 0) v = -v;
        std::int32_t c = v >> 9;
        if (even_odd) {
            c &= 511;
            if (c > 256) c = 512 - c;
        }
        coverage[index] = static_cast<std::uint8_t>(c > 255 ? 255 : c);
    }
    return winding;
}

void Rasterizer::line(std::int32_t x1, std::int32_t y1, std::int32_t x2, std::int32_t y2) {
    if (y1 == y2) return;
    if (std::max(y1, y2) <= 0 || std::min(y1, y2) >= height_ * one) return;
    // Every crossing of a row boundary is computed from the edge's own
    // endpoints, and rows outside [0, height) are skipped rather than the edge
    // cut: the coverage of a row does not depend on which other rows are
    // rasterised. So a band of rows renders exactly as it does in a whole
    // surface (damage-region rendering relies on it).
    const std::int64_t dx = static_cast<std::int64_t>(x2) - x1, dy = static_cast<std::int64_t>(y2) - y1;
    const std::int32_t ey1 = y1 >> 8, ey2 = y2 >> 8;
    const std::int32_t fy1 = y1 & (one - 1), fy2 = y2 & (one - 1);
    if (ey1 == ey2) {
        if (ey1 >= 0 && ey1 < height_) scanline(ey1, x1, fy1, x2, fy2);
        return;
    }
    // The x where the edge crosses boundary y: x1 + ⌊(y − y1)·dx / dy⌋. The
    // boundaries are a row apart, so after the first the quotient is carried
    // on with its remainder (⌊(n + step)/d⌋ from ⌊n/d⌋ and n mod d) — the
    // same integers as dividing again, without a division a row. Either way
    // round the divisor is |dy| and the numerator grows by one·dx a row.
    const std::int64_t divisor = dy > 0 ? dy : -dy;
    const std::int64_t step = static_cast<std::int64_t>(one) * dx;
    std::int64_t quotient = 0, rest = 0, step_quotient = 0, step_rest = 0;
    // The step's own quotient, found once an edge crosses two boundaries or more (with one, it would
    // be a division more than it saves).
    const auto steps = [&] {
        step_quotient = floor_div(step, divisor);
        step_rest = step - step_quotient * divisor;
    };
    const auto start = [&](std::int64_t boundary) {
        const std::int64_t numerator = (dy > 0 ? 1 : -1) * (boundary - y1) * dx;
        quotient = floor_div(numerator, divisor);
        rest = numerator - quotient * divisor;
        return static_cast<std::int32_t>(x1 + quotient);
    };
    const auto next = [&] {
        quotient += step_quotient;
        rest += step_rest;
        if (rest >= divisor) rest -= divisor, ++quotient;
        return static_cast<std::int32_t>(x1 + quotient);
    };
    if (dy > 0) {
        // Rows ey1 (from y1) … ey2 (to y2), downwards.
        std::int32_t ey = std::max(ey1, 0);
        std::int32_t xb;
        if (ey == ey1) {
            xb = start(static_cast<std::int64_t>(ey1 + 1) * one);
            scanline(ey1, x1, fy1, xb, one);
            ++ey;
        } else {
            xb = start(static_cast<std::int64_t>(ey) * one);
        }
        const std::int32_t last = std::min(ey2 - 1, height_ - 1);
        if (ey <= last) steps();
        for (; ey <= last; ++ey) {
            const std::int32_t xn = next();
            scanline(ey, xb, 0, xn, one);
            xb = xn;
        }
        if (ey2 < height_ && ey == ey2) scanline(ey2, xb, 0, x2, fy2);
    } else {
        // Rows ey1 (from y1) … ey2 (to y2), upwards.
        std::int32_t ey = std::min(ey1, height_ - 1);
        std::int32_t xb;
        if (ey == ey1) {
            xb = start(static_cast<std::int64_t>(ey1) * one);
            scanline(ey1, x1, fy1, xb, 0);
            --ey;
        } else {
            xb = start(static_cast<std::int64_t>(ey + 1) * one);
        }
        const std::int32_t last = std::max(ey2 + 1, 0);
        if (ey >= last) steps();
        for (; ey >= last; --ey) {
            const std::int32_t xn = next();
            scanline(ey, xb, one, xn, 0);
            xb = xn;
        }
        if (ey2 >= 0 && ey == ey2) scanline(ey2, xb, one, x2, fy2);
    }
}

bool Rasterizer::prepare(const Polygons& polygons, PixelRect clip) {
    if (polygons.points.empty() || clip.empty()) return false;
    float l = polygons.points[0].x, t = polygons.points[0].y, r = l, b = t;
    for (const Point& p : polygons.points) {
        l = std::min(l, p.x);
        t = std::min(t, p.y);
        r = std::max(r, p.x);
        b = std::max(b, p.y);
    }
    // Each point to subpixels once, before any edge (it ends one edge and starts the next; and the
    // conversions, apart from the edges' work, go at the processor's pace rather than the edges').
    subpixels_.resize(2 * polygons.points.size());
    std::int32_t* const subpixels = subpixels_.data();
    for (std::size_t at = 0; at < polygons.points.size(); ++at) {
        subpixels[2 * at] = to_sub(polygons.points[at].x);
        subpixels[2 * at + 1] = to_sub(polygons.points[at].y);
    }
    auto floori = [](float v) { return static_cast<std::int32_t>(std::floor(std::clamp(v, -1e6f, 1e6f))); };
    auto ceili = [](float v) { return static_cast<std::int32_t>(std::ceil(std::clamp(v, -1e6f, 1e6f))); };
    std::int32_t x0 = std::max(floori(l), clip.x), y0 = std::max(floori(t), clip.y);
    std::int32_t x1 = std::min(ceili(r), clip.x + clip.width), y1 = std::min(ceili(b), clip.y + clip.height);
    if (x1 <= x0 || y1 <= y0) return false;
    min_x_ = x0;
    box_y_ = min_y_ = y0;
    width_ = x1 - x0;
    box_height_ = height_ = y1 - y0;
    words_ = (width_ + 63) / 64;
    stride_ = static_cast<std::size_t>(width_) + cell_slack;
    return true;
}

std::int32_t Rasterizer::band_rows() const {
    constexpr std::int64_t most_cells = std::int64_t{1} << 20;  // 8 MiB of cells a band, whatever the shape's size
    return static_cast<std::int32_t>(std::clamp<std::int64_t>(most_cells / std::max(width_, 1), 1, std::max(box_height_, 1)));
}

void Rasterizer::band(const Polygons& polygons, std::int32_t first_row, std::int32_t rows) {
    min_y_ = box_y_ + first_row;
    height_ = rows;
    // Every cell and mark is zero between bands (the sweep leaves them so): only grown.
    const std::size_t area = stride_ * static_cast<std::size_t>(height_);
    if (cells_.size() < area) cells_.resize(area);
    if (marked_.size() < static_cast<std::size_t>(words_) * static_cast<std::size_t>(height_))
        marked_.resize(static_cast<std::size_t>(words_) * static_cast<std::size_t>(height_));

    // An edge is cut where it crosses the clip's sides: what lies left of the
    // clip runs down its first column (keeping its winding), what lies right
    // of it down the extra column (changing no visible pixel), and the part
    // between is the edge itself — not a line to its clamped end, which
    // would tilt it.
    const std::int64_t max_sub = static_cast<std::int64_t>(width_) * one;
    // The points in subpixels (prepare's), from the band's corner.
    const std::int64_t left = static_cast<std::int64_t>(min_x_) * one, top = static_cast<std::int64_t>(min_y_) * one;
    const std::int32_t* const subpixels = subpixels_.data();
    auto sx = [&](std::size_t at) { return static_cast<std::int64_t>(subpixels[2 * at]) - left; };
    auto sy = [&](std::size_t at) { return static_cast<std::int64_t>(subpixels[2 * at + 1]) - top; };
    auto piece = [&](std::int64_t x1, std::int64_t y1, std::int64_t x2, std::int64_t y2) {
        line(static_cast<std::int32_t>(std::clamp<std::int64_t>(x1, 0, max_sub)), static_cast<std::int32_t>(y1),
             static_cast<std::int32_t>(std::clamp<std::int64_t>(x2, 0, max_sub)), static_cast<std::int32_t>(y2));
    };
    auto edge = [&](std::int64_t ax, std::int64_t ay, std::int64_t cx, std::int64_t cy) {
        std::array<std::int64_t, 2> sides{0, max_sub};
        if (cx < ax) std::swap(sides[0], sides[1]);  // crossed in the order the edge runs
        std::int64_t px = ax, py = ay;
        for (const std::int64_t side : sides)
            if ((px < side && side < cx) || (cx < side && side < px)) {
                const std::int64_t y = ay + floor_div((side - ax) * (cy - ay), cx - ax);
                piece(px, py, side, y);
                px = side, py = y;
            }
        piece(px, py, cx, cy);
    };
    for (std::size_t pg = 0; pg < polygons.count(); ++pg) {
        const std::size_t begin = polygons.starts[pg], end = pg + 1 < polygons.count() ? polygons.starts[pg + 1] : polygons.points.size();
        if (end - begin < 2) continue;
        const std::int64_t first_x = sx(begin), first_y = sy(begin);
        std::int64_t from_x = first_x, from_y = first_y;
        for (std::size_t at = begin + 1; at < end; ++at) {
            const std::int64_t to_x = sx(at), to_y = sy(at);
            edge(from_x, from_y, to_x, to_y);
            from_x = to_x, from_y = to_y;
        }
        edge(from_x, from_y, first_x, first_y);
    }
}

void Rasterizer::rasterize(const Polygons& polygons, FillRule rule, PixelRect clip, Coverage& out) {
    out.values.clear();
    out.bounds = {};
    if (!prepare(polygons, clip)) return;
    out.bounds = {min_x_, box_y_, width_, box_height_};
    out.values.resize(static_cast<std::size_t>(width_) * box_height_);
    sweep_bands(polygons, rule, [&](std::int32_t y, std::int32_t x, std::int32_t count, std::uint8_t v) {
        std::fill_n(out.values.data() + static_cast<std::size_t>(y + min_y_ - box_y_) * width_ + x, count, v);
    });
}

void Rasterizer::rasterize(const Polygons& polygons, FillRule rule, PixelRect clip, Spans& out) {
    out.runs.clear();
    out.bounds = {};
    if (!prepare(polygons, clip)) return;
    out.bounds = {min_x_, box_y_, width_, box_height_};
    sweep_bands(polygons, rule, [&](std::int32_t y, std::int32_t x, std::int32_t count, std::uint8_t v) {
        if (v == 0) return;
        const std::int32_t gy = y + min_y_, gx = x + min_x_;
        if (!out.runs.empty()) {
            Span& last = out.runs.back();
            if (last.y == gy && last.value == v && last.x + last.length == gx) {
                last.length += count;
                return;
            }
        }
        out.runs.push_back({gy, gx, count, v});
    });
}

void fill_coverage(PathData path, const Affine& m, FillRule rule, PixelRect clip, Coverage& out) {
    Polygons polys;
    flatten(path, m, polys);
    Rasterizer r;
    r.rasterize(polys, rule, clip, out);
}

}  // namespace mrender::raster
