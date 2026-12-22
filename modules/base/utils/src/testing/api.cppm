// mlibs.testing.api — what openmui's test programs share beyond their test
// framework (mcpplibs.mtest, D-147): a named scratch directory whose files
// stay for a person to look at (README media are read from it), the target's
// constants (threads), work done on a thread's stack, and the FNV-1a hash of
// pinned determinism values.
// The checks, cases and suites are mtest's; this is not a test framework.
export module mlibs.testing.api;

import std;
export import mlibs.hash;
export import :target;

export namespace mlibs::testing {

// FNV-1a over bytes, for the pinned hashes of determinism tests: one value per
// sampled table keeps the tests short and makes a cross-platform difference a
// single, comparable line in the CI log (mlibs.hash's: bytes, u64, f64,
// f32, str, value, hex).
using Hash = ::mlibs::hash::Fnv1a;

// A directory a test may write into, removed when the program starts again.
[[nodiscard]] std::filesystem::path scratch_dir(std::string_view test_name);

// `work` done on a thread of its own, and its answer given back: what a text nested without end is read on. A thread's
// stack is what a reader may run on: 512 KB on macOS, 1 MB on Windows; on Linux the shell's limit (`ulimit -s 512` runs a
// program as macOS does). Where there are no threads (the Web), on the caller's.
template <class Work>
[[nodiscard]] auto on_a_thread(Work&& work) {
    std::optional<std::invoke_result_t<Work>> answer;
    if constexpr (threads) std::thread([&] { answer.emplace(work()); }).join();
    else answer.emplace(work());
    return std::move(*answer);
}

}  // namespace mlibs::testing
