module mlibs.image.api;

import std;
import mlibs.compose;

namespace mlibs::image {

namespace {

// UTF-8 text of a path (generic separators for `generic_utf8`), never
// through the process's code page: std::filesystem::path::string() throws on
// Windows for a name the ANSI code page cannot spell (lint rule `paths`).
[[maybe_unused]] std::string utf8(const std::filesystem::path& p) {
    const std::u8string u = p.u8string();
    return std::string(reinterpret_cast<const char*>(u.data()), u.size());
}
[[maybe_unused]] std::string generic_utf8(const std::filesystem::path& p) {
    const std::u8string u = p.generic_u8string();
    return std::string(reinterpret_cast<const char*>(u.data()), u.size());
}

}  // namespace

View view(const Image& img) noexcept { return {img.rgba.data(), img.width, img.height, img.width * 4, img.alpha}; }

void premultiply(Image& img) {
    if (img.alpha == Alpha::premultiplied) return;
    for (std::size_t i = 0; i + 3 < img.rgba.size(); i += 4) {
        std::uint32_t a = img.rgba[i + 3];
        for (int c = 0; c < 3; ++c) {
            std::uint32_t t = img.rgba[i + static_cast<std::size_t>(c)] * a + 128;
            img.rgba[i + static_cast<std::size_t>(c)] = static_cast<std::uint8_t>((t + (t >> 8)) >> 8);
        }
    }
    img.alpha = Alpha::premultiplied;
}

Image reduced(const View& pixels, int longest) {
    Image out{.width = pixels.width, .height = pixels.height, .alpha = pixels.alpha, .rgba = {}};
    out.rgba.resize(static_cast<std::size_t>(std::max(0, pixels.width)) * std::max(0, pixels.height) * 4);
    for (int y = 0; y < pixels.height; ++y)
        std::copy_n(pixels.rgba + static_cast<std::size_t>(y) * pixels.stride, static_cast<std::size_t>(pixels.width) * 4, out.rgba.data() + static_cast<std::size_t>(y) * pixels.width * 4);
    const bool straight = pixels.alpha == Alpha::straight;
    longest = std::max(1, longest);
    while (std::max(out.width, out.height) > longest) {
        Image half{.width = std::max(1, (out.width + 1) / 2), .height = std::max(1, (out.height + 1) / 2), .alpha = out.alpha, .rgba = {}};
        half.rgba.resize(static_cast<std::size_t>(half.width) * half.height * 4);
        for (int y = 0; y < half.height; ++y)
            for (int x = 0; x < half.width; ++x) {
                std::uint64_t colour[3] = {0, 0, 0}, alpha = 0, count = 0;
                for (int dy = 0; dy < 2; ++dy)
                    for (int dx = 0; dx < 2; ++dx) {
                        const int sx = x * 2 + dx, sy = y * 2 + dy;
                        if (sx >= out.width || sy >= out.height) continue;
                        const std::uint8_t* at = out.rgba.data() + (static_cast<std::size_t>(sy) * out.width + sx) * 4;
                        // Straight colours count as much as they cover; premultiplied ones already do.
                        const std::uint64_t weight = straight ? at[3] : 1;
                        for (int channel = 0; channel < 3; ++channel) colour[channel] += at[channel] * weight;
                        alpha += at[3];
                        ++count;
                    }
                std::uint8_t* to = half.rgba.data() + (static_cast<std::size_t>(y) * half.width + x) * 4;
                const std::uint64_t share = straight ? alpha : count;
                for (int channel = 0; channel < 3; ++channel) to[channel] = share == 0 ? 0 : static_cast<std::uint8_t>((colour[channel] + share / 2) / share);
                to[3] = static_cast<std::uint8_t>((alpha + count / 2) / count);
            }
        out = std::move(half);
    }
    return out;
}

void unpremultiply(Image& img) {
    if (img.alpha == Alpha::straight) return;
    for (std::size_t i = 0; i + 3 < img.rgba.size(); i += 4) {
        std::uint32_t a = img.rgba[i + 3];
        for (int c = 0; c < 3; ++c) {
            std::uint32_t v = img.rgba[i + static_cast<std::size_t>(c)];
            img.rgba[i + static_cast<std::size_t>(c)] = a == 0 ? 0 : static_cast<std::uint8_t>(std::min<std::uint32_t>(255, (v * 255 + a / 2) / a));
        }
    }
    img.alpha = Alpha::straight;
}

Straight straight(const View& pixels) {
    if (pixels.alpha == Alpha::straight) return {{}, pixels.rgba, pixels.stride};
    Image tmp;
    tmp.width = pixels.width;
    tmp.height = pixels.height;
    tmp.alpha = Alpha::premultiplied;
    tmp.rgba.resize(static_cast<std::size_t>(pixels.width) * pixels.height * 4);
    for (int y = 0; y < pixels.height; ++y)
        std::memcpy(tmp.rgba.data() + static_cast<std::size_t>(y) * pixels.width * 4, pixels.rgba + static_cast<std::size_t>(y) * pixels.stride,
                    static_cast<std::size_t>(pixels.width) * 4);
    unpremultiply(tmp);
    Straight out{std::move(tmp.rgba), nullptr, pixels.width * 4};
    out.rgba = out.copy.data();
    return out;
}

namespace {

std::expected<void, std::string> write_file(const std::filesystem::path& file, std::expected<std::vector<std::uint8_t>, std::string> bytes) {
    if (!bytes) return std::unexpected(bytes.error());
    std::ofstream out(file, std::ios::binary);
    if (!out) return std::unexpected(std::format("cannot write {}", generic_utf8(file)));
    out.write(reinterpret_cast<const char*>(bytes->data()), static_cast<std::streamsize>(bytes->size()));
    if (!out) return std::unexpected(std::format("cannot write {}", generic_utf8(file)));
    return {};
}

std::expected<std::vector<std::uint8_t>, std::string> read_file(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::unexpected(std::format("cannot read {}", generic_utf8(file)));
    return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

bool is_png(std::span<const std::uint8_t> b) {
    constexpr std::array<std::uint8_t, 8> sig{0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    return b.size() >= sig.size() && std::equal(sig.begin(), sig.end(), b.begin());
}
bool is_webp(std::span<const std::uint8_t> b) {
    auto at = [&](std::size_t i, std::string_view tag) { return std::equal(tag.begin(), tag.end(), b.begin() + static_cast<std::ptrdiff_t>(i)); };
    return b.size() >= 12 && at(0, "RIFF") && at(8, "WEBP");
}
bool is_jpeg(std::span<const std::uint8_t> b) { return b.size() >= 3 && b[0] == 0xff && b[1] == 0xd8 && b[2] == 0xff; }

}  // namespace

std::expected<void, std::string> save_jpeg(const std::filesystem::path& file, const View& pixels, JpegOptions options) { return write_file(file, encode_jpeg(pixels, options)); }

std::expected<Image, std::string> load_jpeg(const std::filesystem::path& file) { return read_file(file).and_then([](const auto& b) { return decode_jpeg(b); }); }
std::expected<Light, std::string> load_hdr(const std::filesystem::path& file) { return read_file(file).and_then([](const auto& b) { return decode_hdr(b); }); }
std::expected<void, std::string> save_hdr(const std::filesystem::path& file, const Light& light) {
    std::vector<std::uint8_t> bytes = encode_hdr(light);
    if (bytes.empty()) return std::unexpected(std::string("no picture of light to write"));
    return write_file(file, std::move(bytes));
}

std::expected<void, std::string> save_png(const std::filesystem::path& file, const View& pixels) { return write_file(file, encode_png(pixels)); }

std::expected<void, std::string> save_apng(const std::filesystem::path& file, std::span<const View> frames, ApngOptions options) {
    return write_file(file, encode_apng(frames, options));
}

std::expected<void, std::string> save_webp(const std::filesystem::path& file, const View& pixels, WebpOptions options) {
    return write_file(file, encode_webp(pixels, options));
}

std::expected<void, std::string> save_animated_webp(const std::filesystem::path& file, std::span<const View> frames, AnimatedWebpOptions options) {
    return write_file(file, encode_animated_webp(frames, options));
}

std::expected<Animation, std::string> load_animated_webp(const std::filesystem::path& file) {
    return read_file(file).and_then([](const auto& b) { return decode_animated_webp(b); });
}

std::expected<Image, std::string> load_png(const std::filesystem::path& file) { return read_file(file).and_then([](const auto& b) { return decode_png(b); }); }

namespace {
// The decoder the slot gave, once it gave one.
std::atomic<const Decoder*> found_decoder{nullptr};
}  // namespace

const Decoder* decoder() noexcept {
    if (const Decoder* found = found_decoder.load(std::memory_order_acquire)) return found;
    const Decoder* found = mlibs::compose::process().get(decoder_slot);
    if (found) found_decoder.store(found, std::memory_order_release);
    return found;
}

std::expected<void, mlibs::compose::Error> install() {
    // Made when installed, never at program start: a program that installs none reads no PNG.
    static const Decoder png{.name = "png", .load = &load_png};
    mlibs::compose::Composition& composition = mlibs::compose::process();
    if (composition.get(decoder_slot) == &png) return {};
    return composition.install(decoder_slot, png, "mlibs.image");
}

std::expected<Image, std::string> load_webp(const std::filesystem::path& file) { return read_file(file).and_then([](const auto& b) { return decode_webp(b); }); }

std::expected<Image, std::string> decode(std::span<const std::uint8_t> bytes) {
    if (is_png(bytes)) return decode_png(bytes);
    if (is_webp(bytes)) return decode_webp(bytes);
    if (is_jpeg(bytes)) return decode_jpeg(bytes);
    return std::unexpected("not a PNG, WebP or JPEG image");
}

std::expected<Image, std::string> load(const std::filesystem::path& file) { return read_file(file).and_then([](const auto& b) { return decode(b); }); }

namespace {

std::uint32_t crc32(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b = {}) {
    static const std::array<std::uint32_t, 256> table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t n = 0; n < 256; ++n) {
            std::uint32_t c = n;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
            t[n] = c;
        }
        return t;
    }();
    std::uint32_t c = 0xffffffffu;
    for (const auto part : {a, b})
        for (const std::uint8_t x : part) c = table[(c ^ x) & 0xff] ^ (c >> 8);
    return c ^ 0xffffffffu;
}

void be32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    for (int s = 24; s >= 0; s -= 8) out.push_back(static_cast<std::uint8_t>(v >> s));
}
void be16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v >> 8));
    out.push_back(static_cast<std::uint8_t>(v));
}

