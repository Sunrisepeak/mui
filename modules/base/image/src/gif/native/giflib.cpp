// The one unit that names giflib (D-83): the file written and read; the palette is ours
// (palette.cpp).
module mlibs.image.gif;

import std;
import mlibs.image;
import mcpplibs.mwrap.giflib;

namespace mlibs::image {

namespace {

namespace gif = mcpplibs::mwrap::giflib::macros;

// A path's UTF-8 text, never through the process's code page.
std::string utf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

int written(GifFileType* file, const GifByteType* bytes, int length) {
    auto* out = static_cast<std::vector<std::uint8_t>*>(file->UserData);
    out->insert(out->end(), bytes, bytes + length);
    return length;
}

struct Source {
    std::span<const std::uint8_t> bytes;
    std::size_t at = 0;
};

int read_bytes(GifFileType* file, GifByteType* into, int length) {
    auto* source = static_cast<Source*>(file->UserData);
    const std::size_t count =
        std::min<std::size_t>(static_cast<std::size_t>(length), source->bytes.size() - source->at);
    std::copy_n(source->bytes.data() + source->at, count, into);
    source->at += count;
    return static_cast<int>(count);
}

std::string why(std::string_view doing, int error) {
    return std::format("gif: {}: {}", doing, GifErrorString(error));
}

// The smallest power of two that holds `count` colours (GIF's colour tables), at least 2.
int table_size(std::size_t count) noexcept {
    int size = 2;
    while (static_cast<std::size_t>(size) < count)
        size *= 2;
    return size;
}

}  // namespace

std::expected<std::vector<std::uint8_t>, std::string> encode_gif(std::span<const View> frames,
                                                                 GifOptions options) {
    auto palette = gif_palette(frames, options);
    if (!palette)
        return std::unexpected(palette.error());
    if (options.delay_den == 0)
        return std::unexpected(std::string("gif: a delay over zero"));
    const int width = frames.front().width, height = frames.front().height;
    const std::size_t transparent = palette->colours.size();  // its index, when there is one
    const int size = table_size(palette->colours.size() + (palette->transparent ? 1 : 0));
    std::vector<GifColorType> table(static_cast<std::size_t>(size), GifColorType{0, 0, 0});
    for (std::size_t index = 0; index < palette->colours.size(); ++index)
        table[index] = {palette->colours[index][0], palette->colours[index][1],
                        palette->colours[index][2]};

    std::vector<std::uint8_t> out;
    int error = 0;
    GifFileType* file = EGifOpen(&out, written, &error);
    if (!file)
        return std::unexpected(why("open", error));
    const auto fail = [&](std::string_view doing) {
        const int code = file->Error;
        EGifCloseFile(file, nullptr);
        return std::unexpected(why(doing, code));
    };
    EGifSetGifVersion(file, true);
    ColorMapObject* map = GifMakeMapObject(size, table.data());
    const int screen = EGifPutScreenDesc(file, width, height, 8, 0, map);
    GifFreeMapObject(map);
    if (screen != gif::GIF_OK)
        return fail("the screen");
    if (frames.size() > 1) {
        // NETSCAPE2.0: how many times the animation plays (0, forever).
        const std::uint16_t loops =
            static_cast<std::uint16_t>(std::min<std::uint32_t>(options.loops, 65535));
        const GifByteType application[] = {'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.', '0'};
        const GifByteType count[] = {1, static_cast<GifByteType>(loops & 0xff),
                                     static_cast<GifByteType>(loops >> 8)};
        if (EGifPutExtensionLeader(file, gif::APPLICATION_EXT_FUNC_CODE) != gif::GIF_OK ||
            EGifPutExtensionBlock(file, sizeof application, application) != gif::GIF_OK ||
            EGifPutExtensionBlock(file, sizeof count, count) != gif::GIF_OK ||
            EGifPutExtensionTrailer(file) != gif::GIF_OK)
            return fail("the loop count");
    }
    std::unordered_map<std::uint32_t, std::uint8_t> remembered;
    std::vector<GifPixelType> row(static_cast<std::size_t>(width));
    const double delay = static_cast<double>(options.delay_num) / options.delay_den;
    for (std::size_t at = 0; at < frames.size(); ++at) {
        // Frame i starts at i × delay, rounded to the hundredth: the delays never drift.
        const auto start = [&](std::size_t frame) {
            return static_cast<int>(std::llround(static_cast<double>(frame) * delay * 100));
        };
        GraphicsControlBlock control{};
        control.DisposalMode = gif::DISPOSE_BACKGROUND;
        control.UserInputFlag = false;
        control.DelayTime = frames.size() > 1 ? std::min(65535, start(at + 1) - start(at)) : 0;
        control.TransparentColor =
            palette->transparent ? static_cast<int>(transparent) : gif::NO_TRANSPARENT_COLOR;
        GifByteType extension[4];
        const std::size_t length = EGifGCBToExtension(&control, extension);
        if (EGifPutExtension(file, gif::GRAPHICS_EXT_FUNC_CODE, static_cast<int>(length),
                             extension) != gif::GIF_OK)
            return fail("a frame's timing");
        if (EGifPutImageDesc(file, 0, 0, width, height, false, nullptr) != gif::GIF_OK)
            return fail("a frame");
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const auto pixel = gif_detail::straight_pixel(frames[at], x, y);
                if (pixel[3] < options.opaque) {
                    row[static_cast<std::size_t>(x)] = static_cast<GifPixelType>(transparent);
                    continue;
                }
                const std::uint32_t rgb =
                    (std::uint32_t{pixel[0]} << 16) | (std::uint32_t{pixel[1]} << 8) | pixel[2];
                auto found = remembered.find(rgb);
                if (found == remembered.end())
                    found = remembered
                                .emplace(rgb, static_cast<std::uint8_t>(
                                                  palette->nearest({pixel[0], pixel[1], pixel[2]})))
                                .first;
                row[static_cast<std::size_t>(x)] = found->second;
            }
            if (EGifPutLine(file, row.data(), width) != gif::GIF_OK)
                return fail("a row");
        }
    }
    if (EGifCloseFile(file, &error) != gif::GIF_OK)
        return std::unexpected(why("the end", error));
    return out;
}

