// The UI queue over moodycamel's ConcurrentQueue (imported as a module,
// mcpplibs.mwrap.concurrentqueue), in an implementation unit: nothing of it
// is exported (D-40).
module omui.core;

import std;
import mcpplibs.mwrap.concurrentqueue;

namespace omui {

struct UiQueue::Impl {
    moodycamel::ConcurrentQueue<std::function<void()>> queue;
    std::mutex                                         mutex;  // `wake`: set by its host, called by any thread
    std::shared_ptr<const std::function<void()>>       wake;
};

UiQueue::UiQueue() : impl_(std::make_unique<Impl>()) {}
UiQueue::~UiQueue() = default;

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
