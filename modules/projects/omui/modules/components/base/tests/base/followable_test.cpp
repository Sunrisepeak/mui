// The process measured (Live Design followable §4, D-474, LD7): a headless window drawn frame by frame at 60 a second
// with the presence layer over it, and a piece of work made of the agent's own requests — what it is about to do, eight
// seconds of nothing, a change of looks alone, another agent's change, four seconds. Read from the pictures: how long
// one stood still while a participant was at work (F1), how long from a request to the mark at its place (F2), and the
// frames in which a participant that is here had no mark (F3). And a session of changes alone, nothing said between
// them, as far apart as an agent's were: how much of it stood still (F10).
import std;
import mlibs.text.harfbuzz;
import mlibs.hash;
import omui.ui.base;
import omui.agent;
import meng.agent;
import omui.host.headless;
import mcpplibs.mtest;

using namespace omui;
using namespace mcpplibs::mtest;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection collection = [] {
        mlibs::text::FontCollection made{mlibs::text::harfbuzz::shaper()};
        (void)made.add_defaults();
        return made;
    }();
    return collection;
}

constexpr int smooth = 60, sampled = 5;                        // frames a second; of a long session
constexpr double still_at_most = 2, placed_at_most = 0.1;      // F1, F2 (seconds)

// Between one agent's changes, in seconds: as recorded on 2026-12-24, three agents designing Meng Studio's bar (those of
// forty at most).
constexpr std::array<double, 6> recorded_gaps{15, 21, 27, 6, 27, 8};
constexpr double still_share = 0.1;  // F10

struct Said {
    double           at;
    int              by;
    std::string_view name, request, place;
};
constexpr std::string_view looks = R"({"op":"ui.invoke","verb":"design.set"})";
constexpr std::array<Said, 3> said_first{{
    {0.5, 0, "intend", R"({"op":"ui.intend","text":"Tidy the settings","node":"main/body/list"})", "main/body/list"},
    {8.5, 0, "looks", looks, "main/body/swatch"},
    {9.5, 1, "another", R"({"op":"ui.act","node":"main/body/volume","action":"set_value","args":{"value":70}})", "main/body/volume"},
}};
constexpr auto changes_alone = [] {
    std::array<Said, recorded_gaps.size() + 1> out{};
    double at = 0.5;
    for (std::size_t each = 0; each < out.size(); ++each) {
        out[each] = {at, 0, "change", looks, "main/body/swatch"};
        if (each < recorded_gaps.size()) at += recorded_gaps[each];
    }
    return out;
}();

struct Measured {
    double      still = 0, still_from = 0;  // the longest stretch at work in which the picture did not change
    int         working = 0, changed = 0;   // frames at work, and those of them that differ from the one before
    std::string placed;                     // each request: how long until the mark was at its place
    double      slowest = 0;                // the longest of those (seconds); a mark that never came: the whole run
    std::array<int, 2>    unmarked{};       // frames in which ada, bo, here, had no mark
    std::array<double, 2> unmarked_from{-1, -1};
    std::string refused;                    // requests that did not run
    double      stood = 0;                  // from the first request to the last, the share in stretches over two seconds
};

// Pixels of the picture within `area` that are `ink` over white, at a third of its strength or more.
int inked(const mrender::raster::Surface& picture, Color ink, Rect area) {
    const std::array<double, 3> full{(ink.r - 1.0) * 255, (ink.g - 1.0) * 255, (ink.b - 1.0) * 255};
    const double length = full[0] * full[0] + full[1] * full[1] + full[2] * full[2];
    int count = 0;
    const int left = std::max(0, static_cast<int>(area.x)), top = std::max(0, static_cast<int>(area.y));
    const int right = std::min(picture.width(), static_cast<int>(area.right())), bottom = std::min(picture.height(), static_cast<int>(area.bottom()));
    for (int y = top; y < bottom; ++y)
        for (int x = left; x < right; ++x) {
            const mrender::raster::Rgba8 pixel = picture.at(x, y);
            const std::array<double, 3> from{pixel.r - 255.0, pixel.g - 255.0, pixel.b - 255.0};
            const double share = (from[0] * full[0] + from[1] * full[1] + from[2] * full[2]) / length;
            if (share < 0.35 || share > 1.05) continue;
            double off = 0;
            for (std::size_t channel = 0; channel < 3; ++channel) off = std::max(off, std::abs(from[channel] - share * full[channel]));
            count += off <= 6;
        }
    return count;
}

