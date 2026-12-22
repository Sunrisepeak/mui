// mlibs.testing.api — what openmui's test programs share beyond their test
// framework (mcpplibs.mtest, D-147): a named scratch directory whose files
// stay for a person to look at (README media are read from it), the target's
// constants (threads), a stack as small as a thread's may be, and the FNV-1a
// hash of pinned determinism values.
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

// `work` done on a stack of 512 KB — a thread's on macOS, the smallest a program of ours runs a reader on — and its
// answer given back: what a text nested without end is read on. Where there are no threads (the Web), on the caller's.
void run_on_small_stack(void (*work)(void*), void* given);
template <class Work>
[[nodiscard]] auto on_small_stack(Work&& work) {
    std::optional<std::invoke_result_t<Work>> answer;
    const auto step = [&] { answer.emplace(work()); };
    run_on_small_stack([](void* given) { (*static_cast<decltype(step)*>(given))(); }, const_cast<void*>(static_cast<const void*>(&step)));
    return std::move(*answer);
}

}  // namespace mlibs::testing
