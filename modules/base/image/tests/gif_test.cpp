// mlibs.image.gif: our palette the same for the same frames; a GIF decodes to what was written.
import std;
import mlibs.image;
import mlibs.image.gif;
import mlibs.hash;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace image = mlibs::image;

namespace {

// A picture of `colours` flat bands over a gradient-free background; `clear` leaves a transparent
// corner.
image::Image bands(int width, int height, int colours, int shift, bool clear) {
    image::Image out{width, height, image::Alpha::straight,
                     std::vector<std::uint8_t>(static_cast<std::size_t>(width) * height * 4)};
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            std::uint8_t* pixel = out.rgba.data() + (static_cast<std::size_t>(y) * width + x) * 4;
            const int band = ((x + shift) * colours / width) % colours;
            pixel[0] = static_cast<std::uint8_t>(band * 37 % 256);
            pixel[1] = static_cast<std::uint8_t>(band * 91 % 256);
            pixel[2] = static_cast<std::uint8_t>(255 - band * 13 % 256);
            pixel[3] = clear && x < 4 && y < 4 ? 0 : 255;
        }
    return out;
}

// A smooth picture of many colours: more than a GIF holds.
image::Image gradient(int width, int height) {
    image::Image out{width, height, image::Alpha::straight,
                     std::vector<std::uint8_t>(static_cast<std::size_t>(width) * height * 4)};
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            std::uint8_t* pixel = out.rgba.data() + (static_cast<std::size_t>(y) * width + x) * 4;
            pixel[0] = static_cast<std::uint8_t>(x * 255 / (width - 1));
            pixel[1] = static_cast<std::uint8_t>(y * 255 / (height - 1));
            pixel[2] = static_cast<std::uint8_t>((x + y) * 255 / (width + height - 2));
            pixel[3] = 255;
        }
    return out;
}

std::uint64_t digest(const image::Palette& palette) {
    mlibs::hash::Fnv1a hash;
    for (const auto& colour : palette.colours)
        hash.byte(colour[0]).byte(colour[1]).byte(colour[2]);
    return hash.byte(palette.transparent ? 1 : 0).value();
}

}  // namespace

UTest
    gif_round_trip{"few colours: what is decoded is what was written, frame for frame", [] {
                       std::vector<image::Image> pictures;
                       for (int at = 0; at < 6; ++at)
                           pictures.push_back(bands(64, 40, 12, at * 5, at % 2 == 1));
                       std::vector<image::View> frames;
                       for (const auto& picture : pictures)
                           frames.push_back(image::view(picture));
                       const auto bytes =
                           image::encode_gif(frames, {.delay_num = 1, .delay_den = 12, .loops = 3});
                       expect(bytes.has_value()) << (bytes ? "" : bytes.error());
                       if (!bytes)
                           return;
                       expect(bytes->size() > 6 &&
                              std::string_view(reinterpret_cast<const char*>(bytes->data()), 6) ==
                                  "GIF89a")
                           << "a GIF89a";
                       const auto back = image::decode_gif(*bytes);
                       expect(back.has_value()) << (back ? "" : back.error());
                       if (!back)
                           return;
                       expect(back->width == 64 && back->height == 40 && back->loops == 3 &&
                              back->frames.size() == 6)
                           << "the canvas, the loops, six frames";
                       std::uint32_t total = 0;
                       for (std::size_t at = 0; at < back->frames.size() && at < 6; ++at) {
                           auto expected = pictures[at];
                           for (std::size_t pixel = 0; pixel < expected.rgba.size(); pixel += 4)
                               if (expected.rgba[pixel + 3] == 0)
                                   std::fill_n(expected.rgba.begin() +
                                                   static_cast<std::ptrdiff_t>(pixel),
                                               4, 0);
                           expect(back->frames[at].image.rgba == expected.rgba)
                               << std::format("frame {}, pixel for pixel (its clear corner clear)",
                                              at);
                           total += back->frames[at].delay_ms;
                       }
                       expect(back->frames[0].delay_ms == 80 && back->frames[1].delay_ms == 90 &&
                              total == 500)
                           << "1/12 s a frame in hundredths that never drift: 8, 9, 8, 9 … making "
                              "0.5 s";
                       const auto again =
                           image::encode_gif(frames, {.delay_num = 1, .delay_den = 12, .loops = 3});
                       expect(again && *again == *bytes) << "the same frames, the same bytes";
                   }};

UTest gif_palette{"many colours: the palette is ours, the same twice, and close", [] {
                      const auto picture = gradient(96, 64);
                      const image::View frames[] = {image::view(picture)};
                      const auto one = image::gif_palette(frames);
                      const auto other = image::gif_palette(frames);
                      expect(one && other && *one == *other && one->colours.size() <= 256 &&
                             one->colours.size() > 200 && !one->transparent)
                          << std::format("median cut to at most 256 colours ({}), twice the same",
                                         one ? one->colours.size() : 0);
                      expect(one && std::ranges::is_sorted(one->colours)) << "sorted";
                      // Pinned: the palette on this build is the palette on every build.
                      expect(one && one->colours.size() == 256 &&
                             digest(*one) == 0x07fac2b79d3bbfbaull)
                          << std::format("the palette pinned ({} colours, {:016x})",
                                         one ? one->colours.size() : 0, one ? digest(*one) : 0);
                      const auto bytes = image::encode_gif(frames);
                      const auto back = bytes ? image::decode_gif(*bytes)
                                              : std::expected<image::Animation, std::string>{
                                                    std::unexpected(bytes.error())};
                      expect(back && back->frames.size() == 1 && back->loops == 0) << "a still GIF";
                      if (!back || back->frames.empty())
                          return;
                      int worst = 0;
                      for (std::size_t pixel = 0; pixel < picture.rgba.size(); pixel += 4)
                          for (int which = 0; which < 3; ++which)
                              worst = std::max(worst,
                                               std::abs(
                                                   int{picture.rgba[pixel + which]} -
                                                   int{back->frames[0].image.rgba[pixel + which]}));
                      expect(worst <= 16)
                          << std::format("each pixel within 16 of its colour (worst {})", worst);
                      for (const std::size_t limit : {2, 16, 64}) {
                          const auto few = image::gif_palette(frames, {.colours = limit});
                          expect(few && few->colours.size() <= limit &&
                                 few->colours.size() >= limit / 2)
                              << std::format("{} colours asked", limit);
                      }
                  }};

UTest gif_refused{"what a GIF cannot hold is refused, saying why", [] {
                      expect(!image::encode_gif(std::span<const image::View>{})) << "no frames";
                      const auto small = bands(8, 8, 3, 0, false),
                                 large = bands(16, 8, 3, 0, false);
                      const image::View mixed[] = {image::view(small), image::view(large)};
                      const auto refused = image::encode_gif(mixed);
                      expect(!refused && refused.error().find("frame 1") != std::string::npos)
                          << "frames of two sizes";
                      const image::View one[] = {image::view(small)};
                      expect(!image::gif_palette(one, {.colours = 1}) &&
                             !image::gif_palette(one, {.colours = 257}))
                          << "colours outside 2–256";
                      const std::uint8_t junk[] = {'G', 'I', 'F', '8', '9', 'a', 0, 0};
                      expect(!image::decode_gif(junk)) << "a file cut short";
                  }};
