// meng.agent:annotations (annotations.cppm): the book of annotations, and of the reviews whose marks some of them are.
module meng.agent;

import std;
import openas;
import mlibs.json;
import mcpplibs.os;

namespace meng::agent {

namespace {

// Whether `address` is `node` or inside it ("sky/sun" is inside "sky").
bool at_or_inside(std::string_view address, std::string_view node) {
    return address == node || (address.size() > node.size() && address.starts_with(node) && address[node.size()] == '/');
}

std::string numbers(std::span<const double> values) {
    std::string out = "[";
    for (std::size_t index = 0; index < values.size(); ++index) out += std::format("{}{}", index ? "," : "", values[index]);
    return out + "]";
}

std::string words(std::span<const std::string> values) {
    std::string out = "[";
    for (const std::string& value : values) out += std::format("{}{}", out.size() > 1 ? "," : "", json_text(value));
    return out + "]";
}

std::string seen_json(const Seen& seen) {
    std::string out;
    const auto member = [&](std::string_view key, const std::string& value) { out += std::format("{}{}:{}", out.empty() ? "" : ",", json_text(key), value); };
    if (!seen.version.empty()) member("version", seen.version);
    if (seen.time) member("time", std::format("{}", *seen.time));
    if (seen.size) member("size", numbers(*seen.size));
    if (seen.scale > 0) member("scale", std::format("{}", seen.scale));
    if (!seen.source.empty()) member("source", json_text(seen.source));
    if (!seen.values.empty()) member("values", seen.values);
    if (!seen.picture.empty()) member("picture", json_text(seen.picture));
    return "{" + out + "}";
}

std::string puts_json(const std::map<std::string, std::string>& puts) {
    std::string out;
    for (const auto& [property, value] : puts) out += std::format("{}{}:{}", out.empty() ? "" : ",", json_text(property), value);
    return std::format("{{{}}}", out);
}

// A mark's members of its annotation, after a comma.
std::string mark_members(const Mark& mark) {
    std::string out = std::format(R"(,"review":{},"number":{},"asks":"{}","state":"{}")", mark.review, mark.number, name(mark.asks), name(mark.state));
    if (mark.box) out += std::format(R"(,"box":{})", numbers(*mark.box));
    if (!mark.ink.empty()) {
        std::string lines;
        for (const std::vector<double>& line : mark.ink) lines += std::format("{}{}", lines.empty() ? "" : ",", numbers(line));
        out += std::format(R"(,"ink":[{}])", lines);
    }
    if (!mark.pictures.empty()) out += std::format(R"(,"pictures":{})", words(mark.pictures));
    if (!mark.with.empty()) out += std::format(R"(,"with":{})", words(mark.with));
    if (!mark.puts.empty()) out += std::format(R"(,"puts":{})", puts_json(mark.puts));
    out += std::format(R"(,"seen":{})", seen_json(mark.seen));
    if (!mark.taker.empty()) out += std::format(R"(,"taker":{})", json_text(mark.taker));
    if (!mark.suggested.empty()) out += std::format(R"(,"suggested":{})", json_text(mark.suggested));
    if (!mark.batches.empty()) {
        std::string batches;
        for (const std::uint64_t batch : mark.batches) batches += std::format("{}{}", batches.empty() ? "" : ",", batch);
        out += std::format(R"(,"batches":[{}])", batches);
    }
    return out;
}

// A claim's part for a place: "<subject>/<address>", a subject's name for the whole of it.
std::string part_of(std::string_view subject, std::string_view address) {
    return address.empty() ? std::string(subject) : std::format("{}/{}", subject, address);
}

// Whether a mark of a review handed over still waits to be closed.
bool open_mark(const Annotation& one) { return one.mark && one.mark->state != MarkState::closed; }

}  // namespace

std::string_view name(Asks asks) noexcept {
    constexpr std::array<std::string_view, 3> names{"change", "question", "keep"};
    return names[static_cast<std::size_t>(asks)];
}

std::optional<Asks> asks_named(std::string_view word) noexcept {
    for (const Asks asks : {Asks::change, Asks::question, Asks::keep})
        if (name(asks) == word) return asks;
    return std::nullopt;
}

std::string_view name(MarkState state) noexcept {
    constexpr std::array<std::string_view, 6> names{"draft", "open", "taken", "asked", "done", "closed"};
    return names[static_cast<std::size_t>(state)];
}

std::string_view name(ReviewState state) noexcept {
    constexpr std::array<std::string_view, 3> names{"making", "submitted", "left"};
    return names[static_cast<std::size_t>(state)];
}

std::string json_of(const Annotation& annotation) {
    std::string thread;
    for (const Remark& remark : annotation.thread)
        thread += std::format(R"({}{{"by":{},"text":{},"at":{},"{}":"{}"}})", thread.empty() ? "" : ",", json_text(remark.by), json_text(remark.text), remark.at,
                              openas::content::key, openas::content::remark);
    std::string out = std::format(R"({{"id":{},"subject":{},"address":{},"property":{},"resolved":{},"detached":{},"thread":[{}])", annotation.id,
                                  json_text(annotation.subject), json_text(annotation.address), json_text(annotation.property), annotation.resolved, annotation.detached, thread);
    if (annotation.resolved) out += std::format(R"(,"resolved_by":{},"resolved_at":{})", json_text(annotation.resolved_by), annotation.resolved_at);
    if (annotation.mark) out += mark_members(*annotation.mark);
    return out + "}";
}

namespace {

// What a review is, without what is in it.
std::string head_json(const Review& of) {
    std::string out = std::format(R"({{"id":{},"by":{},"state":"{}","from":{:.3f},"version":{})", of.id, json_text(of.by), name(of.state), of.from, of.version);
    if (of.time) out += std::format(R"(,"time":{})", *of.time);
    return out;
}

// A mark handed over, whole: what was marked, and what happened to its places since the picture — one entry a batch and
// node, the latest 32.
std::string told_whole(const Annotation& one, const Review& of, const Changes& changes) {
    struct Entry {
        std::uint64_t            version = 0, batch = 0;
        std::string              by, at;
        std::vector<std::string> changed;
    };
    std::vector<Entry> entries;
    bool lost = false;
    std::vector<std::string_view> places{one.mark->marked};
    places.insert(places.end(), one.mark->with.begin(), one.mark->with.end());
    for (const std::string_view place : places) {
        const PlaceSince since = place_since(changes, of.cursor, one.subject, place);
        lost = lost || since.lost;
        for (const Delta& delta : since.changes) {
            const std::string what = delta.property.empty() ? delta.kind : delta.property;
            auto found = std::ranges::find_if(entries, [&](const Entry& each) { return each.batch == delta.batch && each.at == delta.address; });
            if (found == entries.end()) found = entries.insert(entries.end(), {.version = delta.cursor, .batch = delta.batch, .by = openas::format(delta.actor), .at = delta.address, .changed = {}});
            found->version = std::max(found->version, delta.cursor);
            if (!std::ranges::contains(found->changed, what)) found->changed.push_back(what);
        }
    }
    std::ranges::sort(entries, {}, &Entry::version);
    const std::size_t left_out = entries.size() > 32 ? entries.size() - 32 : 0;
    std::string since;
    for (const Entry& each : entries | std::views::drop(left_out))
        since += std::format(R"({}{{"version":{},"by":{},"at":{},"changed":{}}})", since.empty() ? "" : ",", each.version, json_text(each.by), json_text(each.at), words(each.changed));
    std::string out = json_of(one);
    out.pop_back();
    out += std::format(R"(,"since":[{}])", since);
    if (left_out) out += std::format(R"(,"since_more":{})", left_out);
    if (lost) out += R"(,"since_lost":true)";
    return out + "}";
}

}  // namespace

PlaceSince place_since(const Changes& changes, std::uint64_t cursor, std::string_view subject, std::string_view address) {
    PlaceSince out{.at = std::string(address), .gone = false, .lost = !changes.kept_since(cursor), .changes = {}};
    for (const Delta& delta : changes.read({.since = cursor, .subject = subject, .at = {}, .limit = static_cast<std::size_t>(changes.last())})) {
        const bool holds = at_or_inside(out.at, delta.address);  // the change's node is the place, or holds it
        if (!at_or_inside(delta.address, out.at) && !(holds && delta.property.empty())) continue;
        out.changes.push_back(delta);
        if (!holds || !delta.property.empty()) continue;
        if (delta.kind == "remove") {
            out.gone = true;
        } else if (delta.kind == "insert") {
            out.gone = false;
        } else if (delta.kind == "move" && !delta.value.empty()) {
            auto parsed = mlibs::json::Document::parse(delta.value, "move");
            if (const auto place = parsed ? parsed->root().text() : std::nullopt; place && *place != delta.address) out.at = *place + out.at.substr(delta.address.size());
        }
    }
    return out;
}

std::uint64_t Annotations::add(std::string subject, std::string address, std::string property, Remark first) {
    held_.push_back({.id = ++last_, .subject = std::move(subject), .address = std::move(address), .property = std::move(property), .thread = {std::move(first)},
                     .resolved = false, .resolved_by = {}, .resolved_at = 0, .detached = false, .mark = {}});
    ++revision_;
    return last_;
}

std::expected<void, std::string> Annotations::reply(std::uint64_t id, Remark remark) {
    Annotation* const found = held(id);
    if (!found) return std::unexpected(std::format("no annotation {} here", id));
    const std::string by = remark.by;
    found->thread.push_back(std::move(remark));
    ++revision_;
    if (found->mark && found->mark->state == MarkState::asked && by.starts_with("person:")) {
        found->mark->state = MarkState::taken, found->mark->answered = true;
        changed(found->mark->review, by);
    }
    return {};
}

std::expected<void, std::string> Annotations::resolve(std::uint64_t id, std::string by, double at, bool open) {
    Annotation* const found = held(id);
    if (!found) return std::unexpected(std::format("no annotation {} here", id));
    found->resolved = !open;
    found->resolved_by = open ? std::string() : by;
    found->resolved_at = open ? 0 : at;
    ++revision_;
    if (found->mark) {
        found->mark->state = open ? MarkState::open : MarkState::closed;
        found->mark->taker.clear(), found->mark->answered = false;
        changed(found->mark->review, by);
    }
    return {};
}

std::vector<Annotation> Annotations::read(const Asked& asked) const {
    std::vector<Annotation> out;
    for (const Annotation& one : held_)
        if ((asked.subject.empty() || one.subject == asked.subject) && (asked.at.empty() || at_or_inside(one.address, asked.at)) && (!asked.open || !one.resolved))
            out.push_back(one);
    return out;
}

std::optional<Annotation> Annotations::find(std::uint64_t id) const {
    const auto found = std::ranges::find(held_, id, &Annotation::id);
    if (found == held_.end()) return std::nullopt;
    return *found;
}

void Annotations::follow(std::span<const Delta> batch) {
    // Every change of the batch read against the addresses before it: a node moved carries what is at or inside it to
    // its new place; one removed detaches what is there; a detached one stays where it was (not carried by the node
    // that comes to its old place) until a node is put back there.
    const auto moved_to = [&](std::string_view subject, const std::string& address) {
        std::optional<std::string> to;
        for (const Delta& delta : batch) {
            if (delta.subject != subject || delta.kind != "move" || delta.value.empty() || !at_or_inside(address, delta.address)) continue;
            auto parsed = mlibs::json::Document::parse(delta.value, "move");
            if (const auto place = parsed ? parsed->root().text() : std::nullopt; place && *place != delta.address) to = *place + address.substr(delta.address.size());
        }
        return to;
    };
    for (Annotation& one : held_) {
        const std::string before = one.address;
        const bool was_detached = one.detached;
        bool removed = false, inserted = false;
        for (const Delta& delta : batch) {
            if (delta.subject != one.subject) continue;
            if (delta.kind == "remove" && at_or_inside(before, delta.address)) removed = true;
            if (delta.kind == "insert" && at_or_inside(before, delta.address)) inserted = true;
        }
        if (const auto to = was_detached ? std::nullopt : moved_to(one.subject, before)) one.address = *to;
        else if (removed && !one.detached) one.detached = true;
        else if (inserted && one.detached) one.detached = false;
        bool beside = false;
        if (one.mark)
            for (std::string& other : one.mark->with)
                if (const auto to = moved_to(one.subject, other)) other = *to, beside = true;
        if (one.address == before && one.detached == was_detached && !beside) continue;
        ++revision_;
        if (one.mark && one.mark->state != MarkState::draft) changed(one.mark->review, {});
    }
}

// ── reviews ──

Annotation* Annotations::held(std::uint64_t id) noexcept {
    const auto found = std::ranges::find(held_, id, &Annotation::id);
    return found == held_.end() ? nullptr : &*found;
}

const Review* Annotations::review(std::uint64_t id) const noexcept {
    const auto found = std::ranges::find(reviews_, id, &Review::id);
    return found == reviews_.end() ? nullptr : &*found;
}

const Review* Annotations::making(std::string_view by) const noexcept {
    const std::string who = participant_of(by);
    for (const Review& one : reviews_)
        if (one.state == ReviewState::making && participant_of(one.by) == who) return &one;
    return nullptr;
}

Review* Annotations::mutable_making(std::string_view by) noexcept {
    const Review* const found = making(by);
    return found ? &reviews_[static_cast<std::size_t>(found - reviews_.data())] : nullptr;
}

void Annotations::changed(std::uint64_t review, std::string_view by) {
    const std::uint64_t before = changes_++;
    stamped_[review] = changes_;
    ++revision_;
    if (by.empty()) return;
    if (const auto told = told_.find(participant_of(by)); told != told_.end() && told->second == before) told->second = changes_;
}

std::uint64_t Annotations::begin(std::string_view by, std::uint64_t cursor, std::string version, std::optional<double> time, double now) {
    if (const Review* already = making(by)) return already->id;
    if (version.empty()) version = std::to_string(cursor);
    const std::string who = participant_of(by);
    for (Review& one : reviews_)
        if (one.state == ReviewState::left && participant_of(one.by) == who) {
            one.state = ReviewState::making, one.cursor = cursor, one.version = std::move(version), one.time = time;
            changed(one.id, by);
            return one.id;
        }
    reviews_.push_back({.id = ++last_review_, .by = std::string(by), .from = now, .submitted = 0, .cursor = cursor, .version = std::move(version), .time = time,
                        .state = ReviewState::making, .words = {}});
    changed(last_review_, by);
    return last_review_;
}

std::uint64_t Annotations::put(std::uint64_t review, std::string subject, std::string address, std::string property, Remark first, Mark mark, const Changes& changes) {
    mark.review = review, mark.state = MarkState::draft, mark.number = 1;
    for (const Annotation& one : held_)
        if (one.mark && one.mark->review == review) mark.number = std::max(mark.number, one.mark->number + 1);
    mark.marked = address;
    const Review* const of = this->review(review);
    const PlaceSince now = place_since(changes, of ? of->cursor : changes.last(), subject, address);
    const std::uint64_t id = add(std::move(subject), now.at, std::move(property), std::move(first));
    held(id)->mark = std::move(mark);
    held(id)->detached = now.gone;
    return id;
}

std::expected<void, std::string> Annotations::edit(std::uint64_t id, std::string_view by, std::string text, double at, const std::function<void(Mark&)>& say) {
    Annotation* const found = held(id);
    const Review* const own = making(by);
    if (!found || !found->mark || found->mark->state != MarkState::draft || !own || found->mark->review != own->id)
        return std::unexpected(std::format("{} is no draft of a review you are making", id));
    if (!text.empty()) found->thread.front().text = std::move(text), found->thread.front().at = at;
    say(*found->mark);
    ++revision_;
    return {};
}

std::expected<void, std::string> Annotations::withdraw(std::uint64_t id, std::string_view by) {
    const Annotation* const found = held(id);
    const Review* const own = making(by);
    if (!found || !found->mark || found->mark->state != MarkState::draft || !own || found->mark->review != own->id)
        return std::unexpected(std::format("{} is no draft of a review you are making", id));
    std::erase_if(held_, [&](const Annotation& one) { return one.id == id; });
    ++revision_;
    return {};
}

std::expected<std::size_t, std::string> Annotations::submit(std::string_view by, std::string overall, double now, const Changes& changes) {
    Review* const own = mutable_making(by);
    if (!own) return std::unexpected(std::string("you are making no review"));
    const auto drafts = std::ranges::count_if(held_, [&](const Annotation& one) { return one.mark && one.mark->review == own->id && one.mark->state == MarkState::draft; });
    if (drafts == 0 && overall.empty()) return std::unexpected(std::string("the review has no mark and no words: nothing to hand over"));
    own->state = ReviewState::submitted, own->submitted = now, own->words = std::move(overall);
    const std::string reviewer = participant_of(own->by);
    for (Annotation& one : held_)
        if (one.mark && one.mark->review == own->id && one.mark->state == MarkState::draft) {
            one.mark->state = MarkState::open;
            // Who last changed it, of the agents: by its address now and by the one the picture had.
            std::uint64_t latest = 0;
            for (const std::string_view at : {std::string_view(one.address), std::string_view(one.mark->marked)})
                for (const Delta& delta : changes.read({.since = 0, .subject = one.subject, .at = at, .limit = static_cast<std::size_t>(changes.last())}))
                    if (delta.cursor > latest && delta.actor.kind == openas::Kind::agent && participant_of(openas::format(delta.actor)) != reviewer)
                        latest = delta.cursor, one.mark->suggested = openas::format(delta.actor);
        }
    changed(own->id, by);
    handed_[own->id] = changes_;
    return static_cast<std::size_t>(drafts);
}

std::expected<void, std::string> Annotations::leave(std::string_view by) {
    Review* const own = mutable_making(by);
    if (!own) return std::unexpected(std::string("you are making no review"));
    own->state = ReviewState::left;
    changed(own->id, by);
    return {};
}

std::expected<void, std::string> Annotations::take(std::uint64_t id, std::string_view by) {
    Annotation* const found = held(id);
    if (!found || !found->mark) return std::unexpected(std::format("no mark {} here", id));
    Mark& mark = *found->mark;
    if (mark.state == MarkState::draft) return std::unexpected(std::format("mark {} is not handed over yet", id));
    if (mark.asks == Asks::keep) return std::unexpected(std::format("mark {} asks to keep its place as it is: there is nothing to take", id));
    if (mark.state == MarkState::done || mark.state == MarkState::closed) return std::unexpected(std::format("mark {} is {}", id, name(mark.state)));
    if (mark.state != MarkState::open && participant_of(mark.taker) != participant_of(by)) return std::unexpected(std::format("mark {} is {}'s", id, mark.taker));
    mark.state = MarkState::taken, mark.taker = std::string(by);
    changed(mark.review, by);
    return {};
}

namespace {

std::expected<void, std::string> takers(const Annotation* found, std::uint64_t id, std::string_view by) {
    if (!found || !found->mark) return std::unexpected(std::format("no mark {} here", id));
    const Mark& mark = *found->mark;
    if ((mark.state == MarkState::taken || mark.state == MarkState::asked) && participant_of(mark.taker) == participant_of(by)) return {};
    return std::unexpected(mark.taker.empty() ? std::format("mark {} is not yours: it is {}", id, name(mark.state)) : std::format("mark {} is {}'s", id, mark.taker));
}

}  // namespace

std::expected<void, std::string> Annotations::done(std::uint64_t id, std::string_view by, std::string text, double now) {
    Annotation* const found = held(id);
    if (const auto mine = takers(found, id, by); !mine) return mine;
    found->mark->state = MarkState::done, found->mark->answered = false;
    if (!text.empty()) found->thread.push_back({.by = std::string(by), .text = std::move(text), .at = now});
    changed(found->mark->review, by);
    return {};
}

std::expected<void, std::string> Annotations::ask(std::uint64_t id, std::string_view by, std::string text, double now) {
    Annotation* const found = held(id);
    if (const auto mine = takers(found, id, by); !mine) return mine;
    found->mark->state = MarkState::asked, found->mark->answered = false;
    found->thread.push_back({.by = std::string(by), .text = std::move(text), .at = now});
    changed(found->mark->review, by);
    return {};
}

void Annotations::made(std::uint64_t id, std::uint64_t batch) {
    Annotation* const found = held(id);
    if (!found || !found->mark || batch == 0 || std::ranges::contains(found->mark->batches, batch)) return;
    found->mark->batches.push_back(batch);
    changed(found->mark->review, found->mark->taker);
}

void Annotations::hold(Claims& claims) const {
    if (reviews_.empty()) return;  // a book without reviews says nothing of claims it may share
    std::vector<Claim> holds;
    for (const Annotation& one : held_) {
        if (!one.mark || one.detached) continue;
        const Mark& mark = *one.mark;
        const Review* const of = review(mark.review);
        if (!of) continue;
        std::string holder;
        if (mark.state == MarkState::open && mark.asks == Asks::keep) holder = of->by;
        else if (mark.state == MarkState::taken || mark.state == MarkState::asked) holder = mark.taker;
        if (holder.empty()) continue;
        const auto held_at = [&](std::string_view address, std::string_view property) {
            holds.push_back({.part = part_of(one.subject, address), .property = std::string(property), .subtree = true, .actor = holder,
                             .intent = std::format("review {}, mark {}", mark.review, mark.number), .since = of->submitted, .until = 0, .first = of->submitted, .reach = {},
                             .kind = ClaimKind::review, .mark = one.id});
        };
        held_at(one.address, one.property);
        for (const std::string& other : mark.with) held_at(other, {});
    }
    claims.hold_reviews(std::move(holds));
}

std::optional<std::string> Annotations::news(std::string_view participant, const Changes& changes) {
    if (changes_ == 0) return std::nullopt;
    const std::string who = participant_of(participant);
    const auto known = told_.find(who);
    const std::uint64_t told = known == told_.end() ? 0 : known->second;
    if (told == changes_) return std::nullopt;
    const bool first = known == told_.end();
    told_[who] = changes_;
    const Review* latest = nullptr;
    std::string more;
    for (const Review& one : reviews_) {
        const std::uint64_t stamp = stamped_[one.id];
        if (stamp <= told || participant_of(one.by) == who) continue;
        const bool under_way = one.state == ReviewState::making ||
                               (one.state == ReviewState::submitted && std::ranges::any_of(held_, [&](const Annotation& each) { return open_mark(each) && each.mark->review == one.id; }));
        if (first && !under_way) continue;
        const Review* const other = !latest ? nullptr : stamp > stamped_[latest->id] ? latest : &one;
        if (!latest || stamp > stamped_[latest->id]) latest = &one;
        if (other) more += std::format("{}{}", more.empty() ? "" : ",", other->id);
    }
    if (!latest) return std::nullopt;
    std::string out = head_json(*latest);
    if (latest->state == ReviewState::submitted) {
        const bool whole = handed_[latest->id] > told;
        std::string marks;
        for (const Annotation& one : held_) {
            if (!one.mark || one.mark->review != latest->id) continue;
            const Mark& mark = *one.mark;
            std::string each;
            if (whole) {
                each = told_whole(one, *latest, changes);
            } else {
                each = std::format(R"({{"id":{},"number":{},"subject":{},"address":{},"state":"{}")", one.id, mark.number, json_text(one.subject), json_text(one.address), name(mark.state));
                if (!mark.taker.empty()) each += std::format(R"(,"taker":{})", json_text(mark.taker));
                each += "}";
            }
            marks += (marks.empty() ? "" : ",") + each;
        }
        out += std::format(R"(,"words":{},"marks":[{}])", json_text(latest->words), marks);
    }
    if (!more.empty()) out += std::format(R"(,"more":[{}])", more);
    out += std::format(R"(,"next":[{},{}]}})", way_out("every review, and each mark whole", R"({"op":"reviews","open":true})"),
                       way_out("how a review goes, and what to do with a mark", R"({"op":"describe","subject":"review"})"));
    return out;
}

bool Annotations::awaits(std::string_view participant) const {
    const std::string who = participant_of(participant);
    const auto known = told_.find(who);
    const std::uint64_t told = known == told_.end() ? 0 : known->second;
    for (const auto& [id, stamp] : handed_)
        if (const Review* const of = review(id); of && participant_of(of->by) != who && stamp > told) return true;
    return std::ranges::any_of(held_, [&](const Annotation& one) {
        if (!one.mark) return false;
        const Mark& mark = *one.mark;
        const Review* const of = review(mark.review);
        if (!of || participant_of(of->by) == who) return false;
        if (mark.state == MarkState::open && mark.asks != Asks::keep) return true;
        return mark.state == MarkState::taken && mark.answered && participant_of(mark.taker) == who;
    });
}

std::string Annotations::whole(std::uint64_t id, const Changes& changes) const {
    const std::optional<Annotation> one = find(id);
    const Review* const of = one && one->mark ? review(one->mark->review) : nullptr;
    return of ? told_whole(*one, *of, changes) : std::string("null");
}

std::string Annotations::work(std::string_view participant, const Changes& changes) {
    const std::string who = participant_of(participant);
    std::string reviews;
    for (const Review& of : reviews_) {
        if (of.state != ReviewState::submitted || participant_of(of.by) == who) continue;
        std::string marks;
        for (Annotation& one : held_) {
            if (!one.mark || one.mark->review != of.id) continue;
            Mark& mark = *one.mark;
            const bool mine = participant_of(mark.taker) == who && mark.answered;
            if (mark.state != MarkState::open && !mine) continue;
            marks += (marks.empty() ? "" : ",") + told_whole(one, of, changes);
            if (mine) mark.answered = false;
        }
        if (marks.empty() && of.words.empty()) continue;
        reviews += std::format(R"({}{},"words":{},"marks":[{}]}})", reviews.empty() ? "" : ",", head_json(of), json_text(of.words), marks);
    }
    return "[" + reviews + "]";
}

std::string Annotations::list(std::string_view participant, bool open, const Changes& changes) const {
    const std::string who = participant_of(participant);
    std::string out;
    for (const Review& of : reviews_) {
        const bool own = participant_of(of.by) == who;
        std::string marks;
        std::size_t done = 0, all = 0;
        bool any_open = false;
        for (const Annotation& one : held_) {
            if (!one.mark || one.mark->review != of.id) continue;
            const Mark& mark = *one.mark;
            ++all;
            done += mark.state == MarkState::done || mark.state == MarkState::closed;
            any_open = any_open || mark.state != MarkState::closed;
            marks += (marks.empty() ? "" : ",") + (mark.state == MarkState::draft ? json_of(one) : told_whole(one, of, changes));
        }
        if (open && !any_open && of.state != ReviewState::making) continue;
        std::string entry = head_json(of);
        // A draft's places and words are its reviewer's until handed over: half a sentence would be acted on.
        if (of.state == ReviewState::submitted || own) {
            if (of.state == ReviewState::submitted) entry += std::format(R"(,"submitted":{:.3f},"words":{})", of.submitted, json_text(of.words));
            if (!pictures_.empty()) entry += std::format(R"(,"pictures":{})", json_text(mcpplibs::os::fs::generic_utf8(pictures_ / std::to_string(of.id))));
            entry += std::format(R"(,"progress":{{"done":{},"of":{}}},"marks":[{}])", done, all, marks);
        }
        out += (out.empty() ? "" : ",") + entry + "}";
    }
    return "[" + out + "]";
}

std::optional<ReviewRefusal> held_for_review(const Claims& claims, const Annotations& book, std::string_view actor, std::span<const std::string> parts) {
    for (const std::string& part : parts) {
        const std::optional<Claim> claim = claims.reviewed(part, actor);
        if (!claim) continue;
        const std::optional<Annotation> one = book.find(claim->mark);
        const Review* const of = one && one->mark ? book.review(one->mark->review) : nullptr;
        if (!of) continue;
        const Mark& mark = *one->mark;
        const std::string why = mark.asks == Asks::keep ? std::string("it is to be kept as it is until its reviewer lets it go")
                                                        : std::format("{} has it, and changes it for that mark", mark.taker);
        ReviewRefusal out;
        out.mark = one->id;
        out.text = std::format("`{}` is held by {}'s review {} (mark {}): {}. Change another part", part, of->by, of->id, mark.number, why);
        out.data = std::format(R"({{"held_by":{},"review":{},"mark":{},"part":{}}})", json_text(claim->actor), of->id, one->id, json_text(part));
        out.next = "[" + way_out("what is marked, by whom, and who has it", R"({"op":"reviews","open":true})") + "," +
                   way_out("who holds what here", R"({"op":"claim","list":true})") + "]";
        return out;
    }
    return std::nullopt;
}

}  // namespace meng::agent
