// mpal:native — a system's notification centre reached through its object
// model (mcpplibs.os's windows::com, macos::objc): declared on every target,
// defined in that system's own unit (src/windows, src/macos, selected by the
// manifest), and called only in a branch `if constexpr (os::is_windows)` or
// `os::is_macos` keeps — elsewhere the branch is discarded, no use, no link.
// An ok image is no native build of either: there notifications are the
// session bus's (Linux) or unsupported.
module mcpplibs.mpal:native;

import std;
import :error;
import :notify;

namespace mcpplibs::mpal::native {

// What a centre's callbacks answer, in order, until `next` takes it; `stop` wakes a waiting `next`,
// and it and every later one answer none.
class Answers {
public:
    void push(Answer answer) {
        {
            const std::scoped_lock lock(mutex_);
            answers_.push_back(std::move(answer));
        }
        changed_.notify_all();
    }
    [[nodiscard]] std::optional<Answer> next(std::chrono::milliseconds wait) {
        std::unique_lock lock(mutex_);
        if (!changed_.wait_for(lock, wait, [&] { return stopped_ || !answers_.empty(); }) ||
            stopped_)
            return std::nullopt;
        Answer answer = std::move(answers_.front());
        answers_.pop_front();
        return answer;
    }
    void stop() {
        {
            const std::scoped_lock lock(mutex_);
            stopped_ = true;
        }
        changed_.notify_all();
    }
private:
    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<Answer> answers_;
    bool stopped_ = false;
};

[[nodiscard]] std::expected<std::shared_ptr<Centre>, Error> open();
[[nodiscard]] std::expected<std::uint32_t, Error> show(Centre& centre, const Notification& notification);
[[nodiscard]] std::expected<void, Error> close(Centre& centre, std::uint32_t id);
[[nodiscard]] std::expected<std::optional<Answer>, Error> next(Centre& centre, std::chrono::milliseconds wait);
// Wakes a `next` waiting on another thread: it, and every later one, answers none.
void stop(Centre& centre);

}  // namespace mcpplibs::mpal::native
