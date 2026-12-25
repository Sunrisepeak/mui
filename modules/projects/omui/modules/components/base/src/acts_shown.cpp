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
// be laid out, the places of one act answer after one another, a press takes to its deepest, and a pointer whose place is
// there no more lingers.
constexpr double most_behind = 1.0, usual = 0.55, stays = 0.16, fades = 0.16, comes = 0.18, unanswered = 0.25, laid_out = 0.25, apart = 0.03, most_apart = 0.3, presses = 0.1, lingers = 1.2;
// So many times as fast as when nothing presses an act can still be followed.
constexpr double fastest = 3.5;
// Drawing out or carrying takes its time however short the way.
constexpr double by_hand_least = 0.2;
// (A trail of so many places has no corners to see, a whole window's width long.)
constexpr std::size_t most_begun = 64, most_waiting = 256, most_together = 24, trail_points = 48, most_places = 64;

Vec2 middle(const Rect& box) { return {box.x + box.width / 2.0, box.y + box.height / 2.0}; }
Vec2 inside(const Rect& box, Vec2 grip) { return {box.x + box.width * grip.x, box.y + box.height * grip.y}; }
bool sizeless(const Rect& box) { return box.width == 0 && box.height == 0; }
// Not shown here: no place at all (a point has one, and no size).
bool nowhere(const Rect& box) { return !std::isfinite(box.x); }
// Drawn once, where the pointer is, however many places the act has.
bool by_the_pointer(const ActPiece& piece) { return piece.draw == "ring" || piece.draw == "words" || !act_icon(piece.draw).empty(); }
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
    const auto plain = [](const Value& one) { return one.type() == Value::Type::text ? std::string(one.as_string()) : one.is_number() ? std::format("{:.5g}", one.as_double()) : one.json(); };
    std::string out;
    // Of a map, what it says without its names, the plain ones alone: a stroke is a colour and a width.
    if (const auto* const members = value.map())
        for (const auto& [name, member] : *members)
            if (!member.map() && !member.list() && !member.is_null()) out += std::format("{}{}", out.empty() ? "" : " ", plain(member));
    if (out.empty()) out = plain(value);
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

