// mlibs.ts:source — where each value of a document is written, and the document changed there (see source.cppm).
//
// A small lexer is enough: strings, template literals, comments and regular expressions are taken as wholes, so
// the brackets left are the code's and match. A pointer is followed from the document's value (a JSON text's
// whole, a module's default export: through its define call to the first argument, through a `const` named once)
// down object and array literals; anything else is computed, and where it is computed is its place.
module mlibs.ts;

import std;

namespace mlibs::ts::source {

namespace {

using Kind = Code::Kind;
using Token = Code::Token;
constexpr std::size_t none = std::string_view::npos;

bool name_start(unsigned char letter) {
    return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') || letter == '_' || letter == '$' || letter >= 0x80;
}
bool name_part(unsigned char letter) { return name_start(letter) || (letter >= '0' && letter <= '9'); }

// Words after which a `/` begins a regular expression, not a division.
constexpr std::array regex_after{std::string_view{"return"}, std::string_view{"typeof"}, std::string_view{"case"},
                                 std::string_view{"do"},     std::string_view{"else"},   std::string_view{"in"},
                                 std::string_view{"of"},     std::string_view{"new"},    std::string_view{"delete"},
                                 std::string_view{"void"},   std::string_view{"throw"},  std::string_view{"yield"},
                                 std::string_view{"await"}};

class Lexer {
public:
    explicit Lexer(std::string_view text) : text_(text) {}

    std::expected<std::vector<Token>, std::string> run() {
        while (position_ < text_.size()) {
            const auto letter = static_cast<unsigned char>(text_[position_]);
            const std::size_t start = position_;
            if (letter == ' ' || letter == '\t' || letter == '\n' || letter == '\r') {
                ++position_;
            } else if (text_.substr(position_).starts_with("//")) {
                position_ = std::min(text_.find('\n', position_), text_.size());
            } else if (text_.substr(position_).starts_with("/*")) {
                const auto close = text_.find("*/", position_ + 2);
                if (close == none) return problem(start, "a comment is not closed");
                position_ = close + 2;
            } else if (letter == '"' || letter == '\'') {
                if (!quoted(static_cast<char>(letter))) return problem(start, "a string is not closed");
                out_.push_back({Kind::literal, start, position_});
            } else if (letter == '`') {
                ++position_;
                if (!template_rest()) return problem(start, "a template is not closed");
                out_.push_back({Kind::literal, start, position_});
            } else if (letter == '}' && !templates_.empty() && templates_.back() == depth_ - 1) {
                // The end of a template's `${ … }`: the template goes on.
                templates_.pop_back();
                --depth_;
                ++position_;
                if (!template_rest()) return problem(start, "a template is not closed");
                out_.push_back({Kind::literal, start, position_});
            } else if (letter == '/' && regex_here()) {
                if (!regex()) return problem(start, "a regular expression is not closed");
                out_.push_back({Kind::literal, start, position_});
            } else if (name_start(letter)) {
                while (position_ < text_.size() && name_part(static_cast<unsigned char>(text_[position_]))) ++position_;
                out_.push_back({Kind::name, start, position_});
            } else if (letter >= '0' && letter <= '9') {
                while (position_ < text_.size()) {
                    const char next = text_[position_];
                    const bool exponent_sign = (next == '+' || next == '-') && (text_[position_ - 1] == 'e' || text_[position_ - 1] == 'E') &&
                                               !text_.substr(start, position_ - start).starts_with("0x");
                    if (!name_part(static_cast<unsigned char>(next)) && next != '.' && !exponent_sign) break;
                    ++position_;
                }
                out_.push_back({Kind::literal, start, position_});
            } else if (text_.substr(position_).starts_with("...")) {
                position_ += 3;
                out_.push_back({Kind::punct, start, position_});
            } else {
                if (letter == '{' || letter == '(' || letter == '[') ++depth_;
                if (letter == '}' || letter == ')' || letter == ']') --depth_;
                ++position_;
                out_.push_back({Kind::punct, start, position_});
            }
        }
        return std::move(out_);
    }

private:
    std::unexpected<std::string> problem(std::size_t at, std::string_view what) const {
        const auto line = std::ranges::count(text_.substr(0, at), '\n') + 1;
        return std::unexpected(std::format("line {}: {}", line, what));
    }
    bool quoted(char quote) {
        for (++position_; position_ < text_.size(); ++position_) {
            if (text_[position_] == '\\') ++position_;
            else if (text_[position_] == quote) return ++position_, true;
            else if (text_[position_] == '\n') return false;
        }
        return false;
    }
    // From inside a template to its end, or to a `${` (its expression is lexed as code).
    bool template_rest() {
        for (; position_ < text_.size(); ++position_) {
            if (text_[position_] == '\\') {
                ++position_;
            } else if (text_[position_] == '`') {
                return ++position_, true;
            } else if (text_.substr(position_).starts_with("${")) {
                position_ += 2;
                templates_.push_back(depth_++);  // its `}` comes back to this depth (`${` counts as a bracket)
                return true;
            }
        }
        return false;
    }
    bool regex_here() const {
        if (out_.empty()) return true;
        const Token& last = out_.back();
        const std::string_view word = text_.substr(last.begin, last.end - last.begin);
        if (last.kind == Kind::name) return std::ranges::find(regex_after, word) != regex_after.end();
        if (last.kind == Kind::literal) return false;
        return word != ")" && word != "]" && word != "}";
    }
    bool regex() {
        bool in_class = false;
        for (++position_; position_ < text_.size(); ++position_) {
            const char letter = text_[position_];
            if (letter == '\\') {
                ++position_;
            } else if (letter == '\n') {
                return false;
            } else if (letter == '[') {
                in_class = true;
            } else if (letter == ']') {
                in_class = false;
            } else if (letter == '/' && !in_class) {
                ++position_;
                while (position_ < text_.size() && name_part(static_cast<unsigned char>(text_[position_]))) ++position_;  // its flags
                return true;
            }
        }
        return false;
    }

