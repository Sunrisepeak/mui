// showcase-devtools bench apps: what is read of a process from outside it — pmap's totals by the
// header's names (private dirty, USS = private clean + dirty, PSS, RSS), pidstat's context switches
// a second summed over the threads — and the pictures' hash and uniformity the start is judged by.
// Launching real windows is the command's own run (it needs an X server and the competitors'
// builds), not this test's. And the borrowing of a desktop's pointer (GP3), with a pointer and a
// clock of the test's own: waited for, given back, left where its person moved it.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import showcase.devtools.bench;
import omui.devtools.x11;

using namespace mcpplibs::mtest;
namespace bench = showcase::devtools::bench;
namespace x11 = omui::devtools::x11;

namespace {

// pmap -XX's shape (procps-ng 4.0.4): the header, a mapping, the rule, the totals in KiB.
constexpr std::string_view pmap_output =
    "1234:   ./omui-bench-hello\n"
    "         Address Perm   Offset Device    Inode  Size KernelPageSize MMUPageSize   Rss   Pss "
    "Pss_Dirty Shared_Clean Shared_Dirty Private_Clean "
    "Private_Dirty Referenced Anonymous KSM LazyFree AnonHugePages ShmemPmdMapped FilePmdMapped "
    "Shared_Hugetlb Private_Hugetlb Swap SwapPss Locked "
    "THPeligible ProtectionKey              VmFlags Mapping\n"
    "    5d1a0000 r--p 00000000  103:05 13108653   192              4           4   192    23      "
    "   0          192            0             0 "
    "            0        192         0   0        0             0              0             0    "
    "          0               0    0       0      0 "
    "          0             0          rd mr mw me sd omui-bench-hello\n"
    "                                               ===== ============== =========== ===== ===== "
    "========= ============ ============ ============= "
    "============= ========== ========= === ======== ============= ============== ============= "
    "============== =============== ==== ======= ====== "
    "=========== ============= \n"
    "                                               30640            888         888 22624 17235   "
    "  14636         5808            0          2180 "
    "        14636      22500     14636   0        0             0              0             0    "
    "          0               0    8       0      0 "
    "          0             0 KB \n";

constexpr std::string_view pidstat_output =
    "Linux 6.8.0 (host)  11/19/2026  _x86_64_  (32 CPU)\n"
    "\n"
    "10:16:11 AM   UID      TGID       TID   cswch/s nvcswch/s  Command\n"
    "10:16:16 AM  1000      4242         -      2.00      0.20  omui\n"
    "10:16:16 AM  1000         -      4242      2.00      0.20  |__omui\n"
    "10:16:16 AM  1000         -      4250      1.00      0.40  |__omui-render\n"
    "Average:     1000      4242         -      2.00      0.20  omui\n"
    "Average:     1000         -      4242      2.00      0.20  |__omui\n"
    "Average:     1000         -      4250      1.00      0.40  |__omui-render\n";

// A pointer and a clock of the test's own: `person` is what its person does as the clock passes.
// The server's idle counter is reset by any input, the harness's own among them.
struct Desk {
    bench::PointerAt at{.x = 100, .y = 200};
    std::chrono::steady_clock::time_point time{}, last_input{};
    std::optional<std::chrono::steady_clock::time_point> last_sent;
    std::function<void(Desk&, std::chrono::milliseconds)> person;
    std::chrono::milliseconds passed{0};
    std::vector<std::pair<std::int32_t, std::int32_t>> moves;
    std::vector<bool> presses;

    // The person presses a key: input the server counts, nothing on the screen's pointer.
    void types() {
        last_input = time;
    }
    void passes(std::chrono::milliseconds span) {
        time += span;
        passed += span;
    }
    void sends() {
        last_sent = last_input = time;
    }

    bench::Hand hand() {
        return {.at = [this] { return std::optional{at}; },
                .move =
                    [this](std::int32_t x, std::int32_t y) {
                        at.x = x, at.y = y;
                        sends();
                        moves.emplace_back(x, y);
                    },
                .button =
                    [this](bool down) {
                        at.held = down ? at.held | 1u : at.held & ~1u;
                        sends();
                        presses.push_back(down);
                    },
                .now = [this] { return time; },
                .pause =
                    [this](std::chrono::milliseconds span) {
                        passes(span);
                        if (person)
                            person(*this, passed);
                    },
                .idle = [this]() -> std::optional<std::chrono::milliseconds> {
                    return std::chrono::duration_cast<std::chrono::milliseconds>(time - last_input);
                },
                .since_sent = [this]() -> std::optional<std::chrono::milliseconds> {
                    if (!last_sent)
                        return std::nullopt;
                    return std::chrono::duration_cast<std::chrono::milliseconds>(time - *last_sent);
                }};
    }
};

using Moves = std::vector<std::pair<std::int32_t, std::int32_t>>;

}  // namespace

