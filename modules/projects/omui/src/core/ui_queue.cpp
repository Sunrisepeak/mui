// The UI queue: work in the order it was posted, by any thread, under one lock. A thread that posted may end whenever it
// does, before the queue or after: nothing of the queue's is left with it.
module omui.core;

import std;

namespace omui {

struct UiQueue::Poster::Way {
    std::mutex mutex;           // held while something is put in: the queue does not go meanwhile
    UiQueue*   queue = nullptr;  // none: gone
};

struct UiQueue::Impl {
    std::shared_ptr<Poster::Way>                 way = std::make_shared<Poster::Way>();
    mutable std::mutex                           mutex;  // of what follows
    std::deque<std::function<void()>>            queue;
    std::shared_ptr<const std::function<void()>> wake;  // set by its host, called by any thread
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
    std::shared_ptr<const std::function<void()>> wake;
    {
        const std::scoped_lock lock(impl_->mutex);
        impl_->queue.push_back(std::move(fn));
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
    const std::size_t limit = approximate_size();
    std::size_t       ran = 0;
    for (; ran < limit; ++ran) {
        std::function<void()> fn;
        {
            const std::scoped_lock lock(impl_->mutex);
            if (impl_->queue.empty()) break;
            fn = std::move(impl_->queue.front());
            impl_->queue.pop_front();
        }
        fn();
    }
    return ran;
}

std::size_t UiQueue::approximate_size() const noexcept {
    const std::scoped_lock lock(impl_->mutex);
    return impl_->queue.size();
}

}  // namespace omui