void chunk(std::vector<std::uint8_t>& out, std::string_view type, std::span<const std::uint8_t> data) {
    be32(out, static_cast<std::uint32_t>(data.size()));
    const std::array<std::uint8_t, 4> t{static_cast<std::uint8_t>(type[0]), static_cast<std::uint8_t>(type[1]), static_cast<std::uint8_t>(type[2]),
                                        static_cast<std::uint8_t>(type[3])};
    out.insert(out.end(), t.begin(), t.end());
    out.insert(out.end(), data.begin(), data.end());
    be32(out, crc32(t, data));
}

// A PNG's chunks of one type, their data in order.
std::vector<std::span<const std::uint8_t>> chunks(std::span<const std::uint8_t> png, std::string_view type) {
    std::vector<std::span<const std::uint8_t>> found;
    for (std::size_t at = 8; at + 12 <= png.size();) {
        const std::uint32_t n = (std::uint32_t{png[at]} << 24) | (std::uint32_t{png[at + 1]} << 16) | (std::uint32_t{png[at + 2]} << 8) | png[at + 3];
        if (at + 12 + n > png.size()) break;
        if (std::string_view(reinterpret_cast<const char*>(png.data() + at + 4), 4) == type) found.push_back(png.subspan(at + 8, n));
        at += 12 + n;
    }
    return found;
}

