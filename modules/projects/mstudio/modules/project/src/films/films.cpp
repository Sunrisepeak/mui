module mstudio.project.films;

import std;
import mlibs.image;
import meng.agent;
import meng.video;
import meng.video.webm;

namespace mstudio {

namespace {

std::span<const std::byte> bytes_of(std::string_view text) { return std::as_bytes(std::span(text)); }

std::optional<std::expected<assets::Imported, std::string>> import_film(std::string_view bytes) {
    if (!bytes.starts_with("\x1a\x45\xdf\xa3")) return std::nullopt;  // EBML: Matroska's and WebM's
    const auto facts = meng::video::webm_facts(bytes_of(bytes));
    if (!facts) return std::unexpected(std::format("the film does not read: {}", facts.error()));
    if (facts->video_codec != "V_VP9") return std::unexpected(std::format("a film's pictures are VP9 here, not `{}`", facts->video_codec.empty() ? "none" : facts->video_codec));
    // Its first picture decoded: a file that names VP9 and holds something else is not kept.
    if (const auto first = meng::video::decode_webm(bytes_of(bytes), {.each = [](meng::video::Yuv420&&, std::int64_t) { return false; }, .sound = false}); !first)
        return std::unexpected(std::format("the film does not read: {}", first.error()));
    const double seconds = static_cast<double>(facts->duration_ns) / 1e9, rate = seconds > 0 ? std::round(static_cast<double>(facts->frames) / seconds * 1000) / 1000 : 0;
    return assets::Imported{.kind = "video", .format = "video/webm", .bytes = std::string(bytes),
                            .facts = std::format(R"({{"width":{},"height":{},"duration":{},"frames":{},"frame_rate":{},"channels":{}}})", facts->width, facts->height, seconds, facts->frames, rate,
                                                 facts->channels),
                            .importer = "meng.video.webm@1"};
}

std::expected<meng::agent::Picture, std::string> film_picture(std::string_view block, double time, double scale) {
    // The picture shown at a moment: the last that began by then.
    const auto at = static_cast<std::int64_t>(std::llround(std::max(time, 0.0) * 1e9));
    std::optional<meng::video::Yuv420> shown;
    const auto read = meng::video::decode_webm(bytes_of(block), {.each =
                                                                    [&](meng::video::Yuv420&& picture, std::int64_t begins) {
                                                                        if (shown && begins > at) return false;
                                                                        shown = std::move(picture);
                                                                        return begins < at;
                                                                    },
                                                                .from_ns = at,
                                                                .sound = false});
    if (!read) return std::unexpected(read.error());
    if (!shown) return std::unexpected("the film has no picture");
    mlibs::image::Image image = meng::video::to_rgba(*shown);
    if (scale < 1) image = mlibs::image::scaled_down(image, std::max(1, static_cast<int>(std::lround(image.width * scale))), std::max(1, static_cast<int>(std::lround(image.height * scale))));
    return meng::agent::Picture{.format = std::string(meng::agent::rgba8), .width = static_cast<std::uint32_t>(image.width), .height = static_cast<std::uint32_t>(image.height),
                                .bytes = std::string(image.rgba.begin(), image.rgba.end())};
}

}  // namespace

assets::Importer films() { return {.kind = "video", .reads = "a film (.webm: VP9)", .import = import_film, .picture = film_picture}; }

}  // namespace mstudio
