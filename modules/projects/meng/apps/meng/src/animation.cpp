// The frames of an animation document (hanim's) for a film, drawn on the graphics card or on every core (hanim.studio's
// `Frames`), a few ahead of the encoder.
module meng.cli;

import std;
import mcpplibs.os;
import mlibs.image;
import mlibs.rhi;
import hanim.studio;
import mrender.film;
import mrender.raster;
import mrender.rhi.sdl;
import meng.video;
import meng.video.tool;

namespace meng::cli {

namespace {

namespace vid = meng::video;
using vid::tool::Source;

// An animation as a film names it: an address from the film's directory, or the content itself (a film made in code holds
// what other modules made).
std::expected<hanim::document::Document, std::string> document_of(std::string_view source, const std::filesystem::path& base) {
    using Written = hanim::studio::Studio::Written;
    const std::string name = vid::is_content(source) ? std::string("an animation of the film's") : std::string(source);
    const auto written = vid::is_content(source) ? std::expected<Written, std::string>(Written{vid::content_snapshot("animation", source), base})
                                                 : hanim::studio::Studio::written(mcpplibs::os::fs::utf8(base / mcpplibs::os::fs::from_utf8(std::string(source))));
    if (!written) return std::unexpected(std::format("cannot read {}: {}", name, written.error()));
    auto read = hanim::document::read(written->text, hanim::studio::extensions());
    if (!read) return std::unexpected(std::format("{}: {}", name, hanim::document::to_text(read.error())));
    read->directory = written->directory;
    return std::move(*read);
}

// What draws the animations of this program's films: chosen once, shared by every animation of a cut.
struct Drawing {
    std::optional<mlibs::rhi::Drawer>  drawer;
    std::optional<mlibs::rhi::SharedDevice>   device;
    std::atomic<bool>                         used = false;  // something was drawn on it
};

// The size asked for is the size made: the animation is drawn large enough to cover it and what is over, a pixel or so
// where the shapes differ by that, is left off both sides.
class AnimationFrames final : public vid::FrameSource {
public:
    AnimationFrames(const vid::Description& description, hanim::studio::Studio stage, double width, double height, mlibs::rhi::SharedDevice* device)
        : width_(description.width), height_(description.height),
          frames_(std::move(stage), {.times = times_of(description), .scale = static_cast<float>(std::max(description.width / width, description.height / height)), .device = device}) {}

    std::expected<mlibs::image::View, std::string> frame(std::int64_t index) override {
        const auto drawn = frames_.frame(static_cast<std::size_t>(std::max<std::int64_t>(index, 0)));
        if (!drawn) return std::unexpected(std::format("frame {}: {}", index, hanim::document::to_text(drawn.error())));
        const mrender::raster::Surface& picture = **drawn;
        const int left = std::max(0, (picture.width() - width_) / 2), top = std::max(0, (picture.height() - height_) / 2);
        return mlibs::image::View{reinterpret_cast<const std::uint8_t*>(picture.row(top)) + left * 4, std::min(width_, picture.width()), std::min(height_, picture.height()), picture.width() * 4,
                                  mlibs::image::Alpha::premultiplied};
    }

    [[nodiscard]] bool forward_only() const noexcept override { return true; }
    void begin(std::int64_t index) override { frames_.begin(static_cast<std::size_t>(std::max<std::int64_t>(index, 0))); }

private:
    static std::vector<double> times_of(const vid::Description& description) {
        std::vector<double> times(static_cast<std::size_t>(std::max<std::int64_t>(description.frames, 0)));
        const double rate = static_cast<double>(description.fps.num) / static_cast<double>(description.fps.den);
        for (std::size_t index = 0; index < times.size(); ++index) times[index] = static_cast<double>(index) / rate;
        return times;
    }
    int width_, height_;
    hanim::studio::Frames frames_;
};

}  // namespace

Source animation_source() {
    const auto drawing = std::make_shared<Drawing>();
    const auto failed = [](std::string why) { return Source::Refused{.message = std::move(why), .hint = {}, .with = {}}; };
    return {.extent = [failed](const vid::Description& shot, const std::filesystem::path& base) -> std::expected<Source::Extent, Source::Refused> {
                if (const auto why = vid::tool::unread(shot.kind, shot.with)) return std::unexpected(*why);
                auto document = document_of(shot.source, base);
                if (!document) return std::unexpected(failed(document.error()));
                auto studio = hanim::studio::Studio::open(*document);
                if (!studio) return std::unexpected(failed(hanim::document::to_text(studio.error())));
                return Source::Extent{static_cast<int>(document->width), static_cast<int>(document->height), studio->duration().count()};
            },
            .frames = [drawing, failed](const vid::Description& shot, const std::filesystem::path& base, std::int64_t) -> std::expected<std::unique_ptr<vid::FrameSource>, Source::Refused> {
                auto document = document_of(shot.source, base);
                if (!document) return std::unexpected(failed(document.error()));
                if (std::abs(shot.width * document->height - shot.height * document->width) > document->width) {
                    // The nearest that fits: of the two that keep one of the sides asked for, the one that changes less.
                    const long tall = std::lround(shot.width * document->height / document->width), wide = std::lround(shot.height * document->width / document->height);
                    const bool keep_width = std::abs(tall - shot.height) * static_cast<double>(shot.width) <= std::abs(wide - shot.width) * static_cast<double>(shot.height);
                    return std::unexpected(failed(std::format("a film of {} x {} is not the animation's shape ({:.0f} x {:.0f}): the nearest size that fits is {}x{}", shot.width, shot.height, document->width,
                                                              document->height, keep_width ? shot.width : wide, keep_width ? tall : shot.height)));
                }
                auto studio = hanim::studio::Studio::open(*document);
                if (!studio) return std::unexpected(failed(hanim::document::to_text(studio.error())));
                // One not seen through its look is drawn by the CPU, which is as fast.
                mlibs::rhi::SharedDevice* const device = drawing->device && studio->developed() ? &*drawing->device : nullptr;
                if (device) drawing->used = true;
                return std::make_unique<AnimationFrames>(shot, std::move(*studio), document->width, document->height, device);
            },
            .ahead = true,
            .draw_on = [drawing](std::string_view device) -> std::expected<void, std::string> {
                if (drawing->drawer) return {};
                auto drawer = mrender::rhi::sdl::drawer(device, mrender::film::Film::shader_formats());
                if (!drawer) return std::unexpected(drawer.error());
                drawing->drawer.emplace(std::move(*drawer));
                if (drawing->drawer->device) drawing->device.emplace(*drawing->drawer->device);
                return {};
            },
            .drawn = [drawing]() -> Source::Drawn {
                if (!drawing->drawer) return {};
                return {.on = drawing->used ? drawing->drawer->name : std::string("cpu"), .no_device = drawing->drawer->why};
            }};
}

}  // namespace meng::cli