std::expected<Animation, std::string> decode_gif(std::span<const std::uint8_t> bytes) {
    Source source{bytes};
    int error = 0;
    GifFileType* file = DGifOpen(&source, read_bytes, &error);
    if (!file)
        return std::unexpected(why("open", error));
    if (DGifSlurp(file) != gif::GIF_OK) {
        const int code = file->Error;
        DGifCloseFile(file, nullptr);
        return std::unexpected(why("read", code));
    }
    Animation out;
    out.width = file->SWidth;
    out.height = file->SHeight;
    out.loops = 1;  // without NETSCAPE2.0 an animation plays once
    if (out.width <= 0 || out.height <= 0 || file->ImageCount <= 0) {
        DGifCloseFile(file, nullptr);
        return std::unexpected(std::string("gif: no picture"));
    }
    std::vector<std::uint8_t> canvas(static_cast<std::size_t>(out.width) * out.height * 4, 0);
    for (int index = 0; index < file->ImageCount; ++index) {
        const SavedImage& image = file->SavedImages[index];
        for (int block = 0; block + 1 < image.ExtensionBlockCount; ++block) {
            const ExtensionBlock& leader = image.ExtensionBlocks[block];
            if (leader.Function == gif::APPLICATION_EXT_FUNC_CODE && leader.ByteCount == 11 &&
                std::memcmp(leader.Bytes, "NETSCAPE2.0", 11) == 0) {
                const ExtensionBlock& data = image.ExtensionBlocks[block + 1];
                if (data.ByteCount >= 3 && data.Bytes[0] == 1)
                    out.loops = static_cast<std::uint32_t>(data.Bytes[1] | (data.Bytes[2] << 8));
            }
        }
        GraphicsControlBlock control{gif::DISPOSAL_UNSPECIFIED, false, 0,
                                     gif::NO_TRANSPARENT_COLOR};
        DGifSavedExtensionToGCB(file, index, &control);
        const ColorMapObject* map =
            image.ImageDesc.ColorMap ? image.ImageDesc.ColorMap : file->SColorMap;
        if (!map) {
            DGifCloseFile(file, nullptr);
            return std::unexpected(std::format("gif: frame {} has no colours", index));
        }
        const std::vector<std::uint8_t> before =
            control.DisposalMode == gif::DISPOSE_PREVIOUS ? canvas : std::vector<std::uint8_t>{};
        const GifImageDesc& at = image.ImageDesc;
        for (int y = 0; y < at.Height; ++y)
            for (int x = 0; x < at.Width; ++x) {
                const int cx = at.Left + x, cy = at.Top + y;
                if (cx < 0 || cy < 0 || cx >= out.width || cy >= out.height)
                    continue;
                const int colour = image.RasterBits[static_cast<std::size_t>(y) * at.Width + x];
                if (colour == control.TransparentColor || colour >= map->ColorCount)
                    continue;
                std::uint8_t* pixel =
                    canvas.data() + (static_cast<std::size_t>(cy) * out.width + cx) * 4;
                pixel[0] = map->Colors[colour].Red;
                pixel[1] = map->Colors[colour].Green;
                pixel[2] = map->Colors[colour].Blue;
                pixel[3] = 255;
            }
        AnimationFrame frame;
        frame.image = Image{out.width, out.height, Alpha::straight, canvas};
        frame.delay_ms = static_cast<std::uint32_t>(control.DelayTime) * 10;
        out.frames.push_back(std::move(frame));
        if (control.DisposalMode == gif::DISPOSE_BACKGROUND) {
            for (int y = std::max(0, at.Top); y < std::min(out.height, at.Top + at.Height); ++y)
                for (int x = std::max(0, at.Left); x < std::min(out.width, at.Left + at.Width); ++x)
                    std::fill_n(canvas.data() + (static_cast<std::size_t>(y) * out.width + x) * 4,
                                4, 0);
        } else if (control.DisposalMode == gif::DISPOSE_PREVIOUS) {
            canvas = before;
        }
    }
    if (out.frames.size() == 1)
        out.loops = 0;
    DGifCloseFile(file, nullptr);
    return out;
}

std::expected<void, std::string> save_gif(const std::filesystem::path& file,
                                          std::span<const View> frames, GifOptions options) {
    auto bytes = encode_gif(frames, options);
    if (!bytes)
        return std::unexpected(bytes.error());
    std::ofstream out(file, std::ios::binary);
    if (!out)
        return std::unexpected(std::format("gif: {} cannot be written", utf8(file)));
    out.write(reinterpret_cast<const char*>(bytes->data()),
              static_cast<std::streamsize>(bytes->size()));
    if (!out)
        return std::unexpected(std::format("gif: {} cannot be written", utf8(file)));
    return {};
}

std::expected<Animation, std::string> load_gif(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return std::unexpected(std::format("gif: {} cannot be read", utf8(file)));
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in),
                                          std::istreambuf_iterator<char>()};
    return decode_gif(bytes);
}

}  // namespace mlibs::image
