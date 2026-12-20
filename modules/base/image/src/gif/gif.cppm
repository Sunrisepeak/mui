// mlibs.image.gif — GIF, animated or still: the palette chosen by us, the file written and read by
// giflib.
//
//     const auto palette = image::gif_palette(frames);           // at most 256 colours, the same
//     for the same frames const auto bytes = image::encode_gif(frames, {.delay_num = 1, .delay_den
//     = 25}); const auto back = image::decode_gif(*bytes);                // an Animation, like
//     decode_animated_webp's
//
// A GIF holds at most 256 colours and alpha that is on or off. The palette is ours (giflib writes
// and reads the file, its own quantiser is not used): every colour of the frames when there are few
// enough, otherwise median cut over the colours and how often each occurs, splitting the box whose
// longest side is longest at the median of its pixels, ties by channel and then by the box's place,
// each colour the rounded mean of its box. The colours are sorted, so the same frames give the same
// palette, index for index, on every machine; each pixel takes the nearest colour (ties: the lower
// index). A pixel below `opaque` alpha is transparent (one index kept for it when any is). Every
// frame is the whole canvas, shown `delay` (num / den) seconds, the start of frame i at i × delay
// rounded to the hundredth (GIF's unit), so it never drifts; each frame replaces the one before.
export module mlibs.image.gif;

import std;
export import mlibs.image;

export namespace mlibs::image {

struct Palette {
    std::vector<std::array<std::uint8_t, 3>>
        colours;               // at most 256, the transparent one not among them
    bool transparent = false;  // whether a pixel of the frames is transparent
    // The index of the colour nearest `rgb` (ties: the lower index).
    [[nodiscard]] std::size_t nearest(std::array<std::uint8_t, 3> rgb) const noexcept;
    friend bool operator==(const Palette&,
                           const Palette&);  // defaulted in the implementation (GCC 16.1)
};

struct GifOptions {
    std::uint16_t delay_num = 1, delay_den = 12;
    std::uint32_t loops = 0;    // 0: forever (at most 65535); written only for more than one frame
    std::uint8_t opaque = 128;  // the least alpha a pixel shows with
    std::size_t colours =
        256;  // the most colours the palette may hold, 2 to 256 (with the transparent one)
};

// The palette of `frames` (each the size of the first). Refused, with why: no frames, frames of
// other sizes, a count of colours outside 2–256.
[[nodiscard]] std::expected<Palette, std::string> gif_palette(std::span<const View> frames,
                                                              GifOptions options = {});

[[nodiscard]] std::expected<std::vector<std::uint8_t>, std::string>
encode_gif(std::span<const View> frames, GifOptions options = {});
[[nodiscard]] std::expected<void, std::string>
save_gif(const std::filesystem::path& file, std::span<const View> frames, GifOptions options = {});

// Any GIF: each shown frame the whole canvas (straight alpha; transparent where nothing is drawn),
// composed as its disposal says, and how long it is shown; a still GIF is an animation of one
// frame.
[[nodiscard]] std::expected<Animation, std::string> decode_gif(std::span<const std::uint8_t> bytes);
[[nodiscard]] std::expected<Animation, std::string> load_gif(const std::filesystem::path& file);

}  // namespace mlibs::image

// For the implementation's units: a pixel as GIF sees it (straight colour), and the frames' checks.
namespace mlibs::image::gif_detail {
std::array<std::uint8_t, 4> straight_pixel(const View& view, int x, int y) noexcept;
std::expected<void, std::string> check_frames(std::span<const View> frames,
                                              const GifOptions& options);
}  // namespace mlibs::image::gif_detail