    std::string_view text_;
    std::size_t position_ = 0;
    int depth_ = 0;
    std::vector<int> templates_;  // the bracket depth each open `${` returns to
    std::vector<Token> out_;
};

bool is_name(std::string_view word) {
    return !word.empty() && name_start(static_cast<unsigned char>(word.front())) &&
           std::ranges::all_of(word, [](char letter) { return name_part(static_cast<unsigned char>(letter)); });
}

bool closing(std::string_view word) { return word == "}" || word == "]" || word == ")"; }

// A quoted string's text, its common escapes read.
std::string unquoted(std::string_view word) {
    std::string out;
    for (std::size_t index = 1; index + 1 < word.size(); ++index) {
        if (word[index] == '\\' && index + 2 < word.size()) {
            ++index;
            switch (word[index]) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                default: out += word[index]; break;
            }
        } else {
            out += word[index];
        }
    }
    return out;
}

// The key an object's member is written with (`name`, `"name"`, `'name'`, `12`); nothing for a computed one.
std::optional<std::string> key_at(const Code& code, std::size_t index) {
    const std::string_view word = code.word(index);
    if (code.token(index).kind == Kind::name) return std::string(word);
    if (code.token(index).kind != Kind::literal || word.empty()) return std::nullopt;
    if (word.front() == '"' || word.front() == '\'') return unquoted(word);
    if (word.front() >= '0' && word.front() <= '9') return std::string(word);
    return std::nullopt;
}

std::string quoted_key(std::string_view name) {
    std::string out = "\"";
    for (const char letter : name) {
        if (letter == '"' || letter == '\\') out += '\\';
        out += letter;
    }
    return out + "\"";
}

// Whether a new key in the object at `open` is quoted: as its members' are, and in JSON always.
bool quotes_keys(const Code& code, std::size_t open) {
    if (code.json()) return true;
    for (const auto& [first, last] : code.items(open)) {
        if (code.is(first, "...") || code.is(first, "[")) continue;
        const std::string_view word = code.word(first);
        return code.token(first).kind == Kind::literal && !word.empty() && (word.front() == '"' || word.front() == '\'');
    }
    return false;
}

std::string key_for(const Code& code, std::size_t open, std::string_view name) {
    return quotes_keys(code, open) || !is_name(name) ? quoted_key(name) : std::string(name);
}

// The whitespace a line begins with, for the line holding `offset`.
std::string indentation_at(std::string_view text, std::size_t offset) {
    const std::size_t start = offset == 0 ? none : text.rfind('\n', offset - 1);
    const std::size_t begin = start == none ? 0 : start + 1;
    std::size_t end = begin;
    while (end < text.size() && (text[end] == ' ' || text[end] == '\t')) ++end;
    return std::string(text.substr(begin, end - begin));
}

std::size_t line_start_of(std::string_view text, std::size_t offset) {
    const std::size_t start = offset == 0 ? none : text.rfind('\n', offset - 1);
    return start == none ? 0 : start + 1;
}

std::string spliced(std::string_view text, std::size_t from, std::size_t to, std::string_view with) {
    return std::format("{}{}{}", text.substr(0, from), with, text.substr(to));
}

// `addition` written into a bracket's items after the last (or as the only one), as they are laid out: on one
// line, or one a line at their indentation.
std::string appended(const Code& code, std::size_t open, std::string_view addition) {
    const std::string_view text = code.text();
    const std::size_t close = code.partner(open);
    const auto list = code.items(open);
    const std::size_t inside_from = code.token(open).end, inside_to = code.token(close).begin;
    if (list.empty()) {
        const bool spaced = code.is(open, "{") && !code.json();
        return spliced(text, inside_from, inside_to, spaced ? std::format(" {} ", addition) : std::string(addition));
    }
    const std::size_t last_end = code.token(list.back().second).end;
    const bool trailing_comma = code.is(list.back().second + 1, ",");
    const bool lines = text.substr(inside_from, inside_to - inside_from).contains('\n');
    if (!lines) return spliced(text, last_end, last_end, std::format(", {}", addition));
    const std::string indent = indentation_at(text, code.token(list.back().first).begin);
    if (trailing_comma) {
        const std::size_t comma_end = code.token(list.back().second + 1).end;
        return spliced(text, comma_end, comma_end, std::format("\n{}{},", indent, addition));
    }
    return spliced(text, last_end, last_end, std::format(",\n{}{}", indent, addition));
}

// ---- values ------------------------------------------------------------------------------------------------

// A value as written: its tokens, whether it is written as itself, and — for a member or an element written on
// its own — the item that holds it (`name: value`, or the element), which can be taken out.
struct Value {
    std::size_t first = 0, last = 0;
    bool literal = true;
    std::string what;
    std::optional<std::pair<std::size_t, std::size_t>> item;
};

Value computed(std::size_t first, std::size_t last, std::string what) { return {first, last, false, std::move(what), std::nullopt}; }

bool statement_word(std::string_view word) {
    static constexpr std::array words{std::string_view{"export"}, std::string_view{"import"}, std::string_view{"const"},
                                      std::string_view{"let"},    std::string_view{"var"},    std::string_view{"function"},
                                      std::string_view{"class"},  std::string_view{"return"}, std::string_view{"if"},
                                      std::string_view{"for"},    std::string_view{"while"}};
    return std::ranges::find(words, word) != words.end();
}

// The last token of the expression beginning at `first`: up to a `;`, a `,` or a closing bracket of its level, or
// a statement that begins on a later line.
std::size_t expression_end(const Code& code, std::size_t first) {
    std::size_t last = first;
    for (std::size_t index = first; index < code.size(); ++index) {
        const std::string_view word = code.word(index);
        if (index > first && (word == ";" || word == "," || closing(word))) break;
        if (index > first && code.token(index).kind == Kind::name && statement_word(word)) {
            const auto [line, column] = code.line_column(code.token(index).begin);
            if (line > code.line_column(code.token(last).begin).first) break;
        }
        const std::size_t partner = code.partner(index);
        last = partner != none && partner > index ? partner : index;
        index = last;
    }
    return last;
}

class Resolver {
public:
    explicit Resolver(const Code& code) : code_(code) {}