static UTest cases{
    "devtools.bench.apps", [] {
        "pmap's totals are read by the header's names: RSS, PSS, USS (private clean and dirty), private dirty, swap"_test =
            [] {
                const auto memory = bench::memory_of(pmap_output);
                expect(fatal(memory.has_value()));
                expect(eq(memory->rss, std::uint64_t{22624} * 1024));
                expect(eq(memory->pss, std::uint64_t{17235} * 1024));
                expect(eq(memory->uss, std::uint64_t{2180 + 14636} * 1024))
                    << "USS = private clean + private dirty";
                expect(eq(memory->private_dirty, std::uint64_t{14636} * 1024));
                expect(eq(memory->swap, std::uint64_t{8} * 1024));
            };

        "a pmap without its totals or its names says nothing"_test = [] {
            expect(!bench::memory_of("1234: ./x\n").has_value());
            expect(!bench::memory_of("  Address Perm Offset Device Inode Size Rss\n 1 2 KB\n")
                        .has_value())
                << "no PSS or private columns";
        };

        "pidstat: the threads' averages summed (voluntary and not); the process's own line and the per-second lines left out"_test =
            [] {
                const auto switches = bench::switches_of(pidstat_output);
                expect(fatal(switches.has_value()));
                expect(std::abs(*switches - 3.6) < 1e-9) << *switches;
                expect(!bench::switches_of("Linux 6.8.0\n").has_value());
                // Which threads woke: the first thread as "main" (by its TID, the process's), the others by name.
                const auto waking = bench::waking_of(pidstat_output);
                expect(waking.size() == 2 && std::abs(waking.at("main") - 2.2) < 1e-9 && std::abs(waking.at("omui-render") - 1.4) < 1e-9)
                    << waking.size();
            };

        "a thread no one named is not the main thread: the first thread by its TID, the others by name"_test = [] {
            // NVIDIA's Vulkan driver starts a thread in vkCreateDevice that has the program's name and wakes every 10 ms.
            constexpr std::string_view unnamed =
                "Average:     1000      4242         -    100.00      0.00  omui\n"
                "Average:     1000         -      4242      0.20      0.00  |__omui\n"
                "Average:     1000         -      4260     99.20      0.00  |__omui\n"
                "Average:     1000         -      4258     10.00      0.00  |__[vkrt] Analysis\n";
            const auto waking = bench::waking_of(unnamed);
            expect(std::abs(waking.at("main") - 0.2) < 1e-9 && std::abs(waking.at("omui") - 99.2) < 1e-9) << waking.size();
        };

        "each thread's processor time at rest: the first thread as main, the others by their first word, a new thread in full"_test = [] {
            using mcpplibs::os::process::thread_info;
            const std::vector<thread_info> before{{4242, "omui", 1'000'000'000}, {4260, "omui", 0}},
                after{{4242, "omui", 1'000'000'000}, {4260, "omui", 20'000'000}, {4270, "[vkrt] Analysis", 5'000'000}};
            const auto share = bench::cpu_by_thread(before, after, 4242, 5.0);
            expect(!share.contains("main")) << "the main thread did not run";
            expect(std::abs(share.at("omui") - 0.4) < 1e-9) << "20 ms in 5 s";
            expect(std::abs(share.at("[vkrt]") - 0.1) < 1e-9) << "a thread started meanwhile, all of its time";
        };

        "the pointer is waited for until it has lain still off the window, and not moved"_test =
            [] {
                using namespace std::chrono_literals;
                Desk desk;
                // Its person moves it for 500 ms, then lets it lie.
                desk.person = [](Desk& on, std::chrono::milliseconds passed) {
                    if (passed <= 500ms)
                        on.at.x += 3;
                };
                const auto hand = desk.hand();
                bench::Stillness stillness;
                const auto from = bench::wait_still(hand, stillness, 0, 1000ms, 10s);
                expect(fatal(from.has_value()));
                expect(desk.passed >= 1500ms && desk.passed <= 1600ms)
                    << desk.passed.count() << "a second of stillness after the last motion";
                expect(desk.moves.empty()) << "waiting moves nothing";
                // Still already, and looked at: the next borrowing does not wait again.
                desk.passed = 0ms;
                expect(bench::wait_still(hand, stillness, 0, 1000ms, 10s).has_value() &&
                       desk.passed == 0ms);
            };

        "… and given up where its person holds a button, never stops or has it on the window"_test =
            [] {
                using namespace std::chrono_literals;
                Desk held;
                held.at.held = 1;
                bench::Stillness first;
                expect(!bench::wait_still(held.hand(), first, 0, 100ms, 2s).has_value());
                expect(held.passed >= 2000ms);
                Desk restless;
                restless.person = [](Desk& on, std::chrono::milliseconds) { on.at.y += 1; };
                bench::Stillness second;
                expect(!bench::wait_still(restless.hand(), second, 0, 100ms, 2s).has_value());
                Desk over;
                over.at.over = 42;
                bench::Stillness third;
                expect(!bench::wait_still(over.hand(), third, 42, 100ms, 2s).has_value())
                    << "it lies on the window";
                expect(bench::wait_still(over.hand(), third, 7, 100ms, 2s).has_value());
                expect(held.moves.empty() && restless.moves.empty() && over.moves.empty());
            };

        "a borrowed pointer goes back to where it lay, with the button it pressed let go"_test =
            [] {
                Desk desk;
                const auto hand = desk.hand();
                {
                    bench::Borrowed borrowed(hand, desk.at);
                    borrowed.put(400, 109);
                    desk.at.over = 42;
                    expect(borrowed.untouched(42) && !borrowed.untouched(7));
                    borrowed.press();
                    expect(borrowed.untouched(42)) << "its own press is not the person's";
                    // … left early, as on an error
                }
                expect(desk.presses == std::vector<bool>{true, false});
                expect(desk.moves == Moves{{400, 109}, {100, 200}});
            };

        "… and stays where its person moved it, or while they hold a button"_test = [] {
            Desk moved;
            const auto first = moved.hand();
            {
                bench::Borrowed borrowed(first, moved.at);
                borrowed.put(400, 109);
                moved.at.x = 403;
                expect(!borrowed.untouched());
            }
            expect(moved.moves == Moves{{400, 109}}) << "not warped back under the person's hand";
            Desk dragging;
            const auto second = dragging.hand();
            {
                bench::Borrowed borrowed(second, dragging.at);
                borrowed.put(400, 109);
                dragging.at.held = 2;
                expect(!borrowed.untouched());
            }
            expect(dragging.moves == Moves{{400, 109}});
            Desk never;
            const auto third = never.hand();
            { bench::Borrowed borrowed(third, never.at); }
            expect(never.moves.empty()) << "never moved: nothing to give back";
        };

        "a borrowing needs the person away: no input for long enough, our own input not counted as theirs"_test =
            [] {
                using namespace std::chrono_literals;
                Desk desk;
                const auto hand = desk.hand();
                bench::Away away;
                desk.passes(5min);
                expect(!away.look(hand, 10min)) << "five minutes are not ten";
                desk.passes(5min);
                expect(away.look(hand, 10min));
                desk.sends();  // the harness clicks: the server's counter starts again
                desk.passes(2s);
                expect(away.look(hand, 10min)) << "our own input is not the person's";
                desk.types();
                desk.passes(1s);
                expect(!away.look(hand, 10min)) << "a key they pressed, the pointer where it was";
                desk.passes(10min);
                expect(away.look(hand, 10min)) << "gone again";
                away.back();
                desk.sends();
                expect(!away.look(hand, 10min)) << "seen back: ten minutes again";
                expect(away.look(hand, 0ms)) << "the harness's own server has no person";
            };

        "… waited for, saying how long it has been, and never taken where the server cannot say"_test =
            [] {
                using namespace std::chrono_literals;
                Desk desk;
                desk.person = [](Desk& on, std::chrono::milliseconds passed) {
                    if (passed <= 3min)
                        on.types();
                };
                const auto hand = desk.hand();
                bench::Away away;
                std::vector<std::chrono::milliseconds> said;
                expect(bench::wait_away(hand, away, 10min, [&](std::chrono::milliseconds idle) {
                    said.push_back(idle);
                }));
                expect(desk.passed >= 13min && desk.passed < 13min + 5s) << desk.passed.count();
                expect(said.size() == 2) << said.size() << "at the first look, and ten minutes on";
                expect(desk.moves.empty() && desk.presses.empty()) << "waiting sends nothing";
                bench::Hand silent = desk.hand();
                silent.idle = [] { return std::optional<std::chrono::milliseconds>{}; };
                bench::Away unknown;
                expect(!unknown.look(silent, 10min));
                expect(!bench::wait_away(silent, unknown, 10min, [](std::chrono::milliseconds) {}));
            };

        "input we did not send ends a borrowing: the sample is not taken, the pointer goes back where it was"_test =
            [] {
                using namespace std::chrono_literals;
                Desk desk;
                const auto hand = desk.hand();
                {
                    bench::Borrowed borrowed(hand, desk.at);
                    borrowed.put(400, 109);
                    desk.passes(500ms);
                    expect(borrowed.untouched()) << "only time has passed";
                    desk.types();
                    desk.passes(20ms);
                    expect(!borrowed.untouched()) << "a key is input too";
                    expect(bench::other_input(hand));
                }
                expect(desk.moves == Moves{{400, 109}, {100, 200}})
                    << "they did not move it: it goes back";
            };

        "a span watched says whether the pointer moved or was on the window"_test = [] {
            bench::Sight sight;
            sight.look({.x = 10, .y = 10, .over = 3}, 42);
            sight.look({.x = 10, .y = 10, .over = 3}, 42);
            expect(!sight.moved && !sight.on_window);
            sight.look({.x = 11, .y = 10, .over = 3}, 42);
            expect(sight.moved && !sight.on_window);
            sight.look({.x = 11, .y = 10, .over = 42}, 42);
            expect(sight.on_window);
            bench::Sight none;
            none.look({.x = 1, .y = 1, .over = 0}, 0);
            expect(!none.on_window) << "no window yet: not on it";
        };

        "the keyboard goes back to the person's window, the one time the program takes it"_test =
            [] {
                bench::Keyboard keyboard;
                expect(!keyboard.look(0x10, false).has_value()) << "the person's: watched";
                expect(!keyboard.look(0x11, false).has_value()) << "they moved to another";
                const auto back = keyboard.look(0x20, true);
                expect(fatal(back.has_value()));
                expect(eq(*back, std::uint32_t{0x11})) << "the window that had it last";
                expect(!keyboard.look(0x20, true).has_value()) << "once";
                expect(keyboard.given_back());
                bench::Keyboard nobody;
                (void)nobody.look(0, false);
                expect(!nobody.look(0x20, true).has_value() && !nobody.given_back())
                    << "no window had it: nothing to give it to";
                bench::Keyboard shell;
                (void)shell.look(0x10, false);
                (void)shell.look(0, false);
                expect(eq(shell.look(0x20, true).value_or(0), std::uint32_t{0x10}))
                    << "nothing active for a moment does not forget whose it was";
            };

        "a picture's hash ignores the unused byte; a cleared window is uniform, a drawn one is not"_test =
            [] {
                const std::vector<std::uint32_t> cleared(64, 0x00f8f9fau),
                    with_pad(64, 0xfff8f9fau);
                std::vector<std::uint32_t> drawn = cleared;
                drawn[17] = 0x00101828u;
                expect(x11::uniform(cleared) && !x11::uniform(drawn));
                expect(eq(x11::hash(cleared), x11::hash(with_pad)))
                    << "X's 32-bit pixels carry a byte nothing draws";
                expect(x11::hash(cleared) != x11::hash(drawn));
            };

        "a desktop's display is authorised by the session's cookie: this machine's entry for the display, else a wildcard's"_test =
            [] {
                // Xauthority's entries: a family (big-endian), then the address, the display's
                // number, the scheme and its data, each counted by two big-endian bytes.
                const auto entry = [](std::uint16_t family, std::string_view address,
                                      std::string_view number, std::string_view name,
                                      std::string_view data) {
                    std::string out{static_cast<char>(family >> 8), static_cast<char>(family & 0xff)};
                    for (const std::string_view part : {address, number, name, data}) {
                        out += static_cast<char>(part.size() >> 8);
                        out += static_cast<char>(part.size() & 0xff);
                        out += part;
                    }
                    return out;
                };
                const std::string file =
                    entry(256, "other-pc", "1", "MIT-MAGIC-COOKIE-1", "AAAA") +
                    entry(65535, "", "", "MIT-MAGIC-COOKIE-1", "WILD") +
                    entry(256, "this-pc", "0", "MIT-MAGIC-COOKIE-1", "ZERO") +
                    entry(256, "this-pc", "1", "XDM-AUTHORIZATION-1", "XDMX") +
                    entry(256, "this-pc", "1", "MIT-MAGIC-COOKIE-1", "MINE");
                expect(eq(x11::cookie(file, 1, "this-pc").value_or("none"), std::string("MINE")));
                expect(eq(x11::cookie(file, 0, "this-pc").value_or("none"), std::string("ZERO")));
                expect(eq(x11::cookie(file, 7, "this-pc").value_or("none"), std::string("WILD")))
                    << "no entry of this machine's for :7: the wildcard's";
                expect(eq(x11::cookie(file, 1, "third-pc").value_or("none"), std::string("WILD")))
                    << "another host's local entry is not this machine's";
                expect(!x11::cookie("", 1, "this-pc").has_value());
                expect(!x11::cookie(file.substr(0, 9), 1, "this-pc").has_value())
                    << "a cut-off file says nothing";
            };
    }};
