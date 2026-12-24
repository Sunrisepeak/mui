// The book of remarks and reviews as a text, and read back: what a host writes beside its project, so that a window
// closed takes nothing of what was said with it (annotations.cppm, `kept`, `restore`).
module meng.agent;

import std;
import mlibs.json;

namespace meng::agent {

namespace {

constexpr std::string_view format = "reviews@1";

std::string list_of(std::span<const std::string> words) {
    std::string out;
    for (const std::string& word : words) out += (out.empty() ? "" : ",") + json_text(word);
    return std::format("[{}]", out);
}
std::string numbers_of(std::span<const double> numbers) {
    std::string out;
    for (const double number : numbers) out += std::format("{}{}", out.empty() ? "" : ",", number);
    return std::format("[{}]", out);
}

std::string kept_of(const Mark& mark) {
    std::string out = std::format(R"({{"review":{},"number":{},"asks":"{}","state":"{}","pictures":{},"with":{},"marked":{},"taker":{},"suggested":{},"answered":{})", mark.review, mark.number, name(mark.asks),
                                  name(mark.state), list_of(mark.pictures), list_of(mark.with), json_text(mark.marked), json_text(mark.taker), json_text(mark.suggested), mark.answered);
    if (mark.box) out += std::format(R"(,"box":{})", numbers_of(*mark.box));
    if (!mark.ink.empty()) {
        std::string lines;
        for (const std::vector<double>& line : mark.ink) lines += (lines.empty() ? "" : ",") + numbers_of(line);
        out += std::format(R"(,"ink":[{}])", lines);
    }
    std::string puts;
    for (const auto& [property, value] : mark.puts) puts += std::format("{}{}:{}", puts.empty() ? "" : ",", json_text(property), value);
    if (!puts.empty()) out += std::format(R"(,"puts":{{{}}})", puts);
    const Seen& seen = mark.seen;
    out += std::format(R"(,"seen":{{"version":{},"scale":{},"source":{},"values":{},"picture":{})", json_text(seen.version), seen.scale, json_text(seen.source), json_text(seen.values), json_text(seen.picture));
    if (seen.time) out += std::format(R"(,"time":{})", *seen.time);
    if (seen.size) out += std::format(R"(,"size":{})", numbers_of(*seen.size));
    return out + "}}";
}

std::string word(const mlibs::json::Node& node) { return std::string(node.text().value_or("")); }
std::vector<std::string> words(const mlibs::json::Node& node) {
    std::vector<std::string> out;
    for (const auto& one : node.items()) out.push_back(word(one));
    return out;
}
std::vector<double> numbers(const mlibs::json::Node& node) {
    std::vector<double> out;
    for (const auto& one : node.items()) out.push_back(one.number().value_or(0));
    return out;
}
std::uint64_t count(const mlibs::json::Node& node) { return static_cast<std::uint64_t>(std::max<std::int64_t>(0, node.integer().value_or(0))); }

template <class Enum, std::size_t Count>
std::optional<Enum> named(std::string_view said) {
    for (std::size_t index = 0; index < Count; ++index)
        if (name(static_cast<Enum>(index)) == said) return static_cast<Enum>(index);
    return std::nullopt;
}

std::optional<Mark> mark_of(const mlibs::json::Node& node) {
    const auto asks = asks_named(word(node["asks"]));
    const auto state = named<MarkState, 6>(word(node["state"]));
    if (!asks || !state) return std::nullopt;
    Mark out{.review = count(node["review"]), .number = static_cast<std::uint32_t>(count(node["number"])), .asks = *asks, .state = *state, .box = {}, .ink = {}, .pictures = words(node["pictures"]),
             .with = words(node["with"]), .puts = {}, .marked = word(node["marked"]), .seen = {}, .taker = word(node["taker"]), .suggested = word(node["suggested"]), .batches = {},
             .answered = node["answered"].boolean().value_or(false)};
    if (const std::vector<double> box = numbers(node["box"]); box.size() == 4) out.box = {box[0], box[1], box[2], box[3]};
    for (const auto& line : node["ink"].items()) out.ink.push_back(numbers(line));
    for (const auto& [property, value] : node["puts"].members()) out.puts.emplace(property, value.dump());
    const mlibs::json::Node seen = node["seen"];
    out.seen = {.version = word(seen["version"]), .time = seen["time"].number(), .size = {}, .scale = seen["scale"].number().value_or(0), .source = word(seen["source"]), .values = word(seen["values"]),
                .picture = word(seen["picture"])};
    if (const std::vector<double> size = numbers(seen["size"]); size.size() == 2) out.seen.size = {size[0], size[1]};
    return out;
}

}  // namespace

std::string Annotations::kept(double now, double wall) const {
    if (held_.empty() && reviews_.empty()) return {};
    std::string said, rounds;
    for (const Annotation& one : held_) {
        std::string thread;
        for (const Remark& remark : one.thread) thread += std::format(R"({}{{"by":{},"text":{},"at":{}}})", thread.empty() ? "" : ",", json_text(remark.by), json_text(remark.text), remark.at);
        said += std::format("{}\n{}", said.empty() ? "" : ",",
                            std::format(R"({{"id":{},"subject":{},"address":{},"property":{},"thread":[{}],"resolved":{},"resolved_by":{},"resolved_at":{},"detached":{}{}}})", one.id, json_text(one.subject),
                                        json_text(one.address), json_text(one.property), thread, one.resolved, json_text(one.resolved_by), one.resolved_at, one.detached,
                                        one.mark ? std::format(R"(,"mark":{})", kept_of(*one.mark)) : std::string()));
    }
    for (const Review& one : reviews_)
        rounds += std::format("{}\n{}", rounds.empty() ? "" : ",",
                              std::format(R"({{"id":{},"by":{},"from":{},"submitted":{},"version":{},"state":"{}","words":{}{}}})", one.id, json_text(one.by), one.from, one.submitted, json_text(one.version),
                                          name(one.state), json_text(one.words), one.time ? std::format(R"(,"time":{})", *one.time) : std::string()));
    return std::format(R"({{"$format":"{}","now":{},"wall":{},"last":{},"last_review":{},"annotations":[{}],"reviews":[{}]}})", format, now, wall, last_, last_review_, said, rounds) + "\n";
}

std::expected<void, std::string> Annotations::restore(std::string_view text, double now, double wall, std::uint64_t cursor) {
    const auto document = mlibs::json::Document::parse(std::string(text), "reviews");
    if (!document) return std::unexpected(std::string("it is not JSON"));
    const mlibs::json::Node root = document->root();
    if (word(root["$format"]) != format) return std::unexpected(std::format("its `$format` is not `{}`", format));
    // The host's clock begins anew each time: what was said then is as long ago as the wall's clock says.
    const double back = now - root["now"].number().value_or(0) - std::max(0.0, wall - root["wall"].number().value_or(wall));
    const auto when = [&](const mlibs::json::Node& node) { return node.number().value_or(0) + back; };
    std::vector<Annotation> held;
    std::vector<Review> reviews;
    for (const auto& one : root["annotations"].items()) {
        Annotation made{.id = count(one["id"]), .subject = word(one["subject"]), .address = word(one["address"]), .property = word(one["property"]), .thread = {},
                        .resolved = one["resolved"].boolean().value_or(false), .resolved_by = word(one["resolved_by"]), .resolved_at = when(one["resolved_at"]),
                        .detached = one["detached"].boolean().value_or(false), .mark = {}};
        for (const auto& remark : one["thread"].items()) made.thread.push_back({.by = word(remark["by"]), .text = word(remark["text"]), .at = when(remark["at"])});
        if (one["mark"]) made.mark = mark_of(one["mark"]);
        if (made.id != 0) held.push_back(std::move(made));
    }
    for (const auto& one : root["reviews"].items()) {
        const auto state = named<ReviewState, 3>(word(one["state"]));
        if (!state || count(one["id"]) == 0) continue;
        // (Its picture is of a session that ended: what has happened since is told from here on.)
        reviews.push_back({.id = count(one["id"]), .by = word(one["by"]), .from = when(one["from"]), .submitted = when(one["submitted"]), .cursor = cursor, .version = word(one["version"]), .time = one["time"].number(),
                           .state = *state == ReviewState::making ? ReviewState::left : *state, .words = word(one["words"])});
    }
    held_ = std::move(held), reviews_ = std::move(reviews);
    last_ = count(root["last"]), last_review_ = count(root["last_review"]);
    for (const Annotation& one : held_) last_ = std::max(last_, one.id);
    stamped_.clear(), handed_.clear(), told_.clear();
    for (const Review& one : reviews_) {
        last_review_ = std::max(last_review_, one.id);
        stamped_[one.id] = ++changes_;
        if (one.state == ReviewState::submitted) handed_[one.id] = changes_;
    }
    ++revision_;
    return {};
}

}  // namespace meng::agent