    // The document's value: a JSON text's whole; a module's default export, through its define call and the
    // `const` it names.
    std::expected<Value, std::string> root() {
        if (code_.json()) return Value{0, code_.size() - 1, true, {}, std::nullopt};
        std::size_t depth = 0;
        for (std::size_t index = 0; index + 1 < code_.size(); ++index) {
            const std::string_view word = code_.word(index);
            if (word == "{" || word == "[" || word == "(") ++depth;
            if (closing(word) && depth > 0) --depth;
            if (depth != 0 || word != "export" || !code_.is(index + 1, "default") || index + 2 >= code_.size()) continue;
            Value value = classify(index + 2, expression_end(code_, index + 2));
            for (int hop = 0; hop < 8 && !value.literal; ++hop) {
                if (value.what == "a call") {
                    const std::size_t open = call_open(value.first);
                    const auto arguments = code_.items(open);
                    if (arguments.empty()) return std::unexpected(std::string("the default export's define call has no argument"));
                    value = classify(arguments.front().first, arguments.front().second);
                } else if (value.what == "a name" && value.first == value.last) {
                    auto followed = follow(value.first);
                    if (!followed) break;
                    value = std::move(*followed);
                } else {
                    break;
                }
            }
            value.item.reset();
            return value;
        }
        return std::unexpected(std::string("the module has no default export (`export default define…({ … })`)"));
    }

