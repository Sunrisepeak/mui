import std;
import mlibs.image;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
namespace image = mlibs::image;

namespace {

std::uint32_t be32(std::span<const std::uint8_t> b, std::size_t at) {
    return (std::uint32_t{b[at]} << 24) | (std::uint32_t{b[at + 1]} << 16) | (std::uint32_t{b[at + 2]} << 8) | b[at + 3];
}

// A PNG chunk written by hand: its length, type, data and CRC.
void put_chunk(std::vector<std::uint8_t>& png, std::string_view type, std::span<const std::uint8_t> body, std::optional<std::uint32_t> sequence = {}) {
    std::vector<std::uint8_t> typed(type.begin(), type.end());
    if (sequence)
        for (int shift = 24; shift >= 0; shift -= 8) typed.push_back(static_cast<std::uint8_t>(*sequence >> shift));
    typed.insert(typed.end(), body.begin(), body.end());
    for (int shift = 24; shift >= 0; shift -= 8) png.push_back(static_cast<std::uint8_t>((typed.size() - 4) >> shift));
    png.insert(png.end(), typed.begin(), typed.end());
    std::uint32_t crc = 0xffffffffu;
    for (const std::uint8_t byte : typed) {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit) crc = (crc & 1) ? 0xedb88320u ^ (crc >> 1) : crc >> 1;
    }
    crc ^= 0xffffffffu;
    for (int shift = 24; shift >= 0; shift -= 8) png.push_back(static_cast<std::uint8_t>(crc >> shift));
}

// A picture's image data as a PNG of it holds it (its IDAT chunks joined: one zlib stream).
std::vector<std::uint8_t> image_data(const image::Image& picture) {
    const auto png = image::encode_png(image::view(picture));
    expect(fatal(png.has_value()));
    std::vector<std::uint8_t> data;
    for (std::size_t at = 8; at + 12 <= png->size();) {
        const std::uint32_t length = be32(*png, at);
        if (std::string_view(reinterpret_cast<const char*>(png->data() + at + 4), 4) == "IDAT") data.insert(data.end(), png->begin() + static_cast<std::ptrdiff_t>(at + 8), png->begin() + static_cast<std::ptrdiff_t>(at + 8 + length));
        at += 12 + length;
    }
    return data;
}

image::Image pixels(int width, std::initializer_list<std::array<std::uint8_t, 4>> colours) {
    image::Image picture{.width = width, .height = 1};
    for (const auto& colour : colours) picture.rgba.insert(picture.rgba.end(), colour.begin(), colour.end());
    return picture;
}

// FNV-1a over the pixels: a pin that names a whole picture.
std::uint64_t fnv(std::span<const std::uint8_t> b) { return mlibs::hash::Fnv1a().bytes(b).value(); }

// A picture like art or a photograph: smooth colour with a little grain
// (what lossy coding is for), alpha rising left to right, and a clear band
// on the left whose colours must survive (exact).
image::Image test_picture(int w, int h) {
    image::Image img;
    img.width = w, img.height = h;
    img.rgba.resize(static_cast<std::size_t>(w) * h * 4);
    std::uint32_t grain = 12345;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            auto px = img.rgba.begin() + (static_cast<std::ptrdiff_t>(y) * w + x) * 4;
            const std::array<int, 3> c{x * 255 / (w - 1), y * 255 / (h - 1), 255 - (x + y) * 255 / (w + h - 2)};
            for (std::size_t k = 0; k < 3; ++k) {
                grain = grain * 1664525u + 1013904223u;
                px[static_cast<std::ptrdiff_t>(k)] = static_cast<std::uint8_t>(std::clamp(c[k] + static_cast<int>(grain >> 29) - 4, 0, 255));
            }
            px[3] = x < w / 8 ? 0 : static_cast<std::uint8_t>(std::min(255, 64 + x * 255 / w));
        }
    return img;
}

// The frames of a moving box over a still background (frames 3 and 4 the
// same): what encode_apng's test draws, here for animated WebP too.
std::vector<image::Image> moving_box(int w = 64, int h = 40) {
    std::vector<image::Image> frames;
    for (int f = 0; f < 6; ++f) {
        image::Image img;
        img.width = w, img.height = h;
        img.rgba.assign(static_cast<std::size_t>(w) * h * 4, 0);
        for (std::size_t i = 0; i < img.rgba.size(); i += 4) img.rgba[i] = 30, img.rgba[i + 1] = 40, img.rgba[i + 2] = 60, img.rgba[i + 3] = 255;
        const int x = 4 + 8 * std::min(f, 3) + (f >= 5 ? 8 : 0);
        for (int y = 10; y < 22; ++y)
            for (int k = x; k < x + 12; ++k) {
                auto px = img.rgba.begin() + (static_cast<std::ptrdiff_t>(y) * w + k) * 4;
                px[0] = 240, px[1] = 200, px[2] = 80;
            }
        frames.push_back(std::move(img));
    }
    return frames;
}

// A README-like loop: a soft shaded panel (a gradient with a little grain, as
// the renderer's antialiased UI and art are) and an antialiased disc moving
// over it, a caption bar that blinks.
std::vector<image::Image> readme_loop(int w, int h, int count) {
    std::vector<image::Image> frames;
    for (int f = 0; f < count; ++f) {
        image::Image img = test_picture(w, h);
        for (std::size_t i = 3; i < img.rgba.size(); i += 4) img.rgba[i] = 255;
        const double cx = 30 + (w - 60) * f / double(count - 1), cy = h / 2.0 + 30 * std::sin(f * 0.4), r = 22;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const double d = std::sqrt((x + 0.5 - cx) * (x + 0.5 - cx) + (y + 0.5 - cy) * (y + 0.5 - cy));
                const double a = std::clamp(r - d + 0.5, 0.0, 1.0);
                auto px = img.rgba.begin() + (static_cast<std::ptrdiff_t>(y) * w + x) * 4;
                const std::array<double, 3> disc{250, 120, 40};
                for (std::size_t c = 0; c < 3; ++c) px[static_cast<std::ptrdiff_t>(c)] = static_cast<std::uint8_t>(std::lround(px[static_cast<std::ptrdiff_t>(c)] * (1 - a) + disc[c] * a));
                if (y >= h - 16 && (f / 4) % 2 == 0 && x >= 8 && x < w / 2) px[0] = px[1] = px[2] = 245;
            }
        frames.push_back(std::move(img));
    }
    return frames;
}

std::vector<image::View> views_of(const std::vector<image::Image>& frames) {
    std::vector<image::View> v;
    for (const auto& f : frames) v.push_back(image::view(f));
    return v;
}

}  // namespace

