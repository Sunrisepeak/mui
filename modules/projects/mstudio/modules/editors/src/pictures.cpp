// mstudio.editors: the thread a window's pictures are drawn on (pictures.cppm).
module mstudio.editors;

import std;
import mlibs.trace;
import meng.agent;
import mrender.raster;

namespace mstudio::editors {

std::expected<std::shared_ptr<const mrender::raster::Surface>, std::string> surface_of(const meng::agent::Picture& picture, std::string_view subject, std::string_view of) {
    if (picture.format != meng::agent::rgba8 || picture.bytes.size() != std::size_t{picture.width} * picture.height * 4)
        return std::unexpected(std::format("`{}` drew no {}×{} RGBA8 picture of `{}`", subject, picture.width, picture.height, of));
    auto surface = std::make_shared<mrender::raster::Surface>(static_cast<int>(picture.width), static_cast<int>(picture.height));
    std::memcpy(surface->pixels().data(), picture.bytes.data(), picture.bytes.size());
    return surface;
}

namespace {

DrawnPicture drawn_by(PictureSource& source, PictureAsk asked, std::stop_token let_go) {
    const mlibs::trace::Span span("studio.picture.apart", "mstudio.editors");
    DrawnPicture out{.asked = std::move(asked), .surface = {}, .why = {}};
    const PictureAsk& ask = out.asked;
    meng::agent::Design* const design = source.design(ask.subject);
    if (!design) {
        out.why = std::format("`{}` has no pictures here", ask.subject);
        return out;
    }
    const auto began = std::chrono::steady_clock::now();
    if (ask.boxes) {
        if (auto boxes = design->boxes(ask.of, ask.time)) out.boxes = std::move(*boxes);
        else out.why = std::move(boxes.error());
        out.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
        return out;
    }
    const auto picture = design->preview({.at = ask.of, .time = ask.time, .format = std::string(meng::agent::rgba8), .scale = ask.scale, .moving = ask.quick, .let_go = std::move(let_go)});
    if (!picture) {
        out.why = picture.error();
        return out;
    }
    auto surface = surface_of(*picture, ask.subject, ask.of);
    if (surface) out.surface = std::move(*surface);
    else out.why = std::move(surface.error());
    out.sharp = picture->sharp, out.pending = picture->pending;
    out.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    return out;
}

}  // namespace

PictureThread::PictureThread(std::function<std::unique_ptr<PictureSource>()> make) : make_(std::move(make)) {}

PictureThread::~PictureThread() {
    {
        const std::scoped_lock lock(mutex_);
        told_ = nullptr;
        let_go_.request_stop();
    }
    thread_ = {};
}

void PictureThread::tells(std::function<void()> told) {
    const std::scoped_lock lock(mutex_);
    told_ = std::move(told);
}

void PictureThread::ask(PictureAsk ask) {
    {
        const std::scoped_lock lock(mutex_);
        if (drawing_ && drawing_->view == ask.view && !drawing_->quick && ask.quick) let_go_.request_stop();
        waiting_.insert_or_assign(ask.view, std::move(ask));
    }
    if (!thread_.joinable()) thread_ = std::jthread([this](std::stop_token stop) { run(std::move(stop)); });
    wake_.notify_one();
}

std::vector<DrawnPicture> PictureThread::take() {
    const std::scoped_lock lock(mutex_);
    return std::exchange(drawn_, {});
}

void PictureThread::run(std::stop_token stop) {
    std::unique_ptr<PictureSource> source;
    std::unique_lock lock(mutex_);
    while (wake_.wait(lock, stop, [&] { return !waiting_.empty(); }) && !stop.stop_requested()) {
        const auto next = std::ranges::min_element(waiting_, {}, [&](const auto& one) {
            const auto turn = turns_.find(one.first);
            return turn == turns_.end() ? std::uint64_t{0} : turn->second;
        });
        turns_[next->first] = ++turn_;
        drawing_ = std::move(next->second);
        waiting_.erase(next);
        let_go_ = std::stop_source();
        PictureAsk asked = *drawing_;
        std::stop_token let_go = let_go_.get_token();
        lock.unlock();
        if (!source) source = make_();
        DrawnPicture drawn = drawn_by(*source, std::move(asked), let_go);
        lock.lock();
        drawing_.reset();
        if (let_go.stop_requested() && !drawn.surface && !drawn.asked.boxes) continue;  // no longer wanted: what it would have said is no answer
        drawn_.push_back(std::move(drawn));
        if (told_) told_();
    }
}

}  // namespace mstudio::editors
