// Films with omui's sources (convergence plan RC3.3): films are meng.video's toolkit (the `video` command); the
// source `view` is omui's — a view document drawn on a headless host's clock, a step a frame — and so are the kinds its
// data modules declare (omui.lang.ts); the source `animation` is hanim's (animation.cpp). Registered here, in the
// engine's tier, which knows them all (D-231), by name: a program adds its own beside them.
// omui's command line does not build the video toolkit in; `omui design.film` runs `meng video render`.
module meng.cli;

import std;
import mcpplibs.os;
import omui.core;
import omui.viewdoc;
import omui.host.headless;
import omui.ui.base;
import omui.ui.markdown;
import meng.video;
import meng.video.tool;
import omui.lang.ts;
import hanim.document;
import mlibs.ts;

namespace meng::cli {

namespace vid = meng::video;

namespace {

// The official components, registered once: what a view document may name.
void register_components() {
    static const bool done = [] {
        omui::register_base_components();
        omui::register_markdown_component();
        return true;
    }();
    (void)done;
}

std::string utf8(const std::filesystem::path& p) {
    const std::u8string u = p.generic_u8string();
    return {reinterpret_cast<const char*>(u.data()), u.size()};
}

// The frames a view document draws: a headless host on the video's clock,
// a step a frame (the first at 0 s), CPU pixels.
using omui::Headless, omui::HeadlessOptions;

class ViewFrames final : public vid::FrameSource {
public:
    explicit ViewFrames(const vid::Description& d)
        : headless_(HeadlessOptions{.size = {static_cast<float>(d.width), static_cast<float>(d.height)}, .fps = d.fps, .app = "omui-video"}) {}

    std::expected<void, std::string> load(const std::filesystem::path& file) {
        register_components();
        auto v = omui::viewdoc::View::load_file(headless_.runtime(), file);
        if (!v) {
            std::string all;
            for (const auto& d : v.error()) all += (all.empty() ? "" : "; ") + d.text(utf8(file));
            return std::unexpected(all);
        }
        view_.emplace(std::move(*v));
        view_->mount(headless_.runtime(), "main");
        return {};
    }

    // The frames before the one asked for are stepped and not drawn.
    std::expected<mlibs::image::View, std::string> frame(std::int64_t index) override {
        if (index + 1 < next_) return std::unexpected(std::format("a view's frames come in order (frame {} after {})", index, next_ - 1));
        while (next_ <= index) headless_.step(), ++next_;
        const mrender::raster::Surface& s = headless_.pixels();
        return mlibs::image::View{reinterpret_cast<const std::uint8_t*>(s.row(0)), s.width(), s.height(), s.width() * 4, mlibs::image::Alpha::premultiplied};
    }
    [[nodiscard]] bool forward_only() const noexcept override { return true; }

private:
    Headless                     headless_;
    std::optional<omui::viewdoc::View> view_;
    std::int64_t                 next_ = 0;
};

}  // namespace

namespace {

// What a film's modules import by name outside any workspace: hanim's, and omui's data kinds.
std::vector<mlibs::ts::NamedModule> script_modules() {
    std::vector<mlibs::ts::NamedModule> out = omui::lang::ts::data_options().modules;
    out.push_back({"hanim", std::string(hanim::document::typescript())});
    return out;
}

using vid::tool::Source;

// The source `view`: a view document's file, drawn as long as the film says.
Source view_source() {
    const auto refused = [](const vid::Description& shot) -> std::optional<Source::Refused> {
        if (vid::is_content(shot.source)) return Source::Refused{.message = "a view is a file: `intro.view.xdef.json`", .hint = {}, .with = {}};
        return vid::tool::unread(shot.kind, shot.with);
    };
    return {.extent = [refused](const vid::Description& shot, const std::filesystem::path&) -> std::expected<Source::Extent, Source::Refused> {
                if (const auto why = refused(shot)) return std::unexpected(*why);
                return Source::Extent{};
            },
            .frames = [refused](const vid::Description& shot, const std::filesystem::path& base, std::int64_t) -> std::expected<std::unique_ptr<vid::FrameSource>, Source::Refused> {
                if (const auto why = refused(shot)) return std::unexpected(*why);
                auto frames = std::make_unique<ViewFrames>(shot);
                if (auto loaded = frames->load(base / mcpplibs::os::fs::from_utf8(shot.source)); !loaded)
                    return std::unexpected(Source::Refused{.message = loaded.error(), .hint = {}, .with = {}});
                return frames;
            }};
}

}  // namespace

meng::video::tool::Sources video_sources() {
    return {.kinds = {{"animation", animation_source()}, {"view", view_source()}}, .modules = script_modules()};
}

std::unique_ptr<meng::agent::Subject> films() { return std::make_unique<meng::video::tool::Video>(video_sources()); }

}  // namespace meng::cli
