// mlibs.json.reader — declared data read with checks and its problems gathered (closing design §19, R2): the one
// reader of keys, values and lists, in one wording. Feature `reader` of mlibs.json: it takes mlibs.names, which what
// only parses JSON does not.
export module mlibs.json.reader;

import std;
export import mlibs.json;

export namespace mlibs::json {

// What a number may be: from `least` to `most`, both included.
struct Range {
    double least = -std::numeric_limits<double>::infinity();
    double most = std::numeric_limits<double>::infinity();
};

// A reader of declared data: each value taken is checked, what cannot be read is said where the value is, in one
// wording, and the rest is read on. `what` is how the message calls the value ("a clip's `speed`"). A value that is
// not there is nothing and not a problem: a reader that needs it says so.
//
//     json::Reader read(*doc);
//     if (read.object(clip, clip_keys, "a clip"))
//         if (const auto speed = read.number(clip["speed"], "a clip's `speed`", {0, 8})) out.speed = *speed;
//     if (!read.problems.empty()) return std::unexpected(std::move(read.problems));
class Reader {
public:
    explicit Reader(const Document& document) : document_(&document) {}
    // For a value composed from several files, whose places in one text would mislead: problems by pointer alone.
    Reader() = default;

    std::vector<Problem> problems;

    // A problem of the reader's own rules.
    void say(const Node& at, std::string message, std::string hint = {});
    // An object with no other keys than these: an unknown one is said with the nearest of them. False: no object.
    bool object(const Node& at, std::span<const std::string_view> keys, std::string_view what, std::string_view example = {});
    bool object(const Node& at, std::initializer_list<std::string_view> keys, std::string_view what, std::string_view example = {}) {
        return object(at, std::span<const std::string_view>(keys.begin(), keys.size()), what, example);
    }
    [[nodiscard]] std::optional<std::string> text(const Node& at, std::string_view what, std::string_view example = {});
    [[nodiscard]] std::optional<double> number(const Node& at, std::string_view what, Range range = {});
    [[nodiscard]] std::optional<std::int64_t> whole(const Node& at, std::string_view what, Range range = {});
    [[nodiscard]] std::optional<bool> boolean(const Node& at, std::string_view what);
    // Which of `names` the text is.
    [[nodiscard]] std::optional<std::size_t> choice(const Node& at, std::span<const std::string_view> names, std::string_view what);
    [[nodiscard]] std::optional<std::size_t> choice(const Node& at, std::initializer_list<std::string_view> names, std::string_view what) {
        return choice(at, std::span<const std::string_view>(names.begin(), names.size()), what);
    }
    // The texts of a list of them, the elements of a list, the members of an object: none when it is not one.
    [[nodiscard]] std::vector<std::string> texts(const Node& at, std::string_view what, std::string_view example = {});
    [[nodiscard]] std::vector<Node> list(const Node& at, std::string_view what, std::string_view example = {});
    [[nodiscard]] std::vector<std::pair<std::string, Node>> members(const Node& at, std::string_view what, std::string_view example = {});

private:
    const Document* document_ = nullptr;
};

// A reader whose first problem is its answer, as an error of its own kind (`E`: a code with `format`, the message,
// where): a chart's reader, or a kind's that holds one.
template <class E>
struct FirstProblem : Reader {
    using Reader::Reader;
    [[nodiscard]] E first() const { return E{decltype(E::code)::format, problems.front().text(), problems.front().at}; }
    [[nodiscard]] E problem(const Node& at, std::string message, std::string hint = {}) {
        say(at, std::move(message), std::move(hint));
        return first();
    }
    // An object of these keys — and of `beside`, a domain's — and no other; the problem when it is not.
    [[nodiscard]] std::optional<E> only(const Node& at, std::initializer_list<std::string_view> keys, std::string_view what, std::span<const std::string_view> beside = {}) {
        std::vector<std::string_view> all(keys);
        all.append_range(beside);
        object(at, all, what);
        if (!problems.empty()) return first();
        return std::nullopt;
    }
};

}  // namespace mlibs::json
