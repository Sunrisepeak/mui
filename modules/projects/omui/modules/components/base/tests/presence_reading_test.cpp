// Who is here is read from the journal forward, not over again: what a participant's pointer move costs does not grow
// with the length of the journal. Its own program: it counts every allocation by replacing `operator new`.
import std;
import mlibs.text.harfbuzz;
import omui.ui.base;
import omui.host.headless;
import meng.agent;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace omui;

namespace {
std::atomic<std::uint64_t> allocations{0};
}

void* operator new(std::size_t size) {
    allocations.fetch_add(1, std::memory_order_relaxed);
    if (void* memory = std::malloc(size ? size : 1)) return memory;
    std::abort();  // core code uses no exceptions; running out of memory ends the run
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete[](void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, std::size_t) noexcept { std::free(memory); }
void operator delete[](void* memory, std::size_t) noexcept { std::free(memory); }

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

// The allocations of the frames of 100 moves of a participant's pointer, with `acts` acts of two agents in the journal.
std::uint64_t moving(std::size_t acts) {
    Headless h(HeadlessOptions{.size = {480, 260}, .fonts = &fonts()});
    h.mount(agent_presence_slot, agent_presence({.id = "presence"}));
    h.mount("main", column({.id = "body", .padding = 24, .gap = 16}, {button({.id = "one", .text = "One"}), button({.id = "two", .text = "Two"})}));
    h.settle();
    for (std::size_t i = 0; i < acts; ++i) {
        Invocation call;
        call.actor = {"agent", i % 2 ? "ada" : "bo", {}};
        (void)h.tree().act(i % 2 ? "main/body/one" : "main/body/two", "activate", call);
    }
    h.settle();
    Runtime& rt = h.runtime();
    auto& books = rt.kernel_books();
    const auto move = [&](int step) {
        books.presence->point("agent:ada", meng::agent::Pointed{.target = {"ui", step % 2 ? "main/body/one" : "main/body/two"}, .place = {}, .time = {}, .doing = {}}, h.now().count());
        h.step();
    };
    move(0), move(1);
    const std::uint64_t before = allocations.load();
    for (int step = 0; step < 100; ++step) move(step);
    return allocations.load() - before;
}

}  // namespace

static UTest cases{"ui.base.presence_reading", [] {
    register_base_components();

    "a pointer's move costs no more with ten thousand acts in the journal than with a hundred"_test = [] {
        const std::uint64_t few = moving(100), many = moving(10'000);
        std::println("    allocations over 100 pointer moves: {} with 100 acts, {} with 10000", few, many);
        expect(few > 0) << "the moves are drawn: who is here is asked";
        expect(many < few + few / 2 + 2'000) << std::format("{} with 100 acts, {} with 10000", few, many);
    };
}};
