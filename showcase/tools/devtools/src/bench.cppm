// showcase.devtools.bench — the comparisons with the best of each field, driven (bench/competitors; moved
// from its run.sh, D-206). Our side is built natively and for wasm32-emscripten (showcase.bench.competitors); the
// competitors' own runtimes — GSAP, Skia and resvg in node, ThorVG and rlottie through their Python
// bindings — are installed at their pinned versions in target/bench-competitors and run as programs. The Web's
// sides run in the same node, so the same V8.
//
// Without rounds: every comparison three times, printed (the README's tables). With rounds: the lead ledger
// (Part 2 plan §2.2, D-135) — our side and theirs alternating round after round in this one run, each line a
// sample (mlibs.devtools.lead), each metric judged by the ratio a round, the ledger and its pages written.
//
// `apps` (C1, N2; lead design §2a.1): whole applications side by side — omui's in each world, Slint's, Flutter's
// and NSH's — built at pinned versions (bench/competitors/apps), each launched in a window of an X server of
// the harness's own and measured from outside its process: start to the first presented frame (cold and warm),
// memory at rest (private dirty, USS, PSS, RSS), the processor and the frames at rest, a click to the next
// presented frame; the program's and the package's bytes. Rounds alternate the sides; the ledger judges them.
export module showcase.devtools.bench;

import std;
import mcpplibs.cmdline;
import mcpplibs.os;