Measured measure(std::span<const Said> script, double ends, bool less_motion, int rate = smooth) {
    const int placed_frames = static_cast<int>(placed_at_most * rate);
    register_base_components();
    Headless window(HeadlessOptions{.size = {640, 400}, .fonts = &fonts(), .reduce_motion = less_motion});
    Runtime& runtime = window.runtime();
    auto volume = signal(40.0);
    auto warm = signal(false);
    // The designer's verb as it answers (D-149): a commit, nothing added, changed or removed, and where the line draws;
    // the place is its maker's for half a minute (D-488).
    (void)runtime.verbs().add({"design.set", "Set a property", Effect::reversible, "set", {}}, [&](const Value&) -> VerbResult {
        warm.set(!warm.get());
        if (const auto by = runtime.current_invocation())
            (void)runtime.claim({.part = "main/body/swatch", .intent = "A warmer swatch", .seconds = 30, .kind = meng::agent::ClaimKind::work}, by->actor);
        Value changes;
        changes.set("added", Value(Value::List{})).set("changed", Value(Value::List{})).set("removed", Value(Value::List{}));
        return Value{}.set("commit", "c1").set("changes", changes).set("node", "main/body/swatch");
    });
    window.mount("main", stack({.id = "page", .width = 640.0f, .height = 400.0f},
                               {column({.id = "body", .padding = 32, .gap = 24},
                                       {text({.id = "title", .text = "Settings"}),
                                        column({.id = "list", .gap = 8}, {text({.text = "Name"}), text({.text = "Language"}), text({.text = "Time zone"})}),
                                        slider({.id = "volume", .label = "Volume", .value = volume, .width = 240}),
                                        painter({.id = "swatch", .width = 160, .height = 40, .paint = [warm](PaintContext& ctx) {
                                                     ctx.list.fill_round_rect(ctx.content, CornerRadii::all(6), mrender::Paint::solid(Color::hex(warm.get() ? 0xfde68a : 0xd4d4d8)));
                                                 }})}),
                                agent_presence({.id = "presence"})}));
    window.settle();

    agent::ProcessSession ada{runtime, {.default_actor = "agent:ada"}}, bo{runtime, {.default_actor = "agent:bo"}};
    constexpr std::array<std::string_view, 2> names{"agent:ada", "agent:bo"};
    const Rect all{0, 0, 640, 400};

    Measured out;
    std::size_t next = 0;
    std::uint64_t before = 0;
    int stood = 0, unmoved = 0, over = 0;  // frames the picture has not changed in; those over two seconds, in all
    std::array<int, 2> here{-1, -1};  // the frame each came at
    struct Waited {
        std::string_view name;
        int              by, from;
        Rect             place;
    };
    std::vector<Waited> waited;
    const auto placed = [&](const Waited& one, double took) {
        out.placed += std::format("{}{} {:.0f} ms", out.placed.empty() ? "" : ", ", one.name, took * 1000);
        out.slowest = std::max(out.slowest, took);
    };
    const seconds begins = runtime.now();
    for (int frame = 0; frame < static_cast<int>(ends * rate); ++frame) {
        for (; next < script.size() && frame >= static_cast<int>(script[next].at * rate); ++next) {
            const Said& said = script[next];
            const Rect box = runtime.screen_bounds(runtime.find(said.place));
            std::string answer;
            (said.by == 0 ? ada : bo).request(said.request, [&](std::string_view record) { answer += record, answer += '\n'; });
            if (!answer.contains(R"("exitCode":0)")) out.refused += std::format("{}: {}", said.name, answer);
            if (here[said.by] < 0) here[said.by] = frame;
            waited.push_back({said.name, said.by, frame, {box.x - 24, box.y - 24, box.width + 48, box.height + 48}});
        }
        (void)window.step({}, begins + seconds((frame + 1.0) / rate));
        ada.poll();
        bo.poll();
        const mrender::raster::Surface& picture = window.pixels();
        const std::uint64_t now = picture.hash();
        const AgentPresenceState state = agent_presence_state(runtime, "agent:ada");
        const bool working = state.note && state.note->under_way;
        if (working) {
            ++out.working;
            out.changed += now != before;
        }
        stood = working && now == before ? stood + 1 : 0;
        if (static_cast<double>(stood) / rate > out.still) out.still = static_cast<double>(stood) / rate, out.still_from = static_cast<double>(frame - stood) / rate;
        const bool in_session = frame >= static_cast<int>(script.front().at * rate) && frame < static_cast<int>(script.back().at * rate);
        unmoved = in_session && now == before ? unmoved + 1 : 0;
        over += unmoved > still_at_most * rate;
        before = now;
        // Each one's colour as the layer gives it now (its `hue`): not fixed by who came first.
        const std::vector<AgentPresenceState> present = agent_presence_states(runtime, "agent:");
        const auto marked = [&](std::size_t who, Rect area) {
            const auto found = std::ranges::find(present, names[who], &AgentPresenceState::actor);
            return found != present.end() && inked(picture, agent_ink(window.options().theme, found->hue), area) >= 8;
        };
        std::erase_if(waited, [&](const Waited& one) {
            if (!marked(static_cast<std::size_t>(one.by), one.place)) return false;
            placed(one, static_cast<double>(frame - one.from + 1) / rate);
            return true;
        });
        for (std::size_t each = 0; each < 2; ++each)
            if (here[each] >= 0 && frame - here[each] >= placed_frames && !marked(each, all)) {
                if (out.unmarked[each]++ == 0) out.unmarked_from[each] = static_cast<double>(frame) / rate;
            }
    }
    for (const Waited& one : waited) {
        out.placed += std::format("{}{} never", out.placed.empty() ? "" : ", ", one.name);
        out.slowest = ends;
    }
    out.stood = static_cast<double>(over) / rate / (script.back().at - script.front().at);
    std::println("    followable{}: still {:.2f} s from {:.2f} s; at work {:.2f} s, {} frames of it changed; placed: {}; unmarked: ada {} from {:.2f} s, bo {} from {:.2f} s",
                 less_motion ? " (less motion)" : "", out.still, out.still_from, static_cast<double>(out.working) / rate, out.changed, out.placed, out.unmarked[0],
                 out.unmarked_from[0], out.unmarked[1], out.unmarked_from[1]);
    return out;
}

