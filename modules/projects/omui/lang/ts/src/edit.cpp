// Structured design operations as edits of a script's source (omui.lang.ts:edit).
//
// The text is lexed and its literals spliced by mlibs.ts:source (D-389: one owner of where a value is written and
// how it changes); what is omui's is the builder call — the call an element was built by, its object of properties
// and its list of children — found among the tokens. What is not touched stays byte for byte, and what is written
// follows its neighbours' layout (one line, or one a line at their indentation).
module omui.lang.ts;

import std;
import mlibs.ts;

namespace omui::lang::ts {

namespace {

namespace source = mlibs::ts::source;
using Kind = source::Code::Kind;

std::expected<source::Code, EditFailure> code_of(std::string_view text) {
    auto code = source::Code::of(text);
    if (!code) return std::unexpected(EditFailure{EditError::syntax, code.error()});
    return std::move(*code);
}

std::expected<std::size_t, EditFailure> offset_of(std::string_view text, std::size_t line, std::size_t column) {
    std::size_t offset = 0;
    for (std::size_t current = 1; current < line; ++current) {
        offset = text.find('\n', offset);
        if (offset == std::string_view::npos) return std::unexpected(EditFailure{EditError::no_place, std::format("the text has no line {}", line)});
        ++offset;
    }
    const std::size_t end = std::min(text.find('\n', offset), text.size());
    if (column == 0 || offset + column - 1 > end) return std::unexpected(EditFailure{EditError::no_place, std::format("line {} has no column {}", line, column)});
    return offset + column - 1;
}

bool is_name(const source::Code& code, std::size_t index) { return index < code.size() && code.token(index).kind == Kind::name; }

struct Call {
    BuilderCall found;
    std::size_t open = 0, callee = 0;                 // tokens: its `(`, its callee's first
    std::optional<std::size_t> properties, children;  // tokens: the `{` and the `[`
};

std::expected<Call, EditFailure> call_at(const source::Code& code, std::size_t offset, std::size_t line, std::size_t column) {
    auto none = [&] {
        return std::unexpected(EditFailure{EditError::no_call, std::format("no builder call at line {}, column {} (design.locate says where a node was built)", line, column)});
    };
    std::size_t index = code.at(offset);
    if (index >= code.size()) return none();
    // At its callee (or a name of it, `ui.text`) or at its `(`.
    while (is_name(code, index) && code.is(index + 1, ".") && is_name(code, index + 2)) index += 2;
    std::size_t open = index;
    if (is_name(code, index)) open = index + 1;
    if (!code.is(open, "(") || open == 0 || !is_name(code, open - 1)) return none();
    std::size_t callee = open - 1;
    while (callee >= 2 && code.is(callee - 1, ".") && is_name(code, callee - 2)) callee -= 2;
    Call call;
    call.open = open;
    call.callee = callee;
    const std::size_t close = code.partner(open);
    call.found.start = code.token(callee).begin;
    call.found.end = code.token(close).end;
    call.found.open = code.token(open).begin;
    call.found.callee = std::string(code.text().substr(call.found.start, code.token(open).begin - call.found.start));
    const auto arguments = code.items(open);
    for (std::size_t argument = 0; argument < arguments.size(); ++argument) {
        const auto [first, last] = arguments[argument];
        const bool whole = code.partner(first) == last;
        if (argument == 0 && whole && code.is(first, "{")) call.properties = first;
        else if (whole && code.is(first, "[") && !call.children) call.children = first;
    }
    if (call.properties) call.found.properties = std::pair{code.token(*call.properties).begin, code.token(code.partner(*call.properties)).end};
    if (call.children) call.found.children = std::pair{code.token(*call.children).begin, code.token(code.partner(*call.children)).end};
    return call;
}

struct Found {
    source::Code code;
    Call call;
};

std::expected<Found, EditFailure> find(std::string_view source, std::size_t line, std::size_t column) {
    auto code = code_of(source);
    if (!code) return std::unexpected(code.error());
    auto offset = offset_of(source, line, column);
    if (!offset) return std::unexpected(offset.error());
    auto call = call_at(*code, *offset, line, column);
    if (!call) return std::unexpected(call.error());
    return Found{std::move(*code), std::move(*call)};
}

std::string spliced(std::string_view text, std::size_t from, std::size_t to, std::string_view with) {
    return std::format("{}{}{}", text.substr(0, from), with, text.substr(to));
}

std::string key_of(std::string_view name) {
    const bool bare = !name.empty() && std::ranges::all_of(name, [](char letter) {
        return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9') || letter == '_' || letter == '$';
    }) && !(name.front() >= '0' && name.front() <= '9');
    return bare ? std::string(name) : std::format("\"{}\"", name);
}

}  // namespace

std::expected<BuilderCall, EditFailure> builder_call_at(std::string_view source, std::size_t line, std::size_t column) {
    auto found = find(source, line, column);
    if (!found) return std::unexpected(found.error());
    return found->call.found;
}

std::expected<std::string, EditFailure> set_property(std::string_view source, std::size_t line, std::size_t column, std::string_view name,
                                                     std::string_view value) {
    auto found = find(source, line, column);
    if (!found) return std::unexpected(found.error());
    const source::Code& code = found->code;
    const Call& call = found->call;
    if (!call.properties) {
        // Its object of properties written: first, before its children.
        const std::string object = std::format("{{ {}: {} }}", key_of(name), value);
        const std::size_t after_open = code.token(call.open).end;
        return spliced(source, after_open, after_open, code.is(call.open + 1, ")") ? object : object + ", ");
    }
    return source::with_member(code, *call.properties, name, value);
}

std::expected<std::string, EditFailure> remove_property(std::string_view source, std::size_t line, std::size_t column, std::string_view name) {
    auto found = find(source, line, column);
    if (!found) return std::unexpected(found.error());
    const source::Code& code = found->code;
    const Call& call = found->call;
    const auto at = call.properties ? code.member(*call.properties, name) : std::nullopt;
    if (!at) return std::unexpected(EditFailure{EditError::no_property, std::format("{} has no property `{}` written", call.found.callee, name)});
    return source::without_item(code, at->first, at->second);
}

std::expected<std::string, EditFailure> insert_child(std::string_view source, std::size_t line, std::size_t column, std::string_view element,
                                                     std::optional<std::size_t> index) {
    auto found = find(source, line, column);
    if (!found) return std::unexpected(found.error());
    const source::Code& code = found->code;
    const Call& call = found->call;
    if (!call.children) {
        // A list of children written: after its properties.
        const std::size_t close = code.partner(call.open);
        if (code.is(call.open + 1, ")")) return spliced(source, code.token(close).begin, code.token(close).begin, std::format("[{}]", element));
        const std::size_t last = code.token(close - 1).end;
        return spliced(source, last, last, std::format(", [{}]", element));
    }
    return source::with_item(code, *call.children, index, element);
}

std::expected<std::string, EditFailure> remove_call(std::string_view source, std::size_t line, std::size_t column) {
    auto found = find(source, line, column);
    if (!found) return std::unexpected(found.error());
    const source::Code& code = found->code;
    const Call& call = found->call;
    const std::size_t first = call.callee, last = code.partner(call.open);
    const bool after_list = first > 0 && (code.is(first - 1, "[") || code.is(first - 1, ","));
    const bool before_list = code.is(last + 1, "]") || code.is(last + 1, ",");
    if (!after_list || !before_list)
        return std::unexpected(EditFailure{EditError::not_in_children, std::format("the {} call at line {} is not in a list of children: change the code around it with design.edit", call.found.callee, line)});
    return source::without_item(code, first, last);
}

std::expected<CallIndex, EditFailure> CallIndex::of(std::string_view source) {
    auto code = code_of(source);
    if (!code) return std::unexpected(code.error());
    CallIndex index;
    index.source_ = std::string(source);
    index.line_starts_.push_back(0);
    for (std::size_t at = 0; at < source.size(); ++at)
        if (source[at] == '\n') index.line_starts_.push_back(at + 1);
    for (std::size_t open = 1; open < code->size(); ++open) {
        if (!code->is(open, "(") || !is_name(*code, open - 1)) continue;
        std::size_t callee = open - 1;
        while (callee >= 2 && code->is(callee - 1, ".") && is_name(*code, callee - 2)) callee -= 2;
        index.calls_.push_back({code->token(callee).begin, code->token(code->partner(open)).end, std::string(code->word(open - 1))});
    }
    return index;
}

std::optional<std::pair<std::size_t, std::size_t>> CallIndex::enclosing(std::size_t line, std::size_t column, std::string_view callee,
                                                                        std::size_t skip) const {
    if (line == 0 || line > line_starts_.size()) return std::nullopt;
    const std::size_t offset = line_starts_[line - 1] + column - 1;
    // Outward: the calls around it, the latest start first.
    for (auto call = calls_.rbegin(); call != calls_.rend(); ++call) {
        if (call->start > offset || call->end <= offset || call->name != callee) continue;
        if (skip-- > 0) continue;
        const auto row = std::ranges::upper_bound(line_starts_, call->start) - line_starts_.begin();
        return std::pair{static_cast<std::size_t>(row), call->start - line_starts_[static_cast<std::size_t>(row) - 1] + 1};
    }
    return std::nullopt;
}

}  // namespace omui::lang::ts
