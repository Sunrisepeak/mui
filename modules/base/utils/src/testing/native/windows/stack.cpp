// A thread with a stack of its own size: Windows'.
module;
#include <windows.h>
module mlibs.testing.api;

import std;

namespace mlibs::testing {

void run_on_small_stack(void (*work)(void*), void* given) {
    struct Asked { void (*work)(void*); void* given; } asked{work, given};
    const HANDLE thread = CreateThread(nullptr, 512 * 1024, [](void* one) -> DWORD {
        auto& asked = *static_cast<Asked*>(one);
        asked.work(asked.given);
        return 0;
    }, &asked, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (!thread) std::abort();  // a test that did not run is no test that passed
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
}

}  // namespace mlibs::testing
