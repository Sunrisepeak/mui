module showcase.bench;

import std;
import omui.core;
import omui.view;
import omui.hanim;
import omui.semantic;
import omui.accessibility;
import mrender.vector;
import mrender.raster;
import mlibs.text;
import mlibs.text.harfbuzz;
import mlibs.trace;
import omui.ui.base;
import omui.host.headless;
import hanim.core;
import mlibs.markdown;
import omui.ui.canvas;
import omui.ui.canvas.kit;
import omui.ui.graph;
import meng.agent;
import mlibs.statechart;
import mlibs.expr;
import omui.gallery.markdown_wall;
import omui.gallery.style_gallery;
import omui.theme.styles;
import mlibs.rhi;
import mrender.rhi.sdl;
import mrender.text;
import mcpplibs.os;

namespace omui {  // names this file uses unqualified, from their owner
using mlibs::log::Log;
using mlibs::log::set_log_filter;
using mlibs::log::warn;
}

namespace showcase::bench {

using namespace omui;  // the framework measured here, its names unqualified

namespace {

// The processor this process has used, every thread (ms): what a frame's fan-out costs beside its time.
double processor_ms() {
    const auto used = mcpplibs::os::process::resources();
    return used ? std::chrono::duration<double, std::milli>(used->user + used->system).count() : 0.0;
}

// A frame's processor on every thread to the end of a 3 ms rest after it (untimed), as a 120 Hz window rests between
// frames: what the threads spend after the frame, looking for work, is the frame's (red 160).
template <class Draw>
void framed(State& s, Draw&& draw) {
    const FanOutStats before = Tasks::shared().frame_stats();
    const double      used = processor_ms();
    draw();
    s.pause();
    std::this_thread::sleep_for(std::chrono::milliseconds(3));
    s.counter("cpu_ms", processor_ms() - used);
    s.counter("wakes", static_cast<double>(Tasks::shared().frame_stats().wakes - before.wakes));
    s.resume();
}

// The page of `ui/input/events-10k`: rows of focusable boxes with names and nothing to do when pressed, so what a
// frame of its input costs is the input's own; and the events, a hundred a frame — of every ten, six moves, a
// press, its release and a key down and up (one the boxes do not take).
struct InputPage {
    static constexpr std::size_t rows = 25, across = 12, events = 10'000, a_frame = 100;
    Runtime rt{RuntimeOptions{.size = {1280, 800}, .stages = Stages::layout}};
    std::vector<FrameInput> frames;

    InputPage() {
        std::vector<Element> all;
        for (std::size_t r = 0; r < rows; ++r) {
            std::vector<Element> cells;
            for (std::size_t c = 0; c < across; ++c) {
                const std::string name = std::format("c{}-{}", r, c);
                cells.push_back(box({.id = name, .width = 96, .height = 26, .label = name}).prop("focusable", Source{Value(true), {}, {}}));
            }
            all.push_back(row({.id = std::format("row{}", r), .gap = 4}, std::move(cells)));
        }
        rt.mount("main", column({.id = "page", .padding = 8, .gap = 4}, std::move(all)));
        (void)rt.frame({});
        frames.resize(events / a_frame);
        std::size_t n = 0;
        for (FrameInput& frame : frames) {
            frame.events.reserve(a_frame);
            for (std::size_t i = 0; i < a_frame; i += 10, ++n) {
                // A walk over the page: mostly to the next box, a row down now and then.
                const Point at{56.0f + static_cast<float>((n * 7) % across) * 100.0f, 21.0f + static_cast<float>((n * 3) % rows) * 30.0f};
                for (std::size_t m = 0; m < 6; ++m)
                    frame.events.emplace_back(PointerEvent{.position = {at.x + static_cast<float>(m) * 4.0f, at.y}});
                frame.events.emplace_back(PointerEvent{.kind = PointerKind::down, .position = at, .button = MouseButton::left, .buttons = 1});
                frame.events.emplace_back(PointerEvent{.kind = PointerKind::up, .position = at, .button = MouseButton::left});
                frame.events.emplace_back(KeyEvent{.key = Key::a});
                frame.events.emplace_back(KeyEvent{.kind = KeyKind::up, .key = Key::a});
            }
        }
    }
};

class PlaybackStage final : public mlibs::pipeline::Stage {
public:
    explicit PlaybackStage(animation::Playback& playback):playback_(playback){}
    std::vector<mlibs::pipeline::Port> reads() const override {
        return {mlibs::pipeline::port<FrameTree>(std::string(frame_resource::tree)),mlibs::pipeline::port<FrameLayout>(std::string(frame_resource::layout))};
    }
    std::vector<mlibs::pipeline::Port> writes() const override {return {mlibs::pipeline::port<FrameTree>(std::string(frame_resource::tree))};}
    std::expected<void,std::string> run(mlibs::pipeline::Context&) override {
        if(auto result=playback_.update();!result)return std::unexpected("Hanim host update failed");
        return {};
    }
private:
    animation::Playback& playback_;
};

constexpr Size        full_hd{1920, 1080};
constexpr std::size_t columns = 14;
constexpr std::size_t card_rows = 12;
constexpr std::size_t card_count = columns * card_rows;  // 168 cards of 6 nodes: 1008, and the frame around them

// M1 ⑤'s dashboard: every card has a title, an action, a value and a bar.
// A graph of `nodes` in a grid of twenty a row, each with an edge to the next and the rest to one a row down.
Value mesh_of_nodes(int nodes, int edges) {
    Value::List held, joined;
    for (int i = 0; i < nodes; ++i)
        held.push_back(Value{}.set("id", std::format("n{}", i)).set("label", std::format("step {}", i)).set("at", Value(Value::List{Value(static_cast<double>(i % 20 * 220)), Value(static_cast<double>(i / 20 * 140))})));
    for (int i = 0; i < edges; ++i) {
        const int from = i % nodes, to = (from + (i < nodes ? 1 : 21)) % nodes;
        joined.push_back(Value{}.set("id", std::format("e{}", i)).set("from", std::format("n{}", from)).set("to", std::format("n{}", to)));
    }
    return Value{}.set("nodes", Value(std::move(held))).set("edges", Value(std::move(joined)));
}

struct Dashboard {
    std::vector<Signal<std::int32_t>> values;
    Signal<std::int64_t>              tick = signal(std::int64_t{0});
    Signal<float>                     lift = signal(0.0f);  // every card moves by it, in transition

    Dashboard() {
        values.reserve(card_count);
        for (std::size_t i = 0; i < card_count; ++i) values.push_back(signal(static_cast<std::int32_t>(i * 7 % 100)));
    }

    [[nodiscard]] View view() const {
        std::vector<Element> cards;
        cards.reserve(card_count);
        for (std::size_t i = 0; i < card_count; ++i) {
            const Signal<std::int32_t> v = values[i];
            const Signal<std::int64_t> t = tick;
            cards.push_back(column({.id = std::format("c{}", i), .padding = 6, .gap = 3, .background = "surface", .border_color = "border",
                                    .border_width = 1, .radius = 6, .translate_y = lift,
                                    .animate = {{"translate_y", Transition::tween(seconds(0.5), hanim::ease::linear)}}},
                                   {
                                       row({.id = "head", .gap = 4, .align = "center"},
                                           {
                                               text({.id = "title", .text = std::format("Metric {}", i), .style = "label", .grow = 1}),
                                               button({.id = "open", .text = "Open"}),
                                           }),
                                       text({.id = "value", .text = computed([v, t] { return std::format("{} · {}", v.get(), t.get()); }),
                                             .style = "heading"}),
                                       progress({.id = "bar", .value = computed([v] { return static_cast<double>(v.get() % 101) / 100.0; })}),
                                   }));
        }
        return column({.id = "dash", .padding = 8, .gap = 8, .background = "background"},
                      {
                          text({.id = "heading", .text = "Dashboard — 1000+ nodes", .style = "title"}),
                          grid({.id = "cards", .gap = 6, .grow = 1}, std::format("repeat({}, 1fr)", columns), std::move(cards)),
                      });
    }
};

HeadlessOptions scene_options(HeadlessLevel level = HeadlessLevel::pixels) {
    HeadlessOptions o;
    o.level = level;
    o.size = full_hd;
    o.app = "org.openmui.bench";
    return o;
}

// ── D-247's workloads ──
constexpr Size market_size{1896, 1030};  // the window NSH's Linux numbers were taken in

// A counter: the smallest application a person can act on.
struct Counter {
    Signal<std::int32_t> count = signal(std::int32_t{0});

    [[nodiscard]] View view() const {
        const Signal<std::int32_t> value = count;
        return column({.id = "counter", .padding = 24, .gap = 12, .background = "background"},
                      {
                          text({.id = "value", .text = computed([value] { return std::format("Count: {}", value.get()); }), .style = "title"}),
                          button({.id = "inc", .text = "Increment", .on_activated = [value] { value.set(value.peek() + 1); }}),
                      });
    }
};

// A market board: a watch list with a live sparkline on every quote, an order
// book and a tape, every one of them changing each tick.
struct Market {
    static constexpr std::size_t symbols = 22, points = 120, levels = 20, trades = 30;

    std::array<std::array<float, points>, symbols> history{};  // a ring a symbol, 0..1
    std::size_t                                    head = 0;
    std::uint64_t                                  ticks = 0;
    std::vector<Signal<std::string>>               price, change, bid, ask, tape;
    std::vector<Signal<double>>                    bid_depth, ask_depth;

    Market() {
        for (std::size_t symbol = 0; symbol < symbols; ++symbol) price.push_back(signal(std::string())), change.push_back(signal(std::string()));
        for (std::size_t level = 0; level < levels; ++level) {
            bid.push_back(signal(std::string())), ask.push_back(signal(std::string()));
            bid_depth.push_back(signal(0.0)), ask_depth.push_back(signal(0.0));
        }
        for (std::size_t trade = 0; trade < trades; ++trade) tape.push_back(signal(std::string()));
        for (std::size_t warm = 0; warm < points; ++warm) tick();
    }

    // A wave a symbol, of whole numbers only: the same on every machine.
    [[nodiscard]] static std::uint64_t wave(std::uint64_t at, std::uint64_t period) {
        const std::uint64_t phase = at % (2 * period);
        return phase < period ? phase : 2 * period - phase;
    }

    void tick() {
        ++ticks;
        head = (head + 1) % points;
        for (std::size_t symbol = 0; symbol < symbols; ++symbol) {
            const std::uint64_t period = 37 + symbol * 11;
            const std::uint64_t level = wave(ticks * (3 + symbol % 5) + symbol * 17, period) * 1000 / period + wave(ticks * 7 + symbol, 13) * 6;
            history[symbol][head] = static_cast<float>(level) / 1080.0f;
            const std::uint64_t cents = 10000 + symbol * 731 + level * 3;
            price[symbol].set(std::format("{}.{:02}", cents / 100, cents % 100));
            change[symbol].set(std::format("{}{}.{:02}%", level >= 500 ? "+" : "−", (level >= 500 ? level - 500 : 500 - level) / 100,
                                           (level >= 500 ? level - 500 : 500 - level) % 100));
        }
        for (std::size_t level = 0; level < levels; ++level) {
            const std::uint64_t bids = 100 + wave(ticks * 5 + level * 29, 61) * 40, asks = 100 + wave(ticks * 3 + level * 31, 53) * 45;
            bid[level].set(std::format("{}.{:02}  {}", 182, 50 - level, bids));
            ask[level].set(std::format("{}.{:02}  {}", 182, 51 + level, asks));
            bid_depth[level].set(static_cast<double>(bids) / 2600.0);
            ask_depth[level].set(static_cast<double>(asks) / 2500.0);
        }
        for (std::size_t trade = trades - 1; trade > 0; --trade) tape[trade].set(tape[trade - 1].peek());
        tape[0].set(std::format("{:02}:{:02}.{:03}   182.{:02}   {}", ticks / 7200 % 60, ticks / 120 % 60, ticks % 120 * 1000 / 120, 40 + ticks % 20,
                                100 + wave(ticks * 13, 97) * 10));
    }

