// The frames of an animation document (hanim's) for a film: each is a function of its time alone, so they are drawn on
// several threads at once, a studio each, a few ahead of the encoder, and given in order.
module meng.cli;

import std;
import mcpplibs.os;
import mlibs.image;
import hanim.studio;
import mrender.raster;
import meng.video;
import meng.video.tool;

namespace meng::cli {

namespace {

namespace vid = meng::video;
using vid::tool::AnimationSource;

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

class AnimationFrames final : public vid::FrameSource {
public:
    AnimationFrames(const vid::Description& description, const hanim::document::Document& document)
        : width_(description.width), height_(description.height), count_(description.frames), rate_(static_cast<double>(description.fps.num) / static_cast<double>(description.fps.den)),
          scale_(static_cast<float>(description.width / document.width)), document_(document) {
        // Nine cores in ten, as every long work here: the encoder and the person have the rest.
        const auto threads = static_cast<std::size_t>(std::clamp<std::int64_t>(std::thread::hardware_concurrency() * 9 / 10, 1, std::max<std::int64_t>(count_, 1)));
        kept_.resize(threads * 2);
        for (Kept& one : kept_) one.pixels = mrender::raster::Surface(width_, height_);
        for (std::size_t index = 0; index < threads; ++index) workers_.emplace_back([this](std::stop_token stop) { draw(stop); });
    }
    ~AnimationFrames() override {
        for (std::jthread& worker : workers_) worker.request_stop();
        changed_.notify_all();
    }

    std::expected<mlibs::image::View, std::string> frame(std::int64_t index) override {
        std::unique_lock lock(mutex_);
        if (!begun_) begun_ = true, given_ = next_ = index;
        if (index != given_) return std::unexpected(std::format("an animation's frames come in order (frame {} after {})", index, given_ - 1));
        ++given_;  // the one given before may be drawn over
        changed_.notify_all();
        Kept& slot = kept_[static_cast<std::size_t>(index) % kept_.size()];
        changed_.wait(lock, [&] { return slot.index == index || !failure_.empty(); });
        if (!failure_.empty()) return std::unexpected(failure_);
        return mlibs::image::View{reinterpret_cast<const std::uint8_t*>(slot.pixels.row(0)), width_, height_, width_ * 4, mlibs::image::Alpha::premultiplied};
    }

private:
    struct Kept {
        std::int64_t             index = -1;
        mrender::raster::Surface pixels{1, 1};
    };

    void draw(std::stop_token stop) {
        auto studio = hanim::studio::Studio::open(document_);
        if (!studio) return fail(hanim::document::to_text(studio.error()));
        while (true) {
            std::int64_t index = 0;
            {
                std::unique_lock lock(mutex_);
                // The frame given last stays as it is until the next is asked for.
                changed_.wait(lock, [&] { return stop.stop_requested() || (begun_ && (next_ >= count_ || next_ < given_ - 1 + static_cast<std::int64_t>(kept_.size()))); });
                if (stop.stop_requested() || next_ >= count_) return;
                index = next_++;
            }
            Kept& slot = kept_[static_cast<std::size_t>(index) % kept_.size()];
            if (auto drawn = studio->render(hanim::seconds(static_cast<double>(index) / rate_), slot.pixels, {.scale = scale_}); !drawn)
                return fail(std::format("frame {}: {}", index, hanim::document::to_text(drawn.error())));
            {
                const std::scoped_lock lock(mutex_);
                slot.index = index;
            }
            changed_.notify_all();
        }
    }
    void fail(std::string why) {
        {
            const std::scoped_lock lock(mutex_);
            if (failure_.empty()) failure_ = std::move(why);
        }
        changed_.notify_all();
    }

    int                                width_, height_;
    std::int64_t                       count_;
    double                             rate_;
    float                              scale_;
    const hanim::document::Document    document_;
    std::mutex                         mutex_;
    std::condition_variable            changed_;
    std::vector<Kept>                  kept_;   // a frame at its index modulo their number
    std::int64_t                       next_ = 0, given_ = 0;
    bool                               begun_ = false;
    std::string                        failure_;
    std::vector<std::jthread>          workers_;  // last: ended before what they use
};

}  // namespace

AnimationSource animation_source() {
    return {.extent = [](std::string_view source, const std::filesystem::path& base) -> std::expected<AnimationSource::Extent, std::string> {
                auto document = document_of(source, base);
                if (!document) return std::unexpected(document.error());
                auto studio = hanim::studio::Studio::open(*document);
                if (!studio) return std::unexpected(hanim::document::to_text(studio.error()));
                return AnimationSource::Extent{static_cast<int>(document->width), static_cast<int>(document->height), studio->duration().count()};
            },
            .frames = [](const vid::Description& description, const std::filesystem::path& base) -> std::expected<std::unique_ptr<vid::FrameSource>, std::string> {
                auto document = document_of(description.source, base);
                if (!document) return std::unexpected(document.error());
                if (std::abs(description.width * document->height - description.height * document->width) > document->width)
                    return std::unexpected(std::format("a film of {} x {} is not the animation's shape ({:.0f} x {:.0f})", description.width, description.height, document->width, document->height));
                return std::make_unique<AnimationFrames>(description, *document);
            }};
}

}  // namespace meng::cli