    // What `first`..`last` is: a literal, or what computes it.
    Value classify(std::size_t first, std::size_t last, int hops = 0) {
        if (first > last || last >= code_.size()) return computed(first, first, "nothing");
        const std::string_view word = code_.word(first);
        const Kind kind = code_.token(first).kind;
        if (first == last) {
            if (kind == Kind::literal) {
                if (word.front() == '/') return computed(first, last, "a regular expression");
                if (word.front() == '}' || (word.front() == '`' && (word.size() < 2 || word.back() != '`'))) return computed(first, last, "a template");
                if (word.back() == 'n' && word.front() >= '0' && word.front() <= '9') return computed(first, last, "a bigint");
                return {first, last, true, {}, std::nullopt};
            }
            if (kind == Kind::name) {
                if (word == "true" || word == "false" || word == "null") return {first, last, true, {}, std::nullopt};
                if (hops < 8)
                    if (auto followed = follow(first, hops + 1)) return std::move(*followed);
                return computed(first, last, "a name");
            }
            return computed(first, last, "an expression");
        }
        if (word == "-" && last == first + 1 && code_.token(last).kind == Kind::literal && code_.word(last).front() >= '0' &&
            code_.word(last).front() <= '9')
            return {first, last, true, {}, std::nullopt};
        if ((word == "{" || word == "[") && code_.partner(first) == last) return {first, last, true, {}, std::nullopt};
        if (word == "(" && code_.partner(first) == last) return classify(first + 1, last - 1, hops);
        if (kind == Kind::name) {
            const std::size_t open = call_open(first);
            if (open != none && code_.partner(open) == last) return computed(first, last, "a call");
        }
        if (word.front() == '`') return computed(first, last, "a template");
        return computed(first, last, "an expression");
    }

    // The member `key` of an object literal, or element `key` of an array literal: nothing when it is not written
    // (and could come from nothing else). A member a later spread or computed key may give is computed there.
    std::expected<std::optional<Value>, std::string> lookup(const Value& container, std::string_view key) {
        const std::size_t open = container.first;
        if (code_.is(open, "{")) {
            const auto list = code_.items(open);
            for (auto item = list.rbegin(); item != list.rend(); ++item) {
                const auto [first, last] = *item;
                if (code_.is(first, "...")) return std::optional(computed(first, last, "a spread"));
                if (code_.is(first, "[")) return std::optional(computed(first, last, "a computed key"));
                std::size_t key_token = first;
                if ((code_.is(first, "get") || code_.is(first, "set") || code_.is(first, "async")) && first + 1 <= last && !code_.is(first + 1, ":") &&
                    !code_.is(first + 1, "("))
                    key_token = first + 1;
                const auto name = key_at(code_, key_token);
                if (!name || *name != key) continue;
                Value value;
                if (first == last) value = classify(first, last);  // `{ name }`
                else if (code_.is(key_token + 1, ":")) value = classify(key_token + 2, last);
                else value = computed(first, last, "a function");
                value.item = std::pair{first, last};
                return std::optional(std::move(value));
            }
            return std::optional<Value>();
        }
        if (code_.is(open, "[")) {
            std::size_t index = 0;
            const auto [end, error] = std::from_chars(key.data(), key.data() + key.size(), index);
            if (error != std::errc{} || end != key.data() + key.size() || key.empty())
                return std::unexpected(std::format("`{}` is no index of an array", key));
            const auto list = code_.items(open);
            for (std::size_t at = 0; at < list.size() && at <= index; ++at)
                if (code_.is(list[at].first, "...")) return std::optional(computed(list[at].first, list[at].second, "a spread"));
            if (index >= list.size()) return std::optional<Value>();
            Value value = classify(list[index].first, list[index].second);
            value.item = list[index];
            return std::optional(std::move(value));
        }
        return std::unexpected(std::string("holds no members"));
    }

