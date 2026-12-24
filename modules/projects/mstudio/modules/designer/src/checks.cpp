// The least checks in the thinking time (mstudio.designer:checks, D-486).
module mstudio.designer;

import std;
import omui.core;
import omui.view;
import omui.player;
import :checks;

namespace mstudio::designer {

namespace {

constexpr float narrow = 360;  // the narrow window looked at, logical pixels
constexpr std::size_t told_at_once = 3, told_bytes = 400;

std::string key_of(const Checks::Found& found) { return std::format("{}\n{}", found.node, found.kind); }

// Frames are being made for something a person sees or does.
bool busy(const omui::Runtime& rt) {
    const omui::FrameDemand& demand = rt.frame_demand();
    return !demand.idle() && (demand.reason == "animation" || demand.reason == "input" || demand.reason == "camera");
}

std::string line(const Checks::Found& found) {
    const std::string at = found.node.empty() ? std::string("the window") : std::format("`{}`", found.node);
    return found.where.empty() ? std::format("{}: {}", at, found.fact) : std::format("{}: {} ({})", at, found.fact, found.where);
}

}  // namespace

Checks::~Checks() {
    if (timer) rt.cancel(timer);
}

void Checks::changed(const std::string& by, Texts_ from, Texts_ now) {
    if (!before) before = std::move(from);
    after = std::move(now);
    doing.reset();
    if (!std::ranges::contains(who, by)) who.push_back(by);
    schedule(0.2);
}

void Checks::moved(Texts_ now) {
    if (!after) {
        last.reset();
        return;
    }
    after = std::move(now);
    doing.reset();
}

void Checks::schedule(double delay) {
    if (timer) rt.cancel(timer);
    const std::uint64_t asked_then = requests;
    timer = rt.ambient_after(omui::seconds(delay), [this, asked_then] {
        timer = 0;
        if (busy(rt) || requests != asked_then) return schedule(0.2);
        step();
    });
}

void Checks::step() {
    if (work()) schedule(0.0);
}

bool Checks::work() {
    if (!after) return false;
    // What was wrong before the changes, once: the last look's, where it was of those texts.
    if (!base || base->texts != *before) {
        if (last && last->texts == *before) base = *last;
        else {
            if (!doing) doing = Look{.texts = *before, .shown = nullptr, .found = {}, .next = 0};
            if (look(*doing)) {
                base = Seen{std::move(doing->texts), std::move(doing->found)};
                doing.reset();
            }
            return true;
        }
    }
    if (!doing) doing = Look{.texts = *after, .shown = nullptr, .found = {}, .next = 0};
    if (!look(*doing)) return true;
    last = Seen{std::move(doing->texts), std::move(doing->found)};
    doing.reset();
    tell();
    return false;
}

bool Checks::look(Look& at) {
    const auto add = [&](const std::vector<omui::LookProblem>& problems, std::string_view where) {
        for (const omui::LookProblem& problem : problems) {
            Found found{problem.node, problem.kind, problem.fact, std::string(where)};
            if (std::ranges::none_of(at.found, [&](const Found& one) { return key_of(one) == key_of(found); }))
                at.found.push_back(std::move(found));
        }
    };
    if (!at.shown) {
        auto made = twin();
        if (!made) return true;  // no twin here: nothing is looked at
        at.shown = std::move(*made);
        omui::Runtime& copy = at.shown->runtime();
        copy.resize(rt.size(), rt.scale());
        copy.set_dark_preferred(rt.dark_preferred());
        if (auto ran = at.shown->player().show(at.texts); !ran) {
            at.found.push_back({"", "error", std::format("it does not run: {}", ran.error()), ""});
            return true;
        }
        at.shown->settle();
        add(copy.look_problems(), "");
        at.next = 1;
        return false;
    }
    omui::Runtime& copy = at.shown->runtime();
    if (at.next == 1) {
        at.next = 2;
        if (copy.theme_follows_preference()) {
            copy.set_dark_preferred(!rt.dark_preferred());
            at.shown->settle();
            add(copy.look_problems(), "the other scheme");
            copy.set_dark_preferred(rt.dark_preferred());
            return false;
        }
    }
    if (rt.size().width > narrow) {
        copy.resize({narrow, rt.size().height}, rt.scale());
        at.shown->settle();
        add(copy.look_problems(), "360 wide");
    }
    at.shown.reset();
    return true;
}

void Checks::tell() {
    // What the change brought: wrong now, not before it, and not said yet.
    std::set<std::string, std::less<>> had, now;
    for (const Found& found : base->found) had.insert(key_of(found));
    for (const Found& found : last->found) now.insert(key_of(found));
    std::erase_if(said, [&](const std::string& key) { return !now.contains(key); });
    std::vector<std::string> lines;
    std::size_t bytes = 0, more = 0;
    for (const Found& found : last->found) {
        const std::string key = key_of(found);
        if (had.contains(key) || said.contains(key)) continue;
        said.insert(key);
        std::string one = line(found);
        if (lines.size() < told_at_once && bytes + one.size() <= told_bytes) bytes += one.size(), lines.push_back(std::move(one));
        else ++more;
    }
    if (more && !lines.empty()) lines.back() += std::format(" (and {} more)", more);
    if (!lines.empty())
        for (const std::string& participant : who) rt.keep_checks(participant, lines);
    who.clear();
    before.reset();
    after.reset();
    base = last;
}

}  // namespace mstudio::designer
