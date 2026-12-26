module mrender.raster.api;

import std;
import mlibs.hash;

namespace mrender::raster {

Surface::Surface(int width, int height) { resize(width, height); }

void Surface::resize(int width, int height) {
    width_ = std::max(0, width);
    height_ = std::max(0, height);
    pixels_.assign(static_cast<std::size_t>(width_) * height_, Rgba8{});
}

void Surface::clear(Rgba8 value) {
    // A pixel's four bytes alike (white, transparent black): every byte one value, set by the
    // library's widest stores rather than a pixel at a time.
    if (value.r == value.g && value.g == value.b && value.b == value.a) {
        std::memset(pixels_.data(), value.r, pixels_.size() * sizeof(Rgba8));
        return;
    }
    std::ranges::fill(pixels_, value);
}

std::uint64_t Surface::hash() const noexcept {
    mlibs::hash::Fnv1a h;
    h.le(static_cast<std::uint64_t>(width_), 2).le(static_cast<std::uint64_t>(height_), 2);
    for (const Rgba8& p : pixels_) h.byte(p.r).byte(p.g).byte(p.b).byte(p.a);
    return h.value();
}

Mask::Mask(int width, int height, std::uint8_t fill) { resize(width, height, fill); }

void Mask::resize(int width, int height, std::uint8_t fill) {
    width_ = std::max(0, width);
    height_ = std::max(0, height);
    data_.assign(static_cast<std::size_t>(width_) * height_, fill);
}

void Mask::fill(std::uint8_t v) { std::ranges::fill(data_, v); }

std::vector<ChangedRegion> changed_regions(const Surface& before, const Surface& after, int tile) {
    const int width = after.width(), height = after.height();
    if (before.width() != width || before.height() != height)
        return width > 0 && height > 0 ? std::vector<ChangedRegion>{{0, 0, width, height, static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height)}}
                                       : std::vector<ChangedRegion>{};
    tile = std::max(1, tile);
    const int columns = (width + tile - 1) / tile, rows = (height + tile - 1) / tile;
    std::vector<std::uint64_t> differing(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows), 0);
    for (int y = 0; y < height; ++y) {
        const Rgba8* was = before.row(y);
        const Rgba8* now = after.row(y);
        std::uint64_t* counts = differing.data() + static_cast<std::size_t>(y / tile) * static_cast<std::size_t>(columns);
        for (int x = 0; x < width; ++x)
            if (!(was[x] == now[x])) ++counts[x / tile];
    }
    // A run of differing tiles across a row; carried down while the next row has a run of the same span.
    struct Run {
        int           first = 0, last = 0, top = 0, bottom = 0;
        std::uint64_t pixels = 0;
    };
    std::vector<ChangedRegion> regions;
    const auto close = [&](const Run& run) {
        const int left = run.first * tile, top = run.top * tile;
        regions.push_back({left, top, std::min((run.last + 1) * tile, width) - left, std::min((run.bottom + 1) * tile, height) - top, run.pixels});
    };
    std::vector<Run> open, next;
    for (int row = 0; row < rows; ++row) {
        next.clear();
        const std::uint64_t* counts = differing.data() + static_cast<std::size_t>(row) * static_cast<std::size_t>(columns);
        for (int column = 0; column < columns;) {
            if (counts[column] == 0) {
                ++column;
                continue;
            }
            Run run{.first = column, .top = row, .bottom = row};
            for (; column < columns && counts[column] != 0; ++column) run.pixels += counts[column];
            run.last = column - 1;
            if (const auto above = std::ranges::find_if(open, [&](const Run& was) { return was.first == run.first && was.last == run.last; }); above != open.end()) {
                run.top = above->top;
                run.pixels += above->pixels;
                open.erase(above);
            }
            next.push_back(run);
        }
        for (const Run& ended : open) close(ended);
        open.swap(next);
    }
    for (const Run& ended : open) close(ended);
    std::ranges::sort(regions, [](const ChangedRegion& a, const ChangedRegion& b) { return std::tie(a.y, a.x) < std::tie(b.y, b.x); });
    return regions;
}

namespace {

constexpr std::string_view packed_mark = "mrender1";
constexpr std::uint32_t run_flag = 0x80000000u;
struct PackedHead {
    std::uint32_t width = 0, height = 0;
    std::uint64_t pixels = 0;  // their hash
};

}  // namespace

std::string packed(const Surface& picture) {
    const std::span<const Rgba8> pixels = picture.pixels();
    const PackedHead head{static_cast<std::uint32_t>(picture.width()), static_cast<std::uint32_t>(picture.height()), picture.hash()};
    std::string out(packed_mark);
    out.append(reinterpret_cast<const char*>(&head), sizeof(head));
    const auto same = [](const Rgba8& one, const Rgba8& other) { return std::bit_cast<std::uint32_t>(one) == std::bit_cast<std::uint32_t>(other); };
    const auto put = [&](std::uint32_t told, const Rgba8* from, std::size_t count) {
        out.append(reinterpret_cast<const char*>(&told), sizeof(told));
        out.append(reinterpret_cast<const char*>(from), count * sizeof(Rgba8));
    };
    // A run is told apart from four pixels on: a shorter one takes no less room by itself.
    std::size_t plain = 0;  // where those not in a run begin
    for (std::size_t at = 0; at < pixels.size();) {
        std::size_t end = at + 1;
        while (end < pixels.size() && end - at < run_flag - 1 && same(pixels[end], pixels[at])) ++end;
        if (end - at >= 4) {
            if (at > plain) put(static_cast<std::uint32_t>(at - plain), &pixels[plain], at - plain);
            put(static_cast<std::uint32_t>(end - at) | run_flag, &pixels[at], 1);
            plain = end;
        }
        at = end;
    }
    if (pixels.size() > plain) put(static_cast<std::uint32_t>(pixels.size() - plain), &pixels[plain], pixels.size() - plain);
    return out;
}

std::optional<Surface> unpacked(std::string_view bytes, std::size_t most) {
    PackedHead head;
    if (!bytes.starts_with(packed_mark) || bytes.size() < packed_mark.size() + sizeof(head)) return std::nullopt;
    std::memcpy(&head, bytes.data() + packed_mark.size(), sizeof(head));
    bytes.remove_prefix(packed_mark.size() + sizeof(head));
    constexpr std::uint32_t widest = 1u << 20;
    if (head.width == 0 || head.height == 0 || head.width > widest || head.height > widest || std::size_t{head.width} * head.height > most) return std::nullopt;
    Surface out(static_cast<int>(head.width), static_cast<int>(head.height));
    const std::span<Rgba8> pixels = out.pixels();
    std::size_t at = 0;
    while (at < pixels.size()) {
        std::uint32_t told = 0;
        if (bytes.size() < sizeof(told)) return std::nullopt;
        std::memcpy(&told, bytes.data(), sizeof(told));
        bytes.remove_prefix(sizeof(told));
        const std::size_t count = told & ~run_flag, given = told & run_flag ? 1 : count;
        if (count == 0 || count > pixels.size() - at || bytes.size() / sizeof(Rgba8) < given) return std::nullopt;
        std::memcpy(&pixels[at], bytes.data(), given * sizeof(Rgba8));
        if (told & run_flag) std::ranges::fill(pixels.subspan(at, count), pixels[at]);
        bytes.remove_prefix(given * sizeof(Rgba8));
        at += count;
    }
    if (!bytes.empty() || out.hash() != head.pixels) return std::nullopt;
    return out;
}

}  // namespace mrender::raster