struct Box {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // [x0, x1) × [y0, y1); empty: nothing changed
    [[nodiscard]] bool empty() const noexcept { return x1 <= x0 || y1 <= y0; }
};

// Where `b` differs from `a`.
Box changed(const View& a, const View& b) {
    Box box{b.width, b.height, 0, 0};
    for (int y = 0; y < b.height; ++y) {
        const std::uint8_t* ra = a.rgba + static_cast<std::size_t>(y) * a.stride;
        const std::uint8_t* rb = b.rgba + static_cast<std::size_t>(y) * b.stride;
        if (std::memcmp(ra, rb, static_cast<std::size_t>(b.width) * 4) == 0) continue;
        int l = 0, r = b.width;
        while (l < r && std::memcmp(ra + l * 4, rb + l * 4, 4) == 0) ++l;
        while (r > l && std::memcmp(ra + (r - 1) * 4, rb + (r - 1) * 4, 4) == 0) --r;
        box.x0 = std::min(box.x0, l), box.x1 = std::max(box.x1, r);
        box.y0 = std::min(box.y0, y), box.y1 = std::max(box.y1, y + 1);
    }
    return box;
}

}  // namespace

std::expected<std::vector<std::uint8_t>, std::string> encode_apng(std::span<const View> frames, ApngOptions options) {
    if (frames.empty()) return std::unexpected("no frames");
    const View& first = frames.front();
    for (const View& f : frames)
        if (f.width != first.width || f.height != first.height || !f.rgba) return std::unexpected("every frame is the size of the first");
    if (options.delay_den == 0) return std::unexpected("a delay's denominator is not 0");
    // The frames as shown: each with the rectangle it changes and how many delays it lasts.
    struct Shown {
        std::size_t   frame;
        Box           box;
        std::uint32_t length;
    };
    std::vector<Shown> shown{{0, Box{0, 0, first.width, first.height}, 1}};
    for (std::size_t i = 1; i < frames.size(); ++i) {
        const Box b = changed(frames[i - 1], frames[i]);
        if (b.empty()) ++shown.back().length;
        else shown.push_back({i, b, 1});
    }
    auto png = encode_png(first);
    if (!png) return std::unexpected(png.error());
    std::vector<std::uint8_t> out{0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    const auto ihdr = chunks(*png, "IHDR");
    if (ihdr.empty()) return std::unexpected("png: no IHDR");
    chunk(out, "IHDR", ihdr.front());
    std::vector<std::uint8_t> data;
    be32(data, static_cast<std::uint32_t>(shown.size()));
    be32(data, options.loops);
    chunk(out, "acTL", data);
    std::uint32_t sequence = 0;
    for (std::size_t k = 0; k < shown.size(); ++k) {
        const Shown& s = shown[k];
        const View& f = frames[s.frame];
        const View part{f.rgba + static_cast<std::size_t>(s.box.y0) * f.stride + static_cast<std::size_t>(s.box.x0) * 4, s.box.x1 - s.box.x0,
                        s.box.y1 - s.box.y0, f.stride, f.alpha};
        if (k > 0) {
            png = encode_png(part);
            if (!png) return std::unexpected(png.error());
        }
        const std::uint32_t num = static_cast<std::uint32_t>(options.delay_num) * s.length;
        if (num > 0xffff) return std::unexpected("a frame lasts too long for its delay's numerator");
        data.clear();
        be32(data, sequence++);
        be32(data, static_cast<std::uint32_t>(part.width));
        be32(data, static_cast<std::uint32_t>(part.height));
        be32(data, static_cast<std::uint32_t>(s.box.x0));
        be32(data, static_cast<std::uint32_t>(s.box.y0));
        be16(data, static_cast<std::uint16_t>(num));
        be16(data, options.delay_den);
        data.push_back(0);  // dispose: none (the next frame draws over this one)
        data.push_back(0);  // blend: source (its pixels replace what is there)
        chunk(out, "fcTL", data);
        for (const auto idat : chunks(*png, "IDAT")) {
            if (k == 0) {
                chunk(out, "IDAT", idat);
                continue;
            }
            data.clear();
            be32(data, sequence++);
            data.insert(data.end(), idat.begin(), idat.end());
            chunk(out, "fdAT", data);
        }
    }
    chunk(out, "IEND", {});
    return out;
}

// ── animated PNG, read ──────────────────────────────────────────────────────

std::expected<Animation, std::string> decode_apng(std::span<const std::uint8_t> bytes) {
    constexpr std::array<std::uint8_t, 8> signature{0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    if (bytes.size() < 8 || !std::equal(signature.begin(), signature.end(), bytes.begin())) return std::unexpected("apng: not a PNG");
    const auto be32_at = [](std::span<const std::uint8_t> data, std::size_t at) {
        return (std::uint32_t{data[at]} << 24) | (std::uint32_t{data[at + 1]} << 16) | (std::uint32_t{data[at + 2]} << 8) | data[at + 3];
    };
    // A frame as the file gives it: its rectangle, how long it shows, how it is laid on what is there and what
    // is left after it, and its image data (IDAT, or fdAT's after its sequence number).
    struct Part {
        std::uint32_t width = 0, height = 0, x = 0, y = 0;
        std::uint16_t delay_num = 0, delay_den = 0;
        std::uint8_t  dispose = 0, blend = 0;
        std::vector<std::span<const std::uint8_t>> data;
    };
    std::span<const std::uint8_t> header;
    std::vector<std::pair<std::string, std::span<const std::uint8_t>>> before;  // PLTE, tRNS, gAMA …: every frame's
    std::vector<Part> parts;
    std::uint32_t loops = 0;
    bool animated = false, seen_data = false;
    for (std::size_t at = 8; at + 12 <= bytes.size();) {
        const std::uint32_t length = be32_at(bytes, at);
        if (at + 12 + length > bytes.size()) return std::unexpected("apng: a chunk runs past the end");
        const std::string type(reinterpret_cast<const char*>(bytes.data() + at + 4), 4);
        const std::span<const std::uint8_t> data = bytes.subspan(at + 8, length);
        at += 12 + length;
        if (type == "IHDR") header = data;
        else if (type == "acTL" && length >= 8) animated = true, loops = be32_at(data, 4);
        else if (type == "fcTL" && length >= 26)
            parts.push_back({be32_at(data, 4), be32_at(data, 8), be32_at(data, 12), be32_at(data, 16),
                             static_cast<std::uint16_t>((data[20] << 8) | data[21]), static_cast<std::uint16_t>((data[22] << 8) | data[23]), data[24], data[25], {}});
        else if (type == "IDAT") {
            seen_data = true;
            if (!parts.empty()) parts.back().data.push_back(data);  // the first frame's (a default image before any fcTL is not one)
        } else if (type == "fdAT" && length >= 4) {
            if (parts.empty()) return std::unexpected("apng: frame data before a frame's control");
            parts.back().data.push_back(data.subspan(4));
        } else if (type == "IEND") break;
        else if (!seen_data && type != "acTL" && type != "fcTL") before.emplace_back(type, data);
    }
    if (header.size() != 13) return std::unexpected("apng: no IHDR");
    const int width = static_cast<int>(be32_at(header, 0)), height = static_cast<int>(be32_at(header, 4));
    if (!animated || parts.empty()) {
        auto still = decode_png(bytes);
        if (!still) return std::unexpected(still.error());
        return Animation{.width = still->width, .height = still->height, .loops = 0, .frames = {{std::move(*still), 0}}};
    }
    Animation out{.width = width, .height = height, .loops = loops, .frames = {}};
    Image canvas{.width = width, .height = height, .alpha = Alpha::straight, .rgba = std::vector<std::uint8_t>(static_cast<std::size_t>(width) * height * 4, 0)};
    for (const Part& part : parts) {
        if (part.x + part.width > static_cast<std::uint32_t>(width) || part.y + part.height > static_cast<std::uint32_t>(height) || part.width == 0 || part.height == 0)
            return std::unexpected("apng: a frame outside the image");
        // The frame as a PNG of its own: its size in the header, the shared chunks, its data.
        std::vector<std::uint8_t> png(signature.begin(), signature.end());
        std::vector<std::uint8_t> own(header.begin(), header.end());
        own[0] = static_cast<std::uint8_t>(part.width >> 24), own[1] = static_cast<std::uint8_t>(part.width >> 16), own[2] = static_cast<std::uint8_t>(part.width >> 8),
        own[3] = static_cast<std::uint8_t>(part.width);
        own[4] = static_cast<std::uint8_t>(part.height >> 24), own[5] = static_cast<std::uint8_t>(part.height >> 16), own[6] = static_cast<std::uint8_t>(part.height >> 8),
        own[7] = static_cast<std::uint8_t>(part.height);
        chunk(png, "IHDR", own);
        for (const auto& [type, data] : before) chunk(png, type, data);
        for (const auto data : part.data) chunk(png, "IDAT", data);
        chunk(png, "IEND", {});
        auto image = decode_png(png);
        if (!image) return std::unexpected("apng: a frame: " + image.error());
        const Image previous = canvas;
        for (std::uint32_t y = 0; y < part.height; ++y)
            for (std::uint32_t x = 0; x < part.width; ++x) {
                const std::uint8_t* from = image->rgba.data() + (static_cast<std::size_t>(y) * part.width + x) * 4;
                std::uint8_t* to = canvas.rgba.data() + (static_cast<std::size_t>(part.y + y) * width + part.x + x) * 4;
                if (part.blend == 0 || from[3] == 255) {
                    std::copy_n(from, 4, to);
                } else if (from[3] != 0) {
                    // Over, straight alpha: what the frame covers, then what shows through it.
                    const double cover = from[3] / 255.0, under = to[3] / 255.0, shown = cover + under * (1 - cover);
                    for (int channel = 0; channel < 3; ++channel)
                        to[channel] = static_cast<std::uint8_t>(std::lround((from[channel] * cover + to[channel] * under * (1 - cover)) / shown));
                    to[3] = static_cast<std::uint8_t>(std::lround(shown * 255));
                }
            }
        const std::uint16_t den = part.delay_den ? part.delay_den : 100;
        out.frames.push_back({canvas, static_cast<std::uint32_t>(std::lround(part.delay_num * 1000.0 / den))});
        // What the frame leaves: kept (0), cleared (1), or the canvas before it (2; the first frame's, cleared).
        const std::uint8_t dispose = &part == &parts.front() && part.dispose == 2 ? 1 : part.dispose;
        if (dispose == 1) {
            for (std::uint32_t y = 0; y < part.height; ++y)
                std::fill_n(canvas.rgba.data() + (static_cast<std::size_t>(part.y + y) * width + part.x) * 4, static_cast<std::size_t>(part.width) * 4, std::uint8_t{0});
        } else if (dispose == 2) {
            canvas = previous;
        }
    }
    return out;
}

std::expected<Animation, std::string> load_apng(const std::filesystem::path& file) {
    auto bytes = read_file(file);
    if (!bytes) return std::unexpected(bytes.error());
    return decode_apng(*bytes);
}

// ── cutting ─────────────────────────────────────────────────────────────────

namespace {

// BT.601's chroma, in 0–255 units (the same arithmetic everywhere: no libm).
std::pair<float, float> chroma(float r, float g, float b) {
    return {-0.168736f * r - 0.331264f * g + 0.5f * b, 0.5f * r - 0.418688f * g - 0.081312f * b};
}

}  // namespace

void key_out(Image& img, Key key) {
    if (img.alpha == Alpha::premultiplied) unpremultiply(img);
    const auto [kcb, kcr] = chroma(key.r, key.g, key.b);
    const float span = std::max(1.0f, key.outer - key.inner);
    // Which channel the key is strongest in: what despill takes back.
    const int strong = key.g >= key.r && key.g >= key.b ? 1 : key.b >= key.r ? 2 : 0;
    for (std::size_t i = 0; i + 3 < img.rgba.size(); i += 4) {
        const float r = img.rgba[i], g = img.rgba[i + 1], b = img.rgba[i + 2];
        const auto [cb, cr] = chroma(r, g, b);
        const float d = std::sqrt((cb - kcb) * (cb - kcb) + (cr - kcr) * (cr - kcr));
        const float a = std::clamp((d - key.inner) / span, 0.0f, 1.0f);
        img.rgba[i + 3] = static_cast<std::uint8_t>(std::lround(a * (img.rgba[i + 3] / 255.0f) * 255.0f));
        // Despill: the key's channel no stronger than the other two's larger.
        std::array<float, 3> c{r, g, b};
        const float other = strong == 1 ? std::max(r, b) : strong == 2 ? std::max(r, g) : std::max(g, b);
        if (c[static_cast<std::size_t>(strong)] > other) c[static_cast<std::size_t>(strong)] = other;
        for (std::size_t k = 0; k < 3; ++k) img.rgba[i + k] = static_cast<std::uint8_t>(std::lround(c[k]));
    }
}

std::vector<Piece> pieces(const Image& img, std::uint8_t alpha, std::int32_t gap, std::int64_t min_area, std::vector<std::int32_t>* labels) {
    const std::int32_t w = img.width, h = img.height;
    const auto n = static_cast<std::size_t>(w) * h;
    std::vector<std::uint8_t> solid(n), near(n);
    for (std::size_t i = 0; i < n; ++i) solid[i] = img.rgba[i * 4 + 3] > alpha ? 1 : 0;
    // Pixels within gap/2 of a solid one (a box dilation, rows then columns): pieces closer than `gap` touch.
    const std::int32_t r = std::max(0, gap / 2);
    std::vector<std::uint8_t> rows(n);
    for (std::int32_t y = 0; y < h; ++y) {
        std::int32_t last = -1000000;  // the latest solid pixel at or left of x
        for (std::int32_t x = 0; x < w; ++x) {
            if (solid[static_cast<std::size_t>(y) * w + x]) last = x;
            rows[static_cast<std::size_t>(y) * w + x] = x - last <= r;
        }
        last = 1000000;
        for (std::int32_t x = w - 1; x >= 0; --x) {
            if (solid[static_cast<std::size_t>(y) * w + x]) last = x;
            if (last - x <= r) rows[static_cast<std::size_t>(y) * w + x] = 1;
        }
    }
    for (std::int32_t x = 0; x < w; ++x) {
        std::int32_t last = -1000000;
        for (std::int32_t y = 0; y < h; ++y) {
            if (rows[static_cast<std::size_t>(y) * w + x]) last = y;
            near[static_cast<std::size_t>(y) * w + x] = y - last <= r;
        }
        last = 1000000;
        for (std::int32_t y = h - 1; y >= 0; --y) {
            if (rows[static_cast<std::size_t>(y) * w + x]) last = y;
            if (last - y <= r) near[static_cast<std::size_t>(y) * w + x] = 1;
        }
    }
    // Regions of the dilated mask; each piece's bounds and area from its solid pixels alone.
    std::vector<std::int32_t> label(n, -1);
    std::vector<Piece> found;
    std::vector<std::int32_t> stack;
    for (std::int32_t y = 0; y < h; ++y)
        for (std::int32_t x = 0; x < w; ++x) {
            const auto at0 = static_cast<std::size_t>(y) * w + x;
            if (!solid[at0] || label[at0] >= 0) continue;
            const auto id = static_cast<std::int32_t>(found.size());
            Piece p{x, y, 1, 1, 0};
            std::int32_t x1 = x, y1 = y;
            stack.assign(1, y * w + x);
            label[at0] = id;
            while (!stack.empty()) {
                const std::int32_t at = stack.back();
                stack.pop_back();
                const std::int32_t px = at % w, py = at / w;
                if (solid[static_cast<std::size_t>(at)]) {
                    ++p.area;
                    p.x = std::min(p.x, px), p.y = std::min(p.y, py), x1 = std::max(x1, px), y1 = std::max(y1, py);
                }
                for (const auto [dx, dy] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
                    const std::int32_t nx = px + dx, ny = py + dy;
                    if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                    auto& l = label[static_cast<std::size_t>(ny) * w + nx];
                    if (l >= 0 || !near[static_cast<std::size_t>(ny) * w + nx]) continue;
                    l = id;
                    stack.push_back(ny * w + nx);
                }
            }
            p.width = x1 - p.x + 1, p.height = y1 - p.y + 1;
            found.push_back(p);
        }
    // Each found piece keeps its id (its index before filtering and ordering) to map labels at the end.
    std::vector<std::int32_t> ids(found.size());
    std::iota(ids.begin(), ids.end(), 0);
    std::vector<std::pair<Piece, std::int32_t>> kept;
    for (std::size_t i = 0; i < found.size(); ++i)
        if (found[i].area >= min_area) kept.emplace_back(found[i], static_cast<std::int32_t>(i));
    found.clear();
    for (const auto& [p, id] : kept) found.push_back(p);
    // Reading order: a piece belongs to the row of the first piece it overlaps vertically.
    std::ranges::sort(kept, [](const auto& a, const auto& b) { return a.first.y != b.first.y ? a.first.y < b.first.y : a.first.x < b.first.x; });
    std::vector<std::pair<Piece, std::int32_t>> ordered;
    std::vector<bool> taken(kept.size(), false);
    for (std::size_t i = 0; i < kept.size(); ++i) {
        if (taken[i]) continue;
        const Piece& head = kept[i].first;
        const std::int32_t top = head.y, bottom = head.y + head.height;
        std::vector<std::pair<Piece, std::int32_t>> row;
        for (std::size_t j = i; j < kept.size(); ++j) {
            const Piece& q = kept[j].first;
            if (!taken[j] && q.y < bottom && q.y + q.height > top && q.y < top + head.height / 2) {
                taken[j] = true;
                row.push_back(kept[j]);
            }
        }
        std::ranges::sort(row, [](const auto& a, const auto& b) { return a.first.x < b.first.x; });
        ordered.insert(ordered.end(), row.begin(), row.end());
    }
    std::vector<Piece> out;
    if (labels) {
        std::vector<std::int32_t> remap(ids.size(), -1);
        for (std::size_t k = 0; k < ordered.size(); ++k) remap[static_cast<std::size_t>(ordered[k].second)] = static_cast<std::int32_t>(k);
        labels->assign(label.size(), -1);
        for (std::size_t i = 0; i < label.size(); ++i)
            if (solid[i] && label[i] >= 0) (*labels)[i] = remap[static_cast<std::size_t>(label[i])];
    }
    for (const auto& [p, id] : ordered) out.push_back(p);
    return out;
}

Image scaled_down(const Image& in, std::int32_t width, std::int32_t height) {
    Image img = in;
    if (img.alpha == Alpha::straight) premultiply(img);  // averaged premultiplied: no fringe from clear pixels' colour
    Image out;
    out.width = std::max(1, std::min(width, img.width)), out.height = std::max(1, std::min(height, img.height));
    out.alpha = Alpha::premultiplied;
    out.rgba.assign(static_cast<std::size_t>(out.width) * out.height * 4, 0);
    const double sx = static_cast<double>(img.width) / out.width, sy = static_cast<double>(img.height) / out.height;
    for (std::int32_t y = 0; y < out.height; ++y)
        for (std::int32_t x = 0; x < out.width; ++x) {
            const double x0 = x * sx, x1 = (x + 1) * sx, y0 = y * sy, y1 = (y + 1) * sy;
            std::array<double, 4> sum{};
            double area = 0;
            for (auto yy = static_cast<std::int32_t>(y0); yy < std::min(static_cast<double>(img.height), std::ceil(y1)); ++yy)
                for (auto xx = static_cast<std::int32_t>(x0); xx < std::min(static_cast<double>(img.width), std::ceil(x1)); ++xx) {
                    const double wx = std::min<double>(xx + 1, x1) - std::max<double>(xx, x0), wy = std::min<double>(yy + 1, y1) - std::max<double>(yy, y0);
                    if (wx <= 0 || wy <= 0) continue;
                    const double wgt = wx * wy;
                    area += wgt;
                    for (std::size_t c = 0; c < 4; ++c) sum[c] += wgt * img.rgba[(static_cast<std::size_t>(yy) * img.width + xx) * 4 + c];
                }
            for (std::size_t c = 0; c < 4; ++c)
                out.rgba[(static_cast<std::size_t>(y) * out.width + x) * 4 + c] = static_cast<std::uint8_t>(std::lround(area > 0 ? sum[c] / area : 0));
        }
    if (in.alpha == Alpha::straight) unpremultiply(out);
    return out;
}

Packed pack(std::span<const Image> images, std::int32_t width, std::int32_t padding) {
    Packed out;
    out.at.resize(images.size());
    std::vector<std::size_t> order(images.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) { return images[a].height > images[b].height; });
    std::int32_t x = padding, y = padding, shelf = 0, used = 0;
    for (const std::size_t i : order) {
        const Image& img = images[i];
        if (x + img.width + padding > width && x > padding) x = padding, y += shelf + padding, shelf = 0;
        out.at[i] = {x, y, img.width, img.height, static_cast<std::int64_t>(img.width) * img.height};
        x += img.width + padding;
        shelf = std::max(shelf, img.height);
        used = std::max(used, x);
    }
    out.atlas.width = std::max(1, std::min(width, used));
    out.atlas.height = std::max(1, y + shelf + padding);
    out.atlas.alpha = images.empty() ? Alpha::straight : images[0].alpha;
    out.atlas.rgba.assign(static_cast<std::size_t>(out.atlas.width) * out.atlas.height * 4, 0);
    for (std::size_t i = 0; i < images.size(); ++i) {
        const Image& img = images[i];
        for (std::int32_t r = 0; r < img.height; ++r)
            std::memcpy(out.atlas.rgba.data() + (static_cast<std::size_t>(out.at[i].y + r) * out.atlas.width + out.at[i].x) * 4,
                        img.rgba.data() + static_cast<std::size_t>(r) * img.width * 4, static_cast<std::size_t>(img.width) * 4);
    }
    return out;
}

Image side_by_side(std::span<const Image> pictures, std::int32_t gap) {
    std::int32_t width = 0, height = 0;
    for (const Image& picture : pictures) width += picture.width, height = std::max(height, picture.height);
    width += gap * std::max<std::int32_t>(0, static_cast<std::int32_t>(pictures.size()) - 1);
    Image out;
    out.width = width, out.height = height;
    out.rgba.assign(static_cast<std::size_t>(width) * height * 4, 255);
    std::int32_t left = 0;
    for (const Image& picture : pictures) {
        const bool premultiplied = picture.alpha == Alpha::premultiplied;
        for (std::int32_t line = 0; line < picture.height; ++line)
            for (std::int32_t column = 0; column < picture.width; ++column) {
                const std::uint8_t* from = picture.rgba.data() + (static_cast<std::size_t>(line) * picture.width + column) * 4;
                std::uint8_t* to = out.rgba.data() + (static_cast<std::size_t>(line) * width + left + column) * 4;
                const int alpha = from[3];
                for (int channel = 0; channel < 3; ++channel) {
                    const int over = premultiplied ? from[channel] + 255 - alpha : from[channel] * alpha / 255 + 255 - alpha;
                    to[channel] = static_cast<std::uint8_t>(std::clamp(over, 0, 255));
                }
            }
        left += picture.width + gap;
    }
    return out;
}

Image crop(const Image& img, std::int32_t x, std::int32_t y, std::int32_t width, std::int32_t height) {
    Image out;
    x = std::clamp(x, 0, img.width), y = std::clamp(y, 0, img.height);
    width = std::clamp(width, 0, img.width - x), height = std::clamp(height, 0, img.height - y);
    out.width = width, out.height = height, out.alpha = img.alpha;
    out.rgba.resize(static_cast<std::size_t>(width) * height * 4);
    for (std::int32_t r = 0; r < height; ++r)
        std::memcpy(out.rgba.data() + static_cast<std::size_t>(r) * width * 4, img.rgba.data() + (static_cast<std::size_t>(y + r) * img.width + x) * 4,
                    static_cast<std::size_t>(width) * 4);
    return out;
}

Axis principal_axis(const Image& img, std::uint8_t alpha) {
    // The mean and the covariance of the solid pixels; the axis is the
    // covariance's larger eigenvector (closed form for 2 × 2).
    double n = 0, mx = 0, my = 0;
    for (std::int32_t y = 0; y < img.height; ++y)
        for (std::int32_t x = 0; x < img.width; ++x)
            if (img.rgba[(static_cast<std::size_t>(y) * img.width + x) * 4 + 3] > alpha) n += 1, mx += x + 0.5, my += y + 0.5;
    Axis a;
    if (n < 2) return a;
    mx /= n, my /= n;
    double sxx = 0, syy = 0, sxy = 0;
    for (std::int32_t y = 0; y < img.height; ++y)
        for (std::int32_t x = 0; x < img.width; ++x)
            if (img.rgba[(static_cast<std::size_t>(y) * img.width + x) * 4 + 3] > alpha) {
                const double dx = x + 0.5 - mx, dy = y + 0.5 - my;
                sxx += dx * dx, syy += dy * dy, sxy += dx * dy;
            }
    const double tr = sxx + syy, det = sxx * syy - sxy * sxy, l1 = tr / 2 + std::sqrt(std::max(0.0, tr * tr / 4 - det));
    double ux = sxy != 0 ? l1 - syy : (sxx >= syy ? 1.0 : 0.0), uy = sxy != 0 ? sxy : (sxx >= syy ? 0.0 : 1.0);
    const double len = std::sqrt(ux * ux + uy * uy);
    ux /= len, uy /= len;
    std::vector<double> along, across;
    along.reserve(static_cast<std::size_t>(n));
    across.reserve(static_cast<std::size_t>(n));
    for (std::int32_t y = 0; y < img.height; ++y)
        for (std::int32_t x = 0; x < img.width; ++x)
            if (img.rgba[(static_cast<std::size_t>(y) * img.width + x) * 4 + 3] > alpha) {
                const double dx = x + 0.5 - mx, dy = y + 0.5 - my;
                along.push_back(dx * ux + dy * uy);
                across.push_back(std::abs(-dx * uy + dy * ux));
            }
    auto at = [](std::vector<double>& v, double q) {
        const auto k = static_cast<std::size_t>(q * static_cast<double>(v.size() - 1));
        std::ranges::nth_element(v, v.begin() + static_cast<std::ptrdiff_t>(k));
        return v[k];
    };
    const double lo = at(along, 0.03), hi = at(along, 0.97);
    a.from_x = mx + ux * lo, a.from_y = my + uy * lo, a.to_x = mx + ux * hi, a.to_y = my + uy * hi;
    a.half_width = at(across, 0.9);
    return a;
}

double Apart::decibels() const noexcept { return 10.0 * std::log10(ratio); }
std::optional<Apart> apart(const View& candidate, const View& golden) {
    if (!candidate.rgba || !golden.rgba || candidate.width <= 0 || candidate.height <= 0 || candidate.width != golden.width || candidate.height != golden.height) return std::nullopt;
    Apart all;
    double squares = 0;
    for (int y = 0; y < candidate.height; ++y) {
        const std::uint8_t* ours = candidate.rgba + static_cast<std::size_t>(y) * static_cast<std::size_t>(candidate.stride);
        const std::uint8_t* theirs = golden.rgba + static_cast<std::size_t>(y) * static_cast<std::size_t>(golden.stride);
        for (int x = 0; x < candidate.width; ++x, ours += 4, theirs += 4) {
            if (ours[3] == 0) continue;
            const double cover = ours[3] / 255.0, their_cover = theirs[3] / 255.0;
            std::array<double, 3> off{};
            for (std::size_t channel = 0; channel < 3; ++channel) off[channel] = (255.0 + (ours[channel] - 255.0) * cover) - (255.0 + (theirs[channel] - 255.0) * their_cover);
            const double luma = off[0] * 0.29889531 + off[1] * 0.58662247 + off[2] * 0.11448223, in_phase = off[0] * 0.59597799 - off[1] * 0.27417610 - off[2] * 0.32180189,
                         quadrature = off[0] * 0.21147017 - off[1] * 0.52261711 + off[2] * 0.31114694;
            const double distance = 0.5053 * luma * luma + 0.299 * in_phase * in_phase + 0.1957 * quadrature * quadrature;
            squares += distance * distance, ++all.compared;
        }
    }
    if (all.compared == 0) return std::nullopt;
    all.ratio = std::sqrt(squares / static_cast<double>(all.compared)) / 35215.0;
    return all;
}

}  // namespace mlibs::image