const Measured& measured(bool less_motion) {
    static const Measured moving = measure(said_first, 13.5, false), still = measure(said_first, 13.5, true);
    return less_motion ? still : moving;
}

}  // namespace

static UTest cases{"ui.base.followable", [] {
    "F1: with a participant at work the picture never stands still for over two seconds"_test = [] {
        const Measured& run = measured(false);
        expect(run.refused.empty()) << run.refused;
        expect(run.working >= 8 * smooth) << "at work through the eight seconds of nothing: " << run.working << " frames";
        expect(run.still <= still_at_most) << "stood still " << run.still << " s from " << run.still_from << " s";
    };

    "F2: from a request to the mark at its place, a tenth of a second at most"_test = [] {
        const Measured& run = measured(false);
        expect(run.slowest <= placed_at_most + 1e-9) << run.placed;
        const Measured& quiet = measured(true);
        expect(quiet.slowest <= placed_at_most + 1e-9) << "with less motion: " << quiet.placed;
    };

    "F3: every participant that is here has a mark in every picture"_test = [] {
        const Measured& run = measured(false);
        expect(run.unmarked[0] == 0 && run.unmarked[1] == 0)
            << "ada without a mark in " << run.unmarked[0] << " frames from " << run.unmarked_from[0] << " s, bo in " << run.unmarked[1] << " from " << run.unmarked_from[1] << " s";
    };

    "F10: changes alone, as far apart as an agent's were: a tenth of the session stands still at most"_test = [] {
        for (const bool less_motion : {false, true}) {
            const Measured run = measure(changes_alone, changes_alone.back().at + 1, less_motion, sampled);
            std::println("    a session of {:.0f} s{}: {:.1f} % of it stood still over {} s", changes_alone.back().at - changes_alone.front().at, less_motion ? ", less motion" : "",
                         100 * run.stood, still_at_most);
            expect(run.refused.empty()) << run.refused;
            expect(run.stood <= still_share) << run.stood;
        }
    };

    "F1 with less motion: met by the words that count, not by motion"_test = [] {
        const Measured& run = measured(true);
        expect(run.refused.empty()) << run.refused;
        expect(run.still <= still_at_most) << "stood still " << run.still << " s from " << run.still_from << " s";
        expect(run.changed <= 3 * run.working / smooth) << run.changed << " pictures in " << run.working << " frames at work: something moves";
    };
}};
