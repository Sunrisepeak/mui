// The Web's: no threads, so on the caller's stack (a page's own is as small).
module mlibs.testing.api;

namespace mlibs::testing {

void run_on_small_stack(void (*work)(void*), void* given) { work(given); }

}  // namespace mlibs::testing