    [[nodiscard]] View view() {
        std::vector<Element> watch, book, prints;
        for (std::size_t symbol = 0; symbol < symbols; ++symbol)
            watch.push_back(row({.id = std::format("s{}", symbol), .padding = 6, .gap = 10, .align = "center"},
                                {
                                    text({.id = "name", .text = std::format("SYM{:02}", symbol), .style = "label", .width = 64}),
                                    painter({.id = "line", .height = 28, .grow = 1, .role = Role::figure, .label = std::format("SYM{:02} today", symbol),
                                             .paint = [this, symbol](PaintContext& paint) { sparkline(paint, symbol); }}),
                                    text({.id = "price", .text = price[symbol], .align = "end", .width = 84}),
                                    text({.id = "change", .text = change[symbol], .style = "caption", .align = "end", .width = 72}),
                                }));
        for (std::size_t level = 0; level < levels; ++level)
            book.push_back(row({.id = std::format("l{}", level), .gap = 8, .align = "center"},
                               {
                                   progress({.id = "bids", .value = bid_depth[level], .grow = 1}),
                                   text({.id = "bid", .text = bid[level], .style = "code", .width = 120}),
                                   text({.id = "ask", .text = ask[level], .style = "code", .width = 120}),
                                   progress({.id = "asks", .value = ask_depth[level], .grow = 1}),
                               }));
        for (std::size_t trade = 0; trade < trades; ++trade) prints.push_back(text({.id = std::format("t{}", trade), .text = tape[trade], .style = "code"}));
        return row({.id = "board", .padding = 12, .gap = 12, .background = "background"},
                   {
                       column({.id = "watch", .width = 620, .gap = 2}, std::move(watch)),
                       column({.id = "book", .gap = 4, .grow = 1}, std::move(book)),
                       column({.id = "tape", .width = 360, .gap = 2}, std::move(prints)),
                   });
    }

private:
    void sparkline(PaintContext& paint, std::size_t symbol) const {
        const float   width = paint.size.width, height = paint.size.height;
        mrender::Path path;
        for (std::size_t point = 0; point < points; ++point) {
            const float value = history[symbol][(head + 1 + point) % points];
            const Point at{static_cast<float>(point) * width / static_cast<float>(points - 1), height - 2 - value * (height - 4)};
            if (point == 0) path.move_to(at);
            else path.line_to(at);
        }
        paint.list.stroke_path(path, {.width = 1.5f}, mrender::Paint::solid(paint.theme.color("accent")));
    }
};

// A table of rows, as js-framework-benchmark's: an id, a label, one selected.
struct Table {
    struct Line {
        std::int32_t        id = 0;
        Signal<std::string> label;
        bool operator==(const Line& other) const noexcept { return id == other.id; }
    };
    Signal<std::vector<Line>> lines = signal(std::vector<Line>{});
    Signal<std::int32_t>      selected = signal(std::int32_t{-1});
    std::int32_t              next = 1;

    [[nodiscard]] static Line line(std::int32_t id) {
        constexpr std::array<std::string_view, 8> adjectives{"pretty", "large", "big", "small", "tall", "short", "long", "handsome"};
        constexpr std::array<std::string_view, 7> nouns{"table", "chair", "house", "desk", "car", "mouse", "keyboard"};
        const auto index = static_cast<std::size_t>(id);
        return {id, signal(std::format("{} {}", adjectives[index * 7 % adjectives.size()], nouns[index * 5 % nouns.size()]))};
    }
    void append(std::size_t count) {
        std::vector<Line> all = lines.peek();
        for (std::size_t made = 0; made < count; ++made) all.push_back(line(next++));
        lines.set(std::move(all));
    }
    void clear() { lines.set({}); }
    void fill(std::size_t count) {
        std::vector<Line> all;
        for (std::size_t made = 0; made < count; ++made) all.push_back(line(next++));
        lines.set(std::move(all));
    }
    void keep(std::size_t count) {
        if (lines.peek().size() != count) fill(count);
    }
    void update_every(std::size_t step) {
        const std::vector<Line>& all = lines.peek();
        for (std::size_t at = 0; at < all.size(); at += step) all[at].label.set(all[at].label.peek() + " !!!");
    }
    // Those labels as they were made: each update then changes the same rows by the same text (as the benchmark's
    // page, where a label has at most its warm-ups' few appends), not labels longer by every pass before it.
    void restore_every(std::size_t step) {
        const std::vector<Line>& all = lines.peek();
        for (std::size_t at = 0; at < all.size(); at += step) all[at].label.set(line(all[at].id).label.peek());
    }
    void select_next() {
        const std::vector<Line>& all = lines.peek();
        if (all.empty()) return;
        cursor_ = (cursor_ + 37) % all.size();
        selected.set(all[cursor_].id);
    }
    void swap(std::size_t first, std::size_t second) {
        std::vector<Line> all = lines.peek();
        if (first < all.size() && second < all.size()) std::swap(all[first], all[second]);
        lines.set(std::move(all));
    }
    void remove(std::size_t at) {
        std::vector<Line> all = lines.peek();
        if (at < all.size()) all.erase(all.begin() + static_cast<std::ptrdiff_t>(at));
        lines.set(std::move(all));
    }

    [[nodiscard]] View view() const {
        const Signal<std::int32_t> chosen = selected;
        return scroll({.id = "table", .height = Dim(mlibs::layout::pct(100)), .background = "background"},
                      {each(
                          lines, [](const Line& line) { return line.id; },
                          [chosen](const Line& line) {
                              const std::int32_t id = line.id;
                              return row({.id = std::format("r{}", id), .padding = 6, .gap = 12, .align = "center",
                                          .background = computed([chosen, id] { return Fill(chosen.get() == id ? "surface_variant" : "surface"); })},
                                         {
                                             text({.id = "id", .text = std::format("{}", id), .style = "caption", .width = 56}),
                                             text({.id = "label", .text = line.label, .grow = 1}),
                                             button({.id = "remove", .text = "×"}),
                                         });
                          })});
    }

private:
    std::size_t cursor_ = 0;
};

// What a list is made of, by kind of command: where a frame's masks come from.
std::string made_of(const mrender::DisplayList& list) {
    std::array<std::size_t, std::variant_size_v<mrender::Command>> kinds{};
    std::size_t rounded = 0, smoothed = 0;
    for (const mrender::Command& command : list.commands()) {
        ++kinds[command.index()];
        if (const auto* clip = std::get_if<mrender::PushClipRect>(&command); clip && !clip->radii.zero()) ++rounded, smoothed += clip->radii.smoothing > 0 ? 1 : 0;
    }
    std::string text = rounded > 0 ? std::format("{} clips rounded ({} of them smoothed)", rounded, smoothed) : std::string();
    for (std::size_t kind = 0; kind < kinds.size(); ++kind)
        if (kinds[kind] > 0) text += std::format("{}{} {}", text.empty() ? "" : ", ", kinds[kind], mrender::command_kind_name(kind));
    return text;
}

// A GPU to draw frames on (omui.rhi through SDL), when the machine has one:
// omui-devtools gpu's OMUI_VULKAN_LIBRARY and OMUI_GPU_VIDEO_DRIVER as the
// tests use them. A software device (lavapipe) is counted `software`, so a
// GPU's frame budget is not held to it; the device is in the report.
class Gpu {
public:
    explicit Gpu(Size size) {
        // One device for the program's benchmarks, as a program has one: a device a benchmark
        // gave out at the fifteenth (a driver's limit of them in a process), and the later ones were skipped.
        static mlibs::rhi::Result<std::unique_ptr<mlibs::rhi::Device>> shared = [] {
            mrender::rhi::sdl::Options o;
            o.formats = mrender::gpu_shader_formats();
            o = environment_options(std::move(o));  // OMUI_VULKAN_LIBRARY, OMUI_GPU_VIDEO_DRIVER
            return mrender::rhi::sdl::create(o);
        }();
        if (!shared) {
            why_ = std::format("no GPU device ({})", shared.error().message);
            return;
        }
        device_ = shared->get();
        auto renderer = mrender::GpuRenderer::create(*device_);
        if (!renderer) {
            why_ = std::format("the GPU renderer: {}", renderer.error().message);
            return;
        }
        renderer_.emplace(std::move(*renderer));
        auto target = device_->create(mlibs::rhi::TextureDesc{mlibs::rhi::Format::rgba8_unorm, static_cast<std::uint32_t>(size.width),
                                                       static_cast<std::uint32_t>(size.height),
                                                       mlibs::rhi::TextureUsage::color_target | mlibs::rhi::TextureUsage::sampled, "bench.frame"});
        if (!target) {
            why_ = std::format("the frame's target: {}", target.error().message);
            return;
        }
        target_ = *target;
    }
    ~Gpu() {
        if (device_) static_cast<void>(device_->wait_idle());
        renderer_.reset();
        if (device_ && target_) device_->destroy(target_);
    }
    Gpu(const Gpu&) = delete;
    Gpu& operator=(const Gpu&) = delete;

    // False (and the benchmark skipped) without a device; else the device noted.
    bool ready(State& s) {
        if (!why_.empty()) {
            s.skip(why_);
            return false;
        }
        const mlibs::rhi::Caps& caps = device_->caps();
        s.note("device", std::format("{} ({}{})", caps.device, mlibs::rhi::name(caps.backend), caps.software ? ", software" : ""));
        return true;
    }

