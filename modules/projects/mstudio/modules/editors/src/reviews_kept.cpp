// mstudio.editors: what was said and marked in a window, kept beside its project (editors.cppm, `read_reviews`,
// `keep_reviews`): remarks and their threads, reviews handed over and the one being made. A window closed, or one that
// ended otherwise, takes nothing of a person's work with it; the next window on the project goes on from it.
module mstudio.editors;

import std;
import mcpplibs.os;
import meng.agent;
import omui.view;

namespace mstudio::editors {

namespace {

double wall_now() { return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(); }

}  // namespace

void Studio::read_reviews(omui::Runtime& runtime, const std::filesystem::path& project) {
    const auto& books = runtime.kernel_books();
    if (project.empty() || !books.annotations) return;
    reviews_file_ = project / ".mstudio" / "reviews" / "book.json";
    if (const auto text = mcpplibs::os::fs::read(reviews_file_); text && !text->empty())
        if (const auto read = books.annotations->restore(*text, runtime.now().count(), wall_now(), books.changes ? books.changes->last() : 0); !read) {
            say(words("reviews.unread", omui::Value{}.set("why", read.error())));
            reviews_file_.clear();  // left as it is, for who can read it
        }
    reviews_seen_ = reviews_kept_ = books.annotations->revision();
}

void Studio::keep_reviews(omui::Runtime& runtime, bool now) {
    const auto& annotations = runtime.kernel_books().annotations;
    if (reviews_file_.empty() || !annotations) return;
    const std::uint64_t revision = annotations->revision();
    const bool rests = revision == reviews_seen_;
    reviews_seen_ = revision;
    if (revision == reviews_kept_ || !(rests || now)) return;
    reviews_kept_ = revision;
    std::error_code error;
    const std::string text = annotations->kept(runtime.now().count(), wall_now());
    if (text.empty()) return (void)std::filesystem::remove(reviews_file_, error);
    std::filesystem::create_directories(reviews_file_.parent_path(), error);
    if (const auto written = mcpplibs::os::fs::write_atomic(reviews_file_, text); !written) say(words("reviews.unkept", omui::Value{}.set("why", written.error().message())));
}

}  // namespace mstudio::editors
