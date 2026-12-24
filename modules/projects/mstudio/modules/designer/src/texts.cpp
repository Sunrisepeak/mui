// The design's texts as each participant had them (mstudio.designer:texts; LD6).
module mstudio.designer;

import std;
import meng.agent;
import :texts;

namespace mstudio::designer {

namespace {

constexpr std::size_t texts_kept = 256, writers_kept = 64;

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
                    std::string_view after, std::string_view words) {
    const std::string was = keep(before), now = keep(after);
    if (was == now)
        return;
    if (const auto found = had_.find({std::string(participant), std::string(path)});
        found != had_.end() && found->second == was)
        found->second = now;
    std::vector<By>& writers = by_[std::string(path)];
    writers.push_back({std::string(participant), std::string(words)});
    if (writers.size() > writers_kept)
        writers.erase(writers.begin());
}

void Texts::saved(std::string_view path) {
    by_[std::string(path)].push_back({"a save of its file", {}});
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

std::expected<Texts::Over, Texts::Refusal> Texts::over(std::string_view participant,
                                                       std::string_view path, std::string_view sent,
                                                       std::optional<std::string_view> from,
                                                       std::string_view running) const {
    const std::string now = meng::agent::source_hash(running);
    const std::string way =
        std::format("read design.sources (`{}` is {} now), make your change on that text, and send "
                    "it with `from`: \"{}\"; or change one stretch of it with `find` and `put`",
                    path, now, now);
    const std::string* base = nullptr;
    if (from) {
        if (*from == now)
            return Over{std::string(sent), false};
        base = of(*from);
        if (!base)
            return std::unexpected(
                Refusal{std::format("`{}`: `from` names no text this program gave out ({})", path,
                                    *from),
                        way});
    } else if (const auto had = had_.find({std::string(participant), std::string(path)});
               had != had_.end()) {
        if (had->second == now)
            return Over{std::string(sent), false};
        base = of(had->second);
        if (!base)
            return std::unexpected(Refusal{std::format("`{}` has changed since you read it, and "
                                                       "the text you read is no longer kept",
                                                       path),
                                           way});
    } else if (const auto other = another(participant, path)) {
        return std::unexpected(Refusal{std::format("`{}`: {} changed it and you have not read it "
                                                   "since: a whole text would write over that",
                                                   path, said(*other)),
                                       way});
    } else {
        return Over{std::string(sent), false};
    }
    const meng::agent::TextMerge merged = meng::agent::merge_text(*base, sent, running);
    if (merged.conflict) {
        const auto theirs = meeting(*base, sent, running);
        const auto other = another(participant, path);
        return std::unexpected(
            Refusal{std::format("`{}`: {} changed {} since the text yours was made from, the lines "
                                "you change too: nothing is changed",
                                path, other ? said(*other) : std::string("someone"),
                                lines_said(theirs)),
                    way});
    }
    return Over{merged.text, merged.text != sent};
}

}  // namespace mstudio::designer
