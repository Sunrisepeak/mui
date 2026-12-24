// The UI queue over moodycamel's ConcurrentQueue (imported as a module,
// mcpplibs.mwrap.concurrentqueue), in an implementation unit: nothing of it
// is exported (D-40).
module omui.core;

import std;
import mcpplibs.mwrap.concurrentqueue;

namespace omui {

struct UiQueue::Poster::Way {
    std::mutex mutex;           // held while something is put in: the queue does not go meanwhile
    UiQueue*   queue = nullptr;  // none: gone
};

struct UiQueue::Impl {
    std::shared_ptr<Poster::Way>                       way = std::make_shared<Poster::Way>();
    moodycamel::ConcurrentQueue<std::function<void()>> queue;
    std::mutex                                         mutex;  // `wake`: set by its host, called by any thread
    std::shared_ptr<const std::function<void()>>       wake;
};

UiQueue::UiQueue() : impl_(std::make_unique<Impl>()) { impl_->way->queue = this; }
UiQueue::~UiQueue() {
    const std::scoped_lock lock(impl_->way->mutex);
    impl_->way->queue = nullptr;
}

UiQueue::Poster UiQueue::poster() const {
    Poster out;
    out.way_ = impl_->way;
    return out;
}

bool UiQueue::Poster::post(std::function<void()> fn) const {
    if (!way_) return false;
    const std::scoped_lock lock(way_->mutex);
    if (!way_->queue) return false;
    way_->queue->post(std::move(fn));
    return true;
}

void UiQueue::post(std::function<void()> fn) {
    impl_->queue.enqueue(std::move(fn));
    std::shared_ptr<const std::function<void()>> wake;
    {
        const std::scoped_lock lock(impl_->mutex);
        wake = impl_->wake;
    }
    if (wake) (*wake)();
}

void UiQueue::on_post(std::function<void()> wake) {
    auto next = wake ? std::make_shared<const std::function<void()>>(std::move(wake)) : nullptr;
    const std::scoped_lock lock(impl_->mutex);
    impl_->wake = std::move(next);
}

std::size_t UiQueue::drain() {
    std::size_t limit = impl_->queue.size_approx();
    std::size_t ran = 0;
    std::function<void()> fn;
    while (ran < limit && impl_->queue.try_dequeue(fn)) {
        fn();
        ++ran;
    }
    return ran;
}

std::size_t UiQueue::approximate_size() const noexcept { return impl_->queue.size_approx(); }

}  // namespace omui
