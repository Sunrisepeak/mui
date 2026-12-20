// mlibs.image.gif's palette: ours, so the same frames give the same colours everywhere (no giflib
// here).
module mlibs.image.gif;

import std;
import mlibs.image;

namespace mlibs::image {

namespace {

struct Entry {
    std::uint32_t rgb = 0;  // 0xRRGGBB
    std::uint64_t count = 0;
};

std::uint8_t channel(std::uint32_t rgb, int which) noexcept {
    return static_cast<std::uint8_t>((rgb >> (16 - 8 * which)) & 0xffu);
}

struct Box {
    std::size_t begin = 0, end = 0;  // entries
    [[nodiscard]] std::size_t size() const noexcept {
        return end - begin;
    }
};

}  // namespace

bool operator==(const Palette&, const Palette&) = default;

std::size_t Palette::nearest(std::array<std::uint8_t, 3> rgb) const noexcept {
    std::size_t best = 0;
    std::uint32_t best_distance = std::numeric_limits<std::uint32_t>::max();
    for (std::size_t index = 0; index < colours.size(); ++index) {
        std::uint32_t distance = 0;
        for (int which = 0; which < 3; ++which) {
            const int difference =
                static_cast<int>(colours[index][which]) - static_cast<int>(rgb[which]);
            distance += static_cast<std::uint32_t>(difference * difference);
        }
        if (distance < best_distance) {
            best_distance = distance;
            best = index;
        }
    }
    return best;
}

std::array<std::uint8_t, 4> gif_detail::straight_pixel(const View& view, int x, int y) noexcept {
    const std::uint8_t* at =
        view.rgba + static_cast<std::size_t>(y) * view.stride + static_cast<std::size_t>(x) * 4;
    std::array<std::uint8_t, 4> out{at[0], at[1], at[2], at[3]};
    if (view.alpha == Alpha::premultiplied && out[3] != 0 && out[3] != 255)
        for (int which = 0; which < 3; ++which)
            out[which] = static_cast<std::uint8_t>(
                std::min(255u, (static_cast<unsigned>(out[which]) * 255u + out[3] / 2u) / out[3]));
    return out;
}

std::expected<void, std::string> gif_detail::check_frames(std::span<const View> frames,
                                                          const GifOptions& options) {
    if (frames.empty())
        return std::unexpected(std::string("gif: no frames"));
    if (options.colours < 2 || options.colours > 256)
        return std::unexpected(
            std::format("gif: {} colours (a GIF holds 2 to 256)", options.colours));
    const View& first = frames.front();
    if (first.width <= 0 || first.height <= 0 || first.width > 65535 || first.height > 65535 ||
        !first.rgba)
        return std::unexpected(
            std::format("gif: a frame of {} × {} (1 to 65535 a side)", first.width, first.height));
    for (std::size_t at = 0; at < frames.size(); ++at)
        if (frames[at].width != first.width || frames[at].height != first.height ||
            !frames[at].rgba || frames[at].stride < first.width * 4)
            return std::unexpected(std::format("gif: frame {} is {} × {}, the first {} × {}", at,
                                               frames[at].width, frames[at].height, first.width,
                                               first.height));
    return {};
}

std::expected<Palette, std::string> gif_palette(std::span<const View> frames, GifOptions options) {
    if (auto checked = gif_detail::check_frames(frames, options); !checked)
        return std::unexpected(checked.error());
    std::unordered_map<std::uint32_t, std::uint64_t> counted;
    Palette out;
    for (const View& frame : frames)
        for (int y = 0; y < frame.height; ++y)
            for (int x = 0; x < frame.width; ++x) {
                const auto pixel = gif_detail::straight_pixel(frame, x, y);
                if (pixel[3] < options.opaque) {
                    out.transparent = true;
                    continue;
                }
                ++counted[(std::uint32_t{pixel[0]} << 16) | (std::uint32_t{pixel[1]} << 8) |
                          pixel[2]];
            }
    std::vector<Entry> entries;
    entries.reserve(counted.size());
    for (const auto& [rgb, count] : counted)
        entries.push_back({rgb, count});
    std::ranges::sort(entries, {}, &Entry::rgb);
    const std::size_t room = options.colours - (out.transparent ? 1 : 0);
    std::vector<std::uint32_t> chosen;
    if (entries.size() <= room) {
        for (const Entry& entry : entries)
            chosen.push_back(entry.rgb);
    } else {
        // Median cut: the box whose longest side is longest, at the median of its pixels.
        std::vector<Box> boxes{{0, entries.size()}};
        const auto side = [&](const Box& box, int which) {
            std::uint8_t low = 255, high = 0;
            for (std::size_t at = box.begin; at < box.end; ++at) {
                low = std::min(low, channel(entries[at].rgb, which));
                high = std::max(high, channel(entries[at].rgb, which));
            }
            return high - low;
        };
        while (boxes.size() < room) {
            std::size_t pick = boxes.size();
            int pick_side = -1, pick_channel = 0;
            for (std::size_t index = 0; index < boxes.size(); ++index) {
                if (boxes[index].size() < 2)
                    continue;
                for (int which = 0; which < 3; ++which)
                    if (const int length = side(boxes[index], which); length > pick_side) {
                        pick_side = length;
                        pick = index;
                        pick_channel = which;
                    }
            }
            if (pick == boxes.size())
                break;  // every box is one colour
            Box& box = boxes[pick];
            const auto first = entries.begin() + static_cast<std::ptrdiff_t>(box.begin);
            const auto last = entries.begin() + static_cast<std::ptrdiff_t>(box.end);
            std::sort(first, last, [&](const Entry& one, const Entry& other) {
                const auto a = channel(one.rgb, pick_channel), b = channel(other.rgb, pick_channel);
                return a != b ? a < b : one.rgb < other.rgb;
            });
            std::uint64_t total = 0;
            for (auto at = first; at != last; ++at)
                total += at->count;
            std::uint64_t running = 0;
            std::size_t split = box.begin + 1;
            for (std::size_t at = box.begin; at + 1 < box.end; ++at) {
                running += entries[at].count;
                split = at + 1;
                if (2 * running >= total)
                    break;
            }
            const Box upper{split, box.end};
            box.end = split;
            boxes.insert(boxes.begin() + static_cast<std::ptrdiff_t>(pick) + 1, upper);
        }
        for (const Box& box : boxes) {
            std::array<std::uint64_t, 3> sum{};
            std::uint64_t total = 0;
            for (std::size_t at = box.begin; at < box.end; ++at) {
                for (int which = 0; which < 3; ++which)
                    sum[which] += channel(entries[at].rgb, which) * entries[at].count;
                total += entries[at].count;
            }
            std::uint32_t rgb = 0;
            for (int which = 0; which < 3; ++which)
                rgb = (rgb << 8) | static_cast<std::uint32_t>((sum[which] + total / 2) / total);
            chosen.push_back(rgb);
        }
        std::ranges::sort(chosen);
        chosen.erase(std::ranges::unique(chosen).begin(), chosen.end());
    }
    for (const std::uint32_t rgb : chosen)
        out.colours.push_back({channel(rgb, 0), channel(rgb, 1), channel(rgb, 2)});
    if (out.colours.empty() && !out.transparent)
        out.colours.push_back({0, 0, 0});
    return out;
}

}  // namespace mlibs::image