    // The `(` of a call whose callee begins at `first` (`name`, `a.b.name`, `name<T>` blanked), or npos.
    std::size_t call_open(std::size_t first) const {
        std::size_t index = first;
        if (code_.token(index).kind != Kind::name) return none;
        while (index + 2 < code_.size() && code_.is(index + 1, ".") && code_.token(index + 2).kind == Kind::name) index += 2;
        return code_.is(index + 1, "(") ? index + 1 : none;
    }

private:
    // A `const` (or `let`, `var`) at the module's level named by the token at `name`, followed when the name is
    // used there alone: a value written for several places is not changed for one of them.
    std::optional<Value> follow(std::size_t name, int hops = 0) {
        const std::string_view word = code_.word(name);
        std::size_t depth = 0, declared = none;
        std::size_t uses = 0;
        for (std::size_t index = 0; index < code_.size(); ++index) {
            const std::string_view here = code_.word(index);
            if (here == "{" || here == "[" || here == "(") ++depth;
            if (closing(here) && depth > 0) --depth;
            if (code_.token(index).kind != Kind::name || here != word) continue;
            if (depth == 0 && index >= 1 && index + 1 < code_.size() && code_.is(index + 1, "=") &&
                (code_.is(index - 1, "const") || code_.is(index - 1, "let") || code_.is(index - 1, "var"))) {
                declared = index;
                continue;
            }
            if (index >= 1 && code_.is(index - 1, ".")) continue;
            if (index + 1 < code_.size() && code_.is(index + 1, ":") && index >= 1 && (code_.is(index - 1, "{") || code_.is(index - 1, ",")))
                continue;  // a key
            ++uses;
        }
        if (declared == none || uses != 1 || declared + 2 >= code_.size()) return std::nullopt;
        return classify(declared + 2, expression_end(code_, declared + 2), hops);
    }

    const Code& code_;
};

// A pointer's tokens, `~1` and `~0` read as `/` and `~`.
std::vector<std::string> tokens_of(std::string_view pointer) {
    std::vector<std::string> out;
    if (pointer.empty()) return out;
    for (const auto part : std::views::split(pointer.substr(1), '/')) {
        std::string token;
        const std::string_view raw(part.begin(), part.end());
        for (std::size_t index = 0; index < raw.size(); ++index) {
            if (raw[index] == '~' && index + 1 < raw.size()) {
                token += raw[index + 1] == '1' ? '/' : '~';
                ++index;
            } else {
                token += raw[index];
            }
        }
        out.push_back(std::move(token));
    }
    return out;
}

std::string pointer_of(std::span<const std::string> tokens) {
    std::string out;
    for (const std::string& token : tokens) {
        out += '/';
        for (const char letter : token) out += letter == '~' ? std::string("~0") : letter == '/' ? std::string("~1") : std::string(1, letter);
    }
    return out;
}

// A computed value's refusal: where, what computes it, and the two ways out.
std::string refusal(const Code& code, std::string_view pointer, const Value& value) {
    const std::size_t begin = code.token(value.first).begin, end = code.token(value.last).end;
    const auto [line, column] = code.line_column(begin);
    std::string excerpt;
    for (const char letter : code.text().substr(begin, end - begin)) {
        const bool blank = letter == ' ' || letter == '\n' || letter == '\t' || letter == '\r';
        if (blank && (excerpt.empty() || excerpt.back() == ' ')) continue;
        excerpt += blank ? ' ' : letter;
    }
    if (excerpt.size() > 48) excerpt = excerpt.substr(0, 47) + "…";
    return std::format("`{}` is computed at {}:{} ({}: `{}`): change the code there, or override `{}` in a layer of its own", pointer, line,
                       column, value.what, excerpt, pointer);
}

// The value `tokens` names: a computed one on the way stops it (the caller sees it is not literal).
std::expected<Value, std::string> resolve(const Code& code, Resolver& resolver, std::span<const std::string> tokens) {
    auto value = resolver.root();
    if (!value) return value;
    for (std::size_t index = 0; index < tokens.size(); ++index) {
        if (!value->literal) return value;
        auto next = resolver.lookup(*value, tokens[index]);
        if (!next) return std::unexpected(std::format("`{}` {}", pointer_of(tokens.first(index)), next.error()));
        if (!*next) return std::unexpected(std::format("`{}` leads nowhere written", pointer_of(tokens.first(index + 1))));
        value = std::move(**next);
    }
    return value;
}

struct Parent {
    Code code;
    std::vector<std::string> tokens;
    Value parent;
    std::optional<Value> child;  // the last token's value, when it is written (or computed)
};

// The parent of the value `pointer` names (literal), and that value when it is there.
std::expected<Parent, std::string> parent_of(std::string_view text, std::string_view pointer, std::string_view doing) {
    auto code = Code::of(text);
    if (!code) return std::unexpected(code.error());
    auto tokens = tokens_of(pointer);
    if (tokens.empty()) return std::unexpected(std::format("the whole document is not {}: write its source", doing));
    Resolver resolver(*code);
    auto parent = resolve(*code, resolver, std::span(tokens).first(tokens.size() - 1));
    if (!parent) return std::unexpected(parent.error());
    if (!parent->literal) return std::unexpected(refusal(*code, pointer, *parent));
    auto child = resolver.lookup(*parent, tokens.back());
    if (!child) return std::unexpected(std::format("`{}` {}", pointer_of(std::span(tokens).first(tokens.size() - 1)), child.error()));
    return Parent{std::move(*code), std::move(tokens), std::move(*parent), std::move(*child)};
}

std::optional<std::size_t> index_of(std::string_view token) {
    std::size_t value = 0;
    const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), value);
    if (error != std::errc{} || end != token.data() + token.size() || token.empty()) return std::nullopt;
    return value;
}

}  // namespace

