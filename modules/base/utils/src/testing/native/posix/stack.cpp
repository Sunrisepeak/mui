// A thread with a stack of its own size: POSIX threads.
module;
#include <pthread.h>
module mlibs.testing.api;

import std;

namespace mlibs::testing {

void run_on_small_stack(void (*work)(void*), void* given) {
    struct Asked { void (*work)(void*); void* given; } asked{work, given};
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setstacksize(&attributes, 512 * 1024);
    pthread_t thread;
    const int refused = pthread_create(&thread, &attributes, [](void* one) -> void* {
        auto& asked = *static_cast<Asked*>(one);
        asked.work(asked.given);
        return nullptr;
    }, &asked);
    pthread_attr_destroy(&attributes);
    if (refused != 0) std::abort();  // a test that did not run is no test that passed
    pthread_join(thread, nullptr);
}

}  // namespace mlibs::testing
