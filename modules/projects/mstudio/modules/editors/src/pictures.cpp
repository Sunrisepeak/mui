// mstudio.editors: the thread a window's pictures are drawn on (pictures.cppm).
module mstudio.editors;

import std;
import mcpplibs.os;
import mlibs.hash;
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

namespace {

// A kept picture's file: this, then its pixels.
struct Head {
    std::array<char, 8> kind{'m', 's', 'p', 'i', 'c', 't', '0', '1'};
    std::uint64_t key = 0, state = 0, pixels = 0;  // what it is of, its subject's state, its pixels' hash
    double time = 0, scale = 1;
    std::uint32_t width = 0, height = 0;
};
constexpr std::uint32_t largest_kept = 8192;  // pixels a side
constexpr double worth_keeping = 0.03;        // seconds: what is drawn sooner is drawn again
std::uint64_t key_of(const PictureAsk& ask) { return mlibs::hash::fnv1a(std::format("{}/{}", ask.subject, ask.of)); }

}  // namespace

std::filesystem::path KeptPictures::file_of(std::string_view view) const { return directory_ / std::format("{:016x}.picture", mlibs::hash::fnv1a(view)); }

std::optional<DrawnPicture> KeptPictures::find(const PictureAsk& ask) const {
    const auto bytes = mcpplibs::os::fs::read(file_of(ask.view));
    if (!bytes || bytes->size() < sizeof(Head)) return std::nullopt;
    const std::string_view all(*bytes);
    Head head;
    std::memcpy(&head, all.data(), sizeof(head));
    const std::string_view pixels = all.substr(sizeof(head));
    if (head.kind != Head{}.kind || head.key != key_of(ask) || head.state != ask.state || head.time != ask.time || !(head.scale > 0) || head.width == 0 || head.height == 0 ||
        head.width > largest_kept || head.height > largest_kept || pixels.size() != std::size_t{head.width} * head.height * 4 || head.pixels != mlibs::hash::fnv1a(pixels))
        return std::nullopt;
    auto surface = std::make_shared<mrender::raster::Surface>(static_cast<int>(head.width), static_cast<int>(head.height));
    std::memcpy(surface->pixels().data(), pixels.data(), pixels.size());
    DrawnPicture out{.asked = ask, .surface = std::move(surface), .why = {}, .sharp = true};
    out.asked.scale = head.scale, out.asked.quick = true;  // what it shows may have a file that changed: drawn anew all the same
    return out;
}

void KeptPictures::keep(const DrawnPicture& picture) const {
    const auto pixels = picture.surface->bytes();
    const std::string_view text(reinterpret_cast<const char*>(pixels.data()), pixels.size());
    const Head head{.key = key_of(picture.asked), .state = picture.asked.state, .pixels = mlibs::hash::fnv1a(text), .time = picture.asked.time, .scale = picture.asked.scale,
                    .width = static_cast<std::uint32_t>(picture.surface->width()), .height = static_cast<std::uint32_t>(picture.surface->height())};
    std::error_code error;
    std::filesystem::create_directories(directory_, error);
    std::string out(sizeof(head) + text.size(), '\0');
    std::memcpy(out.data(), &head, sizeof(head));
    std::memcpy(out.data() + sizeof(head), text.data(), text.size());
    static_cast<void>(mcpplibs::os::fs::write_atomic(file_of(picture.asked.view), out));  // (one not kept is drawn, the next time)
}

PictureThread::PictureThread(std::function<std::unique_ptr<PictureSource>()> make, std::optional<KeptPictures> kept) : make_(std::move(make)), kept_(std::move(kept)) {}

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
    std::map<std::string, DrawnPicture, std::less<>> unkept;  // the last whole one of each view, not kept yet
    const auto keep = [&] {
        for (const auto& [view, picture] : unkept) kept_->keep(picture);
        unkept.clear();
    };
    std::unique_lock lock(mutex_);
    while (!stop.stop_requested()) {
        const auto asked_for = [&] { return !waiting_.empty(); };
        if (!unkept.empty() && !wake_.wait_for(lock, stop, std::chrono::seconds(2), asked_for) && !stop.stop_requested()) {
            lock.unlock();
            keep();
            lock.lock();
        }
        if (!wake_.wait(lock, stop, asked_for) || stop.stop_requested()) break;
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
        if (kept_ && drawn.surface && !drawn.pending && !drawn.sharp && !drawn.asked.quick && drawn.asked.saved && drawn.seconds > worth_keeping) unkept.insert_or_assign(drawn.asked.view, drawn);
        drawn_.push_back(std::move(drawn));
        if (told_) told_();
    }
    lock.unlock();
    keep();
}

}  // namespace mstudio::editors