// ---- Code ----------------------------------------------------------------------------------------------------

std::expected<Code, std::string> Code::of(std::string_view text) {
    Code code;
    code.text_ = std::string(text);
    code.line_starts_.push_back(0);
    for (std::size_t at = 0; at < text.size(); ++at)
        if (text[at] == '\n') code.line_starts_.push_back(at + 1);
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    const bool bracketed = first != none && (text[first] == '{' || text[first] == '[');
    std::string blanked;
    if (!bracketed) {
        auto javascript = strip_types(text);
        if (!javascript) {
            const auto& problem = javascript.error().front();
            return std::unexpected(std::format("{}:{}: {}", problem.line, problem.column, problem.text));
        }
        if (javascript->size() != text.size()) return std::unexpected(std::string("the TypeScript's types did not blank in place"));
        blanked = std::move(*javascript);
    }
    auto tokens = Lexer(bracketed ? std::string_view(code.text_) : std::string_view(blanked)).run();
    if (!tokens) return std::unexpected(tokens.error());
    code.tokens_ = std::move(*tokens);
    code.partners_.assign(code.tokens_.size(), none);
    std::vector<std::size_t> open;
    for (std::size_t index = 0; index < code.tokens_.size(); ++index) {
        if (code.tokens_[index].kind != Kind::punct) continue;
        const std::string_view bracket = code.word(index);
        if (bracket == "(" || bracket == "[" || bracket == "{") {
            open.push_back(index);
        } else if (closing(bracket)) {
            if (open.empty()) return std::unexpected(std::format("line {}: a `{}` closes nothing", code.line_column(code.tokens_[index].begin).first, bracket));
            const std::string_view opening = code.word(open.back());
            if ((bracket == ")") != (opening == "(") || (bracket == "]") != (opening == "["))
                return std::unexpected(std::format("line {}: a `{}` closes a `{}`", code.line_column(code.tokens_[index].begin).first, bracket, opening));
            code.partners_[open.back()] = index;
            code.partners_[index] = open.back();
            open.pop_back();
        }
    }
    if (!open.empty()) return std::unexpected(std::format("a `{}` is not closed", code.word(open.back())));
    code.json_ = bracketed && !code.tokens_.empty() && code.partners_[0] == code.tokens_.size() - 1;
    return code;
}

std::string_view Code::word(std::size_t index) const {
    return index < tokens_.size() ? std::string_view(text_).substr(tokens_[index].begin, tokens_[index].end - tokens_[index].begin) : std::string_view();
}

bool Code::is(std::size_t index, std::string_view word) const { return this->word(index) == word && index < tokens_.size(); }

std::size_t Code::partner(std::size_t index) const { return index < partners_.size() ? partners_[index] : none; }

std::size_t Code::at(std::size_t offset) const {
    const auto found = std::ranges::find_if(tokens_, [&](const Token& token) { return token.end > offset; });
    return static_cast<std::size_t>(found - tokens_.begin());
}

std::vector<std::pair<std::size_t, std::size_t>> Code::items(std::size_t open) const {
    std::vector<std::pair<std::size_t, std::size_t>> out;
    const std::size_t close = partner(open);
    if (close == none || close < open) return out;
    std::size_t first = open + 1;
    for (std::size_t index = open + 1; index < close; ++index) {
        if (partners_[index] != none && partners_[index] > index) {
            index = partners_[index];
            continue;
        }
        if (is(index, ",")) {
            if (index > first) out.emplace_back(first, index - 1);
            first = index + 1;
        }
    }
    if (close > first) out.emplace_back(first, close - 1);
    return out;
}