// A piece's words, what it names filled in, of `{intent|operation}` the first that says something; an arrow with nothing
// on one side goes with it.
std::string filled(std::string_view text, const Act& act, bool reversed) {
    const Said change = said_of(act, reversed);
    const std::array<std::pair<std::string_view, std::string_view>, 6> known{{{"property", change.property}, {"before", change.before}, {"after", change.after},
                                                                              {"operation", act.operation}, {"intent", act.intent}, {"text", act.text}}};
    std::string asked(text), out;
    const auto without = [&](std::string_view part) {
        if (const auto at = asked.find(part); at != std::string::npos) asked.erase(at, part.size());
    };
    if (change.before.empty()) without("{before} → ");
    if (change.after.empty()) without(" → {after}");
    for (std::string_view rest = asked; !rest.empty();) {
        const auto open = rest.find('{'), close = open == std::string_view::npos ? open : rest.find('}', open);
        out += rest.substr(0, close == std::string_view::npos ? close : open);
        if (close == std::string_view::npos) break;
        std::string_view said;
        bool named = false;
        for (const auto part : std::views::split(rest.substr(open + 1, close - open - 1), '|'))
            if (const auto found = std::ranges::find(known, std::string_view(part), &std::pair<std::string_view, std::string_view>::first); found != known.end())
                named = true, said = said.empty() ? found->second : said;
        out += named ? said : rest.substr(open, close + 1 - open);  // (any other word in braces is as it stands)
        rest.remove_prefix(close + 1);
    }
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

double seen_for(const ActMotion& motion) {
    if (motion.hidden) return 0;
    const bool by_hand = motion.hand == "drag" || motion.hand == "carry";
    const std::optional<hanim::Recipe> hand = hand_of(motion.hand, 1);
    double seen = std::max(stays, hand ? hand_lasts(*hand) : 0.0);
    for (const ActPiece& piece : motion.pieces) {
        const auto made = piece.play.empty() ? std::expected<hanim::Recipe, hanim::PresenceError>{} : hanim::Recipe::named(piece.play, piece.amount, hanim::seconds(piece.lasts));
        // What goes round goes on for as long as the act does.
        if (!made || made->loops()) continue;
        seen = std::max(seen, piece.at + (piece.lasts > 0 ? piece.lasts : made->duration().count()) + piece.stays + (made->goes() ? 0 : fades));
    }
    return (by_hand ? by_hand_least : 0) + seen;
}

std::optional<ActsLevel> parse_acts_level(std::string_view name) noexcept {
    if (name == "full") return ActsLevel::full;
    if (name == "pointer") return ActsLevel::pointer;
    if (name == "marks") return ActsLevel::marks;
    if (name == "off") return ActsLevel::off;
    return std::nullopt;
}

void ActsShown::tell(const Act& act, const Act* undone, double known, const MarkPlace& place, std::span<const Rect> foreseen) {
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
    if (stop.due > known && foreseen.size() == stop.act.targets.size()) stop.foreseen.assign(foreseen.begin(), foreseen.end());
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
        // Back again: from where it was, or, gone, anew.
        if (gone_) came_.reset(), ways_.clear();
        went_.reset(), gone_ = false;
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
        if (!boxes.empty() && !nowhere(boxes.front())) return inside(boxes.front(), way.grip);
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

namespace {

hanim::TravelRules rules_to(const Rect& there, double pace, double least, const TravelStyle& style) {
    return {.bend = style.bend, .size = sizeless(there) ? 16.0 : std::clamp<double>(std::min(there.width, there.height), 10, 160),
            .least = hanim::seconds(std::max<double>(style.least, least)), .most = hanim::seconds(std::max<double>(style.most, least)), .pace = pace};
}
}  // namespace

void ActsShown::go(Stop& stop, bool was, Vec2 grip, double when, const Manner& manner, double least) {
    const Rect& there = was ? stop.before.front() : stop.boxes.front();
    const Vec2 to = inside(there, grip);
    if (ways_.empty() || manner.level == ActsLevel::marks) {
        // The first time it is seen it is there; so it is wherever nothing moves.
        if (!came_) came_ = when;
        ways_.push_back({hanim::Travel::standing(to).onward(hanim::seconds(when), to), stop.act.number, was, grip});
        return;
    }
    const hanim::Travel from = ways_.back().travel.ending(end_of(ways_.back()));
    ways_.push_back({from.onward(hanim::seconds(when), to, rules_to(there, stop.pace, least, manner.theme->travel)), stop.act.number, was, grip});
}

// The pieces of an act's motion, each with when it plays.
void ActsShown::play(Stop& stop) {
    stop.pieces.clear(), stop.words.clear();
    stop.over = stop.leaves;
    // Its other places answer after the first, one after another.
    const double after = std::min(most_apart, apart * static_cast<double>(stop.boxes.size() - 1)) / stop.pace;
    for (const ActPiece& piece : stop.motion.pieces) {
        Playing one;
        // With no recipe it goes along with the hand that draws or carries it; the others begin as the act is done, or,
        // backwards, end with it.
        const bool along = piece.play.empty() && (stop.drags || stop.carries);
        one.from = along ? stop.there : (stop.reversed && stop.drags ? stop.there : stop.done) + piece.at / stop.pace;
        if (!piece.play.empty())
            if (const auto made = hanim::Recipe::named(piece.play, piece.amount, hanim::seconds(piece.lasts / stop.pace))) one.recipe = *made;
        const double lasts = piece.lasts > 0 ? piece.lasts / stop.pace : one.recipe.duration().count() / (piece.play.empty() ? 1 : stop.pace);
        one.until = along ? stop.done_with_hand + (stop.reversed ? 0 : 0.08 / stop.pace) : one.from + lasts + piece.stays / stop.pace;
        if (one.recipe.loops()) one.until = stop.open ? std::numeric_limits<double>::infinity() : std::max(one.until, stop.leaves);
        if (piece.draw == "words" && stop.words.empty()) {
            stop.words = filled(piece.text, stop.act, stop.reversed);
            if (stop.others > 0 && !stop.words.empty()) stop.words += std::format("  +{}", stop.others);
        }
        stop.over = std::max(stop.over, one.until + (goes(stop, piece, one) ? 0 : fades) + after);
        stop.pieces.push_back(std::move(one));
    }
}

// Whether a piece takes itself away at its end, or is let fade. Backwards what comes in goes out, and what was drawn out
// by the hand is drawn in again.
bool ActsShown::goes(const Stop& stop, const ActPiece& piece, const Playing& playing) noexcept {
    if (stop.reversed && piece.draw != "words") return piece.play.empty() || playing.recipe.comes();
    return playing.recipe.goes();
}

void ActsShown::placed(Stop& stop, double time, const MarkPlace& place) {
    const bool ahead = time < stop.due;
    for (std::size_t each = 0; each < stop.act.targets.size(); ++each) {
        const std::optional<Rect> now = place(stop.act.targets[each], each == 0 && stop.act.place.count ? &stop.act.place : nullptr);
        if (ahead && now) stop.before[each] = *now;
        // Before it is done: what is not there yet, and what is carried, goes to where it will be.
        const bool will_be = ahead && each < stop.foreseen.size() && !nowhere(stop.foreseen[each]) && (!now || stop.kind == ActKind::move);
        if (will_be) stop.boxes[each] = stop.foreseen[each];
        else if (now) stop.boxes[each] = *now;
    }
    if (stop.pieces.empty() && !stop.act.place.count) closest(stop);
}

// What has no place of its own — a value a page keeps, among the elements it is changed with — is shown at the whole of
// its document. Beside a target that has one inside it, that says nothing more, and would mark all of it. It is known by
// lying about another target without being what holds it: a page's size may be another by the time it is done.
void ActsShown::closest(Stop& stop) {
    for (std::size_t each = stop.act.targets.size(); each-- > 0 && stop.act.targets.size() > 1;) {
        const Target& target = stop.act.targets[each];
        const Rect box = stop.boxes[each];
        if (!target.at.contains('/') || nowhere(box)) continue;
        const auto lies_about = [&](std::size_t other) {
            const Rect& inner = stop.boxes[other];
            const Target& held = stop.act.targets[other];
            return !nowhere(inner) && inner.width * inner.height < box.width * box.height && inner.x >= box.x - 0.5f && inner.y >= box.y - 0.5f &&
                   inner.right() <= box.right() + 0.5f && inner.bottom() <= box.bottom() + 0.5f && held.subject == target.subject &&
                   !held.at.starts_with(target.at + "/");
        };
        if (std::ranges::none_of(std::views::iota(std::size_t{0}, stop.act.targets.size()), lies_about)) continue;
        const auto at = static_cast<std::ptrdiff_t>(each);
        stop.act.targets.erase(stop.act.targets.begin() + at), stop.boxes.erase(stop.boxes.begin() + at), stop.before.erase(stop.before.begin() + at);
        if (each < stop.foreseen.size()) stop.foreseen.erase(stop.foreseen.begin() + at);
    }
}

void ActsShown::decide(Stop& stop, const Manner& manner) {
    if (stop.follows) {
        stop.motion.hand.clear();
    } else if (const Theme& theme = *manner.theme; stop.act.kind == ActKind::undo) {
        // Backwards, as the act it takes back; a table that says something else of an undo has it so.
        const ActMotion& own = theme.act("undo", stop.act.operation, manner.participant, manner.role, stop.act.number);
        if (!own.reversed) stop.kind = ActKind::undo, stop.reversed = false;
        stop.motion = own.reversed && stop.reversed ? theme.act(meng::agent::act_kind_name(stop.kind), {}, manner.participant, manner.role) : own;
    } else {
        stop.motion = theme.act(meng::agent::act_kind_name(stop.kind), stop.act.operation, manner.participant, manner.role, stop.act.number);
    }
    stop.seen = !stop.boxes.empty() && (!nowhere(stop.boxes.front()) || !nowhere(stop.before.front()));
    if (stop.motion.hidden || !stop.seen) return;
    // Gone, or not laid out yet: where it was.
    for (std::size_t index = 0; index < stop.boxes.size(); ++index)
        if (nowhere(stop.boxes[index])) stop.boxes[index] = stop.before[index];
        else if (nowhere(stop.before[index])) stop.before[index] = stop.boxes[index];
    if (manner.level != ActsLevel::full) stop.motion.hand.clear(), stop.motion.pieces.clear();
    const Rect &was = stop.before.front(), &is = stop.boxes.front();
    stop.drags = stop.motion.hand == "drag" && !sizeless(is);
    stop.carries = stop.motion.hand == "carry" && !sizeless(was) && !(was == is);
    if (!stop.drags && !stop.carries && (stop.motion.hand == "drag" || stop.motion.hand == "carry")) stop.motion.hand = "press";
}

namespace {

// Where in its place a hand takes hold, and where it lets go.
Vec2 takes_hold(bool drags, bool carries, bool reversed, const Rect& is, Vec2 from) { return drags ? (reversed ? Vec2{1, 1} : Vec2{0, 0}) : carries ? Vec2{0.5, 0.5} : grip_in(is, from); }
Vec2 lets_go(bool drags, bool reversed) { return drags ? (reversed ? Vec2{0, 0} : Vec2{1, 1}) : Vec2{0.5, 0.5}; }
double between(Vec2 a, Vec2 b) { return std::hypot(b.x - a.x, b.y - a.y); }

}  // namespace

double ActsShown::takes(const Stop& stop, Vec2 from, const Manner& manner) const {
    if (ways_.empty() || manner.level == ActsLevel::marks) return 0;
    const TravelStyle& style = manner.theme->travel;
    const Rect &held = stop.carries ? stop.before.front() : stop.boxes.front(), &is = stop.boxes.front();
    const Vec2 first = inside(held, takes_hold(stop.drags, stop.carries, stop.reversed, is, from));
    const double comes_there = hanim::travel_time(between(from, first), rules_to(held, 1, 0, style)).count();
    if (stop.drags || stop.carries)
        return comes_there + hanim::travel_time(between(first, inside(is, lets_go(stop.drags, stop.reversed))), rules_to(is, 1, by_hand_least, style)).count();
    return comes_there + (stop.motion.hand == "press" ? presses : 0);
}

void ActsShown::set_out(Stop& stop, double when, double pace, bool more, const Manner& manner) {
    stop.sets_out = stop.there = stop.done_with_hand = stop.done = stop.leaves = stop.over = when;
    stop.pace = pace;
    if (stop.motion.hidden || !stop.seen) return;
    const Vec2 from = ways_.empty() ? middle(stop.boxes.front()) : pointer_at(when);
    stop.stands = takes_hold(stop.drags, stop.carries, stop.reversed, stop.boxes.front(), from);
    go(stop, stop.carries, stop.stands, when, manner);
    stop.there = stop.done_with_hand = std::max(when, ways_.back().travel.arrives().count());
    if (stop.drags || stop.carries) {
        stop.stands = lets_go(stop.drags, stop.reversed);
        go(stop, false, stop.stands, stop.there, manner, by_hand_least);
        stop.done_with_hand = ways_.back().travel.arrives().count();
    }
    // Seen done as its hand is done; not before it is.
    stop.done = std::max(stop.done_with_hand, stop.due);
    stop.behind = std::max(stop.behind, stop.done - stop.due);
    stop.hand = hand_of(stop.motion.hand, pace);
    // It stays long enough to be seen there; with nothing else waiting, until what its hand does is done.
    const double hand_done = stop.hand ? stop.there + hand_lasts(*stop.hand) * (more ? 0.6 : 1) : stop.done;
    stop.leaves = manner.level == ActsLevel::marks ? when : std::max(stop.done + (stop.follows ? 0 : stays / pace), hand_done);
    play(stop);
}

// One seen while the pointer goes to another: at its own place, by its pieces alone.
void ActsShown::answer(Stop& stop, double when, double pace, const Manner& manner) {
    stop.sets_out = stop.there = stop.done_with_hand = stop.done = stop.leaves = stop.over = when;
    stop.pace = pace, stop.aside = true;
    if (stop.motion.hidden || !stop.seen || manner.level != ActsLevel::full) return;
    stop.motion.hand.clear(), stop.drags = stop.carries = false;
    std::erase_if(stop.motion.pieces, by_the_pointer);
    play(stop);
}

void ActsShown::plan(double time, const Manner& manner, const MarkPlace& place) {
    while (planned_ < stops_.size()) {
        // Its own way does not hold the pointer: it is left for whatever comes.
        const Stop* const last = planned_ > 0 ? &stops_[planned_ - 1] : nullptr;
        const double free = std::max(!last ? -std::numeric_limits<double>::infinity() : last->follows ? last->sets_out : last->leaves, stops_[planned_].known);
        if (free > time) return;
        // So fast that each that waits is seen within `most_behind` of its being done; what is faster than anyone follows is
        // made up by seeing several together.
        double pace = 1;
        std::size_t waiting = 0;
        for (; planned_ + waiting < stops_.size() && stops_[planned_ + waiting].known <= free; ++waiting)
            pace = std::max(pace, usual * static_cast<double>(waiting + 1) / std::max(0.1, stops_[planned_ + waiting].due + most_behind - free));
        std::size_t together = std::clamp<std::size_t>(static_cast<std::size_t>(pace / fastest), 1, waiting);
        pace = std::min(pace, fastest);
        for (std::size_t each = 0; each < together; ++each) placed(stops_[planned_ + each], time, place);
        // The pointer goes to the last of them that is shown here.
        std::size_t at = together - 1;
        while (at > 0 && (stops_[planned_ + at].boxes.empty() || nowhere(stops_[planned_ + at].boxes.front()))) --at;
        together = at + 1;
        Stop& next = stops_[planned_ + at];
        // What was just put in is not laid out in the same moment.
        if (next.kind == ActKind::insert && !next.reversed && std::ranges::any_of(next.boxes, nowhere) && time - next.due < laid_out) {
            next.known = std::max(next.known, time);
            return;
        }
        decide(next, manner);
        double sets_out = free;
        if (next.due > free && next.seen && !next.motion.hidden) {
            // Known before it is done (a film's): done as its hand is.
            const double needs = takes(next, ways_.empty() ? Vec2{} : pointer_at(free), manner);
            pace = std::clamp(needs / ((next.due - free) * manner.pace), pace, fastest);
            sets_out = std::max(free, next.due - needs / (pace * manner.pace));
            if (sets_out > time) return;
        }
        pace *= manner.pace;
        next.others = together - 1;
        for (std::size_t each = 0; each + 1 < together; ++each) next.behind = std::max(next.behind, free - stops_[planned_ + each].due);
        set_out(next, sets_out, pace, waiting > together, manner);
        // The others answer in the order they were done, as the pointer goes by.
        const std::size_t skipped = together - 1 > most_together ? together - 1 - most_together : 0;
        for (std::size_t each = 0; each + 1 < together; ++each) {
            Stop& other = stops_[planned_ + each];
            decide(other, manner);
            if (each < skipped) other.motion.hidden = true;
            const double along = static_cast<double>(each + 1 - std::min(each + 1, skipped)) / static_cast<double>(together - skipped);
            answer(other, std::max(std::lerp(sets_out, next.there, along), other.due), pace, manner);
        }
        planned_ += together;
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
            if (one.act.targets.empty() || stop_of(one.act.number)) continue;
            if (time - one.act.at < unanswered) {
                seen_.next = std::min(seen_.next, one.act.at + unanswered);
                continue;
            }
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
    // Where the places still looked at are now (one that answers aside is over too soon to follow).
    for (std::size_t index = 0; index < planned_; ++index)
        if (stops_[index].seen && !stops_[index].aside) placed(stops_[index], time, place);

    seen_.moving = planned_ < stops_.size();
    if (ways_.empty()) return seen_;
    const Vec2 at = pointer_at(time);
    const double there = ways_.back().travel.arrives().count();
    seen_.under_way = time < there;
    seen_.since = there;
    seen_.moving = seen_.moving || seen_.under_way;
    double shown = came_ ? std::clamp((time - *came_) / comes, 0.0, 1.0) : 1.0;
    if (went_) {
        // Its place is there no more (what stood there is gone, or they are): it goes once what it does is done.
        double leaves = *went_;
        for (std::size_t index = 0; index < planned_; ++index)
            if (const Stop& stop = stops_[index]; stop.seen && !stop.follows && !stop.aside) leaves = std::max(leaves, stop.leaves + lingers);
        if (planned_ == stops_.size()) shown = std::min(shown, 1 - std::clamp((time - leaves) / comes, 0.0, 1.0));
        if (shown <= 0) gone_ = true;
        else if (time < leaves) seen_.next = std::min(seen_.next, leaves);
        else seen_.moving = true;
    }
    if (manner.level == ActsLevel::marks) shown = went_ ? 0 : 1;
    seen_.there = static_cast<float>(shown);
    seen_.moving = seen_.moving || (!went_ && shown < 1);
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
        if (!stop.follows && !stop.aside) seen_.act = &stop.act, seen_.behind = stop.behind;
        if (!stop.aside) seen_.at = nullptr;
        if (time < stop.there) continue;
        if (!stop.aside) seen_.at = &stop.act.targets.front();
        // Its words stand where it was done, and go as the pointer sets out for the next.
        double left = std::numeric_limits<double>::infinity();
        if (!stop.words.empty())
            for (std::size_t later = index + 1; later < planned_ && !std::isfinite(left); ++later)
                if (stops_[later].seen && !stops_[later].aside) left = stops_[later].sets_out;
        const Vec2 stood = inside(stop.boxes.front(), stop.stands);
        // What the hand does, and what it draws or carries with it, pressed in all the way.
        if (stop.hand && time < stop.there + hand_lasts(*stop.hand)) seen_.hand = stop.hand->at(hanim::seconds(time - stop.there)).pose, seen_.moving = true;
        else if (time < stop.done_with_hand) seen_.hand.scale = {0.88, 0.88};
        for (std::size_t each = 0; each < stop.pieces.size(); ++each) {
            const Playing& playing = stop.pieces[each];
            const ActPiece& piece = stop.motion.pieces[each];
            const bool backwards = stop.reversed && piece.draw != "words";
            const double end = std::min(playing.until + (goes(stop, piece, playing) ? 0 : fades), piece.draw == "words" ? left + fades : std::numeric_limits<double>::infinity());
            const std::size_t places = by_the_pointer(piece) ? 1 : std::min(stop.boxes.size(), most_places);
            for (std::size_t box = 0; box < places; ++box) {
                const double then = time - std::min(most_apart, apart * static_cast<double>(box)) / stop.pace;
                if (nowhere(stop.boxes[box]) || then >= end) continue;
                if (!std::isfinite(playing.until)) seen_.goes_on = true;
                else seen_.moving = true;
                if (then < playing.from) continue;
                const double elapsed = then - playing.from;
                hanim::RecipePose look = playing.recipe.at(hanim::seconds(backwards ? playing.recipe.duration().count() - elapsed : elapsed));
                if (then > playing.until) look.opacity *= 1 - (then - playing.until) / fades;
                if (piece.draw == "words" && then > left) look.opacity *= 1 - (then - left) / fades;
                Rect drawn = stop.boxes[box];
                if (by_the_pointer(piece)) {
                    drawn = {static_cast<float>(stood.x), static_cast<float>(stood.y), 0, 0};
                } else if (piece.play.empty() && time < stop.done_with_hand && box == 0) {
                    // Drawn out to where the hand is, or carried by it.
                    if (stop.drags) {
                        const Rect& whole = stop.boxes[box];
                        drawn = {whole.x, whole.y, std::clamp(static_cast<float>(at.x) - whole.x, 0.0f, whole.width), std::clamp(static_cast<float>(at.y) - whole.y, 0.0f, whole.height)};
                    } else if (stop.carries) {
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
