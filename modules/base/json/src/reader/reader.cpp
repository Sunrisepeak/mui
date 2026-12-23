// mlibs.json.reader: the one wording of its problems.
module mlibs.json.reader;

import std;
import mlibs.names;

namespace mlibs::json {

namespace {

// "0 … 8", "0 or more", "8 or less".
std::string said(const Range& range) {
    if (std::isinf(range.most)) return std::format("{} or more", range.least);
    if (std::isinf(range.least)) return std::format("{} or less", range.most);
    return std::format("{} … {}", range.least, range.most);
}

}  // namespace

void Reader::say(const Node& at, std::string message, std::string hint) {
    if (document_) problems.push_back(document_->problem(at, std::move(message), std::move(hint)));
    else problems.push_back({.at = at.pointer(), .message = std::move(message), .hint = std::move(hint)});
}

bool Reader::object(const Node& at, std::span<const std::string_view> keys, std::string_view what, std::string_view example) {
    if (!at) return false;
    if (!at.is_object()) {
        say(at, std::format("{} is an object", what), std::string(example));
        return false;
    }
    for (const auto& [key, value] : at.members())
        if (std::ranges::find(keys, key) == keys.end()) say(value, std::format("{} has no key `{}`", what, key), mlibs::names::nearest(key, keys));
    return true;
}

std::optional<std::string> Reader::text(const Node& at, std::string_view what, std::string_view example) {
    if (!at) return std::nullopt;
    auto value = at.text();
    if (!value) say(at, std::format("{} is text", what), std::string(example));
    return value;
}

std::optional<double> Reader::number(const Node& at, std::string_view what, Range range) {
    if (!at) return std::nullopt;
    const auto value = at.number();
    if (!value || !std::isfinite(*value)) say(at, std::format("{} is a number", what));
    else if (*value < range.least || *value > range.most) say(at, std::format("{} is {}, not {}", what, said(range), *value));
    else return value;
    return std::nullopt;
}

std::optional<std::int64_t> Reader::whole(const Node& at, std::string_view what, Range range) {
    if (!at) return std::nullopt;
    const auto value = at.integer();
    if (!value) say(at, std::format("{} is a whole number", what));
    else if (static_cast<double>(*value) < range.least || static_cast<double>(*value) > range.most)
        say(at, std::format("{} is {}, not {}", what, said(range), *value));
    else return value;
    return std::nullopt;
}

std::optional<bool> Reader::boolean(const Node& at, std::string_view what) {
    if (!at) return std::nullopt;
    const auto value = at.boolean();
    if (!value) say(at, std::format("{} is true or false", what));
    return value;
}

std::optional<std::size_t> Reader::choice(const Node& at, std::span<const std::string_view> names, std::string_view what) {
    if (!at) return std::nullopt;
    const auto value = at.text();
    if (!value) {
        say(at, std::format("{} is a name", what), mlibs::names::nearest("", names));
        return std::nullopt;
    }
    const auto found = std::ranges::find(names, *value);
    if (found != names.end()) return static_cast<std::size_t>(found - names.begin());
    say(at, std::format("`{}` is not {}", *value, what), mlibs::names::nearest(*value, names));
    return std::nullopt;
}

std::vector<std::string> Reader::texts(const Node& at, std::string_view what, std::string_view example) {
    std::vector<std::string> out;
    if (!at) return out;
    if (!at.is_array()) {
        say(at, std::format("{} is a list of texts", what), std::string(example));
        return out;
    }
    for (const Node& item : at.items())
        if (auto value = item.text()) out.push_back(std::move(*value));
        else say(item, std::format("each of {} is text", what));
    return out;
}

std::vector<Node> Reader::list(const Node& at, std::string_view what, std::string_view example) {
    if (!at) return {};
    if (!at.is_array()) say(at, std::format("{} is a list", what), std::string(example));
    return at.is_array() ? at.items() : std::vector<Node>{};
}

std::vector<std::pair<std::string, Node>> Reader::members(const Node& at, std::string_view what, std::string_view example) {
    if (!at) return {};
    if (!at.is_object()) say(at, std::format("{} is an object", what), std::string(example));
    return at.is_object() ? at.members() : std::vector<std::pair<std::string, Node>>{};
}

}  // namespace mlibs::json
