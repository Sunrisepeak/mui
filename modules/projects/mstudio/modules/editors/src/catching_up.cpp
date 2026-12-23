// mstudio.editors: catching up (editors.cppm; D-445, the workbench window's design §4.6). The window knows when its
// person was away (their devices said nothing for a minute, then something again); where others changed something
// meanwhile, the status bar offers it, and pressed, that stretch plays in the preview as a film of at most 20 s —
// then the areas are as they were. Everything it does is a request an agent can send too: `work.since`, `work.cut`
// (the passing cut `.catch-up`, a timeline like any other and no part of the history), `workbench.layout.*`,
// `workbench.area.*`. The pictures are drawn by the timeline's own picture route, a process beside the window.
module mstudio.editors;

import std;
import mlibs.json;
import mlibs.quote;
import omui.ui.base;
import mstudio;

namespace mstudio::editors {

struct Studio::Away {
    std::optional<double> input;  // the person's, as last looked at

    // The stretch offered: its record, its seconds, how long it plays, and the request that takes its cut away.
    std::string record, remove;
    double      from = 0, to = 0, length = 0;
    double      offered_at = 0;  // on the window's clock
    bool        ready = false;   // the first picture has been drawn
    // Playing: the areas it plays in, the layout as it was, where the film is.
    std::string           preview, layout;
    double                at = 0, stated = 0;
    std::optional<double> began;      // the window's clock at the film's 0 (none: its first picture is waited for)
    std::uint64_t         looks = 0;  // each look at a picture another moment, so that it is drawn or heard again