std::optional<std::pair<std::size_t, std::size_t>> Code::member(std::size_t open, std::string_view name) const {
    const auto list = items(open);
    for (auto item = list.rbegin(); item != list.rend(); ++item) {
        const auto [first, last] = *item;
        const auto key = key_at(*this, first);
        if (key && *key == name && (first == last || is(first + 1, ":"))) return *item;
    }
    return std::nullopt;
}

std::pair<std::size_t, std::size_t> Code::line_column(std::size_t offset) const {
    const auto row = static_cast<std::size_t>(std::ranges::upper_bound(line_starts_, offset) - line_starts_.begin());
    return {row, offset - line_starts_[row - 1] + 1};
}

// ---- splices ---------------------------------------------------------------------------------------------------

std::string with_member(const Code& code, std::size_t object, std::string_view name, std::string_view value) {
    const std::string key = key_for(code, object, name);
    if (const auto at = code.member(object, name)) {
        const auto [first, last] = *at;
        if (first == last) return spliced(code.text(), code.token(first).begin, code.token(last).end, std::format("{}: {}", key, value));  // `{ name }`
        return spliced(code.text(), code.token(first + 2).begin, code.token(last).end, value);
    }
    return appended(code, object, std::format("{}: {}", key, value));
}

std::string with_item(const Code& code, std::size_t open, std::optional<std::size_t> index, std::string_view value) {
    const auto list = code.items(open);
    if (!index || *index >= list.size()) return appended(code, open, value);
    const std::string_view text = code.text();
    const std::size_t before = code.token(list[*index].first).begin;
    const std::size_t inside_from = code.token(open).end, inside_to = code.token(code.partner(open)).begin;
    const bool lines = text.substr(inside_from, inside_to - inside_from).contains('\n');
    return spliced(text, before, before, lines ? std::format("{},\n{}", value, indentation_at(text, before)) : std::format("{}, ", value));
}

std::string without_item(const Code& code, std::size_t first, std::size_t last) {
    const std::string_view text = code.text();
    std::size_t from = code.token(first).begin, to = code.token(last).end;
    if (code.is(last + 1, ",")) {
        const std::size_t comma_end = code.token(last + 1).end;
        const std::size_t next = last + 2 < code.size() ? code.token(last + 2).begin : text.size();
        const bool at_close = last + 2 < code.size() && closing(code.word(last + 2));
        to = at_close ? comma_end : next;
        const std::size_t line_start = line_start_of(text, from);
        const bool own_line = indentation_at(text, from).size() == from - line_start;
        if (own_line && text.substr(comma_end, next - comma_end).contains('\n')) {
            from = line_start;
            to = line_start_of(text, next);
        }
    } else if (first > 0 && code.is(first - 1, ",")) {
        from = code.token(first - 1).begin;  // the last one: the comma before it goes
    } else if (first > 0 && last + 1 < code.size()) {
        from = code.token(first - 1).end;  // the only one
        to = code.token(last + 1).begin;
    }
    return spliced(text, from, to, "");
}

// ---- by pointer ------------------------------------------------------------------------------------------------

std::expected<Place, std::string> place(std::string_view text, std::string_view pointer) {
    auto code = Code::of(text);
    if (!code) return std::unexpected(code.error());
    Resolver resolver(*code);
    const auto tokens = tokens_of(pointer);
    auto value = resolve(*code, resolver, tokens);
    if (!value) return std::unexpected(value.error());
    const std::size_t begin = code->token(value->first).begin;
    const auto [line, column] = code->line_column(begin);
    return Place{begin, code->token(value->last).end, line, column, value->literal, value->what};
}

std::optional<std::string_view> value_at(std::string_view text, std::string_view pointer) {
    const auto found = place(text, pointer);
    if (!found || !found->literal) return std::nullopt;
    return text.substr(found->begin, found->end - found->begin);
}

std::expected<std::string, std::string> set(std::string_view text, std::string_view pointer, std::string_view value) {
    auto found = parent_of(text, pointer, "set");
    if (!found) return std::unexpected(found.error());
    const Code& code = found->code;
    if (found->child) {
        if (!found->child->literal) return std::unexpected(refusal(code, pointer, *found->child));
        return spliced(code.text(), code.token(found->child->first).begin, code.token(found->child->last).end, value);
    }
    if (!code.is(found->parent.first, "{")) return std::unexpected(std::format("`{}` leads nowhere written", pointer));
    return with_member(code, found->parent.first, found->tokens.back(), value);
}

