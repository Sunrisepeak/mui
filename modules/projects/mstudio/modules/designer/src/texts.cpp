// The design's texts as each participant had them (mstudio.designer:texts; LD6, D-488).
module mstudio.designer;

import std;
import meng.agent;
import omui.lang.ts;
import :texts;

namespace mstudio::designer {

namespace ts = omui::lang::ts;

namespace {

constexpr std::size_t texts_kept = 256, writers_kept = 64, places_kept = 4096;
// Rounds two may put one place back and forth before the person is asked: it went from the one to
// the other three times over, so the next change would take it back a second time.
constexpr int turns_allowed = 3;

bool person(std::string_view participant) { return participant.starts_with("person"); }

// The lines of `after` that differ from `before`: "line 4", "lines 4–6", several with commas.
std::string lines_said(std::span<const meng::agent::TextHunk> hunks) {
    std::string out;
    for (const meng::agent::TextHunk& hunk : hunks) {
        const std::size_t last = hunk.line + std::max<std::size_t>(hunk.added.size(), 1) - 1;
        out += std::format("{}{}", out.empty() ? "" : ", ",
                           last == hunk.line ? std::format("{}", hunk.line)
                                             : std::format("{}–{}", hunk.line, last));
    }
    return std::format("{} {}", out.contains(',') || out.contains("–") ? "lines" : "line", out);
}

// Whether two runs meet in the text both were made from, as `merge_text` takes them to.
bool meet(const meng::agent::TextHunk& one, const meng::agent::TextHunk& other) {
    const std::size_t end = one.before_line + one.removed.size(),
                      other_end = other.before_line + other.removed.size();
    return one.before_line == other.before_line ||
           (one.before_line < other_end && other.before_line < end);
}

// Of the changes `theirs` made to `base`, those that meet one `ours` made.
std::vector<meng::agent::TextHunk> meeting(std::string_view base, std::string_view ours,
                                           std::string_view theirs) {
    const auto mine = meng::agent::text_hunks(base, ours);
    auto their = meng::agent::text_hunks(base, theirs);
    const std::size_t all = their.size();
    std::vector<meng::agent::TextHunk> out;
    for (const meng::agent::TextHunk& hunk : their)
        if (std::ranges::any_of(mine,
                                [&](const meng::agent::TextHunk& one) { return meet(one, hunk); }))
            out.push_back(hunk);
    if (out.empty() && all != 0)
        out = std::move(their);  // they touch without meeting: all of theirs said
    return out;
}

std::string said(const Texts::By& by) {
    return by.words.empty() ? by.who : std::format("{} (\"{}\")", by.who, by.words);
}

// A place's text in a line of a message: its first line, cut where it is long.
std::string cut(std::string_view text) {
    constexpr std::size_t most = 80;
    std::string_view line = text.substr(0, text.find('\n'));
    const bool more = line.size() < text.size() || line.size() > most;
    if (line.size() > most) {
        std::size_t end = most;
        while (end > 0 && (static_cast<unsigned char>(line[end]) & 0xC0) == 0x80) --end;
        line = line.substr(0, end);
    }
    return std::format("`{}{}`", line, more ? " …" : "");
}

std::size_t line_at(std::string_view text, std::size_t at) {
    return 1 + static_cast<std::size_t>(
                   std::ranges::count(text.substr(0, std::min(at, text.size())), '\n'));
}

std::string described(const Texts::Clash& clash, double now) {
    std::string out = clash.said;
    if (clash.line > 0)
        out += std::format(" (line {})", clash.line);
    out += std::format(": {} ", clash.who);
    if (clash.to.empty())
        out += std::format("took out {}", cut(clash.from));
    else if (clash.from.empty())
        out += std::format("put in {}", cut(clash.to));
    else
        out += std::format("changed it from {} to {}", cut(clash.from), cut(clash.to));
    if (clash.at > 0)
        out += std::format(", {:.0f} s ago", std::max(0.0, now - clash.at));
    if (!clash.say.empty())
        out += std::format(" (\"{}\")", clash.say);
    return out;
}

Texts::Refusal refused(std::string_view path, std::vector<Texts::Clash> clashes,
                       std::string_view running, double now) {
    Texts::Refusal out;
    out.why = std::format("`{}`: ", path);
    for (std::size_t index = 0; index < clashes.size(); ++index)
        out.why += std::format("{}{}", index ? "; " : "", described(clashes[index], now));
    out.why += " since the text yours was made from: nothing is changed";
    out.way = std::format(
        "take theirs: leave it (design.sources gives the text as it runs, `{}` now); insist on "
        "yours: the same call with `over`: true (they are told); or ask the person (annotate the "
        "node)",
        meng::agent::source_hash(running));
    out.clashes = std::move(clashes);
    return out;
}

}  // namespace

std::string Texts::keep(std::string_view text) {
    std::string hash = meng::agent::source_hash(text);
    if (kept_.contains(hash))
        return hash;
    kept_.emplace(hash, std::string(text));
    order_.push_back(hash);
    while (order_.size() > texts_kept) {
        kept_.erase(order_.front());
        order_.pop_front();
    }
    return hash;
}

const std::string* Texts::of(std::string_view hash) const {
    const auto found = kept_.find(hash);
    return found == kept_.end() ? nullptr : &found->second;
}

void Texts::had(std::string_view participant, std::string_view path, std::string_view text) {
    had_.insert_or_assign({std::string(participant), std::string(path)}, keep(text));
}

void Texts::changed(std::string_view participant, std::string_view path, std::string_view before,
                    std::string_view after, std::span<const ts::PlaceChange> changes,
                    std::string_view words, double now, bool whole) {
    const std::string was = keep(before), is = keep(after);
    if (was == is)
        return;
    // What it has of the source gets its own change, and none of the others'.
    if (const auto found = had_.find({std::string(participant), std::string(path)});
        found != had_.end() && !whole) {
        if (found->second == was) {
            found->second = is;
        } else if (const std::string* base = of(found->second)) {
            if (const auto own = ts::merge_places(before, after, *base, true))
                found->second = keep(own->text);
        }
    }
    std::vector<By>& writers = by_[std::string(path)];
    writers.push_back({std::string(participant), std::string(words)});
    if (writers.size() > writers_kept)
        writers.erase(writers.begin());
    for (const ts::PlaceChange& change : changes) {
        Last& last = places_[{std::string(path), change.place.key}];
        if (person(participant)) {
            last.turns = 0;
            last.question = 0;
        } else if (last.who.empty() || person(last.who)) {
            last.turns = 0;
        } else if (last.who != participant) {
            ++last.turns;
        }
        last.who = std::string(participant);
        last.say = std::string(words);
        last.from = change.before;
        last.to = change.after;
        last.at = now;
    }
    while (places_.size() > places_kept)
        places_.erase(std::ranges::min_element(places_, {}, [](const auto& entry) {
            return entry.second.at;
        }));
}

void Texts::saved(std::string_view path) {
    by_[std::string(path)].push_back({"a save of its file", {}});
    std::erase_if(places_, [&](const auto& entry) { return entry.first.first == path; });
}

std::optional<Texts::By> Texts::another(std::string_view participant, std::string_view path) const {
    const auto found = by_.find(path);
    if (found == by_.end())
        return std::nullopt;
    for (const By& by : found->second | std::views::reverse)
        if (by.who != participant)
            return by;
    return std::nullopt;
}

// The last change at a place, or within it, or around it.
const Texts::Last* Texts::last(std::string_view path, std::string_view key) const {
    const auto within = [](std::string_view inner, std::string_view outer) {
        return inner == outer || (inner.starts_with(outer) && inner.size() > outer.size() &&
                                  inner[outer.size()] == '/');
    };
    const Last* out = nullptr;
    for (const auto& [at, entry] : places_)
        if (at.first == path && (within(at.second, key) || within(key, at.second)) &&
            (!out || entry.at > out->at))
            out = &entry;
    return out;
}

Texts::Clash Texts::clash(std::string_view participant, std::string_view path,
                          const ts::SourcePlace& place, std::size_t line, std::string_view from,
                          std::string_view to) const {
    Clash out{.key = place.key, .said = place.said(), .line = line, .from = std::string(from),
              .to = std::string(to)};
    if (const Last* entry = last(path, place.key); entry && entry->who != participant) {
        out.who = entry->who;
        out.say = entry->say;
        out.at = entry->at;
    } else if (const auto other = another(participant, path)) {
        out.who = other->who;
        out.say = other->words;
    } else {
        out.who = "someone";
    }
    return out;
}

std::expected<Texts::Over, Texts::Refusal> Texts::over(std::string_view participant,
                                                       std::string_view path, std::string_view sent,
                                                       std::optional<std::string_view> from,
                                                       std::string_view running, bool insist,
                                                       double now) const {
    const std::string is = meng::agent::source_hash(running);
    const std::string way =
        std::format("read design.sources (`{}` is {} now), make your change on that text, and send "
                    "it with `from`: \"{}\"; or change one stretch of it with `find` and `put`",
                    path, is, is);
    const std::string* base = nullptr;
    if (from) {
        if (*from == is)
            return Over{std::string(sent), false, {}};
        base = of(*from);
        if (!base)
            return std::unexpected(Refusal{
                std::format("`{}`: `from` names no text this program gave out ({})", path, *from),
                way,
                {}});
    } else if (const auto had = had_.find({std::string(participant), std::string(path)});
               had != had_.end()) {
        if (had->second == is)
            return Over{std::string(sent), false, {}};
        base = of(had->second);
        if (!base && !insist)
            return std::unexpected(Refusal{std::format("`{}` has changed since you read it, and "
                                                       "the text you read is no longer kept",
                                                       path),
                                           way,
                                           {}});
    } else if (const auto other = another(participant, path); other && !insist) {
        return std::unexpected(Refusal{std::format("`{}`: {} changed it and you have not read it "
                                                   "since: a whole text would write over that",
                                                   path, said(*other)),
                                       way,
                                       {}});
    }
    if (!base)
        return Over{std::string(sent), false, {}};
    if (const auto merged = ts::merge_places(*base, sent, running, insist)) {
        std::vector<Clash> clashes;
        for (const ts::PlaceConflict& conflict : merged->conflicts)
            clashes.push_back(clash(participant, path, conflict.place, conflict.line, conflict.base,
                                    conflict.theirs));
        if (!clashes.empty() && !insist)
            return std::unexpected(refused(path, std::move(clashes), running, now));
        return Over{merged->text, merged->text != sent, std::move(clashes)};
    }
    // A text that does not read: by whole lines.
    const meng::agent::TextMerge merged = meng::agent::merge_text(*base, sent, running);
    if (merged.conflict) {
        if (insist)
            return Over{std::string(sent), false, {}};
        const auto theirs = meeting(*base, sent, running);
        const auto other = another(participant, path);
        return std::unexpected(
            Refusal{std::format("`{}`: {} changed {} since the text yours was made from, the lines "
                                "you change too: nothing is changed",
                                path, other ? said(*other) : std::string("someone"),
                                lines_said(theirs)),
                    way,
                    {}});
    }
    return Over{merged.text, merged.text != sent, {}};
}

std::expected<std::vector<Texts::Clash>, Texts::Refusal> Texts::upon(
    std::string_view participant, std::string_view path, std::string_view running,
    std::span<const ts::PlaceChange> changes, bool insist, double now) const {
    const std::string* base = nullptr;
    if (const auto had = had_.find({std::string(participant), std::string(path)});
        had != had_.end()) {
        if (had->second == meng::agent::source_hash(running))
            return std::vector<Clash>();
        base = of(had->second);
    }
    std::vector<Clash> clashes;
    for (const ts::PlaceChange& change : changes) {
        if (change.edit == ts::PlaceEdit::added)
            continue;
        const Last* entry = last(path, change.place.key);
        bool stale = entry && entry->who != participant;
        std::string from = entry ? entry->from : std::string();
        if (base) {
            if (const auto read = ts::place_text(*base, change.place.key)) {
                stale = *read != change.before;
                from = *read;
            }
        }
        if (stale)
            clashes.push_back(clash(participant, path, change.place,
                                    line_at(running, change.was.begin), from, change.before));
    }
    if (!clashes.empty() && !insist)
        return std::unexpected(refused(path, std::move(clashes), running, now));
    return clashes;
}

std::optional<Texts::Turn> Texts::third_round(std::string_view participant, std::string_view path,
                                              std::span<const ts::PlaceChange> changes) const {
    if (person(participant))
        return std::nullopt;
    for (const ts::PlaceChange& change : changes) {
        const auto found = places_.find({std::string(path), change.place.key});
        if (found == places_.end())
            continue;
        const Last& entry = found->second;
        if (entry.question != 0 ||
            (entry.who != participant && !person(entry.who) && entry.turns >= turns_allowed))
            return Turn{change.place.key, change.place.said(), entry.who, entry.question};
    }
    return std::nullopt;
}

void Texts::asked(std::string_view path, std::string_view key, std::uint64_t question) {
    places_[{std::string(path), std::string(key)}].question = question;
}

void Texts::settled(std::string_view path, std::string_view key) {
    if (const auto found = places_.find({std::string(path), std::string(key)});
        found != places_.end()) {
        found->second.turns = 0;
        found->second.question = 0;
    }
}

}  // namespace mstudio::designer