export namespace showcase::devtools::bench {

struct Options {
    int rounds = 0;        // 0: the tables
    bool dry_run = false;  // with rounds: the verdicts printed, nothing written
    std::string key;       // with rounds: only the sides of this comparison (`switch-1000`); empty: every one
};

// The run's exit status, or why it could not run.
[[nodiscard]] std::expected<int, std::string> competitors(const std::filesystem::path& root, const Options& options);

// Material 3's controls in four states captured from their page
// (bench/competitors/compare/material3, once its bundle is built) into
// OUT/<control>-<state>.png: the exit status, or why it could not run.
[[nodiscard]] std::expected<int, std::string> material3(const std::filesystem::path& root,
                                                        const std::filesystem::path& out);

// The markdown corpus: what people wrote in the repository (docs/, site/content/, each file in path order,
// joined by a blank line), repeated until it is at least `size` bytes.
[[nodiscard]] std::string corpus(const std::filesystem::path& root, std::size_t size = std::size_t{1} << 20);

// `bench apps`: its command line, and the run (its exit status).
[[nodiscard]] mcpplibs::cmdline::App apps_command_line();
[[nodiscard]] int apps(const std::filesystem::path& root, const mcpplibs::cmdline::ParsedArgs& given);

// `bench windows` (EN2, D-187): a game's window (Quay's, Kiln's; bench/windows.bench.xdef.json) on this machine's own
// display, played by its agent endpoint and measured from outside its process — the intervals between its presented
// frames, its processor, the GPU's share it keeps busy — with its own trace beside them as a diagnostic.
[[nodiscard]] mcpplibs::cmdline::App windows_command_line();
[[nodiscard]] int windows(const std::filesystem::path& root, const mcpplibs::cmdline::ParsedArgs& given);

// `bench sites` (ST7): sites of documents side by side — oweb's beside VitePress's, Astro Starlight's and mdBook's —
// one corpus built by each at its pin (bench/competitors/sites), the build timed, what is written measured,
// each route visited cold in headless Chromium with scripts on and off. Its command line, and the run.
[[nodiscard]] mcpplibs::cmdline::App sites_command_line();
[[nodiscard]] int sites(const std::filesystem::path& root, const mcpplibs::cmdline::ParsedArgs& given);

// What `pmap -XX` says a process holds, in bytes: its totals line read by the header's names.
struct Memory {
    std::uint64_t rss = 0, pss = 0, uss = 0, private_dirty = 0, swap = 0;
};
[[nodiscard]] std::optional<Memory> memory_of(std::string_view pmap_output);

// The context switches a second of a process's threads (`pidstat -w -t`'s averages, voluntary and not).
[[nodiscard]] std::optional<double> switches_of(std::string_view pidstat_output);
// The threads that woke in it, each its switches a second: the process's first thread (TID = TGID) as "main", the
// others by name (a thread no one named has the program's name: a driver's, a library's).
[[nodiscard]] std::map<std::string, double> waking_of(std::string_view pidstat_output);

// Each thread's share of a core between two readings of a process's threads (mcpplibs.os's process::threads), in
// percent over `seconds`: "main" for the first thread (its id the process's), the others by name (its first word, as
// pidstat gives it), those that ran.
[[nodiscard]] std::map<std::string, double> cpu_by_thread(const std::vector<mcpplibs::os::process::thread_info>& before,
                                                          const std::vector<mcpplibs::os::process::thread_info>& after, std::uint64_t pid,
                                                          double seconds);

// --- the person's pointer on a desktop (closing design GP3) -------------------------------
//
// `bench apps` on this machine's own display uses the real pointer only where nothing else does the
// work — a click, and the wheel over another program's list —, only while the person is away from
// the machine, once it has lain still, and puts it back at once. Any input the harness did not send
// ends a borrowing. A sample taken while the person had the pointer on the window, or moved it, is
// left out and counted.

// The pointer as it is read: where it is, the root's child under it (0: none), the buttons held
// (bit 0: the first).
struct PointerAt {
    std::int32_t x = 0, y = 0;
    std::uint32_t over = 0;
    std::uint32_t held = 0;
};

// The pointer's reader, mover and first button (the display's; a test's own), and the clock it is
// timed by.
struct Hand {
    std::function<std::optional<PointerAt>()> at;
    std::function<void(std::int32_t x, std::int32_t y)> move;
    std::function<void(bool down)> button;
    std::function<std::chrono::steady_clock::time_point()> now;
    std::function<void(std::chrono::milliseconds)> pause;
    // Since the server's last input from any device, its own XTEST events among them; none where
    // the server cannot say (or no person is there: the harness's own server).
    std::function<std::optional<std::chrono::milliseconds>()> idle;
    // Since the harness last sent input; none where it never did.
    std::function<std::optional<std::chrono::milliseconds>()> since_sent;
};

// Whether someone else has given input since the harness last did: the server's last input is
// younger than the harness's last event, by more than a tenth of a second.
[[nodiscard]] bool other_input(const Hand& hand);

// Whether the person is away: the server has had no input for `needed`. The harness's own input
// resets the server's counter, so once they were seen to be away, what says they are back is input
// the harness did not send (`other_input`, or `back`: a pointer not where it was left, a button).
class Away {
public:
    // Always away where `needed` is nothing (no person there); never where the server cannot say.
    [[nodiscard]] bool look(const Hand& hand, std::chrono::milliseconds needed);
    void back() {
        away_ = false;
    }
private:
    bool away_ = false;
};

// Waits, looking every second, until the person is away. `say` is told how long the server has had
// no input, at the first look and every ten minutes. False at once where the server cannot say.
[[nodiscard]] bool wait_away(const Hand& hand, Away& away, std::chrono::milliseconds needed,
                             const std::function<void(std::chrono::milliseconds idle)>& say);

// Since when the pointer has lain where it is with no button held, as far as it was looked at.
class Stillness {
public:
    void look(const PointerAt& at, std::chrono::steady_clock::time_point now);
    // Whether it has lain still for `span` by `now` (never before the first look).
    [[nodiscard]] bool lasted(std::chrono::milliseconds span,
                              std::chrono::steady_clock::time_point now) const;
private:
    std::optional<PointerAt> last_;
    std::chrono::steady_clock::time_point since_{};
};

// Waits, looking every 20 ms, until the pointer has lain still for `still` with `window` not under
// it (0: whatever is under it), at most `limit`: where it lies then, which is what `Borrowed` gives
// it back to; none if it never did.
[[nodiscard]] std::optional<PointerAt> wait_still(const Hand& hand, Stillness& stillness,
                                                  std::uint32_t window,
                                                  std::chrono::milliseconds still,
                                                  std::chrono::milliseconds limit);

// The pointer borrowed from where it lay: moved, pressed, and given back — unless the person has
// moved it or holds a button meanwhile, then it stays as they have it. A button pressed here is let
// go here, however the borrowing ends.
class Borrowed {
public:
    Borrowed(const Hand& hand, PointerAt from) : hand_(hand), from_(from) {}
    Borrowed(const Borrowed&) = delete;
    Borrowed& operator=(const Borrowed&) = delete;
    ~Borrowed();
    void put(std::int32_t x, std::int32_t y);
    void press();
    void release();
    // Still where it was put, no button of the person's held, no other input since the harness's
    // last and, where `window` is not 0, that window under it.
    [[nodiscard]] bool untouched(std::uint32_t window = 0) const;
    void give_back();
private:
    const Hand& hand_;
    PointerAt from_;
    std::optional<std::pair<std::int32_t, std::int32_t>> put_;
    bool pressed_ = false;
};

// What the pointer did over a span of watching: whether it moved, and whether it was ever on the
// window.
struct Sight {
    std::optional<PointerAt> first;
    bool moved = false, on_window = false;
    void look(const PointerAt& at, std::uint32_t window);
};

// --- the person's keyboard on a desktop
// -----------------------------------------------------------
//
// A test window does not ask for the keyboard: omui's sides are started with OMUI_OPEN_AT, which
// their host honours. Another program's cannot be told so: when its window takes the keyboard, the
// window that had it is given it back, once.
class Keyboard {
public:
    // `active`: the window the window manager says is active now (0: none); `programs`: whether it
    // is the program's under test. The window to make active again, the person's, the one time the
    // program has taken the keyboard from one.
    [[nodiscard]] std::optional<std::uint32_t> look(std::uint32_t active, bool programs);
    [[nodiscard]] bool given_back() const {
        return given_;
    }
private:
    std::uint32_t persons_ = 0;
    bool given_ = false;
};

// The controls (compare set `components`): ours from the components' quality lab, Material 3's from @material/web in
// the same four states, cells and background; both under target/compare-material/{omui,material3}/<control>.png.
[[nodiscard]] int materials_controls(const std::filesystem::path& root);

}  // namespace showcase::devtools::bench