    // The list drawn whole into the frame and waited for: counted as gpu_ms,
    // of which encode_ms is the CPU's (the list encoded and submitted), and
    // what it uploaded (uploaded_kb: new images, new masks, the instances).
    // Returns the frame's milliseconds (0: not a frame) and leaves its report in `last`.
    double draw(State& s, const mrender::DisplayList& list, const mrender::Resources& resources, Color background) {
        const auto t0 = std::chrono::steady_clock::now();
        auto r = renderer_->render(list, target_, resources, {.scale = 1, .clear = true, .background = background, .glyph_masks = mrender::glyph_masks_a_live_frame});
        last_encode_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        s.counter("encode_ms", last_encode_ms);
        if (r) s.counter("uploaded_kb", static_cast<double>(r->uploaded) / 1024.0);
        if (r) s.counter("masks_made", static_cast<double>(r->masks_made)), s.counter("masks_reused", static_cast<double>(r->masks_reused)),
                   s.counter("glyphs_outlined", static_cast<double>(r->glyphs_outlined));
                   s.counter("glyphs_kept", static_cast<double>(r->glyphs_kept));
                   s.counter("instances", static_cast<double>(r->instances));
        auto w = device_->wait_idle();
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (!r || !w) {  // not a frame: nothing timed counts
            s.fail(std::format("the GPU frame failed: {}", !r ? r.error().message : w.error().message));
            return 0;
        }
        last = *r;
        s.counter("gpu_ms", ms);
        s.counter("software", device_->caps().software ? 1 : 0);
        return ms;
    }
    mrender::RenderReport last{};
    double                last_encode_ms = 0;

private:
    mlibs::rhi::Device*                device_ = nullptr;  // the program's, shared
    std::optional<mrender::GpuRenderer> renderer_;
    mlibs::rhi::Texture                       target_{};
    std::string                        why_;
};

// The phase times and the counts of a frame, as counters.
void frame_counters(State& s, const FrameOutput& f, const Runtime* rt = nullptr) {
    s.counter("nodes", static_cast<double>(f.stats.nodes));
    s.counter("laid_out", static_cast<double>(f.stats.laid_out));
    s.counter("painted", static_cast<double>(f.stats.painted));
    s.counter("layout_ms", f.stats.timings.layout);
    s.counter("paint_ms", f.stats.timings.paint);
    s.counter("runtime_ms", f.stats.timings.total);
    // What the stages declare they cost (performance tiers §3), against what they took: the worst of layout and
    // paint (with motion and debug, timed together), as a fraction of the declaration — 1 is all of it.
    if (!rt) return;
    const auto& plugins = const_cast<Runtime*>(rt)->stage_plugins();
    // By the plugins' whole names: nothing allocated inside the timed frame.
    auto declared_ms = [&](std::initializer_list<std::string_view> stages) {
        double us = 0;
        for (std::string_view st : stages)
            if (const auto* info = plugins.info(st); info && info->cost) us += info->cost->cpu_us;
        return us * std::max(1.0, static_cast<double>(f.stats.nodes) / 1000.0) / 1000.0;
    };
    const double layout = f.stats.timings.layout / declared_ms({"omui.view.layout"});
    const double paint = f.stats.timings.paint / declared_ms({"omui.view.paint", "omui.view.motion", "omui.view.debug"});
    s.counter("declared_cost", std::max(layout, paint));
}

// The centres of the cards' buttons, for the pointer to sweep.
std::vector<Point> button_centres(Runtime& rt) {
    std::vector<Point> out;
    rt.walk([&](NodeId id, int) {
        if (rt.type(id).name == "button") {
            const Rect b = rt.bounds(id);
            out.push_back({b.x + b.width / 2, b.y + b.height / 2});
        }
    });
    return out;
}

// A long Markdown answer as an assistant writes one: headings, paragraphs with
// inline styles and links, lists, fenced code with blank lines, a table.
std::string markdown_answer(int sections) {
    std::string out;
    for (int i = 0; i < sections; ++i)
        out += std::format(
            "## Step {0}\n\nWe compute **{1}** with `f({0})`, as [the guide](https://example.com/guide#{0}) explains; "
            "the *result* must stay positive.\n\n- check the input\n- call `f`\n- [x] compare with {1}\n\n"
            "```cpp\nauto x = f({0});\n\nassert(x > 0);\n```\n\n| n | f(n) |\n|--:|-----:|\n| {0} | {1} |\n\n",
            i, i * i);
    return out;
}

std::string paragraph_text() {
    std::string s;
    for (int i = 0; i < 12; ++i)
        s += std::format("Paragraph {} — openmui lays text out with HarfBuzz and its own line breaking (UAX #14); numbers like {} and "
                         "punctuation, “quotes”, and a long-wordthatmustbreak keep the shaper honest. ",
                         i, i * 1234.5);
    return s;
}


// canvas-markdown §3: a wall of windows on the canvas — a box far out, a
// title bar and greeked lines when larger — `count` of them on a grid.
void canvas_wall(std::string_view name, std::size_t count) {
    auto& sc = world::scene(name);
    sc.clear();
    sc.kind("window", world::Kind{.tiers = {{0, world::Tier::Draw::box}, {80, world::Tier::Draw::custom}},
                                  .draw = [](world::DrawContext& d) {
                                      const Rect r = d.screen;
                                      d.list.fill_round_rect(r, CornerRadii::all(6), mrender::Paint::solid(d.scene.fill(d.node)));
                                      d.list.fill_rect({r.x, r.y, r.width, std::min(r.height, 22.0f)}, Color::hex(0x334155));
                                      for (float y = r.y + 30; y + 6 < r.bottom() - 6; y += 12)
                                          d.list.fill_rect({r.x + 8, y, (r.width - 16) * 0.8f, 5}, Color::hex(0xcbd5e1));
                                  },
                                  .role = Role::window});
    const auto across = static_cast<std::size_t>(std::ceil(std::sqrt(static_cast<double>(count) * 1.5)));
    for (std::size_t i = 0; i < count; ++i)
        sc.add({.kind = "window", .x = static_cast<double>(i % across) * 700.0, .y = static_cast<double>(i / across) * 500.0, .width = 640,
                .height = 440, .key = std::format("w{}", i), .fill = Color::hex(i % 3 ? 0xf8fafc : 0xe0f2fe), .radius = 8});
}

}  // namespace

SceneFacts reference_scene_facts() {
    register_base_components();
    Dashboard d;
    Headless h(scene_options(HeadlessLevel::layout));
    h.mount("main", d.view());
    const FrameOutput f = h.step();
    return {f.stats.nodes, card_count, full_hd.width, full_hd.height};
}

void add_framework_benchmarks() {
    static bool added = false;
    if (added) return;
    added = true;
    // Its scenes draw pixels, so it installs what they name, as a program's root does: effects and morphs.
    if (auto installed = mrender::install_effects(); !installed) warn("the pixel effects: {}", installed.error().message);
    if (auto installed = omui::install_morphs(); !installed) warn("the morphs: {}", installed.error().message);
    register_base_components();
    add_game_benchmarks();
    add_render_benchmarks();
    add_audio_benchmarks();
    add_simulation_benchmarks();
    add_public_motion_benchmarks();

    auto presentation = [](State& s, bool draw, bool drive=false, bool images=false) {
        constexpr std::size_t count=100;
        RuntimeOptions options;options.stages=Stages::paint;options.size={1280,720};
        mlibs::text::FontCollection fonts{mlibs::text::harfbuzz::shaper()};
        if(auto loaded=fonts.add_defaults();!loaded){s.fail(loaded.error());return;}
        options.fonts=&fonts;
        Runtime runtime(options);std::vector<Element> cards;cards.reserve(count);
        for(std::size_t i=0;i<count;++i)
            cards.push_back(column({.id=std::format("c{}",i),.width=110,.height=60,.padding=4,.background="surface",.radius=6},
                {text({.id="title",.text="Live text"}),button({.id="action",.text="Use"})}));
        runtime.mount("main",grid({.gap=4},"repeat(10, 1fr)",std::move(cards)));
        (void)runtime.frame({seconds(0),{}});(void)runtime.frame({seconds(2),{}});
        std::vector<PresentationTarget> targets;targets.reserve(count);
        for(std::size_t i=0;i<count;++i)targets.push_back({runtime.find(std::format("main/c{}",i)),PresentationChannel::translation});
        std::optional<PresentationLease> lease;
        std::optional<animation::Playback> playback;
        if(drive) {
            std::vector<animation::Target> selected{{"root",runtime.find("main"),PresentationChannel::translation}};
            for(std::size_t i=0;i<count;++i)selected.push_back({std::format("c{}",i),targets[i].node,PresentationChannel::translation});
            auto made=animation::Playback::attach(runtime,selected);
            if(!made){s.fail("Hanim host attachment failed");return;}
            playback.emplace(std::move(*made));
            std::vector<hanim::Program> programs;programs.reserve(count);
            for(std::size_t i=0;i<count;++i)programs.push_back(hanim::anim::to(playback->object(),
                {.position=hanim::Vec2{20+static_cast<double>(i%5),0},.part=std::format("c{}",i)}).duration(hanim::seconds(1)));
            auto program=hanim::parallel(programs);
            if(images)program=hanim::composite(hanim::composite(program).with_effect(hanim::fx::blur(0,2)))
                .with_effect(hanim::fx::tone({.amount=0},{.amount=.2f}));
            if(!playback->play(program,{.alternate=true})){s.fail("Hanim public program failed");return;}
            auto added=runtime.stage_plugins().add({.name="showcase.bench.playback",.kind="stage",.description="public Hanim host before paint",
                .trace_category="omui.hanim.playback",.cost=mlibs::pipeline::Cost{.cpu_us=500}},
                [&](const mlibs::pipeline::Config&)->std::expected<std::unique_ptr<mlibs::pipeline::Stage>,std::string>{return std::make_unique<PlaybackStage>(*playback);});
            if(!added){s.fail("Hanim stage registration failed");return;}
            auto graph=runtime.frame_pipeline().description();
            auto bounds=std::ranges::find_if(graph.stages,[](const auto& stage){return stage.name=="bounds";});
            bounds->after.push_back("hanim");graph.stages.insert(bounds,{"hanim","showcase.bench.playback",{"layout"},{}});
            const std::array inputs{mlibs::pipeline::port<FrameInput>(std::string(frame_resource::input)),mlibs::pipeline::port<FrameTree>(std::string(frame_resource::tree))};
            auto built=mlibs::pipeline::Pipeline::build(graph,runtime.stage_plugins(),inputs);
            if(!built){s.fail(mlibs::pipeline::to_text(built.error()));return;}
            runtime.frame_pipeline()=std::move(*built);
        } else {
            auto acquired=runtime.acquire_presentation(targets);
            if(!acquired){s.fail("presentation attachment failed");return;}
            lease.emplace(std::move(*acquired));
        }
        std::array<hanim::Transform2D,count> poses;
        mrender::LayerBoundsMap content_bounds;mrender::text::GlyphCache glyphs(fonts);
        if(images) {
            // This workload animates translation at DPI 1 with fixed glyphs
            // and sizes. Prepare every supported subpixel mask before timing
            // the steady frame; first-use font rasterization is a cold cost.
            for(const auto& command:runtime.display_list().commands())if(const auto* run=std::get_if<mrender::DrawGlyphs>(&command))
                for(const auto& glyph:run->glyphs)for(int y=0;y<mrender::text::GlyphCache::phases;++y)for(int x=0;x<mrender::text::GlyphCache::phases;++x)
                    (void)glyphs.mask(run->font,glyph.id,run->size,{static_cast<float>(x)/mrender::text::GlyphCache::phases,static_cast<float>(y)/mrender::text::GlyphCache::phases});
            s.note("glyph_resources","Fixed glyphs/sizes at DPI 1: all public GlyphCache subpixel phases prepared before timing. Cold mask generation, changing text and new sizes are outside this steady-state budget.");
        }
        s.items(count);
        s.note("scope",images?"100 translated card parts, two nested image scopes, public Hanim sampling/binding, atomic publication, 302-node Runtime paint and shared content bounds with prepared real glyph masks. Cold glyph generation, raster/filter/GPU execution and setup excluded."
                           :drive?"100 independently animated card parts under one selected root: public Hanim program sampling, host time mapping, atomic publication and a 302-node Runtime paint frame. Text, controls, bounds and clips included; raster/GPU/setup excluded."
                           :draw?"100 changing group offsets, atomic publication and a real Runtime paint frame, including text, controls, current hit metadata and clips. No raster, Engine sampling or GPU timing."
                           :"100 changing group offsets and atomic Runtime publication. Setup, Engine sampling, frame painting and renderer excluded; ordinary C++ new calls counted by the harness.");
        std::size_t tick=0;
        while(s.next()) {
            if(!drive) {
                for(std::size_t i=0;i<count;++i)poses[i].tx=static_cast<double>((tick+i)%61)/2.;
                if(!lease->publish(poses)){s.fail("presentation publication failed");return;}
            }
            if(draw) {
                const auto frame=runtime.frame({seconds(3+tick/120.),{}});
                if(!frame.failure.empty()){s.fail(frame.failure);return;}
                frame_counters(s,frame,&runtime);
                const auto state=runtime.presentation(targets.front().node);
                if(!state || !state->applied || state->error){s.fail("published group was not presented");return;}
                s.counter("display_commands",static_cast<double>(runtime.display_list().size()));
                if(images && !content_bounds.measure(runtime.display_list(),{},1,{&runtime.images(),&glyphs})) {
                    s.fail("image content measurement failed");return;
                }
            }
            ++tick;
        }
    };
    add("ui/presentation/publish-100","100 group offsets published through typed channel leases",[presentation](State& s){presentation(s,false);});
    add("ui/presentation/frame-100","100 live component groups projected into current paint and input geometry",[presentation](State& s){presentation(s,true);});
    add("ui/presentation/hanim-frame-100","100 component parts animated by the public native Hanim host",[presentation](State& s){presentation(s,true,true);});
    add("ui/presentation/hanim-effects-frame-100","100 animated component parts with two native image scopes and measured glyph content",[presentation](State& s){presentation(s,true,true,true);});

    // ── canvas-markdown §3.5: the canvas's frame while the camera moves ──
    register_canvas_component();
    auto canvas_frame = [](State& s, std::string_view scene, std::size_t count, double zoom, bool sweep) {
        canvas_wall(scene, count);
        // The runtime's frame — the visible set, tiers, the display list — and
        // no raster (pixels are rasterised only when asked for).
        HeadlessOptions o = scene_options();
        Headless h(o);
        h.mount("main", column({.width = full_hd.width, .height = full_hd.height},
                               {canvas({.id = "wall", .scene = std::string(scene), .x = 9000, .y = 6000, .zoom = zoom,
                                        .width = full_hd.width, .height = full_hd.height})}));
        h.settle();
        int i = 0;
        while (s.next()) {
            ++i;
            if (sweep) h.scroll({960, 540}, {0, (i / 40) % 2 ? 60.0f : -60.0f}, false);  // the wheel, in and out
            else h.scroll({960, 540}, {(i / 60) % 2 ? 37.0f : -37.0f, 23.0f * ((i / 30) % 2 ? 1 : -1)}, true);  // a trackpad pan
            const FrameOutput f = h.step();
            frame_counters(s, f);
            s.counter("display_commands", static_cast<double>(h.runtime().display_list().size()));
        }
    };
    add("canvas/sharpen", "40 windows of content on screen, the camera stops at a new zoom: until every texture is rasterised at it (§3.5, < 300 ms)",
        [](State& s) {
            auto& sc = world::scene("bench-sharpen");
            sc.clear();
            sc.kind("doc", world::Kind{.tiers = {{0, world::Tier::Draw::box}, {60, world::Tier::Draw::texture}},
                                       .content = [](const world::Scene& sc2, world::NodeRef n, mrender::DisplayList& dl) {
                                           const auto r = sc2.rect(n);
                                           const float w = static_cast<float>(r.width), h = static_cast<float>(r.height);
                                           dl.fill_round_rect({0, 0, w, h}, CornerRadii::all(8), mrender::Paint::solid(Color::hex(0xf8fafc)));
                                           dl.fill_rect({0, 0, w, 28}, Color::hex(0x334155));
                                           for (float y = 40; y + 10 < h; y += 18) dl.fill_rect({12, y, (w - 24) * (0.6f + 0.4f * std::fmod(y * 0.37f, 1.0f)), 9}, Color::hex(0x94a3b8));
                                       }});
            for (int i = 0; i < 40; ++i)
                sc.add({.kind = "doc", .x = (i % 8) * 700.0, .y = (i / 8) * 500.0, .width = 640, .height = 440, .key = std::format("d{}", i),
                        .fill = Color::hex(0xe2e8f0)});
            Headless h(scene_options());
            auto zoom = signal(0.3);
            h.mount("main", column({.width = full_hd.width, .height = full_hd.height},
                                   {canvas({.id = "wall", .scene = "bench-sharpen", .x = 2650, .y = 1200, .zoom = zoom,
                                            .width = full_hd.width, .height = full_hd.height})}));
            h.settle();
            int i = 0;
            while (s.next()) {
                // Another mip level, and new content (the cache would answer an old one).
                zoom.set(++i % 2 ? 0.62 : 0.3);
                sc.each([&](world::NodeRef n) { sc.touch(n); });
                h.step();
                h.settle();  // frames until every texture is in
            }
        });
    add("canvas/pan-1000", "1000 windows, a trackpad pans every frame: the visible set, tiers and the display list", [=](State& s) {
        canvas_frame(s, "bench-pan", 1000, 0.18, false);
    });
    add("canvas/zoom-sweep-1000", "1000 windows, the wheel zooms in and out about the centre every frame", [=](State& s) {
        canvas_frame(s, "bench-zoom", 1000, 0.18, true);
    });
    add("canvas/pan-100k", "100,000 windows, a few hundred on screen: the frame follows what is visible, not the scene", [=](State& s) {
        canvas_frame(s, "bench-big", 100000, 0.25, false);
    });
    // canvas-kit: a person dragging a selection about a large scene, with
    // everything on — selection outlines, snapping to what is in view, the
    // grid and the minimap over 100,000 nodes.
    register_canvas_kit();
    add("canvas-kit/drag-100k", "100,000 windows, 10 chosen dragged every frame with select, drag, snap, grid and minimap on", [](State& s) {
        canvas_wall("bench-kit", 100000);
        Headless h(scene_options());
        h.mount("main", column({.width = full_hd.width, .height = full_hd.height},
                               {canvas({.id = "wall",
                                        .behaviors = std::vector<std::string>{"select", "drag", "snap", "grid", "minimap"},
                                        .scene = "bench-kit",
                                        .x = 9000,
                                        .y = 6000,
                                        .zoom = 0.25,
                                        .width = full_hd.width,
                                        .height = full_hd.height})}));
        h.settle();
        // Ten windows near the centre, chosen as an agent would.
        auto& sc = world::scene("bench-kit");
        std::vector<world::NodeRef> near;
        sc.query({8000, 5000, 2000, 2000}, near);
        Invocation call;
        call.actor = {"agent", "bench", {}};
        for (std::size_t i = 0; i < std::min<std::size_t>(10, near.size()); ++i) (void)h.tree().act(std::format("main/wall/{}", sc.key(near[i])), "select", call);
        h.step();
        const world::WorldRect first = sc.rect(near.front());
        const Point grab{static_cast<float>(960 + (first.x + 40 - 9000) * 0.25), static_cast<float>(540 + (first.y + 40 - 6000) * 0.25)};
        h.step({PointerEvent{.kind = PointerKind::down, .position = grab, .button = MouseButton::left, .buttons = 1}});
        int i = 0;
        while (s.next()) {
            ++i;
            // Back and forth, past the snapping distance each way.
            const float dx = 40.0f * std::sin(static_cast<float>(i) * 0.05f), dy = 25.0f * std::cos(static_cast<float>(i) * 0.031f);
            const FrameOutput f = h.step({PointerEvent{.kind = PointerKind::move, .position = {grab.x + dx, grab.y + dy}, .buttons = 1}});
            frame_counters(s, f);
            s.counter("display_commands", static_cast<double>(h.runtime().display_list().size()));
        }
        h.step({PointerEvent{.kind = PointerKind::up, .position = grab, .button = MouseButton::left}});
    });

    // CV1.8: what a canvas behaviour's event costs the statechart it runs on — drag's gesture (canvas-kit's
    // drag.behavior.xdef.ts: idle, held{pressed{chosen, added}, dragging, cancelled}, its conditions compiled from
    // the same text, one a predicate) — an event's record written, its step and the steps after, its effects listed.
    // A lap is one event of a press, eight moves (travelling past 3 px at the third) and a release.
    add("canvas-kit/behavior-event", "one event of a drag gesture on its statechart: the record (11 fields) written, a step, the effects listed (no operation run)", [](State& s) {
        namespace sc = mlibs::statechart;
        sc::Builder b;
        const auto down = b.event("pointer_down"), move = b.event("pointer_move"), up = b.event("pointer_up"), key = b.event("key");
        const std::array inputs{b.boolean("hit"), b.boolean("hit.chosen"), b.boolean("hit.bar"), b.boolean("hit.title"), b.choice("pointer.button", {"left"}),
                                b.number("pointer.clicks"), b.boolean("mods.alt"), b.boolean("mods.shift"), b.number("travel.x"), b.number("travel.y"),
                                b.choice("key", {"Escape"})};
        const auto cancelled = b.boolean("vars.cancelled");
        const auto idle = b.state("idle"), held = b.state("held");
        const auto pressed = b.state("pressed", held), chosen = b.state("chosen", pressed), added = b.state("added", pressed);
        const auto dragging = b.state("dragging", held), stopped = b.state("cancelled", held);
        b.initial(sc::root, idle);
        b.initial(held, pressed);
        b.initial(pressed, added);
        const auto when = [&](std::string_view text) { return *b.condition(*mlibs::expr::parse(text), std::string(text)); };
        const std::string press = "hit && pointer.button == 'left' && pointer.clicks < 2 && !mods.alt && (!hit.bar || hit.title)";
        b.transition({.from = idle, .to = chosen, .on = down, .when = when(press + " && hit.chosen")});
        b.transition({.from = idle, .to = added, .on = down, .when = when(press)});
        b.transition({.from = pressed, .to = dragging, .on = move, .when = when("!vars.cancelled && travel.x * travel.x + travel.y * travel.y > 9")});
        b.transition({.from = pressed, .to = idle, .on = up});
        b.transition({.from = dragging, .to = dragging, .on = move, .internal = true});
        b.transition({.from = dragging, .to = idle, .on = up});
        b.transition({.from = dragging, .to = stopped, .on = key, .when = when("key == 'Escape'")});
        b.transition({.from = stopped, .to = idle, .on = up});
        (void)cancelled;
        auto chart = b.build();
        if (!chart) {
            warn("canvas-kit/behavior-event: {}", chart.error().text());
            return;
        }
        sc::Run run(*chart, 0, {.taken = 0, .effects = 256});
        std::array<sc::Write, 11> record{};
        for (std::size_t i = 0; i < inputs.size(); ++i) record[i].input = inputs[i];
        std::size_t lap = 0, taken = 0;
        while (s.next()) {
            const std::size_t at = lap++ % 10;  // 0: press, 1–8: moves, 9: release
            record[0].value = 1, record[3].value = 1, record[4].value = 1, record[5].value = 1;
            record[8].value = at == 0 || at == 9 ? 0 : 1.5 * static_cast<double>(at), record[9].value = static_cast<double>(at % 3);
            taken += run.apply(record, at == 0 ? down : at == 9 ? up : move) ? 1 : 0;
            run.clear_effects();
        }
        s.counter("transitions_taken", static_cast<double>(taken));
        s.counter("chart_states", static_cast<double>(chart->states()));
    });

    // ── S1, the Markdown wall at 1080p (canvas-markdown §3.5): what a frame
    // costs the UI thread while many windows move at once. The pool's work —
    // laying pages out and rasterising their textures — is waited for before
    // each frame, outside the timed part: it is not the frame's.
    struct Wall {
        omui::wall::Model model;
        Headless          h{scene_options()};
        Wall(std::size_t count, std::size_t groups, std::string scene) {
            model.docs = omui::wall::synthetic(count, 1, groups);
            model.scene = std::move(scene);
            model.hud.set(false);
            auto spec = omui::wall::app(model);
            spec.setup(h.runtime());
            h.mount("main", spec.view());
            h.settle();
        }
        Canvas& canvas() { return *model.canvas(); }
        void camera(double x, double y, double zoom) {
            canvas().set_camera({x, y, zoom});
            h.settle();
        }
        // One frame, timed alone.
        FrameOutput frame(State& s, std::vector<InputEvent> events = {}) {
            s.pause();
            Tasks::shared().wait_idle();
            s.resume();
            const FrameOutput f = h.step(std::move(events));
            const auto& st = canvas().stats();
            s.counter("visible", static_cast<double>(st.visible));
            s.counter("textured", static_cast<double>(st.textured));
            s.counter("stretched", static_cast<double>(st.stretched));
            s.counter("listed", static_cast<double>(st.listed));
            s.counter("live", static_cast<double>(st.promoted));
            s.counter("canvas_paint_ms", st.paint_ms);
            frame_counters(s, f);
            return f;
        }
        Point at(double x, double y) const {
            return world::Camera{model.x.peek(), model.y.peek(), model.zoom.peek()}.to_screen(x, y, full_hd);
        }
    };
    add("wall/zoom-sweep-1000", "1000 windows, the wheel sweeps 1% ↔ 400% about the centre: tiers, textures asked for and stretched", [](State& s) {
        Wall w(1000, 40, "bench-wall-zoom");
        const auto b = world::scene("bench-wall-zoom").bounds();
        w.camera(b.x + b.width / 2, b.y + b.height / 2, 0.01);
        float dir = -1;  // in
        while (s.next()) {
            const double z = w.model.zoom.peek();
            if (z >= 4) dir = 1;
            if (z <= 0.01) dir = -1;
            w.frame(s, {WheelEvent{.position = {960, 540}, .delta = {0, 60 * dir}}});
        }
    });
    // The sweep on the GPU, the windows' content as textures (a level of zoom each, stretched until it is in) or
    // as their lists under the camera (D-188: made once, nothing stretched or swapped).
    for (const bool lists : {false, true})
    add(lists ? "wall/zoom-sweep-1000-gpu-lists" : "wall/zoom-sweep-1000-gpu",
        lists ? "the same sweep, the windows' content drawn as lists under the camera: nothing rasterised, stretched or swapped"
              : "the same sweep with the GPU drawing every frame (S1: 120 Hz, frame p99 under 8.3 ms)", [lists](State& s) {
        Gpu gpu(full_hd);
        if (!gpu.ready(s)) return;
        Wall w(1000, 40, lists ? "bench-wall-zoom-gpu-lists" : "bench-wall-zoom-gpu");
        if (lists) {
            w.h.runtime().set(w.h.runtime().find(w.model.canvas_path), "content", Value(std::string("lists")));
            w.h.settle();
        }
        const auto b = world::scene(lists ? "bench-wall-zoom-gpu-lists" : "bench-wall-zoom-gpu").bounds();
        w.camera(b.x + b.width / 2, b.y + b.height / 2, 0.01);
        mrender::text::GlyphCache glyphs(w.h.runtime().fonts());
        float dir = -1;
        double      slowest_ms = 0;
        std::string slowest;
        std::size_t points_kept = 0, restarts = 0, over = 0;
        std::string late;
        while (s.next()) {
            const double z = w.model.zoom.peek();
            if (z >= 4) dir = 1;
            if (z <= 0.01) dir = -1;
            const auto before = std::chrono::steady_clock::now();
            const FrameOutput out = w.frame(s, {WheelEvent{.position = {960, 540}, .delta = {0, 60 * dir}}});
            const double step_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count();
            const double ms = gpu.draw(s, w.h.runtime().display_list(), {&w.h.runtime().images(), &glyphs}, Color::white());
            if (ms > slowest_ms) {
                slowest_ms = ms;
                slowest = std::format("{:.1f} ms ({:.1f} encoding) at zoom {:.3f}: {} commands, {} outlined, {} outline points kept{}, {} masks made, {} KB sent", ms,
                                      gpu.last_encode_ms, z, w.h.runtime().display_list().commands().size(), gpu.last.glyphs_outlined, gpu.last.outline_points,
                                      gpu.last.outlines_restarted ? " (the store begun again)" : "", gpu.last.masks_made, gpu.last.uploaded / 1024);
                slowest += "; its list: " + made_of(w.h.runtime().display_list());
            }
            points_kept += gpu.last.outline_points;
            restarts += gpu.last.outlines_restarted ? 1 : 0;
            // (The step's time holds the wait for the pool, which the benchmark does not count: the runtime's own is in its output.)
            if (ms + out.stats.timings.total > 8.3 && ++over <= 12)
                late += std::format("{}[zoom {:.3f}: drawing {:.1f} ms ({:.1f} encoding), the runtime {:.1f} ms (its paint {:.1f}; the step with its wait {:.1f}); {} instances, {} kept glyphs, {} KB sent, {} listed]",
                                    late.empty() ? "" : " ", z, ms, gpu.last_encode_ms, out.stats.timings.total, out.stats.timings.paint, step_ms, gpu.last.instances, gpu.last.glyphs_kept,
                                    gpu.last.uploaded / 1024, w.canvas().stats().listed);
        }
        s.note("late", late);
        s.note("outlines", std::format("{} points kept in all, the store begun again {} times; {} frames over 8.3 ms", points_kept, restarts, over));
        s.note("slowest", slowest);
        s.note("list", made_of(w.h.runtime().display_list()));
    });
    // Plan §5.9 step c: the frame new content enters in — a 1080p page of small text over cards, tens of
    // thousands of glyphs none of which the renderer has: as plain commands (every glyph an instance of the
    // frame), and as a kept run of a new revision each frame (its glyphs made and sent, as a host's arrive).
    for (const bool kept : {false, true})
    add(kept ? "render/arrive-page-gpu-kept" : "render/arrive-page-gpu",
        kept ? "the same page as a kept run, new each frame: its glyphs made for the device and sent in that frame"
             : "a 1080p page of small text over cards the renderer has not seen: encoded and drawn in one frame", [kept](State& s) {
        Gpu gpu(full_hd);
        if (!gpu.ready(s)) return;
        mlibs::text::FontCollection fonts{mlibs::text::harfbuzz::shaper()};
        if (auto loaded = fonts.add_defaults(); !loaded) warn("the default fonts did not load: {}", loaded.error());
        std::string text;
        for (int copy = 0; copy < 14; ++copy) text += paragraph_text();
        mlibs::text::ParagraphStyle style;
        style.style.size = 9;
        mlibs::text::Paragraph page(fonts, text, style);
        page.layout(1880);
        mrender::DisplayList content;
        for (int card = 0; card < 4000; ++card)
            content.fill_round_rect({20.0f + static_cast<float>(card % 80) * 23.5f, 20.0f + static_cast<float>(card / 80) * 20.8f, 21, 18}, CornerRadii::all(4),
                                    mrender::Paint::solid(Color::hex(0xf0f2f7)));
        mrender::text::paint(page, content, {20, 20});
        std::size_t glyph_count = 0;
        for (const auto& command : content.commands())
            if (const auto* run = std::get_if<mrender::DrawGlyphs>(&command)) glyph_count += run->glyphs.size();
        mrender::text::GlyphCache glyphs(fonts);
        mrender::DisplayList      frame;
        std::uint64_t             revision = 0;
        s.items(glyph_count + 4000);
        while (s.next()) {
            s.pause();
            frame.clear();
            ++revision;
            frame.push_transform(Affine::translate(static_cast<float>(revision % 7) * 0.25f, 0));
            if (kept) frame.append(content, 1, revision);
            else frame.append(content);
            frame.pop_transform();
            s.resume();
            gpu.draw(s, frame, {nullptr, &glyphs}, Color::white());
            s.counter("glyphs_made", static_cast<double>(gpu.last.glyphs_kept_made));
        }
        s.note("page", std::format("{} glyphs, 4000 cards", glyph_count));
    });
    add("wall/pan-1000", "1000 windows as textures (about 160 px each), a trackpad pans every frame", [](State& s) {
        Wall w(1000, 40, "bench-wall-pan");
        const auto b = world::scene("bench-wall-pan").bounds();
        w.camera(b.x + b.width / 2, b.y + b.height / 2, 0.25);
        int i = 0;
        while (s.next()) {
            ++i;
            w.frame(s, {WheelEvent{.position = {960, 540}, .delta = {(i / 90) % 2 ? 41.0f : -41.0f, (i / 45) % 2 ? 23.0f : -23.0f}, .precise = true}});
        }
    });
    add("wall/workspace-drag-100", "a workspace of 100 windows dragged by its label every frame (a declarative behaviour moving 101 nodes)", [](State& s) {
        Wall w(1000, 10, "bench-wall-workspace");
        auto& sc = world::scene("bench-wall-workspace");
        world::NodeRef ws;
        sc.each([&](world::NodeRef n) {
            if (!ws.valid() && sc.kind_name(n) == "workspace") ws = n;
        });
        const auto r = sc.rect(ws);
        w.camera(r.x + r.width / 2, r.y + r.height / 2, 0.12);
        const Point label = w.at(r.x + 300, r.y + 30);
        w.h.step({PointerEvent{.kind = PointerKind::down, .position = label, .button = MouseButton::left, .buttons = 1}});
        int i = 0;
        while (s.next()) {
            ++i;
            const float t = static_cast<float>(i) * 0.07f;
            w.frame(s, {PointerEvent{.kind = PointerKind::move, .position = {label.x + 120 * std::sin(t), label.y + 70 * std::cos(t * 0.7f)}, .buttons = 1}});
        }
        w.h.step({PointerEvent{.kind = PointerKind::up, .position = label, .button = MouseButton::left}});
    });
    add("wall/selection-drag-1000", "all 1000 windows chosen, dragged by one title bar every frame (canvas-kit's drag and snap)", [](State& s) {
        Wall w(1000, 40, "bench-wall-selection");
        auto& sc = world::scene("bench-wall-selection");
        std::vector<std::string> all;
        world::NodeRef first;
        sc.each([&](world::NodeRef n) {
            if (sc.kind_name(n) != "window") return;
            if (!first.valid()) first = n;
            all.emplace_back(sc.key(n));
        });
        w.canvas().select(all);
        const auto r = sc.rect(first);
        w.camera(r.x + r.width / 2, r.y + r.height / 2, 0.4);
        const Point title = w.at(r.x + r.width / 2, r.y + 12);
        w.h.step({PointerEvent{.kind = PointerKind::down, .position = title, .button = MouseButton::left, .buttons = 1}});
        int i = 0;
        while (s.next()) {
            ++i;
            const float t = static_cast<float>(i) * 0.05f;
            w.frame(s, {PointerEvent{.kind = PointerKind::move, .position = {title.x + 150 * std::sin(t), title.y + 90 * std::sin(t * 0.6f)}, .buttons = 1}});
        }
        w.h.step({PointerEvent{.kind = PointerKind::up, .position = title, .button = MouseButton::left}});
    });
    add("wall/stream-20", "20 windows written into at 50 tokens a second each: live ones append, textures stale four times a second", [](State& s) {
        Wall w(1000, 40, "bench-wall-stream");
        const auto b = world::scene("bench-wall-stream").bounds();
        w.camera(b.x + b.width / 4, b.y + b.height / 4, 0.5);
        w.model.stream(20, 50);
        while (s.next()) w.frame(s);
        w.model.stop_stream();
    });
    add("wall/sharpen", "the camera stops at a new zoom over a wall of 1000 pages: until every window on screen is sharp (§3.5, < 300 ms)", [](State& s) {
        Wall w(1000, 40, "bench-wall-sharpen");
        const auto b = world::scene("bench-wall-sharpen").bounds();
        int i = 0;
        while (s.next()) {
            // Another level, and the pages' content new (the cache would answer an old one).
            w.canvas().set_camera({b.x + b.width / 3, b.y + b.height / 3, ++i % 2 ? 0.31 : 0.17});
            auto& sc = world::scene("bench-wall-sharpen");
            sc.each([&](world::NodeRef n) { sc.touch(n); });
            w.h.step();
            w.h.settle();
        }
    });

    // ── liquid glass (D-64): ten glass panels over a busy 1080p backdrop,
    // the frame drawn whole — by the CPU reference, and on the GPU when the
    // machine has one (lavapipe in CI: a CPU's Vulkan; a real GPU's number is
    // the report's, M4's 120 Hz target).
    auto glass_frame = [](mrender::DisplayList& dl) {
        dl.clear();
        dl.fill_rect({0, 0, 1920, 1080}, Color::hex(0x0f172a));
        for (int i = 0; i < 24; ++i)
            dl.fill_rect({static_cast<float>(i) * 80.0f + 6, 0, 36, 1080}, Color{0.2f + 0.03f * static_cast<float>(i), 0.35f, 0.85f - 0.025f * static_cast<float>(i), 1});
        for (int i = 0; i < 6; ++i) {
            mrender::Path ring;
            ring.add_circle({300.0f + static_cast<float>(i) * 260, 540}, 140).add_circle({300.0f + static_cast<float>(i) * 260, 540}, 110);
            dl.fill_path(ring, mrender::FillRule::even_odd, mrender::Paint::solid(Color::hex(0xf59e0b, 0.8f)));
        }
        const auto ref = mrender::effects().find("liquid_glass");
        const std::array<std::pair<std::string_view, float>, 3> values{{{"blur", 8}, {"tint_a", 0.12f}, {"dispersion", 0.4f}}};
        const auto params = mrender::effects().params(*ref, values);
        for (int i = 0; i < 10; ++i) {
            const Rect r{80.0f + static_cast<float>(i % 5) * 360, 140.0f + static_cast<float>(i / 5) * 440, 300, 360};
            const std::array<mrender::EffectShape, 1> shape{{{r, CornerRadii::all(28)}}};
            dl.push_layer(1, mrender::BlendMode::normal, *ref, params, r, shape);
            dl.fill_rect({r.x + 24, r.y + 24, 120, 18}, Color::hex(0xffffff, 0.85f));
            dl.pop_layer();
        }
    };
    add("glass/10-1080p-cpu", "ten liquid glass panels at 1920×1080, the frame drawn whole by the CPU reference (on the task pool, in bands)", [glass_frame](State& s) {
        mrender::DisplayList dl;
        glass_frame(dl);
        mrender::raster::Surface target(1920, 1080);
        mrender::CpuRenderer r;
        while (s.next()) (void)r.render(dl, target, {}, {.parallel = &raster_parallel()});
    });
    add("glass/10-1080p-gpu", "the same frame on the GPU (omui.rhi), submitted and waited for", [glass_frame](State& s) {
        Gpu gpu(full_hd);
        if (!gpu.ready(s)) return;
        mrender::DisplayList dl;
        glass_frame(dl);
        mrender::ImageStore images;
        while (s.next()) gpu.draw(s, dl, {&images, nullptr}, Color::hex(0x0f172a));
    });

    // What a new image costs a frame: a megabyte of pixels entering the store every frame (a canvas's
    // window textures as they arrive), drawn once; gpu_ms a megabyte is what a frame's budget of new
    // pixels is set from.
    for (const int megabytes : {1, 4, 16})
        add(std::format("render/new-image-{}mb-gpu", megabytes), "a new image of that size every frame: made, sent, drawn, waited for", [megabytes](State& s) {
            Gpu gpu(full_hd);
            if (!gpu.ready(s)) return;
            const int side = megabytes == 1 ? 512 : megabytes == 4 ? 1024 : 2048;
            auto pixels = std::make_shared<mrender::raster::Surface>(side, side);
            for (int row = 0; row < side; ++row)
                for (int column = 0; column < side; ++column)
                    pixels->at(column, row) = {static_cast<std::uint8_t>(column), static_cast<std::uint8_t>(row), 120, 255};
            mrender::ImageStore images;
            mrender::ImageRef   before{};
            while (s.next()) {
                if (before.id) images.remove(before);
                before = images.add(std::shared_ptr<const mrender::raster::Surface>(pixels));
                mrender::DisplayList dl;
                dl.draw_image(before, {0, 0, static_cast<float>(side), static_cast<float>(side)}, {0, 0, 512, 512}, mrender::Sampling::nearest);
                gpu.draw(s, dl, {&images, nullptr}, Color::white());
            }
        });

    // ── S2 (§19.3): every style pack's frame on the GPU — the studio at
    // 1080p, the volume slider moving every frame so every frame is drawn;
    // the runtime's frame (CPU) and the GPU's, both counted.
    for (std::string_view pack : themes::style_names) {
        add(std::format("styles/{}-gpu", pack),
            std::format("S2's interface in the {} pack at 1920×1080, the slider moving: the runtime's frame, then the GPU draws it whole", pack),
            [pack](State& s) {
                Gpu gpu(full_hd);
                if (!gpu.ready(s)) return;
                Headless       h(scene_options());
                styles::Studio studio;
                auto spec = styles::app(studio, pack);
                spec.setup(h.runtime());
                h.mount("main", spec.view());
                h.settle();
                mrender::text::GlyphCache glyphs(h.runtime().fonts());
                std::size_t i = 0;
                while (s.next()) {
                    studio.volume.set(static_cast<double>(++i % 100) / 100.0);
                    const auto f = h.step();
                    frame_counters(s, f);
                    gpu.draw(s, h.runtime().display_list(), {&h.runtime().images(), &glyphs}, Color::white());
                }
            });
    }

    // ── M1 ⑤: the 1000-node dashboard at 1080p, through the CPU renderer ──
    add("ui/frame/idle", "nothing changed: the frame the runtime skips", [](State& s) {
        Dashboard d;
        Headless h(scene_options());
        h.mount("main", d.view());
        h.settle();
        (void)h.pixels();
        while (s.next()) {
            const FrameOutput f = h.step();
            (void)h.pixels();
            frame_counters(s, f, &h.runtime());
        }
    });
    add("ui/frame/one-label", "M1 ⑤: one card's value changes; relayout, repaint and raster at 1920x1080", [](State& s) {
        Dashboard d;
        Headless h(scene_options());
        h.mount("main", d.view());
        h.settle();
        (void)h.pixels();
        std::size_t i = 0;
        while (s.next()) {
            const Signal<std::int32_t>& v = d.values[i++ % card_count];
            v.set(v.peek() + 1);
            const FrameOutput f = h.step();
            (void)h.pixels();
            frame_counters(s, f, &h.runtime());
        }
    });
    add("ui/frame/all-labels", "every card's value changes at once (the worst ordinary frame)", [](State& s) {
        Dashboard d;
        Headless h(scene_options());
        h.mount("main", d.view());
        h.settle();
        (void)h.pixels();
        while (s.next()) {
            d.tick.set(d.tick.peek() + 1);
            const FrameOutput f = h.step();
            (void)h.pixels();
            frame_counters(s, f, &h.runtime());
        }
    });
    add("ui/frame/animate-all", "every card moves at once (a transition on all 168): the whole frame is redrawn", [](State& s) {
        Dashboard d;
        Headless h(scene_options());
        h.mount("main", d.view());
        h.settle();
        (void)h.pixels();
        float to = 0;
        while (s.next()) {
            if (h.step().animating == false) {
                to = to == 0 ? 6.0f : 0.0f;  // turn around: another half second of motion
                d.lift.set(to);
            }
            (void)h.pixels();
        }
    });
    // Universal motion (D-93): a hundred switches flipped at once, each frame of their morphs drawn — by the
    // framework's own motion, and by ink and liquid (an effect on the way: wobble, metaball).
    auto switches = [](std::string_view motion, bool on_gpu = false) {
        return [motion, on_gpu](State& s) {
            std::optional<Gpu> gpu;
            if (on_gpu) {
                gpu.emplace(full_hd);
                if (!gpu->ready(s)) return;
            }
            auto on = signal(false);
            Headless h(scene_options());
            if (!motion.empty()) h.runtime().set_motion_choice(std::string(motion));
            std::vector<Element> rows;
            for (int r = 0; r < 10; ++r) {
                std::vector<Element> row_items;
                for (int c = 0; c < 10; ++c) {
                    Element t = toggle({.id = std::format("t{}", r * 10 + c), .checked = on, .label = std::format("Switch {}", r * 10 + c)});
                    if (!motion.empty()) t.prop("motion", Source(Value(Value::List{Value(std::string(motion)), Value("simple")})));
                    row_items.push_back(std::move(t));
                }
                rows.push_back(row({.gap = 24}, std::move(row_items)));
            }
            h.mount("main", column({.padding = 24, .gap = 20}, std::move(rows)));
            h.settle();
            mrender::text::GlyphCache glyphs(h.runtime().fonts());
            while (s.next()) {
                const FrameOutput f = h.step();
                if (!f.animating) on.set(!on.peek());  // at rest: flip them all again
                if (gpu) gpu->draw(s, h.runtime().display_list(), {&h.runtime().images(), &glyphs}, Color::white());
                else (void)h.pixels();
                frame_counters(s, f, &h.runtime());
            }
            if (gpu) s.note("list", made_of(h.runtime().display_list()));
        };
    };
    add("motion/switches-100", "a hundred switches flipped at once, the framework's own motion: every frame of their morphs drawn", switches(""));
    add("motion/switches-100-ink", "the same, ink's motion: the line wavering on the way (wobble on each)", switches("ink"));
    add("motion/switches-100-liquid", "the same, liquid's: drawn out like drops, merging on the way (metaball on each)", switches("liquid"));
    // Where they run (wobble from T2, metaball from T3: a GPU draws them), on it.
    add("motion/switches-100-ink-gpu", "ink's hundred switches with the GPU drawing every frame (omui.rhi)", switches("ink", true));
    add("motion/switches-100-liquid-gpu", "liquid's hundred switches with the GPU drawing every frame (omui.rhi)", switches("liquid", true));
    add("ui/frame/hover-sweep", "the pointer moves from button to button: hit testing, hover restyle, repaint", [](State& s) {
        Dashboard d;
        Headless h(scene_options());
        h.mount("main", d.view());
        h.settle();
        (void)h.pixels();
        const std::vector<Point> targets = button_centres(h.runtime());
        std::size_t i = 0;
        while (s.next()) {
            h.move(targets[i++ % targets.size()]);
            const FrameOutput f = h.step();
            (void)h.pixels();
            frame_counters(s, f, &h.runtime());
        }
    });
    // D-419: what an input event costs — hit testing, hover, capture, press, focus and delivery — and nothing else
    // (no paint, no action): 10,000 events over a page of some three hundred nodes, a hundred a frame.
    add("ui/input/events-10k", "10,000 pointer moves, presses, releases and keys over a page of 300 focusable boxes, 100 a frame: per event, and what each allocates",
        [](State& s) {
            InputPage page;
            while (s.next()) {
                for (const FrameInput& frame : page.frames) (void)page.rt.frame(frame);
                s.items(InputPage::events);
            }
        });
    add("ui/input/events-10k-two-participants",
        "the same 10,000 events of the system's devices with an agent's 10,000 among them, its own pointer and focus on the same page: per event of the 20,000",
        [](State& s) {
            InputPage page;
            // The agent's: the same walk, a row and a box further on, so that the two rarely meet.
            const Actor agent{"agent", "walker", {}};
            std::vector<FrameInput> frames = page.frames;
            std::vector<InputAttribution> theirs(frames.size());
            for (std::size_t f = 0; f < frames.size(); ++f) {
                for (std::size_t i = 0; i < InputPage::a_frame; ++i) {
                    InputEvent event = page.frames[(f + 37) % frames.size()].events[i];
                    if (auto* pointer = std::get_if<PointerEvent>(&event)) pointer->position.y += 30;
                    frames[f].events.push_back(std::move(event));
                }
                theirs[f] = {InputPage::a_frame, 2 * InputPage::a_frame, agent, {}, InputFrom::virtual_devices};
                frames[f].attribution = std::span(&theirs[f], 1);
            }
            while (s.next()) {
                for (const FrameInput& frame : frames) (void)page.rt.frame(frame);
                s.items(2 * InputPage::events);
            }
        });
    // D-433 … D-437: the layer participants' acts are shown on, over the dashboard with nothing of it changing: eight
    // participants, a hundred acts a second among them, each with its motion. A frame is what the layer costs — what is
    // seen now found, and drawn into the list — and what any frame does besides (ui/frame/idle).
    add("ui/presence/acts-8", "eight participants, a hundred acts a second among them over the 1000-node dashboard, each shown with its motion: the layer found and drawn (no raster)", [](State& s) {
        Dashboard d;
        Headless h(scene_options(HeadlessLevel::layout));
        h.mount(agent_presence_slot, agent_presence({.id = "presence"}));
        h.mount("main", d.view());
        h.settle();
        Runtime& rt = h.runtime();
        std::vector<std::string> places;
        const semantic::Snapshot page = h.tree().snapshot();
        for (const auto& node : page.nodes)
            if (node.role == Role::button && node.bounds && node.bounds->width > 0) places.push_back(node.id);
        auto& books = rt.kernel_books();
        double due = h.now().count();
        std::uint64_t made = 0;
        constexpr std::array kinds{meng::agent::ActKind::set, meng::agent::ActKind::set, meng::agent::ActKind::select, meng::agent::ActKind::look, meng::agent::ActKind::point};
        while (s.next()) {
            s.pause();
            for (const double now = h.now().count(); due <= now; due += 0.01, ++made) {
                meng::agent::Act act{.number = 0, .actor = std::format("agent:a{}", made % 8), .kind = kinds[made / 8 % kinds.size()], .operation = "bench.do",
                                     .targets = {{"ui", places[made * 37 % places.size()]}}, .place = {}, .time = {}, .property = "fill", .before = R"("#cbd5e1")", .after = R"("#ef4444")",
                                     .intent = {}, .code = {}, .text = {}, .at = now};
                act.number = books.acts->begin(act);
                books.presence->point(act.actor, meng::agent::Pointed{.target = act.targets.front(), .place = {}, .time = {}, .doing = {}}, now);
                act.ended = now;
                books.acts->end(act);
            }
            s.resume();
            frame_counters(s, h.step(), &rt);
        }
    });
    add("ui/graph/hover", "a graph of 200 nodes and 300 edges under a pointer that moves across it: what it hovers found, and the picture drawn (no raster)", [](State& s) {
        Headless h(scene_options(HeadlessLevel::layout));
        h.mount("main", graph_editor({.id = "graph", .graph = mesh_of_nodes(200, 300), .x = 1100, .y = 500, .zoom = 0.5}));
        h.settle();
        std::size_t step = 0;
        while (s.next()) {
            PointerEvent move;
            move.kind = PointerKind::move;
            move.position = {100 + static_cast<float>(step * 37 % 1600), 100 + static_cast<float>(step * 23 % 800)};
            ++step;
            frame_counters(s, h.step({move}), &h.runtime());
        }
    });
    add("ui/layout/resize", "the window's width changes: the whole dashboard is laid out again (no raster)", [](State& s) {
        Dashboard d;
        Headless h(scene_options(HeadlessLevel::layout));
        h.mount("main", d.view());
        h.settle();
        std::size_t i = 0;
        while (s.next()) {
            h.runtime().resize({full_hd.width - static_cast<float>(i++ % 2) * 40, full_hd.height}, 1);
            frame_counters(s, h.step());
        }
    });
    add("ui/raster/full-1080p", "the whole dashboard's display list rasterised by the CPU renderer", [](State& s) {
        Dashboard d;
        Headless h(scene_options());
        h.mount("main", d.view());
        h.settle();
        mrender::text::GlyphCache glyphs(h.runtime().fonts());
        mrender::CpuRenderer renderer;
        mrender::raster::Surface target(static_cast<int>(full_hd.width), static_cast<int>(full_hd.height));
        mrender::CpuOptions o;
        o.background = Color::white();
        const mrender::DisplayList& list = h.runtime().display_list();
        s.counter("commands", static_cast<double>(list.size()));
        while (s.next()) (void)renderer.render(list, target, {&h.runtime().images(), &glyphs}, o);
        // Where the time goes, per kind of command (one measured pass after the timed ones).
        o.measure = true;
        const mrender::RenderReport r = renderer.render(list, target, {&h.runtime().images(), &glyphs}, o);
        for (std::size_t k = 0; k < r.kinds.size(); ++k)
            if (r.kinds[k].count) s.counter(std::format("{}_ms", mrender::command_kind_name(k)), r.kinds[k].ms);
    });
    add("ui/raster/full-1080p-parallel", "the same, in bands cut by its work on the pool's frame crew (the same bytes)", [](State& s) {
        Dashboard d;
        Headless h(scene_options());
        h.mount("main", d.view());
        h.settle();
        mrender::text::GlyphCache glyphs(h.runtime().fonts());
        mrender::CpuRenderer renderer;
        mrender::raster::Surface target(static_cast<int>(full_hd.width), static_cast<int>(full_hd.height));
        mrender::CpuOptions o;
        o.background = Color::white();
        o.parallel = &raster_parallel();
        s.note("pool", std::format("{} threads, a frame's crew {} wide", Tasks::shared().threads(), Tasks::shared().frame_width()));
        while (s.next()) framed(s, [&] { (void)renderer.render(h.runtime().display_list(), target, {&h.runtime().images(), &glyphs}, o); });
    });
    add("ui/raster/full-1080p-workers-64", "the same, a task a band of 64 rows on the pool's own workers (how bands were drawn before red 160)", [](State& s) {
        struct WorkerBands final : mrender::Parallel {
            void run(std::size_t count, mlibs::memory::FunctionRef<void(std::size_t)> body) override {
                Tasks::shared().parallel_for(count, 1, [&](std::size_t begin, std::size_t end) {
                    for (std::size_t i = begin; i < end; ++i) body(i);
                });
            }
        } workers;
        Dashboard d;
        Headless h(scene_options());
        h.mount("main", d.view());
        h.settle();
        mrender::text::GlyphCache glyphs(h.runtime().fonts());
        mrender::CpuRenderer renderer;
        mrender::raster::Surface target(static_cast<int>(full_hd.width), static_cast<int>(full_hd.height));
        mrender::CpuOptions o;
        o.background = Color::white();
        o.parallel = &workers;
        o.rows_per_task = 64;
        while (s.next()) framed(s, [&] { (void)renderer.render(h.runtime().display_list(), target, {&h.runtime().images(), &glyphs}, o); });
    });
    add("ui/mount", "the dashboard is built, mounted and laid out (its first frame)", [](State& s) {
        Dashboard d;
        Headless h(scene_options(HeadlessLevel::layout));
        while (s.next()) {
            h.mount("main", d.view());
            frame_counters(s, h.step());
            s.pause();
            h.runtime().unmount("main");
            (void)h.step();
            s.resume();
        }
    });

    // ── D-247: the core standard metrics' workloads (a counter, a list, a live market board, rows) ──
    // In-process parts only: what a process presents and when is measured from outside it
    // (N1's second part), on these same views.
    add("core/engine-start", "the runtime made, no window and no view: fonts, theme, pipeline (NSH's engine start)", [](State& s) {
        std::optional<Headless> host;
        while (s.next()) {
            host.emplace(scene_options(HeadlessLevel::layout));
            s.pause();
            host.reset();
            s.resume();
        }
    });
    add("core/first-frame/counter", "a counter mounted on a fresh runtime, its first frame laid out and painted into a list (NSH's first frame)",
        [](State& s) {
            std::optional<Headless> host;
            while (s.next()) {
                s.pause();
                host.emplace(scene_options(HeadlessLevel::layout));
                Counter counter;
                s.resume();
                host->mount("main", counter.view());
                frame_counters(s, host->step());
                s.pause();
                host.reset();
                s.resume();
            }
        });
    add("core/start-to-first-pixels/counter", "from nothing to the counter's first frame as pixels: runtime made, mounted, laid out, drawn by the CPU at 800×600",
        [](State& s) {
            std::optional<Headless> host;
            while (s.next()) {
                Counter         counter;
                HeadlessOptions o = scene_options();
                o.size = {800, 600};
                host.emplace(o);
                host->mount("main", counter.view());
                frame_counters(s, host->step());
                (void)host->pixels();
                s.pause();
                host.reset();
                s.resume();
            }
        });
    const auto tap = [](HeadlessLevel level) {
        return [level](State& s) {
            Counter         counter;
            HeadlessOptions o = scene_options(level);
            o.size = {800, 600};
            Headless h(o);
            h.mount("main", counter.view());
            h.settle();
            const Rect  button = h.runtime().screen_bounds(h.runtime().find("main/inc"));
            const Point at{button.x + button.width / 2, button.y + button.height / 2};
            while (s.next()) {
                h.click(at);  // move, press and release in one frame: the handler runs, the label is laid out and painted
                if (level == HeadlessLevel::pixels) (void)h.pixels();
            }
            if (counter.count.peek() == 0) s.fail("the taps did not reach the button");
        };
    };
    add("core/tap-to-commit/counter", "one tap on the counter: event to the frame's list (NSH's event to commit)", tap(HeadlessLevel::layout));
    add("core/tap-to-pixels/counter", "one tap on the counter: event to the frame drawn by the CPU (the in-process part of input to next frame)",
        tap(HeadlessLevel::pixels));

    // `reading`: assistive technology reads the window: each frame's changes are told to the platform's mirror (what
    // the accessibility bridge does once a reader, or AT-SPI saying one may be there, has asked for the tree; C1).
    const auto list_scroll = [](bool on_gpu, bool reading = false) {
        return [on_gpu, reading](State& s) {
            std::optional<Gpu> gpu;
            if (on_gpu) {
                gpu.emplace(market_size);
                if (!gpu->ready(s)) return;
            }
            HeadlessOptions o = scene_options();
            o.size = market_size;
            Headless h(o);
            Model&   model = h.runtime().model("orders");
            std::vector<Row> rows;
            for (int i = 0; i < 10000; ++i)
                rows.push_back({std::format("o{}", i), Value{}.set("title", std::format("Order {} — {} shares at {}.{:02}", i, 100 + i % 900, 10 + i % 400, i % 100))});
            if (!model.push(std::move(rows))) return s.fail("the model refused its rows");
            h.mount("main", column({.id = "page", .background = "background"},
                                   {list_view({.id = "orders", .estimate = 36.0, .model = "orders", .height = Dim(mlibs::layout::pct(100))},
                                              [](const Row& entry, std::size_t index) {
                                                  return row({.id = "line", .padding = 8, .gap = 12, .align = "center"},
                                                                {text({.id = "title", .text = Model::label_of(entry), .grow = 1}),
                                                                 text({.id = "state", .text = index % 3 == 0 ? "filled" : "open", .style = "caption"}),
                                                                 button({.id = "open", .text = "Open"})});
                                              })}));
            h.settle();
            if (!on_gpu) (void)h.pixels();
            std::optional<accessibility::Mirror> mirror;
            if (reading) (void)mirror.emplace(h.runtime()).refresh();
            mrender::text::GlyphCache glyphs(h.runtime().fonts());
            const Point at{market_size.width / 2, market_size.height / 2};
            float       position = 0, direction = 1;
            while (s.next()) {
                constexpr float stride = 60, extent = 36.0f * 9000;  // a flick's frame; back before the end
                position += stride * direction;
                if (position > extent || position <= 0) direction = -direction;
                h.scroll(at, {0, stride * direction});
                if (on_gpu) gpu->draw(s, h.runtime().display_list(), {&h.runtime().images(), &glyphs}, Color::white());
                else (void)h.pixels();
                if (mirror && mirror->refresh().empty()) return s.fail("a scrolled list told the mirror nothing");
            }
        };
    };
    add("core/list-scroll/frame", "10,000 rows of three parts each, the wheel scrolling 60 px every frame at 1896×1030: the frame, drawn by the CPU",
        list_scroll(false));
    // Red 160: the list's frames rasterised as a window's CPU path does (only the rows the new list changes, from
    // mrender's damage tracker), three ways — the frame crew with bands cut by the frame's work (what a window does),
    // a task a band of 64 rows on the pool's own workers (what it did before), one thread. Each frame is followed by
    // 3 ms of rest, untimed, as a 120 Hz window rests between frames: the processor a frame takes (`cpu_ms`, every
    // thread of the process, from the frame's start to the end of its rest) counts what threads spend after the
    // frame, looking for work. `wakes`: the crew's helpers woken a frame; `bands`; `work_mu`: the frame's estimated
    // work (millions of CpuOptions::band_work's units) — `ns_per_unit` on one thread is how band_work was chosen.
    struct WorkerBands final : mrender::Parallel {
        void run(std::size_t count, mlibs::memory::FunctionRef<void(std::size_t)> body) override {
            Tasks::shared().parallel_for(count, 1, [&](std::size_t begin, std::size_t end) {
                for (std::size_t i = begin; i < end; ++i) body(i);
            });
        }
    };
    enum class Bands { crew, workers_64, serial };
    const auto list_raster = [](Bands way, float stride) {
        return [way, stride](State& s) {
            HeadlessOptions o = scene_options();
            o.size = market_size;
            Headless h(o);
            Model&   model = h.runtime().model("orders");
            std::vector<Row> rows;
            for (int i = 0; i < 10000; ++i)
                rows.push_back({std::format("o{}", i), Value{}.set("title", std::format("Order {} — {} shares at {}.{:02}", i, 100 + i % 900, 10 + i % 400, i % 100))});
            if (!model.push(std::move(rows))) return s.fail("the model refused its rows");
            h.mount("main", column({.id = "page", .background = "background"},
                                   {list_view({.id = "orders", .estimate = 36.0, .model = "orders", .height = Dim(mlibs::layout::pct(100))},
                                              [](const Row& entry, std::size_t index) {
                                                  return row({.id = "line", .padding = 8, .gap = 12, .align = "center"},
                                                                {text({.id = "title", .text = Model::label_of(entry), .grow = 1}),
                                                                 text({.id = "state", .text = index % 3 == 0 ? "filled" : "open", .style = "caption"}),
                                                                 button({.id = "open", .text = "Open"})});
                                              })}));
            h.settle();
            mrender::text::GlyphCache glyphs(h.runtime().fonts());
            const int width = static_cast<int>(market_size.width), height = static_cast<int>(market_size.height);
            mrender::raster::Surface target(width, height);
            mrender::DamageTracker   damage;
            mrender::CpuRenderer     renderer;
            WorkerBands              workers;
            mrender::CpuOptions      how;
            how.background = Color::white();
            how.parallel = way == Bands::crew ? &raster_parallel() : way == Bands::workers_64 ? static_cast<mrender::Parallel*>(&workers) : nullptr;
            how.rows_per_task = way == Bands::workers_64 ? 64 : 0;
            const mrender::Resources resources{&h.runtime().images(), &glyphs};
            const auto draw = [&] {
                const auto changed = damage.update(h.runtime().display_list(), width, height, 1, resources);
                how.rows = changed;
                return changed.empty() ? mrender::RenderReport{} : renderer.render(h.runtime().display_list(), target, resources, how);
            };
            const mrender::RenderReport whole = draw();
            if (way == Bands::crew) s.note("whole frame", std::format("{} units of work in {} bands", whole.work, whole.bands));
            const Point at{market_size.width / 2, market_size.height / 2};
            float       position = 0, direction = 1;
            while (s.next()) {
                s.pause();
                constexpr float extent = 36.0f * 9000;  // back before the end
                position += stride * direction;
                if (position > extent || position <= 0) direction = -direction;
                h.scroll(at, {0, stride * direction});
                s.resume();
                mrender::RenderReport report;
                framed(s, [&] { report = draw(); });
                s.counter("bands", static_cast<double>(report.bands));
                s.counter("rows", static_cast<double>(report.rows));
                s.counter("work_mu", static_cast<double>(report.work) / 1e6);
            }
            s.note("pool", std::format("{} threads, a frame's crew {} wide", Tasks::shared().threads(), Tasks::shared().frame_width()));
        };
    };
    add("core/list-scroll/raster", "the list scrolled 40 px a frame (a wheel's notch), its changed rows drawn by the frame crew in bands by their work (red 160)",
        list_raster(Bands::crew, 40));
    add("core/list-scroll/raster-workers-64", "the same, a task a band of 64 rows on the pool's own workers (how a window drew before red 160)",
        list_raster(Bands::workers_64, 40));
    add("core/list-scroll/raster-serial", "the same on one thread: against `raster`'s work_mu, a unit's time (how band_work was chosen)", list_raster(Bands::serial, 40));
    add("core/list-scroll/frame-gpu", "the same, the GPU drawing every frame (submitted and waited for)", list_scroll(true));
    add("core/list-scroll/reading", "the same drawn by the CPU, with assistive technology reading: each frame's changes told to the accessibility mirror",
        list_scroll(false, true));

    // An outline of 5,000 rows, Meng Studio's tree at its largest (window design §6): the wheel scrolling it, or a row
    // carried over it — each frame the pointer a little further, the line where it would go moved with it.
    const auto outline = [](bool carried) {
        return [carried](State& s) {
            HeadlessOptions o = scene_options();
            o.size = {360, 1000};
            Headless h(o);
            Value::List rows;
            std::vector<std::string> open;
            for (int i = 0; i < 5000; ++i) {
                Value one = Value{}.set("key", std::format("n{}", i)).set("label", std::format("node {}", i)).set("icon", "dot").set("note", "rect").set("drag", true).set("into", i % 10 == 0);
                if (i % 10 != 0) one.set("parent", std::format("n{}", i - i % 10));
                else open.push_back(std::format("n{}", i));
                rows.push_back(std::move(one));
            }
            h.mount("main", column({.padding = 0, .background = "background"},
                                   {tree_view({.id = "outline", .expanded = open, .rows = Value(std::move(rows)), .width = Dim(360.0f), .height = Dim(1000.0f)})}));
            h.settle();
            (void)h.pixels();
            const auto at = [&](PointerKind kind, float y) {
                PointerEvent event;
                event.kind = kind, event.position = {120, y};
                if (kind != PointerKind::move) event.button = MouseButton::left;
                h.step({event});
            };
            if (carried) at(PointerKind::move, 51), at(PointerKind::down, 51);
            float y = 80, position = 0, direction = 1;
            while (s.next()) {
                if (carried) {
                    y += 7 * direction;
                    if (y > 900 || y < 80) direction = -direction;
                    at(PointerKind::move, y);
                } else {
                    position += 60 * direction;
                    if (position > 30.0f * 4900 || position <= 0) direction = -direction;
                    h.scroll({180, 500}, {0, 60 * direction});
                }
                (void)h.pixels();
            }
            if (carried) at(PointerKind::up, y);
        };
    };
    add("ui/outline-5000/scroll", "a tree of 5,000 rows, the wheel scrolling 60 px every frame at 360×1000: the frame, drawn by the CPU", outline(false));
    add("ui/outline-5000/drag", "the same tree, a row carried over it, 7 px further every frame: the frame, drawn by the CPU", outline(true));

    const auto live = [](bool on_gpu) {
        return [on_gpu](State& s) {
            std::optional<Gpu> gpu;
            if (on_gpu) {
                gpu.emplace(market_size);
                if (!gpu->ready(s)) return;
            }
            Market          market;
            HeadlessOptions o = scene_options();
            o.size = market_size;
            Headless h(o);
            h.mount("main", market.view());
            h.settle();
            if (!on_gpu) (void)h.pixels();
            std::vector<NodeId> lines;
            for (std::size_t symbol = 0; symbol < Market::symbols; ++symbol) {
                const NodeId line = h.runtime().find(std::format("main/watch/s{}/line", symbol));
                if (!line) return s.fail(std::format("no sparkline for symbol {}", symbol));
                lines.push_back(line);
            }
            mrender::text::GlyphCache glyphs(h.runtime().fonts());
            s.note("nodes", std::format("{}", h.runtime().node_count()));
            while (s.next()) {
                market.tick();
                for (const NodeId line : lines) h.runtime().invalidate_paint(line);
                const FrameOutput f = h.step();
                frame_counters(s, f, &h.runtime());
                if (on_gpu) gpu->draw(s, h.runtime().display_list(), {&h.runtime().images(), &glyphs}, Color::white());
                else (void)h.pixels();
            }
        };
    };
    add("core/live-dashboard/frame",
        "22 quotes with live sparklines, a 40-level order book and a 30-row tape all changing every frame at 1896×1030: the frame, drawn by the CPU",
        live(false));
    add("core/live-dashboard/frame-gpu", "the same, the GPU drawing every frame (submitted and waited for)", live(true));

    // The row operations frameworks are compared by (js-framework-benchmark's): each to the frame's pixels.
    const auto rows_scene = [](std::function<void(Table&)> before, std::function<void(Table&)> operation) {
        return [before = std::move(before), operation = std::move(operation)](State& s) {
            Table           table;
            HeadlessOptions o = scene_options();
            o.size = market_size;
            Headless h(o);
            h.mount("main", table.view());
            h.settle();
            while (s.next()) {
                s.pause();
                before(table);
                (void)h.step();
                (void)h.pixels();
                s.resume();
                operation(table);
                frame_counters(s, h.step(), &h.runtime());
                (void)h.pixels();
            }
        };
    };
    add("core/rows/create-1000", "1000 rows made on an empty table (js-framework-benchmark: create rows)",
        rows_scene([](Table& table) { table.clear(); }, [](Table& table) { table.fill(1000); }));
    add("core/rows/replace-1000", "all 1000 rows replaced by new ones (replace all rows)",
        rows_scene([](Table& table) { table.fill(1000); }, [](Table& table) { table.fill(1000); }));
    add("core/rows/update-every-10th", "every tenth row's label changed (partial update)",
        rows_scene(
            [](Table& table) {
                table.keep(1000);
                table.restore_every(10);
            },
            [](Table& table) { table.update_every(10); }));
    add("core/rows/select", "a row chosen, the one before it let go (select row)",
        rows_scene([](Table& table) { table.keep(1000); }, [](Table& table) { table.select_next(); }));
    add("core/rows/swap", "the second row and the next to last change places (swap rows)",
        rows_scene([](Table& table) { table.keep(1000); }, [](Table& table) { table.swap(1, 998); }));
    add("core/rows/remove", "one row removed from the middle (remove row)",
        rows_scene([](Table& table) { table.keep(1000); }, [](Table& table) { table.remove(500); }));
    add("core/rows/append-1000", "1000 rows appended to 1000 (append rows)",
        rows_scene([](Table& table) { table.fill(1000); }, [](Table& table) { table.append(1000); }));
    add("core/rows/clear-1000", "1000 rows cleared (clear rows)",
        rows_scene([](Table& table) { table.fill(1000); }, [](Table& table) { table.clear(); }));

    // ── what agents and tools read ──
    add("agent/snapshot", "the semantic snapshot of the dashboard, as the JSON an agent receives", [](State& s) {
        Dashboard d;
        Headless h(scene_options(HeadlessLevel::layout));
        h.mount("main", d.view());
        h.settle();
        std::size_t bytes = 0;
        while (s.next()) {
            const std::string json = h.tree().snapshot().to_value().json();
            bytes = json.size();
        }
        s.counter("bytes", static_cast<double>(bytes));
    });

    // ── pieces alone ──
    add("text/paragraph", "shaping and breaking 2 KB of text into lines 600 px wide", [](State& s) {
        mlibs::text::FontCollection fonts{mlibs::text::harfbuzz::shaper()};
        if (auto r = fonts.add_defaults(); !r) warn("the default fonts did not load: {}", r.error());
        const std::string source = paragraph_text();
        s.items(source.size());
        while (s.next()) {
            mlibs::text::ParagraphStyle style;
            mlibs::text::Paragraph p(fonts, source, style);
            p.layout(600);
            s.counter("height", static_cast<double>(p.size().height));
        }
    });
    add("markdown/parse", "parsing a 40 KB Markdown answer into the document (md4c and the block / inline model)", [](State& s) {
        const std::string source = markdown_answer(160);
        s.items(source.size());
        while (s.next()) {
            const auto doc = mlibs::markdown::parse(source);
            s.counter("blocks", static_cast<double>(doc.root.children.size()));
        }
    });
    add("markdown/stream-token", "appending a 40 KB answer 4 bytes at a time: the cost of one streamed token", [](State& s) {
        const std::string source = markdown_answer(160);
        constexpr std::size_t token = 4;
        s.items(source.size() / token);
        while (s.next()) {
            mlibs::markdown::Stream stream;
            for (std::size_t pos = 0; pos < source.size(); pos += token) stream.append(std::string_view(source).substr(pos, token));
            s.counter("frozen_blocks", static_cast<double>(stream.stable_blocks()));
        }
    });
    add("markdown/to-html", "the document of a 40 KB answer back to HTML", [](State& s) {
        const std::string source = markdown_answer(160);
        const auto doc = mlibs::markdown::parse(source);
        s.items(source.size());
        while (s.next()) s.counter("bytes", static_cast<double>(mlibs::markdown::to_html(doc).size()));
    });
    add("text/glyph-motion", "one frame of glyph motion over 2 KB of laid-out text: every glyph's style (D-68)", [](State& s) {
        mlibs::text::FontCollection fonts{mlibs::text::harfbuzz::shaper()};
        if (auto r = fonts.add_defaults(); !r) warn("the default fonts did not load: {}", r.error());
        mlibs::text::Paragraph p(fonts, paragraph_text(), {});
        p.layout(600);
        // The glyphs as the runtime animates them: the painted runs.
        mrender::DisplayList painted;
        mrender::text::paint(p, painted, {0, 0});
        std::vector<std::span<const mrender::Glyph>> runs;
        std::size_t n = 0;
        for (const auto& c : painted.commands())
            if (const auto* g = std::get_if<mrender::DrawGlyphs>(&c)) {
                runs.emplace_back(g->glyphs);
                n += g->glyphs.size();
            }
        const GlyphMotion m = GlyphMotion::gather(3);
        s.items(n);
        double t = 0;
        while (s.next()) {
            const GlyphFrame f = glyph_frame(m, hanim::seconds(t += 0.016), runs);
            s.counter("moving", f.moving ? 1 : 0);
        }
    });
    // A gradient over the whole of a 1080p target on the CPU reference (plan §5.9 gap 6): by the row for a padded
    // linear one, a pixel at a time for the rest; a ramp of gentle steps read once a pixel, a steep one between two entries.
    struct GradientFill { std::string_view name, about; bool radial, steep; };
    for (const GradientFill fill : {GradientFill{"render/gradient-fill-1080p-linear", "a padded linear gradient of two stops over 1920 × 1080 on the CPU reference (no entry of its ramp more than a level from the next: one read a pixel)", false, false},
                                    GradientFill{"render/gradient-fill-1080p-linear-steep", "the same of six stops: a pixel's colour between two entries", false, true},
                                    GradientFill{"render/gradient-fill-1080p-radial", "a repeating radial gradient of two stops over 1920 × 1080 on the CPU reference", true, false},
                                    GradientFill{"render/gradient-fill-1080p-radial-steep", "the same of six stops", true, true}})
        add(std::string(fill.name), std::string(fill.about), [fill](State& s) {
            const std::array<mrender::GradientStop, 6> six{{{0, Color::hex(0xef4444)}, {0.2f, Color::hex(0xf59e0b)}, {0.4f, Color::hex(0x22c55e)},
                                                            {0.6f, Color::hex(0x06b6d4)}, {0.8f, Color::hex(0x6366f1)}, {1, Color::hex(0xec4899)}}};
            const std::array<mrender::GradientStop, 2> two{{{0, Color::hex(0x4f46e5)}, {1, Color::hex(0xec4899)}}};
            mrender::Paint paint;
            paint.kind = mrender::Paint::Kind::gradient;
            paint.gradient.kind = fill.radial ? mrender::GradientKind::radial : mrender::GradientKind::linear;
            paint.gradient.start = fill.radial ? Point{960, 540} : Point{0, 0};
            paint.gradient.end = {1920, 1080};
            paint.gradient.radius = 400;
            paint.gradient.spread = fill.radial ? mrender::Spread::repeat : mrender::Spread::pad;
            if (fill.steep) paint.gradient.stops = six;
            else paint.gradient.stops = two;
            mrender::DisplayList dl;
            dl.fill_rect({0, 0, 1920, 1080}, paint);
            mrender::raster::Surface surf(1920, 1080);
            mrender::CpuRenderer cpu;
            s.items(1920 * 1080);
            while (s.next()) (void)cpu.render(dl, surf, {}, {.background = Color::white()});
        });
    add("render/effect-particles", "a 480 × 320 layer bursting into particles: offscreen, effect, composite (D-68)", [](State& s) {
        mrender::DisplayList dl;
        const Rect area{20, 20, 480, 320};
        const auto ref = *mrender::effects().find("particles");
        const std::array<std::pair<std::string_view, float>, 2> given{{{"progress", 0.4f}, {"seed", 2}}};
        const auto params = mrender::effects().params(ref, given);
        dl.push_layer(1, mrender::BlendMode::normal, ref, params, area);
        for (int i = 0; i < 12; ++i)
            dl.fill_round_rect({area.x + 10.0f + 38.0f * static_cast<float>(i), area.y + 20, 30, 280}, CornerRadii::all(8),
                               mrender::Paint::solid(Color::hex(0x4f46e5 + 0x0a0a00 * static_cast<std::uint32_t>(i))));
        dl.pop_layer();
        mrender::raster::Surface surf(560, 400);
        mrender::CpuRenderer cpu;
        s.items(static_cast<std::size_t>(area.width * area.height));
        while (s.next()) {
            const auto r = cpu.render(dl, surf, {}, {.background = Color::white()});
            s.counter("skipped", static_cast<double>(r.effects_skipped));
        }
    });
    // The style packs' and motions' effects, each over the same 480 × 320 layer of rounded bars: what one costs a pixel.
    for (std::string_view name : {"wobble", "metaball", "neon", "paper"})
        add(std::format("render/effect-{}", name), std::format("a 480 × 320 layer of bars through {}: offscreen, effect, composite (per pixel)", name),
            [name](State& s) {
                mrender::DisplayList dl;
                const Rect area{20, 20, 480, 320};
                const auto ref = *mrender::effects().find(name);
                const auto params = mrender::effects().params(ref, {});
                std::array<mrender::EffectShape, 8> shapes{};
                for (int i = 0; i < 8; ++i) shapes[i] = {{area.x + 10.0f + 58.0f * static_cast<float>(i), area.y + 20, 44, 280}, CornerRadii::all(8)};
                dl.push_layer(1, mrender::BlendMode::normal, ref, params, area, shapes);
                for (const auto& sh : shapes) dl.fill_round_rect(sh.rect, sh.radii, mrender::Paint::solid(Color::hex(0x4f46e5)));
                dl.pop_layer();
                mrender::raster::Surface surf(560, 400);
                mrender::CpuRenderer cpu;
                s.items(static_cast<std::size_t>(area.width * area.height));
                while (s.next()) (void)cpu.render(dl, surf, {}, {.background = Color::white()});
            });
    add("trace/span-off", "10 000 spans while nothing records: the cost tracing adds to a normal run", [](State& s) {
        (void)mlibs::trace::stop();
        constexpr std::size_t n = 10'000;
        s.items(n);
        while (s.next())
            for (std::size_t i = 0; i < n; ++i) mlibs::trace::Span span("bench", "bench");
    });
    add("trace/span-on", "10 000 spans while a profile records", [](State& s) {
        constexpr std::size_t n = 10'000;
        s.items(n);
        while (s.next()) {
            s.pause();
            mlibs::trace::start({.events_per_thread = 2 * n});
            s.resume();
            for (std::size_t i = 0; i < n; ++i) mlibs::trace::Span span("bench", "bench");
        }
        (void)mlibs::trace::stop();
    });
    add("log/filtered-out", "10 000 debug records in a category the filter leaves out", [](State& s) {
        constexpr Log bench_log{"bench"};
        constexpr std::size_t n = 10'000;
        if (auto r = set_log_filter("*=info"); !r) warn("{}", r.error());
        s.items(n);
        while (s.next())
            for (std::size_t i = 0; i < n; ++i) bench_log.debug("record {}", i);
    });
}

}  // namespace showcase::bench