std::expected<std::string, std::string> insert(std::string_view text, std::string_view array, std::size_t index, std::string_view value) {
    auto code = Code::of(text);
    if (!code) return std::unexpected(code.error());
    Resolver resolver(*code);
    const auto tokens = tokens_of(array);
    auto list = resolve(*code, resolver, tokens);
    if (!list) return std::unexpected(list.error());
    if (!list->literal) return std::unexpected(refusal(*code, array, *list));
    if (!code->is(list->first, "[")) return std::unexpected(std::format("`{}` is no array", array));
    const auto items = code->items(list->first);
    for (const auto& [first, last] : items)
        if (code->is(first, "...")) return std::unexpected(refusal(*code, array, computed(first, last, "a spread")));
    return with_item(*code, list->first, index >= items.size() ? std::nullopt : std::optional(index), value);
}

std::expected<std::string, std::string> rename(std::string_view text, std::string_view pointer, std::string_view name) {
    auto found = parent_of(text, pointer, "renamed");
    if (!found) return std::unexpected(found.error());
    const Code& code = found->code;
    const std::size_t object = found->parent.first;
    if (!found->child) return std::unexpected(std::format("`{}` leads nowhere written", pointer));
    if (!code.is(object, "{")) return std::unexpected(std::format("`{}` is an element: only an object's members have names", pointer));
    if (code.member(object, name)) return std::unexpected(std::format("`{}` has a member `{}` already", pointer_of(std::span(found->tokens).first(found->tokens.size() - 1)), name));
    const auto at = code.member(object, found->tokens.back());
    if (!at) return std::unexpected(refusal(code, pointer, *found->child));
    const auto [first, last] = *at;
    // The new key as the old one is written: quoted as it is, bare where it is and can be.
    const std::string_view was = code.word(first);
    const bool quoted = code.token(first).kind == Kind::literal && (was.front() == '"' || was.front() == '\'');
    std::string key = !quoted && is_name(name) ? std::string(name) : quoted_key(name);
    if (quoted && was.front() == '\'' && is_name(name)) key = std::format("'{}'", name);
    if (first == last) key += std::format(": {}", was);  // `{ name }`
    return spliced(code.text(), code.token(first).begin, code.token(first).end, key);
}

std::expected<std::string, std::string> remove(std::string_view text, std::string_view pointer) {
    auto found = parent_of(text, pointer, "taken out");
    if (!found) return std::unexpected(found.error());
    if (!found->child) return std::unexpected(std::format("`{}` leads nowhere written", pointer));
    if (!found->child->item) return std::unexpected(refusal(found->code, pointer, *found->child));
    return without_item(found->code, found->child->item->first, found->child->item->second);
}

std::expected<std::string, std::string> move(std::string_view text, std::string_view pointer, std::string_view to, std::size_t index) {
    auto found = parent_of(text, pointer, "moved");
    if (!found) return std::unexpected(found.error());
    if (!found->child) return std::unexpected(std::format("`{}` leads nowhere written", pointer));
    const auto from_index = index_of(found->tokens.back());
    if (!found->code.is(found->parent.first, "[") || !from_index) return std::unexpected(std::format("`{}` is no element: only elements move", pointer));
    if (!found->child->item) return std::unexpected(refusal(found->code, pointer, *found->child));
    const auto [first, last] = *found->child->item;
    const std::string moved(text.substr(found->code.token(first).begin, found->code.token(last).end - found->code.token(first).begin));
    // Where `to` is once the element is out: an index of the same array past the one taken out is one less.
    const std::string from_array = pointer_of(std::span(found->tokens).first(found->tokens.size() - 1));
    std::string target(to);
    std::size_t place_at = index;
    if (target == from_array && place_at > *from_index) --place_at;
    if (target.starts_with(from_array + "/")) {
        const std::string rest = target.substr(from_array.size() + 1);
        const auto slash = rest.find('/');
        if (const auto inner = index_of(rest.substr(0, slash)); inner && *inner > *from_index)
            target = std::format("{}/{}{}", from_array, *inner - 1, slash == std::string::npos ? std::string() : rest.substr(slash));
        else if (inner && *inner == *from_index)
            return std::unexpected(std::format("`{}` does not move into itself", pointer));
    }
    auto out = remove(text, pointer);
    if (!out) return out;
    return insert(*out, target, place_at, moved);
}

}  // namespace mlibs::ts::source