UTest cases{"image", [] {

    "a piece's long axis: a slanted bar's ends and its half thickness"_test = [] {
        mlibs::image::Image img{.width = 100, .height = 100, .alpha = mlibs::image::Alpha::straight, .rgba = std::vector<std::uint8_t>(100 * 100 * 4, 0)};
        // A bar 60 long and 10 thick, from (20, 20) toward (62, 62) (45°).
        for (int y = 0; y < 100; ++y)
            for (int x = 0; x < 100; ++x) {
                const double u = ((x + 0.5 - 20) + (y + 0.5 - 20)) / std::sqrt(2.0), v = std::abs((x + 0.5 - 20) - (y + 0.5 - 20)) / std::sqrt(2.0);
                if (u >= 0 && u <= 60 && v <= 5) img.rgba[(static_cast<std::size_t>(y) * 100 + x) * 4 + 3] = 255;
            }
        const auto a = mlibs::image::principal_axis(img);
        const bool forward = a.from_x < a.to_x;
        const double fx = forward ? a.from_x : a.to_x, fy = forward ? a.from_y : a.to_y, tx = forward ? a.to_x : a.from_x, ty = forward ? a.to_y : a.from_y;
        expect(std::hypot(fx - 21.3, fy - 21.3) < 3 && std::hypot(tx - 60.7, ty - 60.7) < 3) << std::format("ends ({:.1f}, {:.1f}) and ({:.1f}, {:.1f})", fx, fy, tx, ty);
        expect(a.half_width > 3.5 && a.half_width < 5.5) << std::format("half width {:.1f}", a.half_width);
    };

    "PNG round trip keeps every pixel"_test = [] {
        image::Image img;
        img.width = 37;
        img.height = 19;
        img.rgba.resize(37 * 19 * 4);
        for (std::size_t i = 0; i < img.rgba.size(); ++i) img.rgba[i] = static_cast<std::uint8_t>((i * 131) ^ (i >> 3));
        auto png = image::encode_png(image::view(img));
        expect(png.has_value());
        expect(png->size() > 8 && (*png)[1] == 'P' && (*png)[2] == 'N' && (*png)[3] == 'G');
        auto back = image::decode_png(*png);
        expect(back.has_value());
        expect(back->width == 37 && back->height == 19);
        expect(back->rgba == img.rgba);
    };

    "a PNG written fast: the same pixels, noise and flat colour, and smaller than they are"_test = [] {
        constexpr int across = 240, down = 135;
        std::vector<std::uint8_t> rgba(static_cast<std::size_t>(across) * down * 4);
        std::uint32_t seed = 9;
        for (int y = 0; y < down; ++y)
            for (int x = 0; x < across; ++x) {
                seed = seed * 1664525u + 1013904223u;
                const std::size_t at = (static_cast<std::size_t>(y) * across + static_cast<std::size_t>(x)) * 4;
                const auto grain = static_cast<int>(seed >> 30);
                for (std::size_t part = 0; part < 3; ++part) rgba[at + part] = static_cast<std::uint8_t>(x < across / 2 ? 40 * (part + 1) : x / 2 + y / 2 + grain);
                rgba[at + 3] = 255;
            }
        const mlibs::image::View shown{rgba.data(), across, down, across * 4, mlibs::image::Alpha::straight};
        const auto small = mlibs::image::encode_png(shown), fast = mlibs::image::encode_png(shown, {.fast = true});
        expect(fatal(small.has_value() && fast.has_value()));
        const auto back = mlibs::image::decode_png(*fast);
        expect(back.has_value() && back->rgba == rgba);
        std::println("{} bytes of pixels: {} written small, {} written fast", rgba.size(), small->size(), fast->size());
        expect(lt(fast->size(), rgba.size() / 2));
    };

    "premultiplied pixels are written straight"_test = [] {
        image::Image img;
        img.width = 1;
        img.height = 1;
        img.alpha = image::Alpha::premultiplied;
        img.rgba = {64, 0, 0, 128};  // 50% of #800000 premultiplied
        auto back = image::decode_png(*image::encode_png(image::view(img)));
        expect(back->rgba == std::vector<std::uint8_t>{128, 0, 0, 128});
        image::premultiply(*back);
        expect(back->rgba == std::vector<std::uint8_t>{64, 0, 0, 128});
    };

    "an animated PNG: frames as the rectangles that changed, still frames merged, played back to the same pixels"_test = [] {
        // A square moving across a still background, standing for two frames in the middle.
        std::vector<image::Image> frames;
        for (int f = 0; f < 6; ++f) {
            image::Image img;
            img.width = 64;
            img.height = 40;
            img.rgba.assign(64 * 40 * 4, 0);
            for (std::size_t i = 0; i < img.rgba.size(); i += 4) img.rgba[i] = 30, img.rgba[i + 1] = 40, img.rgba[i + 2] = 60, img.rgba[i + 3] = 255;
            const int x = 4 + 8 * std::min(f, 3) + (f >= 5 ? 8 : 0);  // frames 3 and 4 the same
            for (int y = 10; y < 22; ++y)
                for (int k = x; k < x + 12; ++k) {
                    auto px = img.rgba.begin() + (y * 64 + k) * 4;
                    px[0] = 240, px[1] = 200, px[2] = 80;
                }
            frames.push_back(std::move(img));
        }
        std::vector<image::View> views;
        for (const auto& f : frames) views.push_back(image::view(f));
        auto apng = image::encode_apng(views, {.delay_num = 1, .delay_den = 10});
        expect(apng.has_value()) << (apng ? "" : apng.error());
        if (!apng) return;
        // To a viewer without APNG it is the first frame.
        auto still = image::decode_png(*apng);
        expect(still.has_value() && still->rgba == frames[0].rgba) << "the first frame";
        const auto shown = image::decode_apng(*apng);
        expect(fatal(shown.has_value())) << (shown ? "" : shown.error());
        expect(eq(shown->frames.size(), std::size_t{5}));  // frames 3 and 4 are one, shown twice as long
        const std::array<std::size_t, 5> which{0, 1, 2, 3, 5};
        const std::array<std::uint32_t, 5> lasts{100, 100, 100, 200, 100};
        for (std::size_t k = 0; k < shown->frames.size() && k < 5; ++k) {
            expect(shown->frames[k].image.rgba == frames[which[k]].rgba) << std::format("frame {}", k);
            expect(eq(shown->frames[k].delay_ms, lasts[k]));
        }
        auto one = image::encode_apng(std::span(views).first(1));
        expect(one.has_value() && image::decode_apng(*one).value_or(image::Animation{}).frames.size() == 1) << "one frame";
        image::Image other;
        other.width = 8, other.height = 8, other.rgba.assign(8 * 8 * 4, 0);
        const std::array<image::View, 2> mixed{views[0], image::view(other)};
        expect(!image::encode_apng(mixed).has_value()) << "every frame the size of the first";
    };

    "an animated PNG read as a viewer shows it: a frame laid over what is there, the canvas before it put back, its rectangle cleared"_test = [] {
        // Two pixels: red and green; then blue at half alpha over the green, gone after it; then white over the red,
        // which clears to nothing after it — written by hand, as another encoder may.
        std::vector<std::uint8_t> png{0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
        put_chunk(png, "IHDR", std::array<std::uint8_t, 13>{0, 0, 0, 2, 0, 0, 0, 1, 8, 6, 0, 0, 0});
        put_chunk(png, "acTL", std::array<std::uint8_t, 8>{0, 0, 0, 3, 0, 0, 0, 0});
        std::uint32_t sequence = 0;
        const auto control = [&](std::uint8_t width, std::uint8_t x, std::uint8_t dispose, std::uint8_t blend) {
            put_chunk(png, "fcTL", std::array<std::uint8_t, 22>{0, 0, 0, width, 0, 0, 0, 1, 0, 0, 0, x, 0, 0, 0, 0, 0, 1, 0, 10, dispose, blend}, sequence++);
        };
        control(2, 0, 0, 0);
        put_chunk(png, "IDAT", image_data(pixels(2, {{255, 0, 0, 255}, {0, 255, 0, 255}})));
        control(1, 1, 2, 1);
        put_chunk(png, "fdAT", image_data(pixels(1, {{0, 0, 255, 128}})), sequence++);
        control(1, 0, 1, 0);
        put_chunk(png, "fdAT", image_data(pixels(1, {{255, 255, 255, 255}})), sequence++);
        put_chunk(png, "IEND", {});
        const auto shown = image::decode_apng(png);
        expect(fatal(shown.has_value())) << (shown ? "" : shown.error());
        expect(fatal(eq(shown->frames.size(), std::size_t{3})));
        expect(shown->width == 2 && shown->height == 1 && shown->loops == 0);
        const auto rgba = [&](std::size_t frame) { return shown->frames[frame].image.rgba; };
        expect(rgba(0) == std::vector<std::uint8_t>{255, 0, 0, 255, 0, 255, 0, 255}) << "the first frame";
        expect(rgba(1) == std::vector<std::uint8_t>{255, 0, 0, 255, 0, 127, 128, 255}) << "blue at half over green";
        expect(rgba(2) == std::vector<std::uint8_t>{255, 255, 255, 255, 0, 255, 0, 255}) << "the green put back, white in place of red";
        expect(eq(shown->frames[1].delay_ms, std::uint32_t{100}));
        // A still PNG is an animation of one frame; bytes that are not a PNG are refused.
        const auto still = image::encode_png(image::view(pixels(2, {{1, 2, 3, 255}, {4, 5, 6, 255}})));
        expect(fatal(still.has_value()));
        expect(image::decode_apng(*still).value_or(image::Animation{}).frames.size() == 1) << "a still PNG";
        expect(!image::decode_apng(std::array<std::uint8_t, 4>{1, 2, 3, 4}).has_value()) << "not a PNG";
    };

    "cutting art out of a green sheet: keyed out without a fringe, its pieces found, joined across small gaps, in reading order"_test = [] {
        image::Image sheet;
        sheet.width = 120, sheet.height = 80;
        sheet.rgba.resize(120 * 80 * 4);
        auto put = [&](int x, int y, std::array<std::uint8_t, 4> c) { std::copy(c.begin(), c.end(), sheet.rgba.begin() + (y * 120 + x) * 4); };
        for (int y = 0; y < 80; ++y)
            for (int x = 0; x < 120; ++x) put(x, y, {12, 250, 8, 255});  // a green screen, not quite pure
        for (int y = 10; y < 40; ++y)
            for (int x = 10; x < 40; ++x) put(x, y, {200, 30, 30, 255});  // a red piece
        for (int y = 44; y < 46; ++y)
            for (int x = 20; x < 24; ++x) put(x, y, {200, 30, 30, 255});  // its tassel, 4 px below
        for (int y = 12; y < 30; ++y)
            for (int x = 70; x < 110; ++x) put(x, y, {240, 240, 240, 255});  // a white piece
        put(5, 70, {0, 0, 0, 255});  // a speck
        for (int x = 70; x < 110; ++x) put(x, 30, {120, 200, 110, 255});  // an edge half green: keyed partly, despilled
        image::key_out(sheet);
        expect(sheet.rgba[(0 * 120 + 0) * 4 + 3] == 0) << "the screen clear";
        expect(sheet.rgba[(20 * 120 + 20) * 4 + 3] == 255 && sheet.rgba[(20 * 120 + 20) * 4] == 200) << "a piece kept as it was";
        const auto edge = std::span(sheet.rgba).subspan((30 * 120 + 80) * 4, 4);
        expect(edge[1] <= std::max(edge[0], edge[2])) << std::format("despilled: {} {} {}", edge[0], edge[1], edge[2]);
        const auto found = image::pieces(sheet, 8, 6, 20);
        expect(eq(found.size(), std::size_t{2}));  // the tassel joined to its piece, the speck left out
        if (found.size() == 2) {
            expect(found[0].x == 10 && found[0].y == 10 && found[0].height == 36) << std::format("{} {} {} {}", found[0].x, found[0].y, found[0].width, found[0].height);
            expect(found[1].x == 70) << "then the white one, right of it";
            const auto part = image::crop(sheet, found[0].x, found[0].y, found[0].width, found[0].height);
            expect(part.width == 30 && part.height == 36 && part.rgba[3] == 255) << "cropped";
        }
    };

    "WebP: the first use from many threads at once (libwebp's setup made once)"_test = [] {
        const auto img = test_picture(48, 32);
        std::array<std::uint64_t, 8> got{};
        auto one = [&](std::size_t t) {
            auto bytes = image::encode_webp(image::view(img), {.lossless = t % 2 == 1});
            auto back = bytes ? image::decode_webp(*bytes) : std::unexpected(bytes.error());
            got[t] = back ? fnv(back->rgba) : 0;
        };
        if constexpr (mlibs::testing::threads) {
            std::vector<std::jthread> threads;
            for (std::size_t t = 0; t < got.size(); ++t) threads.emplace_back(one, t);
        } else {
            for (std::size_t t = 0; t < got.size(); ++t) one(t);  // the Web row starts no threads
        }
        for (std::size_t t = 2; t < got.size(); ++t) expect(got[t] == got[t % 2]) << std::format("thread {}", t);
        expect(got[0] != 0 && got[1] != 0);
    };

    "WebP lossless round trip keeps every pixel, colours under clear pixels too"_test = [] {
        image::Image img;
        img.width = 37;
        img.height = 19;
        img.rgba.resize(37 * 19 * 4);
        for (std::size_t i = 0; i < img.rgba.size(); ++i) img.rgba[i] = static_cast<std::uint8_t>((i * 131) ^ (i >> 3));
        for (std::size_t i = 3; i < img.rgba.size(); i += 4 * 5) img.rgba[i] = 0;  // every fifth pixel clear, its colour kept
        auto webp = image::encode_webp(image::view(img), {.lossless = true});
        expect(webp.has_value()) << (webp ? "" : webp.error());
        if (!webp) return;
        expect(webp->size() > 12 && std::string_view(reinterpret_cast<const char*>(webp->data()), 4) == "RIFF" &&
              std::string_view(reinterpret_cast<const char*>(webp->data() + 8), 4) == "WEBP");
        auto back = image::decode_webp(*webp);
        expect(back.has_value());
        expect(back->width == 37 && back->height == 19 && back->alpha == image::Alpha::straight);
        expect(back->rgba == img.rgba);
    };

    "WebP lossy: close to the picture, smaller, its alpha exact"_test = [] {
        const auto img = test_picture(96, 64);
        auto webp = image::encode_webp(image::view(img), {.quality = 90});
        expect(webp.has_value()) << (webp ? "" : webp.error());
        if (!webp) return;
        expect(webp->size() < image::encode_webp(image::view(img), {.lossless = true})->size()) << "smaller than lossless";
        auto back = image::decode_webp(*webp);
        expect(back.has_value() && back->width == 96 && back->height == 64);
        if (!back) return;
        double sum = 0;
        int worst = 0, alpha_off = 0;
        for (std::size_t i = 0; i < img.rgba.size(); i += 4) {
            if (back->rgba[i + 3] != img.rgba[i + 3]) ++alpha_off;
            for (std::size_t c = 0; c < 3; ++c) {
                const int d = std::abs(int{back->rgba[i + c]} - int{img.rgba[i + c]});
                sum += d, worst = std::max(worst, d);
            }
        }
        const double mean = sum / (96.0 * 64 * 3);
        expect(mean < 3.0) << std::format("mean difference {:.2f}", mean);
        expect(worst <= 24) << std::format("worst difference {}", worst);
        expect(eq(alpha_off, 0));  // alpha is coded losslessly beside lossy colour
    };

    "WebP is deterministic: a file's pixels and an encoding's, pinned"_test = [] {
        // A 16 × 16 lossy WebP with alpha, as this libwebp writes test_picture(16, 16) at quality 75.
        static constexpr std::array<std::uint8_t, 152> file{
            0x52, 0x49, 0x46, 0x46, 0x90, 0x00, 0x00, 0x00, 0x57, 0x45, 0x42, 0x50, 0x56, 0x50, 0x38, 0x58,
            0x0a, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x0f, 0x00, 0x00, 0x0f, 0x00, 0x00, 0x41, 0x4c,
            0x50, 0x48, 0x22, 0x00, 0x00, 0x00, 0x01, 0x5f, 0x20, 0x10, 0x20, 0x24, 0x38, 0xf4, 0x3f, 0xa2,
            0x21, 0x22, 0x92, 0x1c, 0x10, 0x09, 0x40, 0xb8, 0x62, 0x8b, 0x2d, 0xb6, 0xd8, 0x62, 0x83, 0x8d,
            0x7a, 0x44, 0xff, 0x03, 0x94, 0xd3, 0xed, 0x17, 0x56, 0x50, 0x38, 0x20, 0x48, 0x00, 0x00, 0x00,
            0xb0, 0x02, 0x00, 0x9d, 0x01, 0x2a, 0x10, 0x00, 0x10, 0x00, 0x02, 0x00, 0x34, 0x25, 0xb0, 0x02,
            0x74, 0x73, 0x01, 0x78, 0x03, 0x6c, 0x03, 0xf4, 0x00, 0x0d, 0x07, 0x18, 0x7c, 0xd8, 0x00, 0xfe,
            0xfa, 0x93, 0x32, 0x41, 0x31, 0xb7, 0x44, 0x26, 0x8a, 0xb1, 0xf6, 0x88, 0x18, 0x93, 0xfd, 0x7f,
            0xf5, 0x11, 0x3d, 0x80, 0x10, 0x4c, 0x48, 0x2f, 0xb0, 0xce, 0x86, 0x9d, 0x33, 0xff, 0xe8, 0x76,
            0xfd, 0xff, 0xfa, 0x3c, 0x3d, 0x0a, 0x78, 0x00,
        };
        auto from_file = image::decode_webp(file);
        expect(from_file.has_value() && from_file->width == 16 && from_file->height == 16);
        if (from_file) expect(eq(fnv(from_file->rgba), 0x28d81b35ae3737a6ull));
        const auto img = test_picture(16, 16);
        auto bytes = image::encode_webp(image::view(img), {.quality = 75});
        expect(bytes.has_value() && std::ranges::equal(*bytes, file)) << "the encoder writes the same bytes";
        const auto big = test_picture(96, 64);
        auto lossy = image::decode_webp(*image::encode_webp(image::view(big), {.quality = 80, .method = 6}));
        expect(lossy.has_value());
        if (lossy) expect(eq(fnv(lossy->rgba), 0xbdf44cf8f79c0179ull));
    };

    "WebP: premultiplied pixels are written straight"_test = [] {
        image::Image img;
        img.width = 1;
        img.height = 1;
        img.alpha = image::Alpha::premultiplied;
        img.rgba = {64, 0, 0, 128};  // 50% of #800000 premultiplied
        auto back = image::decode_webp(*image::encode_webp(image::view(img), {.lossless = true}));
        expect(back.has_value() && back->rgba == std::vector<std::uint8_t>{128, 0, 0, 128});
    };

    "JPEG: close to the picture, clear pixels shown over what is behind, every pixel opaque; odd sizes; progressive"_test = [] {
        const auto img = test_picture(96, 64);
        auto jpeg = image::encode_jpeg(image::view(img), {.quality = 92, .full_colour = true});
        expect(jpeg.has_value()) << (jpeg ? "" : jpeg.error());
        if (!jpeg) return;
        expect(jpeg->size() > 3 && (*jpeg)[0] == 0xff && (*jpeg)[1] == 0xd8 && (*jpeg)[2] == 0xff);
        auto back = image::decode_jpeg(*jpeg);
        expect(back.has_value() && back->width == 96 && back->height == 64 && back->alpha == image::Alpha::straight) << (back ? "" : back.error());
        if (!back) return;
        // What was written: each pixel over white.
        long long off = 0;
        int worst = 0;
        bool opaque = true;
        for (std::size_t pixel = 0; pixel < img.rgba.size(); pixel += 4) {
            const int cover = img.rgba[pixel + 3];
            for (std::size_t part = 0; part < 3; ++part) {
                const int shown = (img.rgba[pixel + part] * cover + 255 * (255 - cover) + 127) / 255;
                const int apart = std::abs(shown - int(back->rgba[pixel + part]));
                off += apart, worst = std::max(worst, apart);
            }
            opaque = opaque && back->rgba[pixel + 3] == 255;
        }
        expect(opaque) << "a JPEG has no alpha";
        const double mean = static_cast<double>(off) / static_cast<double>(img.rgba.size() / 4 * 3);
        expect(mean < 2.0 && worst < 48) << std::format("mean {} worst {}", mean, worst);
        // Over another colour.
        const auto clear = test_picture(8, 8);
        image::Image nothing = clear;
        for (std::size_t pixel = 0; pixel < nothing.rgba.size(); pixel += 4) nothing.rgba[pixel + 3] = 0;
        auto over = image::decode_jpeg(*image::encode_jpeg(image::view(nothing), {.quality = 100, .full_colour = true, .behind = {20, 40, 200}}));
        expect(over && std::abs(int(over->rgba[0]) - 20) <= 2 && std::abs(int(over->rgba[1]) - 40) <= 2 && std::abs(int(over->rgba[2]) - 200) <= 2);
        // Sizes that are no multiple of a block, colour at every second pixel; and coarse-to-fine.
        for (const auto [width, height] : {std::pair{17, 13}, std::pair{2, 2}, std::pair{33, 7}}) {
            const auto odd = test_picture(width, height);
            for (const bool progressive : {false, true}) {
                auto written = image::encode_jpeg(image::view(odd), {.quality = 85, .progressive = progressive});
                auto read = written ? image::decode_jpeg(*written) : std::unexpected(written.error());
                expect(read.has_value() && read->width == width && read->height == height) << std::format("{} x {}{}", width, height, progressive ? ", progressive" : "");
            }
        }
        const auto big = test_picture(96, 64);
        expect(image::encode_jpeg(image::view(big), {.quality = 85, .progressive = true})->size() != image::encode_jpeg(image::view(big), {.quality = 85})->size()) << "another file";
    };

    "JPEG is deterministic: an encoding's bytes and its pixels, pinned"_test = [] {
        const auto img = test_picture(96, 64);
        auto jpeg = image::encode_jpeg(image::view(img), {.quality = 80});
        expect(fatal(jpeg.has_value()));
        expect(eq(fnv(*jpeg), 2330307852921621439ull)) << "the encoder writes the same bytes";
        auto back = image::decode_jpeg(*jpeg);
        expect(fatal(back.has_value()));
        expect(eq(fnv(back->rgba), 1682754195325076408ull)) << "and the decoder the same pixels";
        auto full = image::decode_jpeg(*image::encode_jpeg(image::view(img), {.quality = 95, .full_colour = true, .progressive = true}));
        expect(fatal(full.has_value()));
        expect(eq(fnv(full->rgba), 16399885890136014228ull));
    };

    "JPEG: bad input is an error, not a crash"_test = [] {
        const std::vector<std::uint8_t> junk{0xff, 0xd8, 0xff, 1, 2, 3, 4, 5};
        auto bad = image::decode_jpeg(junk);
        expect(!bad.has_value() && bad.error().starts_with("jpeg:")) << (bad ? "" : bad.error());
        expect(!image::decode_jpeg({}).has_value()) << "nothing";
        const auto img = test_picture(40, 24);
        for (const bool progressive : {false, true}) {
            const auto good = *image::encode_jpeg(image::view(img), {.progressive = progressive});
            for (const std::size_t keep : {std::size_t{2}, std::size_t{20}, good.size() / 3, good.size() / 2, good.size() - 3})
                expect(!image::decode_jpeg(std::span(good).first(keep)).has_value()) << std::format("cut to {} of {}", keep, good.size());
            auto scrambled = good;
            for (std::size_t at = good.size() / 2; at < scrambled.size(); at += 7) scrambled[at] ^= 0x5a;
            (void)image::decode_jpeg(scrambled);  // an error or some pixels; only not a crash
        }
        expect(!image::encode_jpeg(image::View{}).has_value()) << "an empty image";
        expect(!image::encode_jpeg(image::view(img), {.quality = 0}).has_value() && !image::encode_jpeg(image::view(img), {.quality = 101}).has_value()) << "a quality that is none";
    };

    "WebP: bad input is an error, not a crash"_test = [] {
        std::array<std::uint8_t, 4> junk{1, 2, 3, 4};
        auto bad = image::decode_webp(junk);
        expect(!bad.has_value() && bad.error().starts_with("webp:"));
        expect(!image::decode_webp({}).has_value()) << "nothing";
        const auto img = test_picture(32, 32);
        for (const bool lossless : {false, true}) {
            auto good = *image::encode_webp(image::view(img), {.lossless = lossless});
            for (const std::size_t keep : {std::size_t{12}, std::size_t{30}, good.size() / 2, good.size() - 1})
                expect(!image::decode_webp(std::span(good).first(keep)).has_value()) << std::format("cut to {} of {}", keep, good.size());
            auto scrambled = good;
            for (std::size_t i = 20; i < scrambled.size(); i += 3) scrambled[i] ^= 0x5a;
            (void)image::decode_webp(scrambled);  // an error or some pixels; only not a crash
        }
        expect(!image::encode_webp(image::View{}).has_value()) << "an empty image";
        image::Image huge;
        huge.width = 20000, huge.height = 1, huge.rgba.assign(20000 * 4, 255);
        auto too_wide = image::encode_webp(image::view(huge));
        expect(!too_wide.has_value() && too_wide.error().starts_with("webp:")) << (too_wide ? "" : too_wide.error());
    };

    "an animated WebP: shaped like an APNG, played back with its frames, delays, size and loops (a still frame merged)"_test = [] {
        const auto frames = moving_box();
        const auto views = views_of(frames);
        auto webp = image::encode_animated_webp(views, {.delay_num = 1, .delay_den = 10, .loops = 3, .lossless = true});
        expect(webp.has_value()) << (webp ? "" : webp.error());
        if (!webp) return;
        expect(webp->size() > 12 && std::string_view(reinterpret_cast<const char*>(webp->data() + 8), 4) == "WEBP");
        auto back = image::decode_animated_webp(*webp);
        expect(back.has_value()) << (back ? "" : back.error());
        if (!back) return;
        expect(back->width == 64 && back->height == 40) << std::format("{} × {}", back->width, back->height);
        expect(eq(back->loops, std::uint32_t{3}));
        expect(eq(back->frames.size(), std::size_t{5}));  // frames 3 and 4 are one, shown twice as long
        const std::array<std::size_t, 5> which{0, 1, 2, 3, 5};
        const std::array<std::uint32_t, 5> lasts{100, 100, 100, 200, 100};
        for (std::size_t k = 0; k < back->frames.size() && k < 5; ++k) {
            expect(back->frames[k].image.rgba == frames[which[k]].rgba) << std::format("frame {} exact", k);
            expect(eq(back->frames[k].delay_ms, lasts[k]));
        }
        // A delay that is not whole milliseconds: the starts rounded, never drifting (1/12 s: 83, 84, 83, ...).
        auto twelfth = image::decode_animated_webp(*image::encode_animated_webp(std::span(views).first(4), {.lossless = true}));
        expect(twelfth.has_value() && twelfth->frames.size() == 4);
        if (twelfth && twelfth->frames.size() == 4) {
            std::uint32_t total = 0;
            for (const auto& f : twelfth->frames) total += f.delay_ms, expect(f.delay_ms == 83 || f.delay_ms == 84) << std::format("{} ms", f.delay_ms);
            expect(eq(total, std::uint32_t{333}));  // 4/12 s
            expect(eq(twelfth->loops, std::uint32_t{0}));
        }
        auto one = image::decode_animated_webp(*image::encode_animated_webp(std::span(views).first(1)));
        expect(one.has_value() && one->frames.size() == 1) << "one frame";
        // A still WebP reads as an animation of one frame; an animated one is not a still.
        auto still = image::decode_animated_webp(*image::encode_webp(views[0], {.lossless = true}));
        expect(still.has_value() && still->frames.size() == 1 && still->frames[0].image.rgba == frames[0].rgba) << "a still WebP";
        auto not_still = image::decode_webp(*webp);
        expect(!not_still.has_value() && not_still.error().contains("decode_animated_webp")) << (not_still ? "" : not_still.error());
    };

    "an animated WebP lossless keeps every pixel: alpha, and colours under clear pixels"_test = [] {
        std::vector<image::Image> frames;
        for (int f = 0; f < 5; ++f) {
            image::Image img;
            img.width = 37, img.height = 19;
            img.rgba.resize(37 * 19 * 4);
            for (std::size_t i = 0; i < img.rgba.size(); ++i) img.rgba[i] = static_cast<std::uint8_t>((i * 131) ^ (i >> 3));
            for (std::size_t i = 3; i < img.rgba.size(); i += 4 * 5) img.rgba[i] = 0;  // every fifth pixel clear, its colour kept
            for (int y = 4; y < 12; ++y)  // a band that moves, part clear
                for (int x = f * 5; x < f * 5 + 9; ++x) {
                    auto px = img.rgba.begin() + (y * 37 + x) * 4;
                    px[0] = 10, px[1] = static_cast<std::uint8_t>(40 * f), px[2] = 200, px[3] = static_cast<std::uint8_t>(x % 3 == 0 ? 0 : 60 * x % 256);
                }
            frames.push_back(std::move(img));
        }
        const auto views = views_of(frames);
        auto webp = image::encode_animated_webp(views, {.lossless = true, .kmin = 2, .kmax = 3});  // key frames among them
        expect(webp.has_value()) << (webp ? "" : webp.error());
        if (!webp) return;
        auto back = image::decode_animated_webp(*webp);
        expect(back.has_value() && back->frames.size() == frames.size());
        if (!back || back->frames.size() != frames.size()) return;
        for (std::size_t k = 0; k < frames.size(); ++k) {
            expect(back->frames[k].image.alpha == image::Alpha::straight);
            int off = 0;
            for (std::size_t i = 0; i < frames[k].rgba.size(); ++i) off += back->frames[k].image.rgba[i] != frames[k].rgba[i];
            expect(eq(off, 0));
        }
        // Premultiplied frames are written straight.
        image::Image pm;
        pm.width = 1, pm.height = 1, pm.alpha = image::Alpha::premultiplied, pm.rgba = {64, 0, 0, 128};
        image::Image pm2 = pm;
        pm2.rgba = {0, 64, 0, 128};
        const std::array<image::View, 2> two{image::view(pm), image::view(pm2)};
        auto straight = image::decode_animated_webp(*image::encode_animated_webp(two, {.lossless = true}));
        expect(straight.has_value() && straight->frames.size() == 2 && straight->frames[0].image.rgba == std::vector<std::uint8_t>{128, 0, 0, 128} &&
              straight->frames[1].image.rgba == std::vector<std::uint8_t>{0, 128, 0, 128});
    };

    "an animated WebP lossy: every frame close to its picture, its alpha exact"_test = [] {
        std::vector<image::Image> frames;
        for (int f = 0; f < 6; ++f) {
            image::Image img = test_picture(96, 64);  // alpha rising, a clear band
            for (int y = 20; y < 40; ++y)
                for (int x = 10 + f * 12; x < 30 + f * 12; ++x) {
                    auto px = img.rgba.begin() + (y * 96 + x) * 4;
                    px[0] = 250, px[1] = 250, px[2] = 250, px[3] = 255;
                }
            frames.push_back(std::move(img));
        }
        const auto views = views_of(frames);
        auto webp = image::encode_animated_webp(views, {.quality = 90});
        expect(webp.has_value()) << (webp ? "" : webp.error());
        if (!webp) return;
        expect(webp->size() < image::encode_animated_webp(views, {.lossless = true})->size()) << "smaller than lossless";
        auto back = image::decode_animated_webp(*webp);
        expect(back.has_value() && back->frames.size() == frames.size());
        if (!back || back->frames.size() != frames.size()) return;
        for (std::size_t k = 0; k < frames.size(); ++k) {
            const auto& got = back->frames[k].image.rgba;
            const auto& want = frames[k].rgba;
            double sum = 0;
            int worst = 0, alpha_off = 0;
            std::size_t counted = 0;
            for (std::size_t i = 0; i < want.size(); i += 4) {
                if (got[i + 3] != want[i + 3]) ++alpha_off;
                if (want[i + 3] == 0) continue;  // a clear pixel's colour is not seen
                ++counted;
                for (std::size_t c = 0; c < 3; ++c) {
                    const int d = std::abs(int{got[i + c]} - int{want[i + c]});
                    sum += d, worst = std::max(worst, d);
                }
            }
            const double mean = sum / (3.0 * static_cast<double>(counted));
            expect(mean < 3.5) << std::format("frame {}: mean difference {:.2f}", k, mean);
            expect(worst <= 40) << std::format("frame {}: worst difference {}", k, worst);
            expect(eq(alpha_off, 0));
        }
    };

    "an animated WebP is deterministic: an encoding's bytes and its played-back pixels, pinned"_test = [] {
        const auto frames = moving_box(32, 24);
        const auto views = views_of(frames);
        auto lossy = image::encode_animated_webp(views, {.delay_num = 1, .delay_den = 10, .quality = 75});
        auto lossless = image::encode_animated_webp(views, {.delay_num = 1, .delay_den = 10, .lossless = true});
        expect(lossy.has_value() && lossless.has_value());
        if (!lossy || !lossless) return;
        std::println("animated webp pins: lossy {} bytes {:#018x}, lossless {} bytes {:#018x}", lossy->size(), fnv(*lossy), lossless->size(), fnv(*lossless));
        expect(eq(lossy->size(), std::size_t{578}));
        expect(eq(fnv(*lossy), 0x714e5b4e9b8c1e08ull));
        expect(eq(lossless->size(), std::size_t{424}));
        expect(eq(fnv(*lossless), 0x14e8478fd980fb93ull));
        auto back = image::decode_animated_webp(*lossy);
        expect(back.has_value());
        if (!back) return;
        std::vector<std::uint8_t> all;
        for (const auto& f : back->frames) all.insert(all.end(), f.image.rgba.begin(), f.image.rgba.end());
        std::println("animated webp pins: lossy played back {:#018x}", fnv(all));
        expect(eq(fnv(all), 0x77dadea3c94e0960ull));
        expect(image::encode_animated_webp(views, {.delay_num = 1, .delay_den = 10, .quality = 75}) == lossy) << "the same again";
    };

    "an animated WebP is much smaller than the APNG of the same loop"_test = [] {
        const auto frames = readme_loop(320, 200, 36);
        const auto views = views_of(frames);
        auto apng = image::encode_apng(views, {.delay_num = 1, .delay_den = 12});
        auto lossy = image::encode_animated_webp(views, {.delay_num = 1, .delay_den = 12});
        auto lossless = image::encode_animated_webp(views, {.delay_num = 1, .delay_den = 12, .lossless = true});
        expect(apng.has_value() && lossy.has_value() && lossless.has_value());
        if (!apng || !lossy || !lossless) return;
        std::println("320 × 200 × 36 frames: APNG {} bytes, animated WebP lossy (quality 80) {} bytes ({:.1f}×smaller), lossless {} bytes",
                     apng->size(), lossy->size(), double(apng->size()) / double(lossy->size()), lossless->size());
        const auto box = moving_box();
        auto box_apng = image::encode_apng(views_of(box));
        auto box_webp = image::encode_animated_webp(views_of(box));
        if (box_apng && box_webp) std::println("moving box 64 × 40 × 6: APNG {} bytes, animated WebP lossy {} bytes", box_apng->size(), box_webp->size());
        expect(lossy->size() * 3 < apng->size()) << "lossy WebP under a third of the APNG";
        auto back = image::decode_animated_webp(*lossy);
        expect(back.has_value() && back->frames.size() == frames.size());
    };

    "an animated WebP: bad input is an error, not a crash"_test = [] {
        const auto frames = moving_box();
        const auto views = views_of(frames);
        expect(!image::encode_animated_webp({}).has_value()) << "no frames";
        image::Image other;
        other.width = 8, other.height = 8, other.rgba.assign(8 * 8 * 4, 0);
        const std::array<image::View, 2> mixed{views[0], image::view(other)};
        expect(!image::encode_animated_webp(mixed).has_value()) << "every frame the size of the first";
        expect(!image::encode_animated_webp(views, {.delay_den = 0}).has_value()) << "a zero denominator";
        expect(!image::encode_animated_webp(views, {.delay_num = 1, .delay_den = 2000}).has_value()) << "under a millisecond";
        expect(!image::encode_animated_webp(views, {.loops = 70000}).has_value()) << "too many loops";
        const std::array<image::View, 1> empty{image::View{}};
        expect(!image::encode_animated_webp(empty).has_value()) << "an empty image";
        image::Image huge;
        huge.width = 20000, huge.height = 1, huge.rgba.assign(20000 * 4, 255);
        const std::array<image::View, 1> wide{image::view(huge)};
        auto too_wide = image::encode_animated_webp(wide);
        expect(!too_wide.has_value() && too_wide.error().starts_with("webp:")) << (too_wide ? "" : too_wide.error());
        std::array<std::uint8_t, 4> junk{1, 2, 3, 4};
        auto bad = image::decode_animated_webp(junk);
        expect(!bad.has_value() && bad.error().starts_with("webp:"));
        expect(!image::decode_animated_webp({}).has_value()) << "nothing";
        for (const bool lossless : {false, true}) {
            auto good = *image::encode_animated_webp(views, {.lossless = lossless});
            for (const std::size_t keep : {std::size_t{12}, std::size_t{30}, good.size() / 2, good.size() - 1})
                expect(!image::decode_animated_webp(std::span(good).first(keep)).has_value()) << std::format("cut to {} of {}", keep, good.size());
            auto scrambled = good;
            for (std::size_t i = 40; i < scrambled.size(); i += 3) scrambled[i] ^= 0x5a;
            (void)image::decode_animated_webp(scrambled);  // an error or some pixels; only not a crash
        }
    };

    "files and errors"_test = [] {
        auto dir = scratch_dir("image");
        image::Image img;
        img.width = 2;
        img.height = 2;
        img.rgba = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255};
        expect(image::save_png(dir / "a.png", image::view(img)).has_value());
        auto back = image::load_png(dir / "a.png");
        expect(back && back->rgba == img.rgba);
        std::array<std::uint8_t, 4> junk{1, 2, 3, 4};
        auto bad = image::decode_png(junk);
        expect(!bad.has_value() && bad.error().starts_with("png:"));
        expect(!image::load_png(dir / "missing.png").has_value());
        expect(image::save_webp(dir / "a.webp", image::view(img), {.lossless = true}).has_value());
        auto webp = image::load_webp(dir / "a.webp");
        expect(webp && webp->rgba == img.rgba);
        // Either format, told by its signature.
        auto sniffed_png = image::load(dir / "a.png");
        auto sniffed_webp = image::load(dir / "a.webp");
        expect(sniffed_png && sniffed_png->rgba == img.rgba) << "load: a PNG";
        expect(sniffed_webp && sniffed_webp->rgba == img.rgba) << "load: a WebP";
        expect(image::save_jpeg(dir / "a.jpg", image::view(img), {.quality = 100, .full_colour = true}).has_value());
        auto sniffed_jpeg = image::load(dir / "a.jpg");
        auto named_jpeg = image::load_jpeg(dir / "a.jpg");
        expect(sniffed_jpeg && named_jpeg && sniffed_jpeg->rgba == named_jpeg->rgba && sniffed_jpeg->width == img.width) << "load: a JPEG";
        auto neither = image::decode(junk);
        expect(!neither.has_value() && neither.error() == "not a PNG, WebP or JPEG image");
        expect(!image::load(dir / "missing.webp").has_value());
        const std::array<image::View, 2> two{image::view(img), image::view(*back)};
        expect(image::save_animated_webp(dir / "anim.webp", two, {.lossless = true}).has_value());
        auto anim = image::load_animated_webp(dir / "anim.webp");
        // The same frame twice is one frame, and libwebp writes a single frame as a still WebP (no delay: 0).
        expect(anim && anim->frames.size() == 1 && anim->frames[0].image.rgba == img.rgba && anim->frames[0].delay_ms == 0) << "the same frame twice: one";
        auto as_still = image::load_webp(dir / "anim.webp");
        expect(as_still && as_still->rgba == img.rgba) << "a still";
        expect(!image::load_animated_webp(dir / "missing.webp").has_value());
    };

    "a normal map: a disc reads as a dome, a fold as a crease, the same bytes everywhere"_test = [] {
        // A 48 × 48 disc of radius 20 (alpha by the pixel's centre), grey,
        // with a dark painted line down its middle.
        image::Image disc;
        disc.width = disc.height = 48;
        disc.rgba.assign(48 * 48 * 4, 0);
        for (int y = 0; y < 48; ++y)
            for (int x = 0; x < 48; ++x) {
                const int dx = 2 * x + 1 - 48, dy = 2 * y + 1 - 48;  // twice the offset from the centre
                if (dx * dx + dy * dy > 40 * 40) continue;
                std::uint8_t* p = disc.rgba.data() + (y * 48 + x) * 4;
                const std::uint8_t v = x == 24 ? 40 : 200;
                p[0] = p[1] = p[2] = v;
                p[3] = 255;
            }
        const auto at = [](const image::Image& m, int x, int y) {
            const std::uint8_t* p = m.rgba.data() + (y * m.width + x) * 4;
            return std::array<int, 4>{p[0] - 128, p[1] - 128, p[2] - 128, p[3]};
        };
        const image::Image dome = image::normal_map(disc, {.bevel = 10, .smooth = 1});
        expect(dome.width == 48 && dome.height == 48 && dome.rgba.size() == 48 * 48 * 4);
        // The middle faces out of the picture; each edge faces away from the middle; it is symmetric.
        const auto mid = at(dome, 24, 24), left = at(dome, 6, 24), right = at(dome, 41, 24), top = at(dome, 24, 6), bottom = at(dome, 24, 41);
        expect(mid[0] == 0 && mid[1] == 0 && mid[2] == 127 && mid[3] == 255) << std::format("middle {} {} {}", mid[0], mid[1], mid[2]);
        expect(left[0] < -60 && right[0] > 60 && top[1] < -60 && bottom[1] > 60) << std::format("edges {} {} {} {}", left[0], right[0], top[1], bottom[1]);
        // Symmetric exactly: mirrored, and turned a quarter (the disc's normal at (x, y) turned is the one at (47 − y, x)).
        bool mirrored = true, turned = true;
        for (int y = 0; y < 48; ++y)
            for (int x = 0; x < 48; ++x) {
                const auto n = at(dome, x, y), m = at(dome, 47 - x, y), t = at(dome, 47 - y, x);
                mirrored = mirrored && m[0] == -n[0] && m[1] == n[1] && m[2] == n[2];
                turned = turned && t[0] == -n[1] && t[1] == n[0] && t[2] == n[2];
            }
        expect(mirrored) << "mirror symmetric";
        expect(turned) << "turn symmetric";
        for (int y = 0; y < 48; ++y)
            for (int x = 0; x < 48; ++x) {
                const auto n = at(dome, x, y);
                const int len2 = n[0] * n[0] + n[1] * n[1] + n[2] * n[2];
                expect(n[2] > 0 && len2 > 124 * 124 && len2 < 130 * 130) << std::format("unit and facing out at {} {}", x, y);
            }
        // Folds: the dark line is a groove — its sides slope toward it.
        const image::Image folds = image::normal_map(disc, {.bevel = 10, .detail = 4, .smooth = 1});
        expect(at(folds, 22, 24)[0] > 10 && at(folds, 26, 24)[0] < -10) << std::format("groove {} {}", at(folds, 22, 24)[0], at(folds, 26, 24)[0]);
        expect(at(dome, 22, 24)[0] == 0 || std::abs(at(dome, 22, 24)[0]) < 4) << "without detail, no groove";
        // Premultiplied input gives the same map (luminance of the straight colour).
        image::Image pm = disc;
        image::premultiply(pm);
        expect(image::normal_map(pm, {.bevel = 10, .detail = 4, .smooth = 1}).rgba == folds.rgba);
        // A picture opaque to its border is bevelled at the border; an empty one is empty.
        image::Image card;
        card.width = 16, card.height = 8;
        card.rgba.assign(16 * 8 * 4, 255);
        const image::Image card_n = image::normal_map(card, {.bevel = 3, .smooth = 0});
        expect(at(card_n, 0, 4)[0] < -40 && at(card_n, 15, 4)[0] > 40 && at(card_n, 8, 4)[0] == 0);
        expect(image::normal_map(image::Image{}).empty());
        std::println("normal map pins: dome {:#018x}, folds {:#018x}", fnv(dome.rgba), fnv(folds.rgba));
        expect(eq(fnv(dome.rgba), 0x0019b8211cd1a2a5ull));
        expect(eq(fnv(folds.rgba), 0xa9643c1106092cbbull));
    };

    "a Radiance picture of light: read and written, light far over a display's white kept, the same bytes everywhere"_test = [] {
        // A sky: dim blue, a sun of 40,000 in one corner, a black edge, runs and rows that do not repeat.
        image::Light sky{.width = 64, .height = 24};
        sky.rgb.resize(64 * 24 * 3);
        for (int y = 0; y < 24; ++y)
            for (int x = 0; x < 64; ++x) {
                float* const pixel = sky.rgb.data() + (static_cast<std::size_t>(y) * 64 + static_cast<std::size_t>(x)) * 3;
                const float up = 1.0f - static_cast<float>(y) / 24.0f;
                pixel[0] = 0.05f + 0.1f * up, pixel[1] = 0.1f + 0.25f * up, pixel[2] = 0.3f + 0.6f * up + (x % 7 == 0 ? 0.013f * static_cast<float>(x) : 0.0f);
                if (x >= 50 && x < 53 && y < 3) pixel[0] = 40000.0f, pixel[1] = 38000.0f, pixel[2] = 30000.0f;
                if (x == 63) pixel[0] = pixel[1] = pixel[2] = 0.0f;
            }
        const std::vector<std::uint8_t> file = image::encode_hdr(sky);
        expect(fatal(image::is_hdr(file) && gt(file.size(), std::size_t{100})));
        expect(lt(file.size(), std::size_t{64} * 24 * 4)) << "runs are packed: " << file.size();
        const auto back = image::decode_hdr(file);
        expect(fatal(back.has_value())) << (back ? "" : back.error());
        expect(eq(back->width, 64) && eq(back->height, 24) && eq(back->rgb.size(), sky.rgb.size()));
        // Each number comes back just below what it was: within a 128th of the pixel's largest.
        float worst = 0;
        for (std::size_t pixel = 0; pixel < sky.rgb.size() / 3; ++pixel) {
            const float most = std::max({sky.rgb[pixel * 3], sky.rgb[pixel * 3 + 1], sky.rgb[pixel * 3 + 2]});
            for (std::size_t channel = 0; channel < 3; ++channel) {
                const float was = sky.rgb[pixel * 3 + channel], is = back->rgb[pixel * 3 + channel];
                expect(is <= was && (most == 0 ? is == 0 : was - is <= most / 128.0f)) << pixel << ' ' << was << ' ' << is;
                if (most > 0) worst = std::max(worst, (was - is) / most);
            }
        }
        expect(eq(back->at(51, 1)[0], 39936.0f) && eq(back->at(63, 5)[2], 0.0f)) << back->at(51, 1)[0];
        // What was read writes the same file again, and the file is pinned.
        expect(image::encode_hdr(*back) == file);
        std::println("radiance pins: file {:#018x} ({} bytes), light {:#018x}; worst loss {:.4f} of a pixel's largest", fnv(file), file.size(),
                     fnv(std::span(reinterpret_cast<const std::uint8_t*>(back->rgb.data()), back->rgb.size() * sizeof(float))), worst);
        expect(eq(fnv(file), 0xb2bd43392a14e281ull));
        expect(eq(fnv(std::span(reinterpret_cast<const std::uint8_t*>(back->rgb.data()), back->rgb.size() * sizeof(float))), 0x9614881222744b30ull));

        // Not packed, rows from the bottom, a narrow picture (under 8 across: never packed): two pixels, the lower first.
        const std::string_view head = "#?RADIANCE\n# made by hand\nFORMAT=32-bit_rle_rgbe\nEXPOSURE=2.0\n\n+Y 2 +X 1\n";
        std::vector<std::uint8_t> by_hand(head.begin(), head.end());
        by_hand.insert(by_hand.end(), {128, 64, 32, 129, 0, 0, 0, 0});
        const auto two = image::decode_hdr(by_hand);
        expect(fatal(two.has_value())) << (two ? "" : two.error());
        expect(eq(two->width, 1) && eq(two->height, 2));
        expect(eq(two->at(0, 1)[0], 1.0f) && eq(two->at(0, 1)[1], 0.5f) && eq(two->at(0, 1)[2], 0.25f) && eq(two->at(0, 0)[0], 0.0f)) << "the first row of the file is the bottom one";
        // Light that is no light: below 0 and not a number are none; more than the format holds is its most.
        image::Light odd{.width = 1, .height = 1, .rgb = {-3.0f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}};
        const auto held = image::decode_hdr(image::encode_hdr(odd));
        expect(fatal(held.has_value()));
        expect(eq(held->rgb[0], 0.0f) && eq(held->rgb[1], 0.0f) && eq(held->rgb[2], 0.0f)) << held->rgb[2];
        image::Light bright{.width = 1, .height = 1, .rgb = {1e38f, 1.0f, 0.0f}};
        const auto most = image::decode_hdr(image::encode_hdr(bright));
        expect(most.has_value() && gt(most->rgb[0], 1e37f) && std::isfinite(most->rgb[0]));
        expect(image::encode_hdr(image::Light{}).empty() && image::encode_hdr(image::Light{.width = 2, .height = 2, .rgb = {1, 2, 3}}).empty());

        // Refusals, each with its reason.
        const auto refused = [](std::span<const std::uint8_t> bytes, std::string_view why) {
            const auto read = image::decode_hdr(bytes);
            return !read.has_value() && read.error().contains(why);
        };
        expect(!image::is_hdr(std::vector<std::uint8_t>{0x89, 'P', 'N', 'G'}) && refused(std::vector<std::uint8_t>(64, 7), "does not begin"));
        for (const std::size_t kept : {std::size_t{12}, std::size_t{30}, std::size_t{48}, file.size() / 2, file.size() - 1})
            expect(refused(std::span(file).first(kept), "cut short")) << kept;
        const auto with_head = [](std::string_view text) { return std::vector<std::uint8_t>(text.begin(), text.end()); };
        expect(refused(with_head("#?RADIANCE\nFORMAT=32-bit_rle_xyze\n\n-Y 1 +X 1\nabcd"), "only 32-bit_rle_rgbe"));
        expect(refused(with_head("#?RADIANCE\n\n-Y 1 +X 1\nabcd"), "does not say its format"));
        expect(refused(with_head("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n+X 1 -Y 1\nabcd"), "only rows of +X"));
        expect(refused(with_head("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 0 +X 4\n"), "of no size"));
        expect(refused(with_head("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 70000 +X 70000\n"), "more than 2^28"));
        std::vector<std::uint8_t> past = with_head("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 8\n");
        past.insert(past.end(), {2, 2, 0, 8, 128 + 9, 5});
        expect(refused(past, "a run past its end"));
    };
    "how far a picture is from another, in the render-fidelity suite's measure: the same picture 0, black from white 0.933 of the most there is, and only where the candidate has anything"_test = [] {
        const auto picture = [](std::array<std::uint8_t, 4> left, std::array<std::uint8_t, 4> right) {
            mlibs::image::Image made{.width = 2, .height = 1};
            made.rgba = {left[0], left[1], left[2], left[3], right[0], right[1], right[2], right[3]};
            return made;
        };
        const mlibs::image::Image black = picture({0, 0, 0, 255}, {0, 0, 0, 255}), white = picture({255, 255, 255, 255}, {255, 255, 255, 255});
        const auto same = mlibs::image::apart(view(black), view(black)), all_the_way = mlibs::image::apart(view(black), view(white));
        expect(fatal(same.has_value() && all_the_way.has_value()));
        expect(eq(same->ratio, 0.0) && eq(same->compared, std::uint64_t{2}) && lt(std::abs(all_the_way->ratio - 0.5053 * 255.0 * 255.0 / 35215.0), 1e-6) && lt(std::abs(all_the_way->decibels() + 0.301), 1e-3)) << all_the_way->ratio;
        // A golden with nothing at a pixel is white there; a candidate with nothing there is not asked.
        const auto over_white = mlibs::image::apart(view(white), view(picture({0, 0, 0, 0}, {0, 0, 0, 0})));
        expect(fatal(over_white.has_value()));
        expect(eq(over_white->ratio, 0.0));
        const auto half = mlibs::image::apart(view(picture({0, 0, 0, 255}, {9, 9, 9, 0})), view(white));
        expect(fatal(half.has_value()));
        expect(eq(half->compared, std::uint64_t{1}) && lt(std::abs(half->ratio - all_the_way->ratio), 1e-9));
        // A grey ten levels off: 0.5053 × 10² and the like — (10² × (0.5053 + 0·…)) over 35,215.
        const auto near_by = mlibs::image::apart(view(picture({100, 100, 100, 255}, {100, 100, 100, 255})), view(picture({110, 110, 110, 255}, {110, 110, 110, 255})));
        expect(fatal(near_by.has_value()));
        expect(lt(std::abs(near_by->ratio - 0.5053 * 100.0 / 35215.0), 1e-6) && lt(near_by->decibels(), -28.0)) << near_by->ratio;
        // Not of one size, or nothing to ask: no answer.
        mlibs::image::Image other{.width = 1, .height = 1};
        other.rgba = {0, 0, 0, 255};
        expect(!mlibs::image::apart(view(black), view(other)).has_value() && !mlibs::image::apart(view(picture({1, 2, 3, 0}, {4, 5, 6, 0})), view(white)).has_value());
    };

    "pictures side by side on white, top-aligned, a gap apart: a transparent pixel is white, a half-covered one half"_test = [] {
        mlibs::image::Image left{.width = 2, .height = 1}, right{.width = 1, .height = 3};
        left.rgba = {10, 20, 30, 255, 0, 0, 0, 0};
        right.rgba = {0, 0, 0, 128, 0, 0, 0, 255, 0, 0, 0, 255};
        const auto strip = mlibs::image::side_by_side(std::vector{left, right}, 2);
        expect(strip.width == 5 && strip.height == 3);
        expect(strip.rgba[0] == 10 && strip.rgba[2] == 30 && strip.rgba[4] == 255) << "the first pixel, then a transparent one: white";
        expect(strip.rgba[4 * 4] == 127) << "black half over white";
        expect(strip.rgba[(2 * 5) * 4] == 255 && strip.rgba[(2 * 5 + 4) * 4] == 0) << "below the shorter picture white; the taller one's own";
    };

    "a picture reduced: halved by 2 × 2 means weighted by alpha until within, an odd edge alone, a small one as it is"_test = [] {
        // 5 × 3: column pairs (0, 1), (2, 3) and the last column alone; row pairs (0, 1) and the last row alone.
        image::Image picture{.width = 5, .height = 3, .alpha = image::Alpha::straight, .rgba = std::vector<std::uint8_t>(5 * 3 * 4, 0)};
        const auto put = [&](int x, int y, std::array<std::uint8_t, 4> rgba) { std::ranges::copy(rgba, picture.rgba.begin() + (y * 5 + x) * 4); };
        put(0, 0, {255, 0, 0, 0});    // red, unseen
        put(1, 0, {0, 0, 255, 255});  // blue
        put(0, 1, {0, 0, 255, 255});
        put(1, 1, {0, 0, 255, 255});
        for (int y = 0; y < 3; ++y) put(4, y, {10, 20, 30, 255});
        const image::Image half = image::reduced(image::view(picture), 3);
        expect(half.width == 3 && half.height == 2);
        expect(half.rgba[0] == 0 && half.rgba[2] == 255 && half.rgba[3] == 191) << "the unseen red counts for nothing; alpha the mean";
        expect(half.rgba[2 * 4] == 10 && half.rgba[2 * 4 + 3] == 255) << "the last column alone";
        const image::Image again = image::reduced(image::view(picture), 3);
        expect(again.rgba == half.rgba) << "the same bytes";
        expect(image::reduced(image::view(picture), 8).rgba == picture.rgba) << "within already: as it is";
        expect(image::reduced(image::view(picture), 1).width == 1 && image::reduced(image::view(picture), 1).height == 1);
    };
}};
