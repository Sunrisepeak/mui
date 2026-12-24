import std;
import omui.core;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;

static UTest cases{"core.task", [] {

    "parallel_for covers every index once, in fixed chunks"_test = [] {
        omui::Tasks tasks(4);
        std::vector<int> hits(10007, 0);
        std::mutex m;
        std::set<std::pair<std::size_t, std::size_t>> chunks;
        tasks.parallel_for(hits.size(), 1000, [&](std::size_t b, std::size_t e) {
            for (std::size_t i = b; i < e; ++i) ++hits[i];
            std::lock_guard lock(m);
            chunks.emplace(b, e);
        });
        expect(std::ranges::all_of(hits, [](int h) { return h == 1; }));
        expect(chunks.size() == 11);
        expect(chunks.rbegin()->second == 10007);
    };

    "nested parallel_for from a worker"_test = [] {
        omui::Tasks tasks(4);
        std::atomic<int> sum = 0;
        tasks.parallel_for(8, 1, [&](std::size_t, std::size_t) {
            tasks.parallel_for(100, 10, [&](std::size_t b, std::size_t e) { sum += static_cast<int>(e - b); });
        });
        expect(eq(sum.load(), 800));
    };

    "a frame's fan-out wakes one helper fewer than its chunks, never more than the crew's width"_test = [] {
        omui::Tasks tasks(16);
        const unsigned width = tasks.frame_width();
        const auto fan_out = [&](std::size_t chunks) {
            std::vector<int> hits(chunks, 0);
            const omui::FanOutStats before = tasks.frame_stats();
            tasks.parallel_for(chunks, 1, [&](std::size_t begin, std::size_t end) {
                for (std::size_t i = begin; i < end; ++i) ++hits[i];
            }, omui::Priority::frame);
            const omui::FanOutStats after = tasks.frame_stats();
            expect(std::ranges::all_of(hits, [](int hit) { return hit == 1; })) << std::format("{} chunks, each once", chunks);
            return after.wakes - before.wakes;
        };
        if (tasks.threads() == 1) {  // the Web: the page's thread runs every chunk
            expect(eq(fan_out(100), std::uint64_t{0}));
            return;
        }
        expect(eq(width, std::min(16u, omui::frame_width_limit)));
        expect(eq(fan_out(1), std::uint64_t{0})) << "one chunk: the caller's";
        expect(eq(fan_out(3), std::uint64_t{2}));
        expect(eq(fan_out(100), std::uint64_t{width - 1}));
        expect(eq(fan_out(2), std::uint64_t{1})) << "the same helper first";
        expect(tasks.frame_stats().helpers <= width - 1);
    };

    "a frame's fan-out from inside one, or beside another, is run by its caller"_test = [] {
        omui::Tasks tasks(8);
        std::atomic<int> sum = 0;
        const omui::FanOutStats before = tasks.frame_stats();
        tasks.parallel_for(4, 1, [&](std::size_t, std::size_t) {
            tasks.parallel_for(10, 1, [&](std::size_t b, std::size_t e) { sum += static_cast<int>(e - b); }, omui::Priority::frame);
        }, omui::Priority::frame);
        expect(eq(sum.load(), 40));
        if (tasks.threads() > 1) expect(tasks.frame_stats().alone - before.alone >= 4) << "the four inner fan-outs ran alone";
        // Two threads fanning out at once: each gets every chunk once.
        std::atomic<int> left = 0, right = 0;
        std::jthread other([&] {
            for (int round = 0; round < 200; ++round)
                tasks.parallel_for(16, 1, [&](std::size_t b, std::size_t e) { left += static_cast<int>(e - b); }, omui::Priority::frame);
        });
        for (int round = 0; round < 200; ++round)
            tasks.parallel_for(16, 1, [&](std::size_t b, std::size_t e) { right += static_cast<int>(e - b); }, omui::Priority::frame);
        other.join();
        expect(eq(left.load(), 3200) && eq(right.load(), 3200));
    };

    "spawn, cancel, wait"_test = [] {
        omui::Tasks tasks(2);
        std::atomic<int> done = 0;
        auto f = tasks.spawn([&](std::stop_token) { done += 1; });
        f.wait();
        expect(eq(done.load(), 1));
        std::atomic<bool> stopped = false;
        if (tasks.threads() == 1) {
            // The Web host executes spawn synchronously. Cancellation has to
            // be requested during that call; a later statement cannot run yet.
            auto g = tasks.spawn([&](std::stop_token token) {
                tasks.cancel_all();
                stopped = token.stop_requested();
            });
            g.wait();
            expect(stopped.load());
            auto next = tasks.spawn([](std::stop_token token) { expect(!token.stop_requested()); });
            next.wait();
            tasks.wait_idle();
            return;
        }
        auto g = tasks.spawn([&](std::stop_token t) {
            while (!t.stop_requested()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            stopped = true;
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        tasks.cancel_all();
        g.wait();
        expect(stopped.load());
        tasks.wait_idle();
    };

    "the UI queue takes posts from any thread"_test = [] {
        omui::UiQueue q;
        omui::Tasks tasks(4);
        tasks.parallel_for(4, 1, [&](std::size_t begin, std::size_t end) {
            for (auto worker = begin; worker < end; ++worker)
                for (int i = 0; i < 250; ++i) q.post([] {});
        });
        std::size_t ran = 0;
        while (q.approximate_size() > 0) ran += q.drain();
        expect(eq(ran, std::size_t{1000}));
        int order = 0;
        q.post([&] { order = order * 10 + 1; });
        q.post([&] { order = order * 10 + 2; q.post([&] { order = order * 10 + 3; }); });
        expect(eq(q.drain(), std::size_t{2}), std::source_location::current());
        expect(eq(order, 12));
        expect(eq(q.drain(), std::size_t{1}));
        expect(eq(order, 123));
    };

    "what outlives the queue posts to it while it is there, and to nothing after"_test = [] {
        omui::UiQueue::Poster to;
        expect(!to.post([] {}));
        int ran = 0;
        {
            omui::UiQueue q;
            to = q.poster();
            expect(to.post([&] { ++ran; }));
            expect(eq(q.drain(), std::size_t{1}));
        }
        expect(!to.post([&] { ++ran; }) && eq(ran, 1));
    };

    "a post wakes the host whose loop sleeps, on the thread that posts, its work already in"_test = [] {
        omui::UiQueue q;
        std::atomic<std::size_t> woken = 0, seen = 0;
        q.on_post([&] { ++woken, seen += q.approximate_size() > 0; });
        std::jthread([&] { q.post([] {}); }).join();
        q.post([] {});
        expect(eq(woken.load(), std::size_t{2}) && eq(seen.load(), std::size_t{2}));
        q.on_post({});
        q.post([] {});
        expect(eq(woken.load(), std::size_t{2}));
        expect(eq(q.drain(), std::size_t{3}));
    };
}};