    omui::Runtime*       runtime = nullptr;
    std::uint64_t        timer = 0;
    std::shared_ptr<int> alive = std::make_shared<int>(0);
};

namespace {

constexpr double           away_after = 60;    // seconds of nothing from the person's devices
constexpr double           longest = 20;       // the stretch as a film, at most
constexpr double           ready_for = 600;    // what draws it ends when it is not looked at within this
constexpr double           every = 1.0 / 30;   // the film's steps
constexpr double           beside_zero = 1e-7;  // another moment that draws the same picture
const std::string          passing{mstudio::passing_cut};

Studio::Away& kept(Studio& studio) {
    if (!studio.away) studio.away = std::make_shared<Studio::Away>();
    return *studio.away;
}

std::optional<mlibs::json::Document> read(const Studio::Reply& reply) {
    if (!reply.done || reply.data.empty()) return std::nullopt;
    auto parsed = mlibs::json::Document::parse(reply.data, "answer");
    return parsed ? std::optional<mlibs::json::Document>(std::move(*parsed)) : std::nullopt;
}

// One request of the person's; what it changed with it is not told in the status bar (the chip says what goes on).
Studio::Reply requested(Studio& studio, const std::string& request) {
    Studio::Reply reply = studio.ask(request);
    studio.told.set({});
    return reply;
}

// Whether the picture at `time` has been drawn (a picture still owed is blank). Error: why it cannot be.
std::expected<bool, std::string> drawn(Studio& studio, double time) {
    const auto picture = studio.picture(passing, time, 1, "timeline");
    if (!picture) return std::unexpected(picture.error());
    return std::ranges::any_of(std::as_bytes(std::span((*picture)->pixels())), [](std::byte one) { return one != std::byte{0}; });
}

// What draws the passing cut is let go: a moment before 0 (`work::pictures`).
void let_go(Studio& studio, Studio::Away& held) {
    (void)studio.picture(passing, -1 - static_cast<double>(++held.looks), 1, "timeline");
    held.ready = false;
}

double time_of(Studio& studio, std::string_view area) {
    for (const Area* one : areas_of(studio.workbench().layout()))
        if (one->id == area) {
            const auto state = mlibs::json::Document::parse(one->state.empty() ? std::string_view("{}") : std::string_view(one->state), "state");
            return state ? state->root()["time"].number().value_or(0) : 0;
        }
    return 0;
}

void step(Studio& studio);
void schedule(Studio& studio, double after = every) {
    Studio::Away& held = kept(studio);
    if (held.timer || !held.runtime) return;
    held.timer = held.runtime->ambient_after(omui::seconds(after), [&studio, alive = std::weak_ptr<int>(held.alive)] {
        if (alive.expired()) return;
        kept(studio).timer = 0;
        step(studio);
    });
}

void unschedule(Studio::Away& held) {
    if (held.timer && held.runtime) held.runtime->cancel(held.timer);
    held.timer = 0;
}

void step(Studio& studio) {
    Studio::Away& held = kept(studio);
    const Studio::Missed missed = studio.missed.peek();
    const double         now = held.runtime->now().count();
    if (missed.state == Studio::Missed::State::offered) {
        // Readied while it is offered, so that the press shows it at once; let go when it is not looked at.
        const double left = held.offered_at + ready_for - now;
        if (left <= 0) {
            if (held.ready) let_go(studio, held);
            return;
        }
        if (!held.ready) {
            const auto there = drawn(studio, static_cast<double>(++held.looks) * beside_zero);
            if (!there) return;  // (said when it is pressed)
            held.ready = *there;
        }
        schedule(studio, held.ready ? left : every);
        return;
    }
    if (missed.state == Studio::Missed::State::none) return;
    const double stated = time_of(studio, held.preview);
    // Sought meanwhile (the timeline, the slider): from there on.
    if (std::abs(stated - held.stated) > 1e-6) {
        held.stated = held.at = stated;
        if (held.began) held.began = now - stated;
    }
    if (missed.state == Studio::Missed::State::playing) {
        if (!held.began) {
            const auto there = drawn(studio, static_cast<double>(++held.looks) * beside_zero);
            if (!there) {
                const std::string why = there.error();
                studio.stop_catching_up();
                studio.say(why);
                return;
            }
            if (*there) held.began = now - held.at, held.ready = true;
        } else {
            held.at = now - *held.began;
            if (held.at >= held.length) return studio.stop_catching_up();
        }
    }
    studio.running.set(Studio::Running{"timeline", passing, held.at, held.alive});
    studio.missed_step.set(studio.missed_step.peek() + 1);  // the preview draws it
    schedule(studio);
}

// The person is back: what others changed since they left, offered with its cut made and its picture readied.
void came_back(Studio& studio, Studio::Away& held, double left, double back) {
    const bool   offered = studio.missed.peek().state == Studio::Missed::State::offered;
    const double from = offered ? held.from : left;  // (not looked at yet: from when they first left)
    const auto since = read(requested(studio, std::format(R"({{"op":"work.since","participant":{},"from":{:.3f}}})", mlibs::quote::json(studio.person()), from)));
    if (!since) return;  // (no record, or no work here)
    const auto root = since->root();
    const auto count = root["count"].integer().value_or(0);
    const std::string record = root["record"].text().value_or("");
    if (count <= 0 || record.empty()) return;
    const auto cut = read(requested(studio, std::format(R"({{"op":"work.cut","record":{},"name":{},"from":{:.3f},"to":{:.3f},"within":{}}})", mlibs::quote::json(record), mlibs::quote::json(passing), from, back, longest)));
    if (!cut) return;  // (nothing of it can be shown: files written from outside, with no act)
    const auto made = cut->root();
    held.record = record, held.from = from, held.to = back;
    held.length = made["seconds"].number().value_or(0);
    held.remove = std::format(R"({{"op":"work.restore","files":[{{"file":{},"text":null,"left":{}}}]}})", mlibs::quote::json(made["file"].text().value_or("")),
                              mlibs::quote::json(made["hash"].text().value_or("")));
    held.offered_at = held.runtime->now().count();
    held.ready = false;
    unschedule(held);
    studio.missed.set({.state = Studio::Missed::State::offered, .changes = static_cast<std::size_t>(count), .minutes = std::max(1, static_cast<int>((back - from) / 60))});
    schedule(studio);
}

// The first area of the layout with an editor of this type ("" none).
std::string area_of(Studio& studio, std::string_view editor) {
    for (const Area* area : areas_of(studio.workbench().layout()))
        if (area->editor == editor) return area->id;
    return {};
}

// An area made to show the passing cut in this editor: one that is there, else one opened `side` of `beside`.
std::string shows(Studio& studio, std::string_view editor, std::string_view beside, std::string_view side) {
    std::string area = area_of(studio, editor);
    if (!area.empty()) {
        if (!requested(studio, std::format(R"({{"op":"workbench.area.switch","area":{},"editor":{},"subject":"timeline","of":{}}})", mlibs::quote::json(area), mlibs::quote::json(editor),
                                     mlibs::quote::json(passing)))
                 .done)
            return {};
    } else {
        const auto opened = read(requested(studio, std::format(R"({{"op":"workbench.area.open","editor":{},"subject":"timeline","of":{}{},"side":{}}})", mlibs::quote::json(editor), mlibs::quote::json(passing),
                                                         beside.empty() ? std::string() : std::format(R"(,"beside":{})", mlibs::quote::json(beside)), mlibs::quote::json(side))));
        if (!opened) return {};
        area = opened->root()["area"].text().value_or("");
    }
    (void)requested(studio, std::format(R"({{"op":"workbench.area.show","area":{}}})", mlibs::quote::json(area)));
    return area;
}

void play(Studio& studio) {
    Studio::Away& held = kept(studio);
    Studio::Missed missed = studio.missed.peek();
    if (missed.state != Studio::Missed::State::offered) return;
    const Studio::Reply layout = studio.ask(R"({"op":"workbench.layout.get"})");
    if (!layout.done) return studio.say(layout.text);
    held.layout = layout.data;
    held.at = held.stated = 0;
    held.began.reset();
    unschedule(held);
    // (Playing before anything is arranged: what arranges it is of the view, no step of a record.)
    missed.state = Studio::Missed::State::playing;
    studio.missed.set(missed);
    // A window filled by one area shows the others again while it plays.
    if (const auto& windows = studio.workbench().layout().windows; !windows.empty() && !windows.front().maximized.empty())
        (void)requested(studio, std::format(R"({{"op":"workbench.area.maximize","area":{}}})", mlibs::quote::json(windows.front().maximized)));
    held.preview = shows(studio, "preview", "", "right");
    if (held.preview.empty()) return studio.stop_catching_up();
    (void)shows(studio, "timeline", held.preview, "bottom");
    (void)requested(studio, std::format(R"({{"op":"workbench.area.state","area":{},"state":{{"time":0}}}})", mlibs::quote::json(held.preview)));
    make_commands(studio);  // Escape is the way back
    schedule(studio);
}

void pause(Studio& studio) {
    Studio::Away& held = kept(studio);
    Studio::Missed missed = studio.missed.peek();
    if (missed.state == Studio::Missed::State::playing) {
        missed.state = Studio::Missed::State::paused;
        held.began.reset();
    } else if (missed.state == Studio::Missed::State::paused) {
        missed.state = Studio::Missed::State::playing;
        held.began = held.runtime->now().count() - held.at;
    } else {
        return;
    }
    studio.missed.set(missed);
    schedule(studio);
}

}  // namespace

bool Studio::catching_up() const {
    const Missed::State state = missed.peek().state;
    return state == Missed::State::playing || state == Missed::State::paused;
}

std::optional<double> Studio::missed_moment(std::string_view area) const {
    if (!catching_up() || !away || away->preview != area) return std::nullopt;
    // (While the first picture is waited for, another moment each look: asked again until it is drawn.)
    return away->began || missed.peek().state == Missed::State::paused ? away->at : away->at + static_cast<double>(away->looks) * beside_zero;
}

void Studio::stop_catching_up() {
    const Missed::State state = missed.peek().state;
    if (!away || state == Missed::State::none) return;
    Away& held = *away;
    unschedule(held);
    let_go(*this, held);
    const bool played = state != Missed::State::offered;
    if (played) {
        running.set(std::nullopt);
        (void)requested(*this, std::format(R"({{"op":"workbench.layout.set","layout":{}}})", held.layout));
    }
    (void)requested(*this, held.remove);
    missed.set({});
    if (played) make_commands(*this);
    held.preview.clear(), held.layout.clear(), held.began.reset();
}

void attend(Studio& studio, omui::Runtime& runtime) {
    Studio::Away& held = kept(studio);
    held.runtime = &runtime;
    const auto input = runtime.person_input();
    if (input && input != held.input) {
        const std::optional<double> left = std::exchange(held.input, input);
        if (left && *input - *left >= away_after && !studio.catching_up()) came_back(studio, held, *left, *input);
    }
}

omui::Element missed_of(Studio& studio) {
    return omui::dynamic([&studio] {
        const Studio::Missed missed = studio.missed.get();
        std::vector<omui::Element> out;
        if (missed.state == Studio::Missed::State::none) return out;
        const auto button = [](std::string id, std::string_view icon, std::string text, std::function<void()> pressed) {
            return low(omui::button({.id = std::move(id), .icon = std::string(icon), .text = std::move(text), .variant = omui::ButtonVariant::ghost, .on_activated = std::move(pressed)}), measures::tool,
                       1.5f * measures::gap);
        };
        omui::languages().track();
        if (missed.state == Studio::Missed::State::offered) {
            out.push_back(omui::text({.id = "workbench.catchup.away",
                                      .text = words("window.missed", omui::Value{}.set("minutes", static_cast<std::int64_t>(missed.minutes)).set("count", static_cast<std::int64_t>(missed.changes))),
                                      .style = "caption",
                                      .wrap = false}));
            out.push_back(button("workbench.catchup.play", "play", words("window.catch_up"), [&studio] { play(studio); }));
            out.push_back(tool("workbench.catchup.dismiss", "close", spoken("window.not_now"), [&studio] { studio.stop_catching_up(); }));
            return out;
        }
        const bool paused = missed.state == Studio::Missed::State::paused;
        out.push_back(omui::text({.id = "workbench.catchup.playing", .text = words("window.catching_up"), .style = "caption", .wrap = false}));
        out.push_back(tool("workbench.catchup.pause", paused ? "play" : "pause", spoken(paused ? "preview.play" : "preview.pause"), [&studio] { pause(studio); }));
        out.push_back(button("workbench.catchup.stop", "last", words("window.back_to_now"), [&studio] { studio.stop_catching_up(); }));
        return out;
    });
}

}  // namespace mstudio::editors
