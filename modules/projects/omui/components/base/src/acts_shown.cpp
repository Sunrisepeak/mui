// What is seen of a participant's acts at a moment (acts_shown.cppm).
module omui.ui.base;

import std;
import omui.core;
import omui.view;
import meng.agent;

namespace omui {

namespace {

using meng::agent::Act;
using meng::agent::ActKind;
using meng::agent::Target;
using hanim::Vec2;

// Seconds: how far behind what is seen may fall, what an act takes when nothing presses, how long the pointer stays at one,
// how long a piece fades, a pointer comes or goes, an operation runs before it is shown running, a new thing may take to
// be laid out, and the places of one act answer after one another.
constexpr double most_behind = 1.0, usual = 0.55, stays = 0.16, fades = 0.16, comes = 0.18, unanswered = 0.25, laid_out = 0.25, apart = 0.03, most_apart = 0.3;
constexpr std::size_t most_begun = 64, most_waiting = 256, trail_points = 18, most_places = 64;

Vec2 middle(const Rect& box) { return {box.x + box.width / 2.0, box.y + box.height / 2.0}; }
Vec2 inside(const Rect& box, Vec2 grip) { return {box.x + box.width * grip.x, box.y + box.height * grip.y}; }
bool sizeless(const Rect& box) { return box.width == 0 && box.height == 0; }
// Not shown here: no place at all (a point has one, and no size).
bool nowhere(const Rect& box) { return !std::isfinite(box.x); }
constexpr Rect none_there{std::numeric_limits<float>::quiet_NaN(), 0, 0, 0};

// Where in a box a hand coming from `from` takes hold of it: the nearest place that is well inside it.
Vec2 grip_in(const Rect& box, Vec2 from) {
    if (sizeless(box)) return {};
    const auto along = [](double low, double size, double at, double most) {
        if (size <= 0) return 0.0;
        const double margin = std::min(size / 2, most);
        return (std::clamp(at, low + margin, low + size - margin) - low) / size;
    };
    return {along(box.x, box.width, from.x, 90), along(box.y, box.height, from.y, 60)};
}

// A value as a few characters say it.
std::string briefly(const Value& value) {
    std::string out = value.type() == Value::Type::text ? std::string(value.as_string()) : value.is_number() ? std::format("{:.5g}", value.as_double()) : value.json();
    constexpr std::size_t most = 28;
    if (out.size() <= most) return out;
    std::size_t end = most;
    while (end > 0 && (static_cast<unsigned char>(out[end]) & 0xC0) == 0x80) --end;  // not inside a character
    return out.substr(0, end) + "…";
}

// A property's change in words: of two objects, the one member that differs, else as they are; "" where not known.
struct Said {
    std::string property, before, after;
};
Said said_of(const Act& act, bool reversed) {
    Said out{act.property, {}, {}};
    const auto read = [](const std::string& text) -> std::optional<Value> {
        if (text.empty()) return std::nullopt;
        auto parsed = parse_json(text);
        return parsed ? std::optional<Value>(std::move(*parsed)) : std::nullopt;
    };
    std::optional<Value> before = read(reversed ? act.after : act.before), after = read(reversed ? act.before : act.after);
    if (before && after && before->map() && after->map()) {
        std::string_view differs;
        std::size_t count = 0;
        for (const auto& [name, value] : *after->map())
            if (const Value* was = before->get(name); !was || was->json() != value.json()) differs = name, ++count;
        if (count == 1) {
            out.property += std::format("{}{}", out.property.empty() ? "" : " ", differs);
            Value one = after->get(differs) ? *after->get(differs) : Value{};
            before = before->get(differs) ? std::optional<Value>(*before->get(differs)) : std::nullopt;
            after = std::move(one);
        }
    }
    if (before && !before->is_null()) out.before = briefly(*before);
    if (after && !after->is_null()) out.after = briefly(*after);
    return out;
}

// A piece's words, what it names filled in; an arrow with nothing on one side goes with it.
std::string filled(std::string_view text, const Act& act, bool reversed) {
    const Said change = said_of(act, reversed);
    std::string out(text);
    const auto put = [&](std::string_view name, std::string_view with) {
        for (auto at = out.find(name); at != std::string::npos; at = out.find(name, at + with.size())) out.replace(at, name.size(), with);
    };
    if (change.before.empty()) put("{before} → ", "");
    if (change.after.empty()) put(" → {after}", "");
    put("{property}", change.property), put("{before}", change.before), put("{after}", change.after);
    put("{operation}", act.operation), put("{intent}", act.intent), put("{text}", act.text);
    const auto first = out.find_first_not_of(' '), last = out.find_last_not_of(' ');
    return first == std::string::npos ? std::string() : out.substr(first, last - first + 1);
}

// What the pointer does by a word of the framework's, else a cue of hanim's as large as a pointer bears.
std::optional<hanim::Recipe> hand_of(std::string_view name, double pace) {
    if (name.empty() || name == "drag" || name == "carry") return std::nullopt;
    const auto made = name == "press"    ? hanim::Recipe::named("pulse", 0.8, hanim::seconds(0.22 / pace))
                      : name == "shake"  ? hanim::Recipe::named("shake", 5, hanim::seconds(0.34 / pace))
                      : name == "nudge"  ? hanim::Recipe::named("nudge", 5, hanim::seconds(0.3 / pace))
                      : name == "bob"    ? hanim::Recipe::named("bob", 4, hanim::seconds(1.1 / pace))
                      : name == "bounce" ? hanim::Recipe::named("bounce", 9, hanim::seconds(0.5 / pace))
                                         : hanim::Recipe::named(name);
    return made ? std::optional(*made) : std::nullopt;
}

// Seconds a hand's cue goes on: a loop, twice round.
double hand_lasts(const hanim::Recipe& hand) { return hand.duration().count() * (hand.loops() ? 2 : 1); }

// Whether two waiting acts are one to whoever looks: the same thing done again to the same place.
bool same_again(const Act& one, const Act& next) {
    using enum ActKind;
    const bool again = next.kind == look || next.kind == point || next.kind == select || next.kind == hold || next.kind == set || next.kind == type || next.kind == move;
    return again && one.kind == next.kind && one.property == next.property && !one.targets.empty() && one.targets == next.targets;
}

}  // namespace

std::optional<ActsLevel> parse_acts_level(std::string_view name) noexcept {
    if (name == "full") return ActsLevel::full;
    if (name == "pointer") return ActsLevel::pointer;
    if (name == "marks") return ActsLevel::marks;
    if (name == "off") return ActsLevel::off;
    return std::nullopt;
}

void ActsShown::tell(const Act& act, const Act* undone, double known, const MarkPlace& place) {
    const auto places = [&](const std::vector<Target>& targets) {
        std::vector<Rect> out;
        for (const Target& target : targets) out.push_back(place(target, out.empty() && act.place.count ? &act.place : nullptr).value_or(none_there));
        return out;
    };
    if (const Stop* already = stop_of(act.number); already && !already->open) return;  // told ahead, now done
    const auto begun = std::ranges::find(begun_, act.number, [](const Begun& one) { return one.act.number; });
    if (act.ended < 0) {
        if (begun != begun_.end()) return;
        if (begun_.size() == most_begun) begun_.erase(begun_.begin());
        begun_.push_back({act, places(act.targets)});
        return;
    }
    told_ = known;
    Stop stop;
    stop.act = act, stop.kind = act.kind, stop.known = known, stop.due = std::max(known, act.at);
    if (begun != begun_.end() && begun->act.targets == act.targets) stop.before = std::move(begun->boxes);
    else if (begun != begun_.end() && !begun->boxes.empty() && !act.targets.empty() && begun->act.targets.front() == act.targets.front())
        stop.before = std::move(begun->boxes), stop.before.resize(act.targets.size(), none_there);
    if (begun != begun_.end()) begun_.erase(begun);
    // Shown running until now: it runs no longer.
    for (Stop& running : stops_)
        if (running.open && running.act.number == act.number) {
            running.open = false, running.over = known + fades;
            running.act.number = ++next_way_ | (std::uint64_t{1} << 63);  // the act itself is the one that follows
            for (Playing& playing : running.pieces) playing.until = std::min(playing.until, known);
            for (Way& way : ways_)
                if (way.stop == act.number) way.stop = running.act.number;
        }
    if (act.kind == ActKind::undo && undone && undone->kind != ActKind::undo) {
        stop.kind = undone->kind, stop.reversed = true;
        if (stop.act.targets.empty()) stop.act.targets = undone->targets;
        stop.act.property = undone->property, stop.act.before = undone->before, stop.act.after = undone->after;
    }
    if (stop.before.size() != stop.act.targets.size()) stop.before = places(stop.act.targets);
    stop.boxes = stop.before;
    if (stops_.size() > planned_ && !stop.reversed && !stops_.back().reversed && !stops_.back().follows && same_again(stops_.back().act, stop.act)) {
        // Its first value to its last, in the place of the one that waits.
        Act& waits = stops_.back().act;
        waits.after = act.after, waits.ended = act.ended, waits.batch = act.batch, waits.fact = act.fact;
        return;
    }
    // So many waiting that a few would never be seen: the oldest of them goes.
    if (stops_.size() - planned_ >= most_waiting) stops_.erase(stops_.begin() + static_cast<std::ptrdiff_t>(planned_));
    stops_.push_back(std::move(stop));
}

void ActsShown::point(const std::optional<meng::agent::Pointed>& where, double since) {
    if (!where) {
        if (pointed_ && !went_) went_ = since;
        pointed_.reset();
        return;
    }
    if (went_) {
        // Back again: from where it was if it had hardly gone, else it comes anew.
        if (since - *went_ > comes) came_.reset(), ways_.clear();
        went_.reset();
    }
    if (pointed_ && pointed_->target == where->target && pointed_->place == where->place) return;
    pointed_ = where;
    const auto leads_there = [&](const Act& act) { return !act.targets.empty() && std::ranges::contains(act.targets, where->target) && (act.place == where->place || !where->place.count); };
    if (std::ranges::any_of(begun_, [&](const Begun& one) { return leads_there(one.act); })) return;
    if (!stops_.empty() && !stops_.back().follows && leads_there(stops_.back().act)) return;
    if (stops_.size() > planned_ && stops_.back().follows) stops_.pop_back();  // only where it is now is of interest
    Stop stop;
    stop.follows = true, stop.known = stop.due = since;
    stop.act.number = ++next_way_ | (std::uint64_t{1} << 63), stop.act.targets = {where->target}, stop.act.place = where->place;
    stop.before = stop.boxes = {none_there};
    stops_.push_back(std::move(stop));
}

const ActsShown::Stop* ActsShown::stop_of(std::uint64_t number) const noexcept {
    const auto found = std::ranges::find(stops_, number, [](const Stop& one) { return one.act.number; });
    return found == stops_.end() ? nullptr : &*found;
}

Vec2 ActsShown::end_of(const Way& way) const noexcept {
    if (const Stop* stop = stop_of(way.stop)) {
        const std::vector<Rect>& boxes = way.was ? stop->before : stop->boxes;
        if (way.box < boxes.size() && !nowhere(boxes[way.box])) return inside(boxes[way.box], way.grip);
    }
    return way.travel.to();
}

// The way it is on: the last that had set out.
Vec2 ActsShown::pointer_at(double time) const noexcept {
    const Way* on = &ways_.front();
    for (const Way& way : ways_)
        if (way.travel.starts().count() <= time) on = &way;
    return on->travel.at(hanim::seconds(time), end_of(*on));
}

void ActsShown::go(Stop& stop, std::size_t box, bool was, Vec2 grip, double when, const Manner& manner, double least) {
    const Rect& there = was ? stop.before[box] : stop.boxes[box];
    const Vec2 to = inside(there, grip);
    if (ways_.empty() || manner.level == ActsLevel::marks) {
        // The first time it is seen it is there; so it is wherever nothing moves.
        if (!came_) came_ = when;
        ways_.push_back({hanim::Travel::standing(to).onward(hanim::seconds(when), to), stop.act.number, box, was, grip});
        return;
    }
    const TravelStyle& style = manner.theme->travel;
    const hanim::TravelRules rules{.bend = style.bend, .size = sizeless(there) ? 16.0 : std::clamp<double>(std::min(there.width, there.height), 10, 160),
                                   .least = hanim::seconds(std::max<double>(style.least, least)), .most = hanim::seconds(std::max<double>(style.most, least)), .pace = stop.pace};
    const hanim::Travel from = ways_.back().travel.ending(end_of(ways_.back()));
    ways_.push_back({from.onward(hanim::seconds(when), to, rules), stop.act.number, box, was, grip});
}

// The pieces of an act's motion, each with when it plays.
void ActsShown::play(Stop& stop) {
    stop.pieces.clear(), stop.words.clear();
    stop.over = stop.leaves;
    // Its other places answer after the first, one after another.
    const double after = std::min(most_apart, apart * static_cast<double>(stop.boxes.size() - 1)) / stop.pace;
    const bool by_hand = stop.motion.hand == "drag" || stop.motion.hand == "carry";
    for (const ActPiece& piece : stop.motion.pieces) {
        Playing one;
        // With no recipe it goes along with the hand that draws or carries it; the others begin when the hand is done.
        const bool along = piece.play.empty() && by_hand;
        one.from = (along || !by_hand ? stop.there : stop.done_with_hand) + (along ? 0 : piece.at / stop.pace);
        if (!piece.play.empty())
            if (const auto made = hanim::Recipe::named(piece.play, piece.amount, hanim::seconds(piece.lasts / stop.pace))) one.recipe = *made;
        const double lasts = piece.lasts > 0 ? piece.lasts / stop.pace : one.recipe.duration().count() / (piece.play.empty() ? 1 : stop.pace);
        one.until = along ? stop.done_with_hand + 0.08 / stop.pace : one.from + lasts + piece.stays / stop.pace;
        if (one.recipe.loops()) one.until = stop.open ? std::numeric_limits<double>::infinity() : std::max(one.until, stop.leaves);
        if (piece.draw == "words" && stop.words.empty()) stop.words = filled(piece.text, stop.act, stop.reversed);
        const bool goes = stop.reversed && piece.draw != "words" ? one.recipe.comes() : one.recipe.goes();
        stop.over = std::max(stop.over, one.until + (goes ? 0 : fades) + after);
        stop.pieces.push_back(std::move(one));
    }
}

void ActsShown::set_out(Stop& stop, double when, double pace, bool more, const Manner& manner) {
    stop.sets_out = stop.there = stop.done_with_hand = stop.leaves = stop.over = when;
    stop.pace = pace;
    if (!stop.follows) {
        using meng::agent::act_kind_name;
        const Theme& theme = *manner.theme;
        if (stop.act.kind == ActKind::undo) {
            // Backwards, as the act it takes back; a table that says something else of an undo has it so.
            const ActMotion& own = theme.act("undo", stop.act.operation, manner.participant, manner.role);
            if (!own.reversed) stop.kind = ActKind::undo, stop.reversed = false;
            stop.motion = own.reversed && stop.reversed ? theme.act(act_kind_name(stop.kind), {}, manner.participant, manner.role) : own;
        } else {
            stop.motion = theme.act(act_kind_name(stop.kind), stop.act.operation, manner.participant, manner.role);
        }
    } else {
        stop.motion.hand.clear();
    }
    stop.seen = !stop.boxes.empty() && (!nowhere(stop.boxes.front()) || !nowhere(stop.before.front()));
    if (stop.motion.hidden || !stop.seen) return;
    // Gone, or not laid out yet: where it was.
    for (std::size_t index = 0; index < stop.boxes.size(); ++index)
        if (nowhere(stop.boxes[index])) stop.boxes[index] = stop.before[index];
        else if (nowhere(stop.before[index])) stop.before[index] = stop.boxes[index];
    if (manner.level != ActsLevel::full) stop.motion.hand.clear(), stop.motion.pieces.clear();

    const Rect &was = stop.before.front(), &is = stop.boxes.front();
    const bool drags = stop.motion.hand == "drag" && !sizeless(is), carries = stop.motion.hand == "carry" && !sizeless(was) && !(was == is);
    if (stop.motion.hand == "drag" || stop.motion.hand == "carry")
        if (!drags && !carries) stop.motion.hand = "press";
    const Vec2 from = ways_.empty() ? middle(is) : pointer_at(when);
    const Vec2 first = drags ? (stop.reversed ? Vec2{1, 1} : Vec2{0, 0}) : carries ? Vec2{0.5, 0.5} : grip_in(is, from);
    go(stop, 0, carries, first, when, manner);
    stop.there = stop.done_with_hand = std::max(when, ways_.back().travel.arrives().count());
    if (drags || carries) {
        go(stop, 0, false, drags ? (stop.reversed ? Vec2{0, 0} : Vec2{1, 1}) : Vec2{0.5, 0.5}, stop.there, manner, 0.2);
        stop.done_with_hand = ways_.back().travel.arrives().count();
    }
    stop.hand = hand_of(stop.motion.hand, pace);
    // It stays long enough to be seen there; with nothing else waiting, until what its hand does is done.
    const double hand_done = stop.hand ? stop.there + hand_lasts(*stop.hand) * (more ? 0.6 : 1) : stop.done_with_hand;
    stop.leaves = manner.level == ActsLevel::marks ? when : std::max(stop.done_with_hand + (stop.follows ? 0 : stays / pace), hand_done);
    play(stop);
}

void ActsShown::plan(double time, const Manner& manner, const MarkPlace& place) {
    while (planned_ < stops_.size()) {
        Stop& next = stops_[planned_];
        // Its own way does not hold the pointer: it is left for whatever comes.
        const Stop* const last = planned_ > 0 ? &stops_[planned_ - 1] : nullptr;
        const double free = std::max(!last ? -std::numeric_limits<double>::infinity() : last->follows ? last->sets_out : last->leaves, next.known);
        if (free > time) return;
        std::size_t waiting = 1;
        while (planned_ + waiting < stops_.size() && stops_[planned_ + waiting].known <= free) ++waiting;
        const double pace = manner.pace * std::max(1.0, usual * static_cast<double>(waiting) / most_behind);
        for (std::size_t index = 0; index < next.act.targets.size(); ++index)
            if (const auto at = place(next.act.targets[index], index == 0 && next.act.place.count ? &next.act.place : nullptr)) next.boxes[index] = *at;
        // What was just put in is not laid out in the same moment.
        if (next.kind == ActKind::insert && !next.reversed && !next.boxes.empty() && nowhere(next.boxes.front()) && time - next.known < laid_out) return;
        double sets_out = free;
        if (next.due > free && !ways_.empty() && !next.boxes.empty() && !nowhere(next.boxes.front())) {
            // Known before it is due (a film's): there as it is done.
            const Vec2 from = pointer_at(free), to = middle(next.boxes.front());
            const hanim::TravelRules rules{.size = 40, .least = hanim::seconds(manner.theme->travel.least), .most = hanim::seconds(manner.theme->travel.most), .pace = pace};
            sets_out = std::max(free, next.due - hanim::travel_time(std::hypot(to.x - from.x, to.y - from.y), rules).count());
            if (sets_out > time) return;
        }
        set_out(next, sets_out, pace, waiting > 1, manner);
        ++planned_;
    }
}

bool ActsShown::idle(double time) const noexcept {
    return begun_.empty() && planned_ == stops_.size() && std::ranges::all_of(stops_, [&](const Stop& stop) { return !stop.open && stop.over <= time; });
}

const ActsSeen& ActsShown::at(double time, const Manner& manner, const MarkPlace& place) {
    seen_ = {};
    seen_pieces_.clear();
    if (manner.level == ActsLevel::off || !manner.theme) return seen_;
    // What has not been answered for a while runs: shown so until it is.
    if (manner.level == ActsLevel::full)
        for (const Begun& one : begun_) {
            if (time - one.act.at < unanswered || one.act.targets.empty() || stop_of(one.act.number)) continue;
            Stop stop;
            stop.act = one.act, stop.kind = ActKind::run, stop.open = true, stop.known = stop.due = one.act.at + unanswered;
            stop.before = stop.boxes = one.boxes;
            stops_.push_back(std::move(stop));
        }
    plan(time, manner, place);

    // What is over goes, but for the one the pointer stands at and those its trail is still of.
    const TravelStyle& style = manner.theme->travel;
    const bool trails = manner.level != ActsLevel::marks && style.trail != "none" && style.lasts > 0;
    const double remembered = time - (trails ? style.lasts : 0);
    while (ways_.size() > 1 && ways_[1].travel.starts().count() <= remembered) ways_.erase(ways_.begin());
    while (planned_ > 1 && stops_.front().over <= time && !stops_.front().open &&
           std::ranges::none_of(ways_, [&](const Way& way) { return way.stop == stops_.front().act.number; }))
        stops_.pop_front(), --planned_;
    // Where the places still looked at are now.
    for (std::size_t index = 0; index < planned_; ++index) {
        Stop& stop = stops_[index];
        if (!stop.seen) continue;
        for (std::size_t each = 0; each < stop.act.targets.size(); ++each)
            if (const auto at = place(stop.act.targets[each], each == 0 && stop.act.place.count ? &stop.act.place : nullptr)) stop.boxes[each] = *at;
    }

    seen_.moving = planned_ < stops_.size();
    if (ways_.empty()) return seen_;
    const Vec2 at = pointer_at(time);
    const double there = ways_.back().travel.arrives().count();
    seen_.under_way = time < there;
    seen_.since = there;
    seen_.moving = seen_.moving || seen_.under_way;
    double shown = came_ ? std::clamp((time - *came_) / comes, 0.0, 1.0) : 1.0;
    if (went_) shown = std::min(shown, 1 - std::clamp((time - *went_) / comes, 0.0, 1.0));
    if (manner.level == ActsLevel::marks) shown = went_ ? 0 : 1;
    seen_.there = static_cast<float>(shown);
    seen_.moving = seen_.moving || (shown > 0 && shown < 1);
    if (shown > 0) seen_.pointer = Point{static_cast<float>(at.x), static_cast<float>(at.y)};
    if (trails && shown > 0) {
        trail_.resize(trail_points);
        const std::size_t count = hanim::trail([this](hanim::seconds moment) { return pointer_at(moment.count()); }, hanim::seconds(time), {.lasts = hanim::seconds(style.lasts)}, trail_);
        seen_.trail = std::span(trail_).first(count);
        seen_.moving = seen_.moving || count > 0;
    }

    for (std::size_t index = 0; index < planned_; ++index) {
        const Stop& stop = stops_[index];
        if (!stop.seen || time < stop.sets_out) continue;
        if (!stop.follows) seen_.act = &stop.act, seen_.behind = std::max(0.0, stop.there - stop.due);
        if (time < stop.there) continue;
        // What the hand does, and what it draws or carries with it, pressed in all the way.
        if (stop.hand && time < stop.there + hand_lasts(*stop.hand)) seen_.hand = stop.hand->at(hanim::seconds(time - stop.there)).pose, seen_.moving = true;
        else if (time < stop.done_with_hand) seen_.hand.scale = {0.88, 0.88};
        for (std::size_t each = 0; each < stop.pieces.size(); ++each) {
            const Playing& playing = stop.pieces[each];
            const ActPiece& piece = stop.motion.pieces[each];
            const bool backwards = stop.reversed && piece.draw != "words";
            const bool goes = backwards ? playing.recipe.comes() : playing.recipe.goes();
            const double end = playing.until + (goes ? 0 : fades);
            const std::size_t places = piece.draw == "ring" || piece.draw == "words" ? 1 : std::min(stop.boxes.size(), most_places);
            for (std::size_t box = 0; box < places; ++box) {
                const double then = time - std::min(most_apart, apart * static_cast<double>(box)) / stop.pace;
                if (nowhere(stop.boxes[box]) || then >= end) continue;
                if (!std::isfinite(playing.until)) seen_.goes_on = true;
                else seen_.moving = true;
                if (then < playing.from) continue;
                const double elapsed = then - playing.from;
                hanim::RecipePose look = playing.recipe.at(hanim::seconds(backwards ? playing.recipe.duration().count() - elapsed : elapsed));
                if (then > playing.until) look.opacity *= 1 - (then - playing.until) / fades;
                Rect drawn = stop.boxes[box];
                if (piece.draw == "ring" || piece.draw == "words") {
                    drawn = {static_cast<float>(at.x), static_cast<float>(at.y), 0, 0};
                } else if (piece.play.empty() && time < stop.done_with_hand && box == 0) {
                    // Drawn out to where the hand is, or carried by it.
                    if (stop.motion.hand == "drag") {
                        const Rect& whole = stop.boxes[box];
                        drawn = {whole.x, whole.y, std::clamp(static_cast<float>(at.x) - whole.x, 0.0f, whole.width), std::clamp(static_cast<float>(at.y) - whole.y, 0.0f, whole.height)};
                    } else if (stop.motion.hand == "carry") {
                        const double gone = std::clamp((time - stop.there) / std::max(1e-6, stop.done_with_hand - stop.there), 0.0, 1.0);
                        const float width = std::lerp(stop.before[box].width, stop.boxes[box].width, static_cast<float>(gone));
                        const float height = std::lerp(stop.before[box].height, stop.boxes[box].height, static_cast<float>(gone));
                        drawn = {static_cast<float>(at.x) - width / 2, static_cast<float>(at.y) - height / 2, width, height};
                    }
                }
                seen_pieces_.push_back({.piece = &piece, .kind = stop.kind, .act = stop.act.number, .index = each, .box = drawn, .look = look, .words = stop.words});
            }
        }
    }
    seen_.pieces = seen_pieces_;
    return seen_;
}

hanim::RecipePose ActsShown::frame(ActKind kind, const Target& target, double time) const noexcept {
    for (std::size_t index = stops_.size(); index-- > 0;) {
        const Stop& stop = stops_[index];
        if (stop.act.kind != kind || !std::ranges::contains(stop.act.targets, target)) continue;
        hanim::RecipePose look;
        if (index >= planned_ || time < stop.there) {
            look.opacity = 0;
            return look;
        }
        for (std::size_t each = 0; each < stop.pieces.size(); ++each)
            if (stop.motion.pieces[each].draw == "frame") return stop.pieces[each].recipe.at(hanim::seconds(time - stop.pieces[each].from));
        return look;
    }
    return {};
}

}  // namespace omui
