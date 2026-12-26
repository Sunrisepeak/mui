// The LaTeX of KaTeX's support table read into a formula's tree: a recursive descent over the bytes, every node
// with its place (address), the bytes it came from and, at the end, its id. Macros (\def, \newcommand, and the
// commands KaTeX defines as macros) are expanded in place in a copy of the source, each expanded byte keeping the
// span of the call it came from. Each refusal names the byte and the way out.
module mlibs.text.math;

import std;
import mlibs.hash;

namespace mlibs::text::math {

namespace {

using tables::Font;
using tables::class_of;
using tables::italic;

// A length's unit in ems, as KaTeX reads them: absolute units at 10 pt an em, an ex Latin Modern's x-height.
constexpr std::array<std::pair<std::string_view, float>, 15> units{{
    {"em", 1.0f}, {"ex", 0.431f}, {"mu", 1.0f / 18}, {"pt", 0.1f}, {"bp", 803.0f / 800 / 10}, {"px", 803.0f / 800 / 10},
    {"pc", 1.2f}, {"dd", 1238.0f / 1157 / 10}, {"cc", 14856.0f / 1157 / 10}, {"nd", 685.0f / 642 / 10}, {"nc", 1370.0f / 107 / 10},
    {"sp", 1.0f / 65536 / 10}, {"mm", 7227.0f / 2540 / 10}, {"cm", 7227.0f / 254 / 10}, {"in", 72.27f / 10},
}};

// amsmath's \jot (3 pt): added below every row of aligned, gathered and their display forms.
constexpr float jot = 0.3f;

// Spaces by name, in ems: TeX's thin, medium and thick (3, 4, 5 mu), their negatives, the quads, an interword space.
constexpr std::array<std::pair<std::string_view, float>, 18> named_spaces{{
    {",", 3.0f / 18}, {"thinspace", 3.0f / 18}, {":", 4.0f / 18}, {">", 4.0f / 18}, {"medspace", 4.0f / 18}, {";", 5.0f / 18},
    {"thickspace", 5.0f / 18}, {"!", -3.0f / 18}, {"negthinspace", -3.0f / 18}, {"negmedspace", -4.0f / 18},
    {"negthickspace", -5.0f / 18}, {"enspace", 0.5f}, {"quad", 1.0f}, {"qquad", 2.0f}, {" ", 1.0f / 3}, {"space", 1.0f / 3},
    {"nobreakspace", 1.0f / 3}, {"enskip", 0.5f},
}};

// Sizes by name (KaTeX's, of a 10 pt text).
constexpr std::array<std::pair<std::string_view, float>, 10> sizes{{
    {"tiny", 0.5f}, {"sixptsize", 0.6f}, {"scriptsize", 0.7f}, {"footnotesize", 0.8f}, {"small", 0.9f}, {"normalsize", 1.0f},
    {"large", 1.2f}, {"Large", 1.44f}, {"LARGE", 1.728f}, {"huge", 2.074f},
}};

// \big and its kin: amsmath's multiple of its \big size (1.2 times a parenthesis' height and depth) and the class.
struct Big {
    std::string_view name;
    float            height;
    AtomClass        atom;
};
constexpr std::array bigs{
    Big{"big", 1.0f, AtomClass::ord},    Big{"Big", 1.5f, AtomClass::ord},    Big{"bigg", 2.0f, AtomClass::ord},    Big{"Bigg", 2.5f, AtomClass::ord},
    Big{"bigl", 1.0f, AtomClass::open},  Big{"Bigl", 1.5f, AtomClass::open},  Big{"biggl", 2.0f, AtomClass::open},  Big{"Biggl", 2.5f, AtomClass::open},
    Big{"bigr", 1.0f, AtomClass::close}, Big{"Bigr", 1.5f, AtomClass::close}, Big{"biggr", 2.0f, AtomClass::close}, Big{"Biggr", 2.5f, AtomClass::close},
    Big{"bigm", 1.0f, AtomClass::rel},   Big{"Bigm", 1.5f, AtomClass::rel},   Big{"biggm", 2.0f, AtomClass::rel},   Big{"Biggm", 2.5f, AtomClass::rel},
};

// The math alphabets by command: those that take an argument, and the old declarations that hold to the group's end.
constexpr std::array<std::pair<std::string_view, Font>, 17> font_commands{{
    {"mathrm", Font::upright}, {"mathit", Font::italic}, {"mathnormal", Font::normal}, {"mathbf", Font::bold}, {"bold", Font::bold},
    {"boldsymbol", Font::bold_italic}, {"bm", Font::bold_italic}, {"pmb", Font::bold_italic}, {"mathbb", Font::double_struck},
    {"Bbb", Font::double_struck}, {"mathcal", Font::script}, {"mathscr", Font::script}, {"mathfrak", Font::fraktur},
    {"frak", Font::fraktur}, {"mathsf", Font::sans}, {"mathtt", Font::monospace}, {"mathup", Font::upright},
}};
constexpr std::array<std::pair<std::string_view, Font>, 6> font_declarations{{
    {"rm", Font::upright}, {"bf", Font::bold}, {"it", Font::italic}, {"sf", Font::sans}, {"tt", Font::monospace}, {"cal", Font::script},
}};
// Text: the font of \text's kin (normal: the text's upright).
constexpr std::array<std::pair<std::string_view, Font>, 9> text_commands{{
    {"text", Font::normal}, {"textrm", Font::upright}, {"textup", Font::upright}, {"textnormal", Font::upright}, {"textmd", Font::upright},
    {"textbf", Font::bold}, {"textit", Font::italic}, {"textsf", Font::sans}, {"texttt", Font::monospace},
}};

// Text's symbols by name (in \text{…}; KaTeX's text-mode commands).
constexpr std::array<std::pair<std::string_view, std::u32string_view>, 46> text_symbols{{
    {"textdollar", U"$"}, {"textasciitilde", U"~"}, {"textasciicircum", U"^"}, {"textbar", U"|"}, {"textbardbl", U"‖"},
    {"textbraceleft", U"{"}, {"textbraceright", U"}"}, {"textdagger", U"†"}, {"textdaggerdbl", U"‡"}, {"textdegree", U"°"},
    {"textellipsis", U"…"}, {"textemdash", U"—"}, {"textendash", U"–"}, {"textgreater", U">"}, {"textless", U"<"},
    {"textquotedblleft", U"“"}, {"textquotedblright", U"”"}, {"textquoteleft", U"‘"}, {"textquoteright", U"’"},
    {"textregistered", U"®"}, {"textsterling", U"£"}, {"textunderscore", U"_"}, {"textbackslash", U"\\"}, {"textcopyright", U"©"},
    {"textperiodcentered", U"·"}, {"textbullet", U"•"}, {"sect", U"§"}, {"S", U"§"}, {"P", U"¶"}, {"AA", U"Å"}, {"aa", U"å"},
    {"AE", U"Æ"}, {"ae", U"æ"}, {"O", U"Ø"}, {"o", U"ø"}, {"OE", U"Œ"}, {"oe", U"œ"}, {"ss", U"ß"}, {"i", U"ı"}, {"j", U"ȷ"},
    {"L", U"Ł"}, {"l", U"ł"}, {"dag", U"†"}, {"ddag", U"‡"}, {"pounds", U"£"}, {"copyright", U"©"},
}};

// The classes \mathbin and its kin give.
constexpr std::array<std::pair<std::string_view, AtomClass>, 7> class_commands{{
    {"mathord", AtomClass::ord}, {"mathbin", AtomClass::bin}, {"mathrel", AtomClass::rel}, {"mathopen", AtomClass::open},
    {"mathclose", AtomClass::close}, {"mathpunct", AtomClass::punct}, {"mathinner", AtomClass::inner},
}};

// The commands KaTeX defines as macros (its macros.js), with their bodies.
constexpr std::array<std::pair<std::string_view, std::string_view>, 27> builtin_macros{{
    {"iff", R"(\;\Longleftrightarrow\;)"},
    {"implies", R"(\;\Longrightarrow\;)"},
    {"impliedby", R"(\;\Longleftarrow\;)"},
    {"bmod", R"(\mathchoice{\mskip1mu}{\mskip1mu}{\mskip5mu}{\mskip5mu}\mathbin{\mathrm{mod}}\mathchoice{\mskip1mu}{\mskip1mu}{\mskip5mu}{\mskip5mu})"},
    {"mod", R"(\mkern18mu\mathrm{mod}\,\,)"},
    {"pmod", R"(\mkern18mu(\mathrm{mod}\mkern6mu#1))"},
    {"pod", R"(\mkern18mu(#1))"},
    {"bra", R"(\mathinner{\langle{#1}|})"},
    {"ket", R"(\mathinner{|{#1}\rangle})"},
    {"braket", R"(\mathinner{\langle{#1}\rangle})"},
    {"Bra", R"(\left\langle#1\right|)"},
    {"Ket", R"(\left|#1\right\rangle)"},
    {"TeX", R"(\textrm{T\kern-.1667em\raisebox{-.5ex}{E}\kern-.125emX})"},
    {"LaTeX", R"(\textrm{L\kern-.36em\raisebox{0.21em}{$\scriptstyle\text{A}$}\kern-.15em\TeX})"},
    {"KaTeX", R"(\textrm{K\kern-.17em\raisebox{0.21em}{$\scriptstyle\text{A}$}\kern-.15em\TeX})"},
    {"varinjlim", R"(\mathop{\underrightarrow{\mathrm{lim}}})"},
    {"varprojlim", R"(\mathop{\underleftarrow{\mathrm{lim}}})"},
    {"varliminf", R"(\mathop{\underline{\mathrm{lim}}})"},
    {"varlimsup", R"(\mathop{\overline{\mathrm{lim}}})"},
    {"operatornamewithlimits", R"(\operatorname*)"},
    {"cfrac", R"({\displaystyle\frac{\strut#1}{#2}\kern-0.12em})"},
    {"strut", R"(\rule[-0.36em]{0em}{1.2em})"},
    {"mathstrut", R"(\vphantom{(})"},
    {"substack", R"(\begin{subarray}{c}#1\end{subarray})"},
    {"arraystretch", R"(1)"},
    {"angln", R"(\angl{n})"},
    {"colon", R"(\nobreak\mskip2mu\mathpunct{}\mathchoice{\mkern-3mu}{\mkern-3mu}{}{}{:}\mskip6mu\relax)"},
}};

// One UTF-8 character from `text` at `at` (advanced); a byte that starts none: U+FFFD.
char32_t next_code(std::string_view text, std::size_t& at) {
    const auto byte = static_cast<unsigned char>(text[at]);
    const std::size_t length = byte < 0x80 ? 1 : (byte >> 5) == 6 ? 2 : (byte >> 4) == 14 ? 3 : (byte >> 3) == 30 ? 4 : 1;
    if (at + length > text.size()) return ++at, U'�';
    char32_t code = length == 1 ? byte : length == 2 ? byte & 0x1f : length == 3 ? byte & 0x0f : byte & 0x07;
    for (std::size_t index = 1; index < length; ++index) code = code << 6 | (static_cast<unsigned char>(text[at + index]) & 0x3f);
    at += length;
    return code;
}

std::u32string decoded(std::string_view text) {
    std::u32string out;
    for (std::size_t at = 0; at < text.size();) out.push_back(next_code(text, at));
    return out;
}

bool letter(char one) { return std::isalpha(static_cast<unsigned char>(one)) != 0; }

// `\not` before a relation: its negated character where Unicode has one.
std::optional<char32_t> negated(char32_t code) {
    constexpr std::array<std::pair<char32_t, char32_t>, 22> pairs{{
        {U'=', U'≠'}, {U'<', U'≮'}, {U'>', U'≯'}, {U'∈', U'∉'}, {U'∋', U'∌'}, {U'≤', U'≰'}, {U'≥', U'≱'}, {U'⊂', U'⊄'},
        {U'⊃', U'⊅'}, {U'⊆', U'⊈'}, {U'⊇', U'⊉'}, {U'∼', U'≁'}, {U'≡', U'≢'}, {U'≈', U'≉'}, {U'≅', U'≇'}, {U'∣', U'∤'},
        {U'∥', U'∦'}, {U'≺', U'⊀'}, {U'≻', U'⊁'}, {U'≃', U'≄'}, {U'⊢', U'⊬'}, {U'⊨', U'⊭'},
    }};
    const auto found = std::ranges::find(pairs, code, &std::pair<char32_t, char32_t>::first);
    return found == pairs.end() ? std::nullopt : std::optional<char32_t>(found->second);
}

// Two fonts in one: bold in italic is bold italic; an emphasis in italic is upright.
Font combined(Font outer, Font inner) {
    if ((outer == Font::bold && inner == Font::italic) || (outer == Font::italic && inner == Font::bold)) return Font::bold_italic;
    return inner;
}

struct Macro {
    std::string body;
    std::size_t parameters = 0;
    std::optional<std::string> first_default;  // \newcommand's optional first argument
};

constexpr std::size_t most_expansions = 1000;  // KaTeX's maxExpand
// Groups and commands one inside another: a level is a call, about 7 KB of stack unoptimised, and the smallest main
// thread is Windows' 1 MB. A count, not the stack left, so that every platform refuses the same formulas.
constexpr std::size_t most_levels = 100;

class Reader {
public:
    explicit Reader(std::string_view text) : source_(text), buffer_(text) {
        text_ = buffer_;
        from_.resize(buffer_.size());
        to_.resize(buffer_.size());
        for (std::size_t at = 0; at < buffer_.size(); ++at) from_[at] = static_cast<std::uint32_t>(at), to_[at] = static_cast<std::uint32_t>(at + 1);
    }

    std::expected<Formula, ParseError> read() {
        out_.source = std::string(source_);
        auto root = lines();
        if (!root) return std::unexpected(root.error());
        if (at_command("right")) return fail(at_, "a \\right without its \\left", "open it: \\left( … \\right)");
        if (at_command("middle")) return fail(at_, "a \\middle outside \\left … \\right", "put it between them: \\left( a \\middle| b \\right)");
        if (at_command("end")) return fail(at_, "an \\end without its \\begin", "open it: \\begin{matrix} … \\end{matrix}");
        if (at_command("cr")) return fail(at_, "\\cr outside a table", "use it in an environment, or \\\\ for a new line");
        if (at_ < text_.size() && text_[at_] == '&') return fail(at_, "`&` outside a table", "use it in an environment: \\begin{aligned} a &= b \\end{aligned}, or write \\&");
        if (at_ < text_.size())
            return fail(at_, std::format("`{}` closes nothing", text_[at_]), "remove it, or open the group it closes with `{`");
        out_.root = tag_ && *tag_ != no_node ? tagged_root(*root) : *root;
        out_.renumber();
        return std::move(out_);
    }

private:
    using Result = std::expected<std::uint32_t, ParseError>;

    // ---- The buffer and its map back to the source.

    // The source bytes [begin, end) of the buffer's [at, …): an expanded byte's are its call's.
    [[nodiscard]] std::uint32_t source_at(std::size_t at) const {
        return at < from_.size() ? from_[at] : static_cast<std::uint32_t>(source_.size());
    }
    [[nodiscard]] std::uint32_t source_before(std::size_t at) const {
        return at == 0 ? 0 : at <= to_.size() ? to_[at - 1] : static_cast<std::uint32_t>(source_.size());
    }
    // The buffer's [begin, end) replaced by `with`, whose bytes come from the source of what they replace.
    void replace(std::size_t begin, std::size_t end, std::string_view with) {
        const std::uint32_t from = source_at(begin), to = std::max(from, source_before(end));
        buffer_.replace(begin, end - begin, with);
        from_.erase(from_.begin() + static_cast<std::ptrdiff_t>(begin), from_.begin() + static_cast<std::ptrdiff_t>(end));
        to_.erase(to_.begin() + static_cast<std::ptrdiff_t>(begin), to_.begin() + static_cast<std::ptrdiff_t>(end));
        from_.insert(from_.begin() + static_cast<std::ptrdiff_t>(begin), with.size(), from);
        to_.insert(to_.begin() + static_cast<std::ptrdiff_t>(begin), with.size(), to);
        text_ = buffer_;
    }

    std::uint32_t make(Kind kind, std::size_t begin) {
        Node node;
        node.kind = kind;
        node.source_begin = source_at(begin);
        node.source_end = std::max(node.source_begin, source_before(at_));
        out_.nodes.push_back(std::move(node));
        return static_cast<std::uint32_t>(out_.nodes.size() - 1);
    }
    std::unexpected<ParseError> fail(std::size_t at, std::string what, std::string way) const {
        return std::unexpected(ParseError{source_at(at), std::move(what), std::move(way)});
    }
    void skip_space() {
        while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == '\t' || text_[at_] == '\n' || text_[at_] == '\r')) ++at_;
    }
    // A command's name after the backslash: letters, or one other character.
    std::string command_name() {
        const std::size_t begin = at_;
        while (at_ < text_.size() && letter(text_[at_])) ++at_;
        if (at_ == begin && at_ < text_.size()) next_code(text_, at_);
        return std::string(text_.substr(begin, at_ - begin));
    }
    // `\name` here as a whole command: \right, not the start of \rightarrow.
    [[nodiscard]] bool at_command(std::string_view name) const {
        if (at_ >= text_.size() || text_[at_] != '\\' || text_.substr(at_ + 1, name.size()) != name) return false;
        const std::size_t after = at_ + 1 + name.size();
        return !letter(name.back()) || after >= text_.size() || !letter(text_[after]);
    }
    bool take_command(std::string_view name) {
        if (!at_command(name)) return false;
        at_ += 1 + name.size();
        return true;
    }
    bool take(char one) {
        skip_space();
        if (at_ >= text_.size() || text_[at_] != one) return false;
        ++at_;
        return true;
    }

    // A length: a signed decimal and its unit (em ex mu pt mm cm in bp pc dd cc nd nc sp px), in ems; in braces
    // or not. TeX's glue (`plus 1fil minus 2pt`) after it is read and left: a formula does not stretch.
    std::expected<float, ParseError> dimension() {
        skip_space();
        if (at_ < text_.size() && text_[at_] == '{') {
            ++at_;
            auto inner = dimension();
            if (!inner) return inner;
            if (!take('}')) return fail(at_, "a length's braces not closed", "close them: {4pt}");
            return inner;
        }
        const std::size_t begin = at_;
        bool negative = false;
        while (at_ < text_.size() && (text_[at_] == '-' || text_[at_] == '+' || text_[at_] == ' ')) negative ^= text_[at_++] == '-';
        const std::size_t digits = at_;
        while (at_ < text_.size() && (std::isdigit(static_cast<unsigned char>(text_[at_])) || text_[at_] == '.')) ++at_;
        float value = 0;
        if (at_ == digits) return fail(begin, "a length without its number", "write one: 4pt, 0.5em, -3mu");
        const std::string number(text_.substr(digits, at_ - digits));
        if (std::from_chars(number.data(), number.data() + number.size(), value).ec != std::errc{})
            return fail(begin, "a length's number not read", "write it as digits and a point: 0.5em");
        skip_space();
        for (const auto& [unit, ems] : units)
            if (text_.substr(at_).starts_with(unit)) {
                at_ += unit.size();
                return (negative ? -value : value) * ems;
            }
        return fail(at_, "a length without its unit", "give it one: em ex mu pt mm cm in bp pc dd cc nd nc sp px");
    }
    // A glue's stretch and shrink after its length (\hskip 1em plus 2em minus 1em): read and dropped.
    void skip_glue() {
        for (const std::string_view word : {"plus", "minus"}) {
            const std::size_t back = at_;
            skip_space();
            if (!text_.substr(at_).starts_with(word)) {
                at_ = back;
                continue;
            }
            at_ += word.size();
            skip_space();
            while (at_ < text_.size() && (std::isdigit(static_cast<unsigned char>(text_[at_])) || text_[at_] == '.' || text_[at_] == '-')) ++at_;
            skip_space();
            while (at_ < text_.size() && letter(text_[at_])) ++at_;  // a unit, or fil fill filll
        }
    }

    // A group's bytes as written, without its braces (nested groups and escaped braces kept whole).
    std::expected<std::string, ParseError> raw_group() {
        skip_space();
        if (at_ >= text_.size() || text_[at_] != '{') return fail(at_, "a group in braces wanted here", "write it in braces: {…}");
        const std::size_t open = at_++;
        int depth = 1;
        const std::size_t begin = at_;
        while (at_ < text_.size()) {
            if (text_[at_] == '\\') {
                at_ += 2;
                continue;
            }
            if (text_[at_] == '{') ++depth;
            if (text_[at_] == '}' && --depth == 0) break;
            ++at_;
        }
        if (at_ >= text_.size()) return fail(open, "a `{` never closed", "close the group with `}`");
        std::string out(text_.substr(begin, at_ - begin));
        ++at_;
        return out;
    }
    // A macro's argument as written: a group without its braces, a command, or one character.
    std::expected<std::string, ParseError> raw_argument() {
        skip_space();
        if (at_ >= text_.size()) return fail(at_, "an argument missing at the end", "give it one: \\foo{x}");
        if (text_[at_] == '{') return raw_group();
        const std::size_t begin = at_;
        if (text_[at_] == '\\') {
            ++at_;
            command_name();
        } else {
            next_code(text_, at_);
        }
        return std::string(text_.substr(begin, at_ - begin));
    }

    // ---- Macros.

    [[nodiscard]] std::optional<Macro> macro(std::string_view name) const {
        for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope)
            if (const auto found = scope->find(name); found != scope->end()) return found->second;
        for (const auto& [known, body] : builtin_macros)
            if (known == name) {
                Macro made{std::string(body)};
                for (std::size_t at = 0; at + 1 < body.size(); ++at)
                    if (body[at] == '#' && std::isdigit(static_cast<unsigned char>(body[at + 1])))
                        made.parameters = std::max<std::size_t>(made.parameters, static_cast<std::size_t>(body[at + 1] - '0'));
                return made;
            }
        return std::nullopt;
    }
    void define(std::string name, Macro made, bool global) {
        (global ? scopes_.front() : scopes_.back())[std::move(name)] = std::move(made);
    }
    // The call of `made` from `begin` (the backslash) to here, with its arguments, replaced by its body.
    std::expected<void, ParseError> expand(std::size_t begin, const Macro& made, std::string_view name) {
        if (++expansions_ > most_expansions)
            return fail(begin, std::format("more than {} expansions: a macro that calls itself (\\{})", most_expansions, name),
                        "define it so it ends: a macro may not expand to itself");
        std::vector<std::string> arguments;
        for (std::size_t index = 0; index < made.parameters; ++index) {
            if (index == 0 && made.first_default) {
                skip_space();
                if (at_ < text_.size() && text_[at_] == '[') {
                    const std::size_t close = text_.find(']', at_);
                    if (close == std::string_view::npos) return fail(at_, "a `[` never closed", "close the optional argument with `]`");
                    arguments.emplace_back(text_.substr(at_ + 1, close - at_ - 1));
                    at_ = close + 1;
                } else {
                    arguments.push_back(*made.first_default);
                }
                continue;
            }
            auto argument = raw_argument();
            if (!argument)
                return fail(begin, std::format("\\{} takes {} argument{}", name, made.parameters, made.parameters == 1 ? "" : "s"),
                            std::format("give them in braces: \\{}{{…}}", name));
            arguments.push_back(std::move(*argument));
        }
        std::string body;
        const auto ends_in_word = [](std::string_view text) {
            std::size_t at = text.size();
            while (at > 0 && letter(text[at - 1])) --at;
            return at > 0 && at < text.size() && text[at - 1] == '\\';
        };
        const auto join = [&](std::string_view next) {
            if (!next.empty() && letter(next.front()) && ends_in_word(body)) body.push_back(' ');
            body += next;
        };
        for (std::size_t at = 0; at < made.body.size(); ++at) {
            const char one = made.body[at];
            if (one == '#' && at + 1 < made.body.size()) {
                const char next = made.body[at + 1];
                if (next == '#') {
                    body.push_back('#');
                    ++at;
                    continue;
                }
                if (std::isdigit(static_cast<unsigned char>(next)) && next > '0' && static_cast<std::size_t>(next - '0') <= arguments.size()) {
                    join(arguments[static_cast<std::size_t>(next - '0') - 1]);
                    ++at;
                    continue;
                }
            }
            body.push_back(one);
        }
        if (at_ < text_.size() && letter(text_[at_]) && ends_in_word(body)) body.push_back(' ');
        replace(begin, at_, body);
        at_ = begin;
        return {};
    }
    // `text` with every macro in it expanded (\edef's body; \noexpand keeps the command after it).
    std::expected<std::string, ParseError> expanded(std::string text) {
        auto saved = std::tuple{std::move(buffer_), std::move(from_), std::move(to_), at_};
        buffer_ = std::move(text);
        from_.assign(buffer_.size(), source_at(std::get<3>(saved)));
        to_.assign(buffer_.size(), source_at(std::get<3>(saved)));
        text_ = buffer_;
        at_ = 0;
        std::expected<void, ParseError> done{};
        while (at_ < text_.size() && done) {
            if (text_[at_] != '\\') {
                ++at_;
                continue;
            }
            const std::size_t begin = at_++;
            const std::string name = command_name();
            if (name == "noexpand") {
                replace(begin, at_, "");
                at_ = begin;
                if (at_ < text_.size() && text_[at_] == '\\') ++at_, command_name();
                continue;
            }
            if (const auto made = macro(name)) done = expand(begin, *made, name);
        }
        std::string out = std::move(buffer_);
        std::tie(buffer_, from_, to_, at_) = std::move(saved);
        text_ = buffer_;
        if (!done) return std::unexpected(done.error());
        return out;
    }

    // \def \gdef \edef \xdef (\global and \long before them), \newcommand \renewcommand \providecommand, \let,
    // \futurelet, \expandafter, \noexpand, \relax: what reads and defines, and leaves no node. False: not one.
    std::expected<bool, ParseError> directive() {
        const std::size_t begin = at_;
        bool global = false;
        while (true) {
            if (take_command("global")) global = true;
            else if (!take_command("long")) break;
            skip_space();
        }
        for (const std::string_view name : {"def", "gdef", "edef", "xdef"}) {
            if (!take_command(name)) continue;
            skip_space();
            if (at_ >= text_.size() || text_[at_] != '\\') return fail(at_, std::format("\\{} wants the name it defines", name), "write \\def\\foo{x^2}");
            ++at_;
            std::string defined = command_name();
            std::size_t parameters = 0;
            while (at_ < text_.size() && text_[at_] != '{') {
                if (text_[at_] == '#' && at_ + 1 < text_.size() && text_[at_ + 1] == static_cast<char>('1' + parameters)) {
                    ++parameters, at_ += 2;
                    continue;
                }
                if (text_[at_] == ' ') {
                    ++at_;
                    continue;
                }
                return fail(at_, "a parameter text other than #1#2…", "give the parameters in order with nothing between them: \\def\\foo#1#2{…}");
            }
            auto body = raw_group();
            if (!body) return std::unexpected(body.error());
            if (name == "edef" || name == "xdef") {
                auto full = expanded(std::move(*body));
                if (!full) return std::unexpected(full.error());
                body = std::move(*full);
            }
            define(std::move(defined), Macro{std::move(*body), parameters}, global || name == "gdef" || name == "xdef");
            return true;
        }
        if (global) return fail(begin, "\\global before something it cannot make global", "put it before \\def: \\global\\def\\foo{…}");
        for (const std::string_view name : {"newcommand", "renewcommand", "providecommand"}) {
            if (!take_command(name)) continue;
            skip_space();
            const bool braced = take('{');
            skip_space();
            if (at_ >= text_.size() || text_[at_] != '\\') return fail(at_, std::format("\\{} wants the name it defines", name), std::format("write \\{}{{\\foo}}{{x^2}}", name));
            ++at_;
            std::string defined = command_name();
            if (braced && !take('}')) return fail(at_, "the name's brace not closed", std::format("write \\{}{{\\foo}}", name));
            Macro made;
            skip_space();
            if (at_ < text_.size() && text_[at_] == '[') {
                const std::size_t close = text_.find(']', at_);
                if (close == std::string_view::npos ||
                    std::from_chars(text_.data() + at_ + 1, text_.data() + close, made.parameters).ec != std::errc{} || made.parameters > 9)
                    return fail(at_, "the number of arguments not read", std::format("write it 0 to 9: \\{}{{\\foo}}[2]{{#1+#2}}", name));
                at_ = close + 1;
                skip_space();
                if (at_ < text_.size() && text_[at_] == '[') {
                    const std::size_t end = text_.find(']', at_);
                    if (end == std::string_view::npos) return fail(at_, "a `[` never closed", "close the default with `]`");
                    made.first_default = std::string(text_.substr(at_ + 1, end - at_ - 1));
                    at_ = end + 1;
                }
            }
            auto body = raw_group();
            if (!body) return std::unexpected(body.error());
            made.body = std::move(*body);
            const bool known = macro(defined) || tables::symbol(defined) || tables::large_operator(defined) || tables::function(defined);
            if (name == "newcommand" && known)
                return fail(begin, std::format("\\{} is defined already", defined), std::format("use \\renewcommand to change it, or another name"));
            if (name == "renewcommand" && !known)
                return fail(begin, std::format("\\{} is not defined yet", defined), "use \\newcommand to define it");
            if (name != "providecommand" || !known) define(std::move(defined), std::move(made), false);
            return true;
        }
        if (take_command("let") || take_command("futurelet")) {
            const bool future = text_.substr(begin + 1).starts_with("futurelet");
            skip_space();
            if (at_ >= text_.size() || text_[at_] != '\\') return fail(at_, "\\let wants the name it defines", "write \\let\\foo=\\alpha");
            ++at_;
            std::string defined = command_name();
            const std::size_t after_name = at_;
            if (future) {  // \futurelet\cs A B: \cs is B, and A B are read on
                auto first = raw_argument();
                if (!first) return std::unexpected(first.error());
            } else {
                skip_space();
                if (at_ < text_.size() && text_[at_] == '=') ++at_;
                if (at_ < text_.size() && text_[at_] == ' ') ++at_;
            }
            const std::size_t token_at = at_;
            auto token = raw_argument();
            if (!token) return std::unexpected(token.error());
            std::optional<Macro> meaning = token->starts_with('\\') ? macro(std::string_view(*token).substr(1)) : std::nullopt;
            define(std::move(defined), meaning.value_or(Macro{std::move(*token)}), false);
            at_ = future ? after_name : at_;
            (void)token_at;
            return true;
        }
        if (take_command("expandafter")) {
            const std::size_t first = at_;
            auto skipped = raw_argument();
            if (!skipped) return std::unexpected(skipped.error());
            skip_space();
            if (at_ < text_.size() && text_[at_] == '\\') {
                const std::size_t call = at_++;
                const std::string name = command_name();
                if (const auto made = macro(name)) {
                    auto done = expand(call, *made, name);
                    if (!done) return std::unexpected(done.error());
                }
            }
            at_ = first;
            return true;
        }
        if (take_command("noexpand") || take_command("relax") || take_command("allowbreak") || take_command("nobreak")) return true;
        return false;
    }

    // ---- Rows.

    // The formula: rows of items, one a line (\\ and \newline at the top: a column of lines, the first on the
    // formula's baseline).
    Result lines() {
        std::vector<std::uint32_t> lines_read;
        while (true) {
            auto line = row(at_, false);
            if (!line) return line;
            lines_read.push_back(*line);
            if (!take_command("\\") && !take_command("newline")) break;
        }
        if (lines_read.size() == 1) return lines_read.front();
        Table table;
        table.align = "c";
        table.gaps.assign(2, 0.0f);
        table.verticals.assign(2, Line::none);
        table.horizontals.assign(lines_read.size() + 1, Line::none);
        table.leading.assign(lines_read.size(), 0.0f);
        table.centred = false;
        const std::uint32_t made = make(Kind::matrix, 0);
        out_.nodes[made].children = std::move(lines_read);
        out_.nodes[made].columns = 1;
        out_.nodes[made].table = std::move(table);
        return made;
    }

    // Items until the end, a closing brace (consumed when `braced`), `&`, `\\`, `\cr`, `\newline`, `\middle`,
    // `\right` or `\end` (or `$` in text). A row's \tag, \nonumber and \notag are taken for the table that numbers
    // it; \over and its kin make the row a fraction of what is before and after them; a declaration (\color{red},
    // \displaystyle, \large) holds to the row's end, the old font switches (\rm, \bf) too.
    Result row(std::size_t begin, bool braced) {
        const Level level(*this);
        if (levels_ > most_levels) return too_deep(begin);
        std::vector<std::uint32_t> items;
        const Font font = font_;
        if (braced) scopes_.emplace_back();
        const auto close = [&] {
            font_ = font;
            if (braced) scopes_.pop_back();
        };
        while (true) {
            skip_space();
            if (at_ >= text_.size()) {
                if (braced) return close(), fail(begin, "a `{` never closed", "close the group with `}`");
                break;
            }
            const char here = text_[at_];
            if (here == '}') {
                if (braced) ++at_;
                break;
            }
            if (here == '&' || (here == '$' && in_text_ > 0)) break;
            if (at_command("\\") || at_command("cr") || at_command("newline") || at_command("right") || at_command("middle") || at_command("end")) break;
            if (take_command("nonumber") || take_command("notag")) {
                tag_ = no_node;
                continue;
            }
            if (at_command("tag")) {
                auto tagged = tag();
                if (!tagged) return close(), tagged;
                continue;
            }
            auto ruled = directive();
            if (!ruled) return close(), std::unexpected(ruled.error());
            if (*ruled) continue;
            if (const auto declared = declaration(); declared) {
                if (!*declared) return close(), std::unexpected(declared->error());
                // What follows, to the row's end, is the declaration's body.
                const std::size_t body_begin = at_;
                std::uint32_t group = **declared;
                auto rest = row(body_begin, false);
                if (!rest) return close(), rest;
                out_.nodes[group].children = {*rest};
                out_.nodes[group].source_end = source_before(at_);
                if (out_.nodes[group].kind == Kind::row) {  // a font switch: no node of its own
                    for (const auto child : out_.nodes[*rest].children) items.push_back(child);
                } else {
                    items.push_back(group);
                }
                continue;
            }
            if (const auto infix = over(begin, items); infix) {
                if (!*infix) return close(), std::unexpected(infix->error());
                items = {**infix};
                continue;
            }
            auto item = scripted();
            if (!item) return close(), item;
            if (*item != no_node) items.push_back(*item);
        }
        close();
        const std::uint32_t made = make(Kind::row, begin);
        out_.nodes[made].children = std::move(items);
        return made;
    }

    // A declaration that holds to the row's end: a style, a size, a colour, an old font switch. Its group node,
    // its body to come; none: not one.
    std::optional<Result> declaration() {
        const std::size_t begin = at_;
        constexpr std::array<std::pair<std::string_view, Style>, 4> styles{
            {{"displaystyle", Style::display}, {"textstyle", Style::text}, {"scriptstyle", Style::script}, {"scriptscriptstyle", Style::script_script}}};
        for (const auto& [name, style] : styles)
            if (take_command(name)) {
                const std::uint32_t made = make(Kind::group, begin);
                out_.nodes[made].style = style;
                return made;
            }
        for (const auto& [name, scale] : sizes)
            if (take_command(name)) {
                const std::uint32_t made = make(Kind::group, begin);
                out_.nodes[made].scale = scale;
                return made;
            }
        if (take_command("Huge")) {
            const std::uint32_t made = make(Kind::group, begin);
            out_.nodes[made].scale = 2.488f;
            return made;
        }
        if (take_command("color")) {
            auto colour = colour_argument();
            if (!colour) return std::unexpected(colour.error());
            const std::uint32_t made = make(Kind::group, begin);
            out_.nodes[made].color = *colour;
            return made;
        }
        for (const auto& [name, font] : font_declarations)
            if (take_command(name)) {
                font_ = font;
                return make(Kind::row, begin);  // a font switch leaves no node: its body's items join the row
            }
        return std::nullopt;
    }

    // \over \atop \choose \brack \brace \above{…}: the row so far over the rest of it. None: not one.
    std::optional<Result> over(std::size_t begin, std::vector<std::uint32_t>& before) {
        struct Infix {
            std::string_view name;
            char32_t         open, close;
            bool             ruled;
        };
        constexpr std::array<Infix, 5> infixes{{{"over", 0, 0, true}, {"atop", 0, 0, false}, {"choose", U'(', U')', false},
                                                {"brack", U'[', U']', false}, {"brace", U'{', U'}', false}}};
        const std::size_t at = at_;
        std::optional<float> thickness;
        const Infix* found = nullptr;
        for (const auto& infix : infixes)
            if (take_command(infix.name)) found = &infix;
        if (!found && take_command("above")) {
            auto length = dimension();
            if (!length) return std::unexpected(length.error());
            thickness = *length;
        } else if (!found) {
            return std::nullopt;
        }
        const std::uint32_t top = make(Kind::row, begin);
        out_.nodes[top].children = std::move(before);
        out_.nodes[top].source_end = source_before(at);
        const bool braced = begin < text_.size() && text_[begin] == '{';
        auto bottom = row(at_, false);
        if (!bottom) return bottom;
        if (braced && at_ < text_.size() && text_[at_] == '}') {
            // The row's closing brace is its caller's: left for it.
        }
        // A side of one item is that item, as \frac's arguments are: {a \over b} is \frac{a}{b}.
        const auto single = [&](std::uint32_t side) { return out_.nodes[side].children.size() == 1 ? out_.nodes[side].children.front() : side; };
        const std::uint32_t made = make(Kind::fraction, begin);
        out_.nodes[made].children = {single(top), single(*bottom)};
        if (found) {
            out_.nodes[made].text = {found->open, found->close};
            if (!found->ruled) out_.nodes[made].thickness = 0.0f;
        } else {
            out_.nodes[made].thickness = thickness;
        }
        return made;
    }

    // An atom and the scripts after it (\limits and \nolimits between an operator and its scripts).
    Result scripted() {
        const std::size_t begin = at_;
        auto base = atom();
        if (!base) return base;
        if (*base == no_node) return base;
        while (true) {
            skip_space();
            const bool limits = take_command("limits");
            if (!limits && !take_command("nolimits")) break;
            Node& node = out_.nodes[*base];
            if (node.kind != Kind::operator_)
                return fail(at_, "\\limits or \\nolimits after something not an operator", "put it after \\sum, \\lim or \\mathop{…}: \\lim\\limits_{x}");
            node.limits = limits;
        }
        std::uint32_t below = no_node, above = no_node;
        std::vector<std::uint32_t> primes;  // x'' is x^{\prime\prime}, x'^2 is x^{\prime 2} (TeX's)
        std::size_t first_prime = 0;
        while (true) {
            skip_space();
            if (at_ >= text_.size() || (text_[at_] != '^' && text_[at_] != '_' && text_[at_] != '\'')) break;
            const char mark = text_[at_];
            const std::size_t at_mark = at_++;
            if (mark == '\'') {
                if (above != no_node) return fail(at_mark, "a prime after a superscript", "write the prime inside the superscript: x^{2\\prime}");
                const std::uint32_t prime = make(Kind::atom, at_mark);
                out_.nodes[prime].text = U"′";
                if (primes.empty()) first_prime = at_mark;
                primes.push_back(prime);
                continue;
            }
            std::uint32_t& slot = mark == '^' ? above : below;
            if (slot != no_node)
                return fail(at_mark, std::format("a second `{}` on one base", mark), "group them: x^{ab}, or give the second its own base: {x^a}^b");
            auto script = argument();
            if (!script) return script;
            slot = *script;
        }
        if (!primes.empty()) {
            // Primes in a row are one character where Unicode has it (″ ‴ ⁗), as unicode-math sets them.
            constexpr std::array<std::u32string_view, 4> marks{U"′", U"″", U"‴", U"⁗"};
            Node& prime = out_.nodes[primes.front()];
            prime.text.clear();
            for (std::size_t left = primes.size(); left > 0; left -= std::min<std::size_t>(left, 4)) prime.text += marks[std::min<std::size_t>(left, 4) - 1];
            prime.source_end = source_before(at_);
            primes.resize(1);
            if (above != no_node) primes.push_back(above);
            above = primes.size() == 1 ? primes.front() : wrap(Kind::row, first_prime, std::move(primes));
        }
        if (below == no_node && above == no_node) return base;
        Node& node_of_base = out_.nodes[*base];
        if (node_of_base.kind == Kind::operator_) {  // an operator's scripts are its own
            node_of_base.children[0] = below, node_of_base.children[1] = above;
            node_of_base.source_end = source_before(at_);
            return base;
        }
        // A brace's label: over \overbrace, under \underbrace (TeX sets them as limits).
        if (node_of_base.kind == Kind::stack && node_of_base.limits) {
            auto& children = node_of_base.children;
            if ((above != no_node && children[1] != no_node) || (below != no_node && children[2] != no_node))
                return fail(at_, "a brace's label given twice", "give one label each side");
            if (above != no_node) children[1] = above;
            if (below != no_node) children[2] = below;
            node_of_base.source_end = source_before(at_);
            return base;
        }
        const std::uint32_t made = make(Kind::scripts, begin);
        out_.nodes[made].children = {*base, below, above};
        return made;
    }

    // One more group or command inside those being read, while it is.
    struct Level {
        explicit Level(Reader& reader) noexcept : reader_(reader) { ++reader_.levels_; }
        Level(const Level&) = delete;
        Level& operator=(const Level&) = delete;
        ~Level() { --reader_.levels_; }
        Reader& reader_;
    };
    std::unexpected<ParseError> too_deep(std::size_t begin) const {
        return fail(begin, std::format("more than {} groups and commands one inside another", most_levels), "define a part of the formula apart, or draw it as formulas side by side");
    }

    // A script's or a command's argument: a group, a command, or one character.
    Result argument() {
        while (true) {
            skip_space();
            if (at_ >= text_.size()) return fail(at_, "an argument missing at the end", "give it one: x^2, x^{n+1}");
            if (text_[at_] == '{') {
                const std::size_t begin = at_++;
                auto group = row(begin, true);
                // A group of one is that one: x^{2} has the tree and the addresses of x^2.
                if (group && out_.nodes[*group].children.size() == 1) return out_.nodes[*group].children.front();
                return group;
            }
            auto one = atom();
            if (!one || *one != no_node) return one;
            // A directive (\relax) is no argument: the next is.
        }
    }
    // An argument in `font`.
    Result argument_in(Font font) {
        const Font outer = std::exchange(font_, font);
        auto made = argument();
        font_ = outer;
        return made;
    }

    std::expected<std::string, ParseError> word_in_braces(std::string_view command) {
        skip_space();
        if (at_ >= text_.size() || text_[at_] != '{') return fail(at_, std::format("\\{} wants its argument in braces", command), std::format("write \\{}{{…}}", command));
        const std::size_t close = text_.find('}', at_);
        if (close == std::string_view::npos) return fail(at_, "a `{` never closed", "close the group with `}`");
        std::string word(text_.substr(at_ + 1, close - at_ - 1));
        at_ = close + 1;
        return word;
    }
    std::expected<std::uint32_t, ParseError> colour_argument() {
        const std::size_t at = at_;
        auto name = word_in_braces("color");
        if (!name) return std::unexpected(name.error());
        std::string trimmed;
        for (const char one : *name)
            if (one != ' ') trimmed.push_back(one);
        const auto value = tables::colour(trimmed);
        if (!value) return fail(at, std::format("`{}` is no colour", *name), "give a CSS colour: red, #0000FF, #f00, or rrggbb");
        return *value;
    }

    // Letters set upright, as one atom (a function's name, a word of text).
    std::uint32_t upright_word(std::u32string word, std::size_t begin, AtomClass atom_class) {
        const std::uint32_t made = make(Kind::atom, begin);
        out_.nodes[made].text = std::move(word);
        out_.nodes[made].upright = true;
        out_.nodes[made].atom = atom_class;
        return made;
    }
    // A word of text and a space between words: set as text is (no script-style forms; the face's word space).
    std::uint32_t text_word(std::u32string word, std::size_t begin) {
        const std::uint32_t made = upright_word(std::move(word), begin, AtomClass::ord);
        out_.nodes[made].in_text = true;
        return made;
    }
    std::uint32_t text_space(std::size_t begin) {
        const std::uint32_t made = make(Kind::space, begin);
        out_.nodes[made].space = 1.0f / 3;  // where the face has no space of its own
        out_.nodes[made].in_text = true;
        return made;
    }

    // An operator: a large one (∑), or a name or body (\lim, \operatorname{…}, \mathop{…}) in its third child.
    std::uint32_t operator_node(std::size_t begin, std::u32string text, bool limits, bool grows, std::uint32_t body = no_node) {
        const std::uint32_t made = make(Kind::operator_, begin);
        out_.nodes[made].text = std::move(text);
        out_.nodes[made].atom = AtomClass::op;
        out_.nodes[made].limits = limits;
        out_.nodes[made].grows = grows;
        out_.nodes[made].upright = true;
        out_.nodes[made].children = {no_node, no_node, body};
        return made;
    }
    std::uint32_t wrap(Kind kind, std::size_t begin, std::vector<std::uint32_t> children) {
        const std::uint32_t made = make(kind, begin);
        out_.nodes[made].children = std::move(children);
        return made;
    }

    // A delimiter after \left, \right, \middle or \big: a character or a command (a dot: none).
    std::expected<char32_t, ParseError> delimiter() {
        skip_space();
        if (at_ >= text_.size()) return fail(at_, "a delimiter missing", "give one: ( [ \\{ | . (none)");
        if (text_[at_] == '\\') {
            const std::size_t begin = at_++;
            const auto name = command_name();
            if (const auto* known = tables::symbol(name); known && known->text.size() == 1) return known->text.front();
            return fail(begin, std::format("\\{} is no delimiter", name), "use ( ) [ ] \\{ \\} | \\| \\langle \\rangle \\lfloor \\rfloor \\lceil \\rceil \\uparrow or .");
        }
        const char32_t code = next_code(text_, at_);
        return code == U'.' ? char32_t{0} : code;
    }

    // ---- Atoms and commands.

    Result atom() {
        // A macro's body in its place, read on here: an expansion is a turn of this loop, not a call inside the last
        // one, so a macro that calls itself ends at the expansions' limit whatever the thread's stack.
        while (true) {
            skip_space();
            if (at_ >= text_.size() || text_[at_] != '\\') break;
            const std::size_t call = at_++;
            const std::string name = command_name();
            const auto made = name.empty() ? std::nullopt : macro(name);
            if (!made) {
                at_ = call;
                break;
            }
            if (auto done = expand(call, *made, name); !done) return std::unexpected(done.error());
        }
        const std::size_t begin = at_;
        if (at_ >= text_.size()) return fail(at_, "something missing at the end", "finish the formula");
        const char here = text_[at_];
        if (here == '{') {
            ++at_;
            return row(begin, true);
        }
        if (here == '^' || here == '_') return fail(at_, std::format("`{}` with no base", here), std::format("give it a base: x{}2, or {{}}{}2", here, here));
        if (here == '}') return fail(at_, "`}` closes nothing", "remove it, or open the group it closes with `{`");
        if (here == '&') return fail(at_, "`&` outside a table", "use it in an environment: \\begin{aligned} a &= b \\end{aligned}, or write \\&");
        if (here == '~') {
            ++at_;
            const std::uint32_t made = make(Kind::space, begin);
            out_.nodes[made].space = 1.0f / 3.0f;
            return made;
        }
        if (here == '\\') {
            ++at_;
            return command(begin);
        }
        const char32_t code = next_code(text_, at_);
        const std::uint32_t made = make(Kind::atom, begin);
        // As TeX's math codes under unicode-math: a hyphen is the minus sign, an asterisk the asterisk operator, a colon
        // the ratio (\mathratio, U+2236: a relation's colon, STIX Two Math's wider than its text one); letters in the font.
        char32_t shown = code == U'-' ? U'−' : code == U'*' ? U'∗' : code == U':' ? U'∶' : code;
        if (font_ == Font::normal) shown = italic(shown);
        else if (font_ != Font::upright) shown = tables::in_font(shown == code ? code : shown, font_);
        out_.nodes[made].text = std::u32string(1, shown);
        out_.nodes[made].atom = class_of(code);
        out_.nodes[made].upright = font_ != Font::normal && font_ != Font::italic;
        return made;
    }

    // A command, the backslash read: each kind of command in a function of its own, tried in turn (none: not one of
    // its). A formula nests by calling them again, so what one kind needs on the stack is not every level's (D-405).
    Result command(std::size_t begin) {
        const Level level(*this);
        if (levels_ > most_levels) return too_deep(begin);
        const std::string name = command_name();
        if (name.empty()) return fail(begin, "a backslash at the end", "remove it, or finish the command");
        using Reads = std::optional<Result> (Reader::*)(std::size_t, const std::string&);
        static constexpr std::array<Reads, 14> kinds{&Reader::ruled, &Reader::symbol, &Reader::worded, &Reader::fraction, &Reader::nested, &Reader::accented, &Reader::crossed,
                                                     &Reader::measured, &Reader::chosen, &Reader::marked, &Reader::stacked, &Reader::enclosed, &Reader::adjusted, &Reader::misplaced};
        for (const Reads kind : kinds)
            if (auto made = (this->*kind)(begin, name)) return std::move(*made);
        return fail(begin, std::format("\\{} is not in the subset", name), "write it with the commands KaTeX supports (mlibs.text.math reads them), or as characters");
    }

    // A macro or a directive.
    std::optional<Result> ruled(std::size_t begin, const std::string& name) {
        // A macro (inside text: math's are atom()'s): its body in its place, read on.
        if (const auto made = macro(name)) {
            auto done = expand(begin, *made, name);
            if (!done) return std::unexpected(done.error());
            return atom();
        }
        // A directive where an atom is read (\relax, \nobreak, a \def from a macro's body): it makes no node.
        {
            const std::size_t after = std::exchange(at_, begin);
            auto ruled = directive();
            if (!ruled) return std::unexpected(ruled.error());
            if (*ruled) return no_node;
            at_ = after;
        }
        return std::nullopt;
    }

    // One that takes nothing: a symbol, an operator, a function's name.
    std::optional<Result> symbol(std::size_t begin, const std::string& name) {
        if (name == "dots") {
            // amsmath's \dots: \cdots before a binary operator or a relation (\dotsb), else \ldots.
            skip_space();
            bool centred = at_ < text_.size() && std::string_view("+-*=<>:").contains(text_[at_]);
            if (at_ < text_.size() && text_[at_] == '\\') {
                const std::size_t back = at_++;
                const std::string next = command_name();
                at_ = back;
                if (const auto* known = tables::symbol(next)) centred = known->atom == AtomClass::bin || known->atom == AtomClass::rel;
                centred = centred || tables::large_operator(next) != nullptr;
            }
            const std::uint32_t made = make(Kind::atom, begin);
            out_.nodes[made].text = centred ? U"⋯" : U"…";
            out_.nodes[made].atom = AtomClass::inner;
            return made;
        }
        if (const auto* known = tables::symbol(name)) {
            const std::uint32_t made = make(Kind::atom, begin);
            out_.nodes[made].text = known->text;
            out_.nodes[made].atom = known->atom;
            if (font_ == Font::bold_italic || font_ == Font::bold)
                for (auto& code : out_.nodes[made].text) code = tables::in_font(code, Font::bold_italic);
            return made;
        }
        if (const auto* op = tables::large_operator(name)) return operator_node(begin, std::u32string(1, op->code), op->limits, op->grows);
        if (const auto* named = tables::function(name)) {
            const auto space = named->word.find(' ');
            if (space == std::string_view::npos) return operator_node(begin, decoded(named->word), named->limits, false);
            // Two words: a row, a thin space between.
            const std::uint32_t first = upright_word(decoded(named->word.substr(0, space)), begin, AtomClass::ord);
            const std::uint32_t gap = make(Kind::space, begin);
            out_.nodes[gap].space = 3.0f / 18;
            const std::uint32_t second = upright_word(decoded(named->word.substr(space + 1)), begin, AtomClass::ord);
            return operator_node(begin, {}, named->limits, false, wrap(Kind::row, begin, {first, gap, second}));
        }
        return std::nullopt;
    }

    // An alphabet's, a class's or a text's: one argument read another way.
    std::optional<Result> worded(std::size_t begin, const std::string& name) {
        if (name == "operatorname") {
            const bool starred = take('*');
            auto body = argument_in(Font::upright);
            if (!body) return body;
            return operator_node(begin, {}, starred, false, *body);
        }
        if (name == "mathop") {
            auto body = argument();
            if (!body) return body;
            return operator_node(begin, {}, true, false, *body);
        }
        for (const auto& [command_name_, atom_class] : class_commands)
            if (name == command_name_) {
                auto body = argument();
                if (!body) return body;
                const std::uint32_t made = wrap(Kind::group, begin, {*body});
                out_.nodes[made].atom = atom_class;
                out_.nodes[made].classed = true;
                return made;
            }
        for (const auto& [command_name_, font] : font_commands)
            if (name == command_name_) return argument_in(font);
        for (const auto& [command_name_, font] : text_commands)
            if (name == command_name_) return text_group(name == "text" ? text_font_ : combined(text_font_, font));
        if (name == "emph") return text_group(text_font_ == Font::italic ? Font::upright : combined(text_font_, Font::italic));
        if (name == "hbox") return text_group(Font::normal);
        if (name == "verb") return verbatim(begin);
        return std::nullopt;
    }

    std::optional<Result> fraction(std::size_t begin, const std::string& name) {
        if (name == "frac" || name == "dfrac" || name == "tfrac" || name == "binom" || name == "dbinom" || name == "tbinom") {
            auto top = argument();
            if (!top) return top;
            auto bottom = argument();
            if (!bottom) return bottom;
            const std::uint32_t made = wrap(Kind::fraction, begin, {*top, *bottom});
            if (name.front() == 'd') out_.nodes[made].style = Style::display;
            if (name.front() == 't') out_.nodes[made].style = Style::text;
            if (name.ends_with("binom")) out_.nodes[made].text = {U'(', U')'}, out_.nodes[made].thickness = 0.0f, out_.nodes[made].grows = true;
            return made;
        }
        if (name == "genfrac") return genfrac(begin);
        return std::nullopt;
    }

    // Those with functions of their own.
    std::optional<Result> nested(std::size_t begin, const std::string& name) {
        if (name == "sqrt") return radical(begin);
        if (name == "left") return fenced(begin);
        if (name == "begin") return environment(begin);
        if (name == "Braket" || name == "set" || name == "Set") return bracketed(begin, name);
        return std::nullopt;
    }

    std::optional<Result> accented(std::size_t begin, const std::string& name) {
        if (const auto* known = tables::accent(name)) {
            auto base = argument();
            if (!base) return base;
            const std::uint32_t made = wrap(Kind::accent, begin, {*base});
            out_.nodes[made].text = std::u32string(1, known->mark);
            out_.nodes[made].grows = known->wide;
            out_.nodes[made].notation = known->below ? 1 : 0;
            // A brace is an operator with limits over or under it (\overbrace{…}^{n}).
            if (known->limits) return operator_node(begin, {}, true, false, made);
            return made;
        }
        return std::nullopt;
    }

    std::optional<Result> crossed(std::size_t begin, const std::string& name) {
        if (name == "not") {
            auto next = argument();
            if (!next) return next;
            Node& negated_node = out_.nodes[*next];
            if (negated_node.kind != Kind::atom || negated_node.text.empty())
                return fail(begin, "\\not before something that is not one symbol", "put it before a relation: \\not=, \\not\\in");
            const auto single = negated_node.text.size() == 1 ? negated(negated_node.text.front()) : std::nullopt;
            if (single) negated_node.text = std::u32string(1, *single);
            else negated_node.text.push_back(U'̸');
            negated_node.atom = AtomClass::rel;
            negated_node.source_begin = source_at(begin);
            return next;
        }
        return std::nullopt;
    }

    // Delimiters and characters by number, spaces and rules by their lengths.
    std::optional<Result> measured(std::size_t begin, const std::string& name) {
        for (const auto& big : bigs)
            if (big.name == name) {
                auto code = delimiter();
                if (!code) return std::unexpected(code.error());
                const std::uint32_t made = make(Kind::atom, begin);
                out_.nodes[made].text = std::u32string(1, *code);
                out_.nodes[made].atom = big.atom;
                out_.nodes[made].height = big.height;
                out_.nodes[made].grows = true;
                return made;
            }
        if (name == "char") {
            skip_space();
            int base_of = 10;
            if (at_ < text_.size() && (text_[at_] == '"' || text_[at_] == '\'')) base_of = text_[at_++] == '"' ? 16 : 8;
            const std::size_t digits = at_;
            while (at_ < text_.size() && std::isxdigit(static_cast<unsigned char>(text_[at_]))) ++at_;
            std::uint32_t code = 0;
            if (at_ == digits || std::from_chars(text_.data() + digits, text_.data() + at_, code, base_of).ec != std::errc{} || code > 0x10FFFF)
                return fail(digits, "\\char wants a character's number", "write it decimal, \"hex or 'octal: \\char\"263A");
            const std::uint32_t made = make(Kind::atom, begin);
            out_.nodes[made].text = std::u32string(1, static_cast<char32_t>(code));
            out_.nodes[made].atom = class_of(static_cast<char32_t>(code));
            return made;
        }
        for (const auto& [space_name, width] : named_spaces)
            if (space_name == name) {
                const std::uint32_t made = make(Kind::space, begin);
                out_.nodes[made].space = width;
                return made;
            }
        if (name == "kern" || name == "mkern" || name == "hskip" || name == "mskip" || name == "hspace") {
            if (name == "hspace") take('*');
            auto length = dimension();
            if (!length) return std::unexpected(length.error());
            if (name.ends_with("skip")) skip_glue();
            const std::uint32_t made = make(Kind::space, begin);
            out_.nodes[made].space = *length;
            return made;
        }
        if (name == "rule") {
            float raise = 0;
            skip_space();
            if (at_ < text_.size() && text_[at_] == '[') {
                ++at_;
                auto length = dimension();
                if (!length) return std::unexpected(length.error());
                if (!take(']')) return fail(at_, "\\rule's raise not closed", "write \\rule[2pt]{1em}{1em}");
                raise = *length;
            }
            auto width = dimension();
            if (!width) return std::unexpected(width.error());
            auto height = dimension();
            if (!height) return std::unexpected(height.error());
            const std::uint32_t made = make(Kind::rule, begin);
            out_.nodes[made].space = *width;
            out_.nodes[made].height = *height;
            out_.nodes[made].raise = raise;
            return made;
        }
        return std::nullopt;
    }

    std::optional<Result> chosen(std::size_t begin, const std::string& name) {
        if (name == "mathchoice") {
            std::vector<std::uint32_t> bodies;
            for (int index = 0; index < 4; ++index) {
                auto body = argument();
                if (!body) return body;
                bodies.push_back(*body);
            }
            return wrap(Kind::choice, begin, std::move(bodies));
        }
        return std::nullopt;
    }

    // A colour, a link, a class or an attribute on what it holds.
    std::optional<Result> marked(std::size_t begin, const std::string& name) {
        if (name == "textcolor") {
            auto colour = colour_argument();
            if (!colour) return std::unexpected(colour.error());
            auto body = argument();
            if (!body) return body;
            const std::uint32_t made = wrap(Kind::group, begin, {*body});
            out_.nodes[made].color = *colour;
            return made;
        }
        if (name == "href" || name == "url") {
            auto target = word_in_braces(name);
            if (!target) return std::unexpected(target.error());
            Result body = name == "href" ? argument() : Result(text_run(*target, Font::monospace, begin));
            if (!body) return body;
            const std::uint32_t made = wrap(Kind::group, begin, {*body});
            out_.nodes[made].link = std::move(*target);
            return made;
        }
        if (name == "htmlClass" || name == "htmlId" || name == "htmlStyle" || name == "htmlData") {
            auto value = word_in_braces(name);
            if (!value) return std::unexpected(value.error());
            auto body = argument();
            if (!body) return body;
            const std::uint32_t made = wrap(Kind::group, begin, {*body});
            if (name == "htmlData") {
                for (std::size_t from = 0; from < value->size();) {
                    std::size_t comma = value->find(',', from);
                    if (comma == std::string::npos) comma = value->size();
                    const std::string pair = value->substr(from, comma - from);
                    const auto equals = pair.find('=');
                    const auto trim = [](std::string text) {
                        while (!text.empty() && text.front() == ' ') text.erase(text.begin());
                        while (!text.empty() && text.back() == ' ') text.pop_back();
                        return text;
                    };
                    if (equals != std::string::npos) out_.nodes[made].attributes.emplace_back("data-" + trim(pair.substr(0, equals)), trim(pair.substr(equals + 1)));
                    from = comma + 1;
                }
            } else {
                out_.nodes[made].attributes.emplace_back(name == "htmlClass" ? "class" : name == "htmlId" ? "id" : "style", std::move(*value));
            }
            return made;
        }
        return std::nullopt;
    }

    // One that belongs to another, met alone.
    std::optional<Result> misplaced(std::size_t begin, const std::string& name) {
        if (name == "right") return fail(begin, "a \\right without its \\left", "open it: \\left( … \\right)");
        if (name == "middle") return fail(begin, "a \\middle outside \\left … \\right", "put it between them: \\left( a \\middle| b \\right)");
        if (name == "end") return fail(begin, "an \\end without its \\begin", "open it: \\begin{matrix} … \\end{matrix}");
        if (name == "nonumber" || name == "notag" || name == "tag")
            return fail(begin, std::format("\\{} where it numbers nothing", name), "put it in a row of the formula or of a numbered environment");
        return std::nullopt;
    }

    // ---- Text.

    // A run of text: words of upright letters in `font`, its spaces, as one row.
    std::uint32_t text_run(std::string_view text, Font font, std::size_t begin) {
        std::vector<std::uint32_t> items;
        std::u32string word;
        const auto flush = [&] {
            if (!word.empty()) items.push_back(text_word(std::exchange(word, {}), begin));
        };
        for (std::size_t at = 0; at < text.size();) {
            const char32_t code = next_code(text, at);
            if (code == U' ') {
                flush();
                items.push_back(text_space(begin));
                continue;
            }
            word.push_back(font == Font::normal ? code : tables::in_font(code, font));
        }
        flush();
        return wrap(Kind::row, begin, std::move(items));
    }

    // \text{…} and its kin: words upright in `font`, spaces kept, `$…$` math inside, nested groups and text
    // commands (\textbf{…}, \& \% \{ \}, accents \'{e}), as one row.
    Result text_group(Font font) {
        skip_space();
        const std::size_t begin = at_;
        if (at_ >= text_.size() || text_[at_] != '{') {
            // One character or command as the argument (\text a): read as if braced.
            if (at_ >= text_.size()) return fail(at_, "text missing at the end", "give it in braces: \\text{…}");
        }
        const bool braced = at_ < text_.size() && text_[at_] == '{';
        if (braced) ++at_;
        const Font outer = std::exchange(text_font_, font);
        std::vector<std::uint32_t> items;
        std::u32string word;
        std::size_t word_begin = at_;
        const auto flush = [&] {
            if (!word.empty()) items.push_back(text_word(std::exchange(word, {}), word_begin));
        };
        const auto letter_of = [&](char32_t code) { return text_font_ == Font::normal ? code : tables::in_font(code, text_font_); };
        bool done = false;
        while (!done) {
            if (at_ >= text_.size()) {
                text_font_ = outer;
                if (braced) return fail(begin, "a `{` never closed", "close the text with `}`");
                break;
            }
            if (word.empty()) word_begin = at_;
            const char here = text_[at_];
            if (here == '}') {
                if (braced) ++at_;
                break;
            }
            if (here == ' ' || here == '\t' || here == '\n' || here == '~') {
                flush();
                while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == '\t' || text_[at_] == '\n' || text_[at_] == '~')) ++at_;
                items.push_back(text_space(word_begin));
            } else if (here == '$') {
                flush();
                const std::size_t math_begin = at_++;
                ++in_text_;
                const Font math_font = std::exchange(font_, Font::normal);
                auto math = row(math_begin, false);
                font_ = math_font;
                --in_text_;
                if (!math) return text_font_ = outer, math;
                if (at_ >= text_.size() || text_[at_] != '$') return text_font_ = outer, fail(math_begin, "a `$` never closed", "close the math with `$`");
                ++at_;
                items.push_back(*math);
            } else if (here == '{') {
                flush();
                auto group = text_group(text_font_);
                if (!group) return text_font_ = outer, group;
                items.push_back(*group);
            } else if (here == '\\') {
                const std::size_t command_begin = at_++;
                const std::string name = command_name();
                if (name.size() == 1 && std::string_view("&%$#_{}").contains(name.front())) {
                    word.push_back(static_cast<char32_t>(name.front()));
                } else if (const auto symbol = std::ranges::find(text_symbols, std::string_view(name), &std::pair<std::string_view, std::u32string_view>::first);
                           symbol != text_symbols.end()) {
                    for (const char32_t code : symbol->second) word.push_back(code);
                    if (letter(name.back())) skip_space();  // a control word's space is its end, not a space
                } else if (const auto mark = tables::text_accent(name)) {
                    skip_space();
                    const bool grouped = take('{');
                    if (at_ >= text_.size()) return text_font_ = outer, fail(at_, "an accent with nothing under it", std::format("write \\{}{{e}}", name));
                    word.push_back(letter_of(next_code(text_, at_)));
                    word.push_back(*mark);
                    if (grouped && !take('}')) return text_font_ = outer, fail(at_, "an accent's letter not closed", std::format("write \\{}{{e}}", name));
                } else if (const auto space = std::ranges::find(named_spaces, std::string_view(name), &std::pair<std::string_view, float>::first);
                           space != named_spaces.end()) {
                    flush();
                    const std::uint32_t gap = make(Kind::space, command_begin);
                    out_.nodes[gap].space = space->second;
                    items.push_back(gap);
                } else {
                    // Another command: a text command (\textbf{…}), a macro, a symbol, or what math mode reads.
                    flush();
                    at_ = command_begin;
                    const std::size_t inner = at_++;
                    auto made = command(inner);
                    if (!made) return text_font_ = outer, made;
                    if (*made != no_node) items.push_back(*made);
                }
            } else if (text_.substr(at_).starts_with("---")) {  // TeX's ligatures in text
                word.push_back(U'—'), at_ += 3;
            } else if (text_.substr(at_).starts_with("--")) {
                word.push_back(U'–'), at_ += 2;
            } else if (text_.substr(at_).starts_with("``") || text_.substr(at_).starts_with("''")) {
                word.push_back(here == '`' ? U'“' : U'”'), at_ += 2;
            } else if (here == '`' || here == '\'') {
                word.push_back(here == '`' ? U'‘' : U'’'), ++at_;
            } else {
                word.push_back(letter_of(next_code(text_, at_)));
            }
            if (!braced && items.size() + (word.empty() ? 0 : 1) >= 1 && here != '{') done = !braced;
        }
        flush();
        text_font_ = outer;
        if (items.size() == 1) return items.front();
        return wrap(Kind::row, begin, std::move(items));
    }

    // \verb!…!: the bytes between two of the same character, in monospace (\verb* shows its spaces as ␣).
    Result verbatim(std::size_t begin) {
        const bool visible = at_ < text_.size() && text_[at_] == '*';
        if (visible) ++at_;
        if (at_ >= text_.size()) return fail(at_, "\\verb without its delimiter", "write \\verb!…! with any character around it");
        const char delimiter_byte = text_[at_++];
        const std::size_t end = text_.find(delimiter_byte, at_);
        if (end == std::string_view::npos) return fail(begin, "\\verb never closed", std::format("close it with `{}`", delimiter_byte));
        std::u32string letters;
        for (std::size_t at = at_; at < end;) {
            const char32_t code = next_code(text_, at);
            letters.push_back(code == U' ' && visible ? U'␣' : tables::in_font(code, Font::monospace));
        }
        at_ = end + 1;
        return text_word(std::move(letters), begin);
    }

    // ---- Fractions, radicals, fences.

    Result genfrac(std::size_t begin) {
        const auto delimiter_of = [&](std::string_view written) -> std::expected<char32_t, ParseError> {
            std::string trimmed;
            for (const char one : written)
                if (one != ' ') trimmed.push_back(one);
            if (trimmed.empty() || trimmed == ".") return char32_t{0};
            if (trimmed.starts_with('\\')) {
                if (const auto* known = tables::symbol(std::string_view(trimmed).substr(1)); known && known->text.size() == 1) return known->text.front();
                return fail(begin, std::format("`{}` is no delimiter", trimmed), "use ( ) [ ] \\{ \\} | or nothing");
            }
            return decoded(trimmed).front();
        };
        auto open_text = raw_argument();
        if (!open_text) return std::unexpected(open_text.error());
        auto close_text = raw_argument();
        if (!close_text) return std::unexpected(close_text.error());
        auto open = delimiter_of(*open_text);
        if (!open) return std::unexpected(open.error());
        auto close = delimiter_of(*close_text);
        if (!close) return std::unexpected(close.error());
        auto thickness_text = raw_argument();
        if (!thickness_text) return std::unexpected(thickness_text.error());
        auto style_text = raw_argument();
        if (!style_text) return std::unexpected(style_text.error());
        std::optional<float> thickness;
        if (std::ranges::any_of(*thickness_text, [](char one) { return one != ' '; })) {
            const std::string kept = *thickness_text;
            const auto saved = std::tuple{buffer_, from_, to_, at_};
            buffer_ = kept, text_ = buffer_, at_ = 0;
            from_.assign(buffer_.size(), source_at(std::get<3>(saved))), to_ = from_;
            auto length = dimension();
            std::tie(buffer_, from_, to_, at_) = saved;
            text_ = buffer_;
            if (!length) return fail(begin, "\\genfrac's thickness not read", "give a length or nothing: \\genfrac(){0pt}{}{a}{b}");
            thickness = *length;
        }
        std::optional<Style> style;
        if (const auto digit = std::ranges::find_if(*style_text, [](char one) { return one != ' '; }); digit != style_text->end()) {
            if (*digit < '0' || *digit > '3') return fail(begin, "\\genfrac's style is 0 to 3", "0 display, 1 text, 2 script, 3 scriptscript, or nothing");
            style = static_cast<Style>(*digit - '0');
        }
        auto top = argument();
        if (!top) return top;
        auto bottom = argument();
        if (!bottom) return bottom;
        const std::uint32_t made = wrap(Kind::fraction, begin, {*top, *bottom});
        out_.nodes[made].text = {*open, *close};
        out_.nodes[made].thickness = thickness;
        out_.nodes[made].style = style;
        out_.nodes[made].grows = true;  // amsmath's sizes for its delimiters (\genfrac), not the primitive's (\choose)
        return made;
    }

    Result radical(std::size_t begin) {
        skip_space();
        std::uint32_t index = no_node;
        if (at_ < text_.size() && text_[at_] == '[') {
            const std::size_t open = at_++;
            std::vector<std::uint32_t> items;
            while (true) {
                skip_space();
                if (at_ >= text_.size()) return fail(open, "a `[` never closed", "close the index with `]`: \\sqrt[3]{x}");
                if (text_[at_] == ']') {
                    ++at_;
                    break;
                }
                auto item = scripted();
                if (!item) return item;
                if (*item != no_node) items.push_back(*item);
            }
            if (items.size() == 1) index = items.front();
            else index = wrap(Kind::row, open, std::move(items));
        }
        auto body = argument();
        if (!body) return body;
        return wrap(Kind::radical, begin, {*body, index});
    }

    // \left( … \middle| … \right): the bodies between the delimiters, one fence.
    Result fenced(std::size_t begin) {
        auto open = delimiter();
        if (!open) return std::unexpected(open.error());
        std::u32string delimiters{*open};
        std::vector<std::uint32_t> bodies;
        while (true) {
            auto body = row(at_, false);
            if (!body) return body;
            bodies.push_back(*body);
            if (take_command("middle")) {
                auto middle = delimiter();
                if (!middle) return std::unexpected(middle.error());
                delimiters.push_back(*middle);
                continue;
            }
            if (!take_command("right")) return fail(begin, "a \\left without its \\right", "close it: \\left( … \\right), or \\right. for none");
            break;
        }
        auto close = delimiter();
        if (!close) return std::unexpected(close.error());
        delimiters.push_back(*close);
        const std::uint32_t made = wrap(Kind::fenced, begin, std::move(bodies));
        out_.nodes[made].text = std::move(delimiters);
        out_.nodes[made].atom = AtomClass::inner;
        return made;
    }

    // \Braket{a|b|c}, \set{x|x>0}, \Set{x|x>0}: the bars inside made \middle bars (\set's first a \mid), read as
    // the macro KaTeX writes.
    Result bracketed(std::size_t begin, std::string_view name) {
        auto inside = raw_group();
        if (!inside) return std::unexpected(inside.error());
        const bool every = name == "Braket";
        const std::string_view single = name == "Braket" ? R"(\,\middle\vert\,)" : name == "Set" ? R"(\;\middle\vert\;)" : R"(\mid )";
        const std::string_view twice = name == "Braket" ? R"(\,\middle\Vert\,)" : name == "Set" ? R"(\;\middle\Vert\;)" : R"(\parallel )";
        std::string body;
        int depth = 0;
        bool replaced = false;
        for (std::size_t at = 0; at < inside->size(); ++at) {
            const char one = (*inside)[at];
            if (one == '\\' && at + 1 < inside->size()) {
                const bool bar = (*inside)[at + 1] == '|';
                if (bar && depth == 0 && (every || !replaced)) body += twice, replaced = true;
                else body += inside->substr(at, 2);
                ++at;
                continue;
            }
            depth += one == '{' ? 1 : one == '}' ? -1 : 0;
            if (one == '|' && depth == 0 && (every || !replaced)) {
                const bool doubled = at + 1 < inside->size() && (*inside)[at + 1] == '|';
                body += doubled ? twice : single;
                at += doubled ? 1 : 0;
                replaced = true;
                continue;
            }
            body.push_back(one);
        }
        const std::string_view open = name == "Braket" ? R"(\left\langle)" : name == "Set" ? R"(\left\{\:)" : R"(\{\,)";
        const std::string_view close = name == "Braket" ? R"(\right\rangle)" : name == "Set" ? R"(\:\right\})" : R"(\,\})";
        replace(begin, at_, std::format("{{{} {} {}}}", open, body, close));
        at_ = begin;
        if (++expansions_ > most_expansions) return fail(begin, "too many expansions", "simplify the formula");
        return atom();
    }

    // ---- Stacks, enclosures, adjustments.

    // \overbrace \underbrace and their kin, \overset \underset \stackrel, the arrows over and under, \underline,
    // the extensible arrows (\xrightarrow[under]{over}). None: not one.
    std::optional<Result> stacked(std::size_t begin, const std::string& name) {
        struct Mark {
            std::string_view name;
            char32_t         over, under;
            bool             limits;
        };
        // U+0305 and U+0332 are drawn as rules; U+20E9 and U+032A as a segment with its ends.
        constexpr std::array<Mark, 8> marks{{
            {"overgroup", U'⏠', 0, false}, {"undergroup", 0, U'⏡', false}, {"Overrightarrow", U'⇒', 0, false},
            {"overlinesegment", U'⃩', 0, false}, {"underlinesegment", 0, U'̪', false},
            {"overline", U'̅', 0, false}, {"underline", 0, U'̲', false}, {"underbar", 0, U'̲', false},
        }};
        for (const auto& mark : marks)
            if (mark.name == name) {
                auto body = argument();
                if (!body) return body;
                const std::uint32_t made = wrap(Kind::stack, begin, {*body, no_node, no_node});
                out_.nodes[made].text = {0, mark.over, mark.under};
                out_.nodes[made].limits = mark.limits;
                out_.nodes[made].atom = mark.limits ? AtomClass::op : AtomClass::ord;
                return made;
            }
        if (name == "overset" || name == "underset" || name == "stackrel") {
            auto label = argument();
            if (!label) return label;
            auto body = argument();
            if (!body) return body;
            const bool over_it = name != "underset";
            const std::uint32_t made = wrap(Kind::stack, begin, {*body, over_it ? *label : no_node, over_it ? no_node : *label});
            out_.nodes[made].text = {0, 0, 0};
            const Node& base = out_.nodes[*body];
            out_.nodes[made].atom = name == "stackrel" ? AtomClass::rel : base.kind == Kind::atom || base.kind == Kind::operator_ ? base.atom : AtomClass::ord;
            return made;
        }
        constexpr std::array<std::pair<std::string_view, char32_t>, 19> arrows{{
            {"xrightarrow", U'→'}, {"xleftarrow", U'←'}, {"xleftrightarrow", U'↔'}, {"xRightarrow", U'⇒'}, {"xLeftarrow", U'⇐'},
            {"xLeftrightarrow", U'⇔'}, {"xhookrightarrow", U'↪'}, {"xhookleftarrow", U'↩'}, {"xmapsto", U'↦'},
            {"xrightharpoonup", U'⇀'}, {"xrightharpoondown", U'⇁'}, {"xleftharpoonup", U'↼'}, {"xleftharpoondown", U'↽'},
            {"xrightleftharpoons", U'⇌'}, {"xleftrightharpoons", U'⇋'}, {"xlongequal", U'='}, {"xtwoheadrightarrow", U'↠'},
            {"xtwoheadleftarrow", U'↞'}, {"xtofrom", U'⇄'},
        }};
        for (const auto& [arrow_name, arrow] : arrows)
            if (arrow_name == name) {
                std::uint32_t under = no_node;
                skip_space();
                if (at_ < text_.size() && text_[at_] == '[') {
                    const std::size_t open = at_++;
                    std::vector<std::uint32_t> items;
                    while (true) {
                        skip_space();
                        if (at_ >= text_.size()) return fail(open, "a `[` never closed", "close the label under it with `]`");
                        if (text_[at_] == ']') {
                            ++at_;
                            break;
                        }
                        auto item = scripted();
                        if (!item) return item;
                        if (*item != no_node) items.push_back(*item);
                    }
                    under = items.size() == 1 ? items.front() : wrap(Kind::row, open, std::move(items));
                }
                auto over_label = argument();
                if (!over_label) return over_label;
                const std::uint32_t made = wrap(Kind::stack, begin, {no_node, *over_label, under});
                out_.nodes[made].text = {arrow, 0, 0};
                out_.nodes[made].atom = AtomClass::rel;
                return made;
            }
        return std::nullopt;
    }

    // \boxed \fbox \colorbox \fcolorbox \cancel \bcancel \xcancel \sout \angl \phase. None: not one.
    std::optional<Result> enclosed(std::size_t begin, const std::string& name) {
        std::uint8_t notation = 0;
        float padding = 0;
        std::uint32_t background = 0, border = 0;
        bool text = false;
        if (name == "boxed") notation = frame, padding = 0.3f;
        else if (name == "fbox") notation = frame, padding = 0.3f, text = true;
        else if (name == "colorbox" || name == "fcolorbox") {
            if (name == "fcolorbox") {
                auto line_colour = colour_argument();
                if (!line_colour) return std::unexpected(line_colour.error());
                border = *line_colour;
                notation = frame;
            }
            auto fill = colour_argument();
            if (!fill) return std::unexpected(fill.error());
            background = *fill;
            notation |= Notation::background;
            padding = 0.3f, text = true;
        } else if (name == "cancel") notation = up_diagonal;
        else if (name == "bcancel") notation = down_diagonal;
        else if (name == "xcancel") notation = up_diagonal | down_diagonal;
        else if (name == "sout") notation = strike;
        else if (name == "angl") notation = top_line | right_line, padding = 0.1f;
        else if (name == "phase") notation = phasor, padding = 0.1f;
        else return std::nullopt;
        auto body = text ? text_group(text_font_) : argument();
        if (!body) return body;
        const std::uint32_t made = wrap(Kind::enclose, begin, {*body});
        out_.nodes[made].notation = notation;
        out_.nodes[made].space = padding;
        out_.nodes[made].color = background;
        out_.nodes[made].border = border;
        out_.nodes[made].thickness = 0.04f;
        return made;
    }

    // \phantom \hphantom \vphantom \smash \llap \rlap \clap (and \math… forms) \raisebox \vcenter \reflectbox
    // \mathreflectbox. None: not one.
    std::optional<Result> adjusted(std::size_t begin, const std::string& name) {
        std::uint8_t how = 0;
        float raise = 0;
        bool text = false;
        if (name == "phantom") how = hidden;
        else if (name == "hphantom") how = hidden | no_height | no_depth;
        else if (name == "vphantom") how = hidden | no_width;
        else if (name == "smash") {
            how = no_height | no_depth;
            skip_space();
            if (at_ < text_.size() && text_[at_] == '[') {
                const std::size_t close = text_.find(']', at_);
                const std::string_view which = close == std::string_view::npos ? std::string_view{} : text_.substr(at_ + 1, close - at_ - 1);
                if (which != "t" && which != "b" && which != "tb" && which != "bt") return fail(at_, "\\smash's option is t or b", "write \\smash[t]{…} or \\smash[b]{…}");
                how = (which.contains('t') ? no_height : 0) | (which.contains('b') ? no_depth : 0);
                at_ = close + 1;
            }
        } else if (name == "llap" || name == "mathllap") how = no_width | lap_left;
        else if (name == "rlap" || name == "mathrlap") how = no_width;
        else if (name == "clap" || name == "mathclap") how = no_width | lap_centre;
        else if (name == "vcenter") how = centred;
        else if (name == "reflectbox") how = mirrored, text = true;
        else if (name == "mathreflectbox") how = mirrored;
        else if (name == "raisebox") {
            auto length = dimension();
            if (!length) return std::unexpected(length.error());
            raise = *length;
            text = true;
        } else return std::nullopt;
        auto body = text ? text_group(text_font_) : argument();
        if (!body) return body;
        const std::uint32_t made = wrap(Kind::adjust, begin, {*body});
        out_.nodes[made].notation = how;
        out_.nodes[made].raise = raise;
        return made;
    }

    // `\tag{…}` (in parentheses) or `\tag*{…}` (as written): the tag of the row it is in.
    Result tag() {
        const std::size_t begin = at_;
        take_command("tag");
        const bool bare = at_ < text_.size() && text_[at_] == '*';
        if (bare) ++at_;
        skip_space();
        if (at_ >= text_.size() || text_[at_] != '{') return fail(at_, "\\tag wants its text in braces", "write \\tag{1a}, or \\tag*{1a} without parentheses");
        auto read_word = word_in_braces("tag");
        if (!read_word) return std::unexpected(read_word.error());
        const std::string word = std::move(*read_word);
        if (tag_ && *tag_ != no_node) return fail(begin, "a second \\tag on one row", "give the row one tag");
        std::u32string letters = bare ? U"" : U"(";
        for (std::size_t at = 0; at < word.size();) letters.push_back(next_code(word, at));
        if (!bare) letters.push_back(U')');
        tag_ = upright_word(std::move(letters), begin, AtomClass::ord);
        return *tag_;
    }

    // The tag a numbered row takes: the one given, none (\nonumber), or the next number.
    std::uint32_t row_tag() {
        const auto given = std::exchange(tag_, std::nullopt);
        if (given) return *given;
        const std::string number = std::format("({})", ++equations_);
        return upright_word(std::u32string(number.begin(), number.end()), at_, AtomClass::ord);
    }

    // An array's columns (`{c|l:r}`): each column's alignment and the rules between them.
    std::expected<std::pair<std::string, std::vector<Line>>, ParseError> column_spec(std::string_view environment) {
        skip_space();
        if (at_ >= text_.size() || text_[at_] != '{')
            return fail(at_, std::format("{} wants its columns", environment), std::format("give them: \\begin{{{}}}{{cc}}, l c r and | : between", environment));
        const std::size_t open = at_;
        auto read_spec = word_in_braces(environment);
        if (!read_spec) return std::unexpected(read_spec.error());
        const std::string spec = std::move(*read_spec);
        std::string align;
        std::vector<Line> rules(1, Line::none);
        for (const char one : spec) {
            if (one == ' ') continue;
            if (one == 'l' || one == 'c' || one == 'r') {
                align.push_back(one);
                rules.push_back(Line::none);
            } else if (one == '|' || one == ':') {
                Line& rule = rules.back();
                rule = rule == Line::none ? (one == '|' ? Line::solid : Line::dashed) : Line::double_;
            } else {
                return fail(open, std::format("`{}` is no column of an array", one), "use l c r for columns, | and : for rules between them");
            }
        }
        if (align.empty()) return fail(open, "an array of no columns", "give it one at least: {c}");
        return std::pair{std::move(align), std::move(rules)};
    }

    // A CD's rows as a table's: an object row `A @>a>b> B` is `A & \xrightarrow[b]{a} & B`; an arrow row
    // `@VaVbV @AAA` has its vertical arrows (\Big, labels lapped left and right) in the objects' columns.
    std::expected<std::string, ParseError> cd_rows(std::string_view body, std::size_t begin) {
        std::string out;
        std::size_t at = 0;
        const auto until = [&](char stop) -> std::optional<std::string> {
            int depth = 0;
            const std::size_t from = at;
            for (; at < body.size(); ++at) {
                depth += body[at] == '{' ? 1 : body[at] == '}' ? -1 : 0;
                if (body[at] == stop && depth == 0) {
                    std::string label(body.substr(from, at - from));
                    ++at;
                    return label;
                }
            }
            return std::nullopt;
        };
        bool arrow_row = false, first_in_row = true;
        std::string row_text;
        const auto end_row = [&] {
            out += row_text;
            row_text.clear();
            arrow_row = false, first_in_row = true;
        };
        while (at < body.size()) {
            if (body.substr(at).starts_with("\\\\")) {
                end_row();
                out += "\\\\";
                at += 2;
                continue;
            }
            if (body[at] != '@' || at + 1 >= body.size()) {
                row_text.push_back(body[at++]);
                continue;
            }
            const char kind = body[at + 1];
            at += 2;
            const auto broken = [&] { return fail(begin, std::format("a CD arrow `@{}` not closed", kind), "write @>above>below>, @<<<, @VleftVrightV, @AAA, @=, @| or @."); };
            if (kind == '>' || kind == '<') {
                auto above = until(kind), below = above ? until(kind) : std::nullopt;
                if (!below) return broken();
                row_text += std::format("&\\x{}arrow{}{{{}}}&", kind == '>' ? "right" : "left", below->empty() ? "" : "[" + *below + "]", *above);
            } else if (kind == '=') {
                row_text += "&\\xlongequal{}&";
            } else if (kind == '.') {
                if (!arrow_row) row_text += "&&";
                else row_text += first_in_row ? "" : "&&";
                first_in_row = false;
            } else if (kind == 'V' || kind == 'A' || kind == '|') {
                std::string left, right;
                if (kind != '|') {
                    auto one = until(kind), other = one ? until(kind) : std::nullopt;
                    if (!other) return broken();
                    left = *one, right = *other;
                }
                const std::string_view arrow = kind == 'V' ? "\\downarrow" : kind == 'A' ? "\\uparrow" : "\\Vert";
                if (!first_in_row) row_text += "&&";
                row_text += std::format("{}\\Big{}{}", left.empty() ? "" : std::format("\\mathllap{{\\scriptstyle {}}}", left), arrow,
                                        right.empty() ? "" : std::format("\\mathrlap{{\\scriptstyle {}}}", right));
                arrow_row = true, first_in_row = false;
            } else {
                return broken();
            }
        }
        end_row();
        return out;
    }

    // An environment: every one is a table (Kind::matrix) set as Table says, some in a fence.
    Result environment(std::size_t begin) {
        skip_space();
        auto read_name = word_in_braces("begin");
        if (!read_name) return std::unexpected(read_name.error());
        const std::string name = std::move(*read_name);
        if (name.empty()) return fail(begin, "\\begin wants an environment's name", "write \\begin{pmatrix} … \\end{pmatrix}");
        const bool starred = name.ends_with('*');
        const std::string_view base = std::string_view(name).substr(0, name.size() - (starred ? 1 : 0));
        const auto any = [&](std::initializer_list<std::string_view> names) { return std::ranges::contains(names, base); };
        Table table;
        // \arraystretch: a macro, 1 unless redefined (\def\arraystretch{1.5}).
        if (const auto stretch = macro("arraystretch")) {
            float value = 1;
            std::string digits;
            for (const char one : stretch->body)
                if (one != ' ') digits.push_back(one);
            if (std::from_chars(digits.data(), digits.data() + digits.size(), value).ec != std::errc{} || !(value >= 0))
                return fail(begin, std::format("\\arraystretch is `{}`, not a number", stretch->body), "define it as one: \\def\\arraystretch{1.5}");
            table.stretch = value;
        }
        char32_t open = 0, close = 0;
        enum class Columns { fill, given, pairs } columns_from = Columns::fill;
        char fill = 'c';
        float inner_gap = 1, outer_gap = 0, pair_gap = 1;
        std::size_t most = std::numeric_limits<std::size_t>::max();
        std::vector<Line> given_rules;
        bool numbered = false;
        if (any({"matrix", "pmatrix", "bmatrix", "Bmatrix", "vmatrix", "Vmatrix"})) {
            constexpr std::array<std::pair<char32_t, char32_t>, 6> fences{{{0, 0}, {U'(', U')'}, {U'[', U']'}, {U'{', U'}'}, {U'|', U'|'}, {U'‖', U'‖'}}};
            constexpr std::array<std::string_view, 6> names{"matrix", "pmatrix", "bmatrix", "Bmatrix", "vmatrix", "Vmatrix"};
            std::tie(open, close) = fences[static_cast<std::size_t>(std::ranges::find(names, base) - names.begin())];
            table.cells = Style::text;
            if (starred) {  // mathtools': its columns' alignment
                skip_space();
                if (at_ < text_.size() && text_[at_] == '[') {
                    const std::size_t close_at = text_.find(']', at_);
                    const std::string_view option = close_at == std::string_view::npos ? std::string_view{} : text_.substr(at_ + 1, close_at - at_ - 1);
                    if (option != "l" && option != "c" && option != "r")
                        return fail(at_, std::format("{}'s option is a column's alignment", name), std::format("write \\begin{{{}}}[r], or [l] or [c]", name));
                    fill = option.front();
                    at_ = close_at + 1;
                }
            }
        } else if (base == "smallmatrix" && !starred) {
            // amsmath's: script cells, a \thickspace between columns and \, outside, rows 0.6 em apart (its
            // \baselineskip) or 0.15 em between their ink (\lineskip), no struts; in the script's ems.
            table.cells = Style::script;
            table.stretch = 0;
            table.baseline = 0.6f / 0.7f;
            table.skip = 0.15f / 0.7f;
            inner_gap = 5.0f / 18 / 0.7f;
            outer_gap = 3.0f / 18 / 0.7f;
        } else if (any({"array", "darray", "subarray"}) && !starred) {
            auto spec = column_spec(name);
            if (!spec) return std::unexpected(spec.error());
            table.align = std::move(spec->first);
            given_rules = std::move(spec->second);
            columns_from = Columns::given;
            table.cells = base == "darray" ? Style::display : base == "subarray" ? Style::script : Style::text;
            if (base == "subarray") {
                if (table.align.size() != 1) return fail(begin, "a subarray has one column", "write \\begin{subarray}{c}, or {l}");
                table.stretch = 0.5f;
                inner_gap = 0;
            } else {
                outer_gap = 0.5f;  // \arraycolsep (5 pt) each side of every column
            }
        } else if (any({"cases", "dcases", "rcases", "drcases"}) && !starred) {
            if (base.ends_with("rcases")) close = U'}';
            else open = U'{';
            table.cells = base.starts_with('d') ? Style::display : Style::text;
            table.stretch = 1.2f;
            fill = 'l';
        } else if (any({"aligned", "align", "split"}) || (any({"alignedat", "alignat"}))) {
            if (base == "aligned" && starred) return fail(begin, "aligned has no starred form", "write \\begin{aligned}");
            columns_from = Columns::pairs;
            table.cells = Style::display;
            table.pairs = true;
            numbered = (base == "align" || base == "alignat") && !starred;
            if (base == "split") most = 2;
            if (base.starts_with("alignat") || base == "alignedat") {
                skip_space();
                auto read_count = word_in_braces(name);
                if (!read_count) return std::unexpected(read_count.error());
                const std::string count = std::move(*read_count);
                std::size_t pairs = 0;
                if (count.empty() || std::from_chars(count.data(), count.data() + count.size(), pairs).ec != std::errc{} || pairs == 0)
                    return fail(at_, std::format("{} wants its number of column pairs", name), std::format("write \\begin{{{}}}{{2}}", name));
                most = 2 * pairs;
                pair_gap = 0;
            }
        } else if (base == "CD" && !starred) {
            // amscd's diagrams, as KaTeX reads them: rewritten in place into a table of objects and arrows.
            const std::size_t end = text_.find("\\end{CD}", at_);
            if (end == std::string_view::npos) return fail(begin, "\\begin{CD} never ended", "end it: \\end{CD}");
            auto rewritten = cd_rows(text_.substr(at_, end - at_), begin);
            if (!rewritten) return std::unexpected(rewritten.error());
            replace(at_, end, *rewritten);
            table.cells = Style::text;
            inner_gap = 0.5f;
        } else if (any({"gathered", "gather", "equation"})) {
            if (base == "gathered" && starred) return fail(begin, "gathered has no starred form", "write \\begin{gathered}");
            table.cells = Style::display;
            numbered = base != "gathered" && !starred;
            if (base == "equation") most = 1;
        } else {
            return fail(begin, std::format("the environment `{}` is not in the subset", name),
                        "use matrix pmatrix bmatrix Bmatrix vmatrix Vmatrix (starred too), smallmatrix, array darray subarray, cases dcases rcases "
                        "drcases, aligned alignedat gathered split, align alignat gather equation (starred too), CD");
        }
        const bool jotted = table.pairs || base.starts_with("gather") || base == "equation";
        const std::optional<std::uint32_t> outer_tag = std::exchange(tag_, std::nullopt);
        std::vector<std::vector<std::uint32_t>> rows(1);
        std::vector<std::uint32_t> tags;
        std::vector<Line> horizontals(1, Line::none);
        std::vector<float> leading;
        // The rules before a row: \hline and \hdashline, two of them a double rule.
        const auto rules_before = [&] {
            while (true) {
                skip_space();
                const bool solid = take_command("hline");
                if (!solid && !take_command("hdashline")) break;
                Line& rule = horizontals.back();
                rule = rule == Line::none ? (solid ? Line::solid : Line::dashed) : Line::double_;
            }
        };
        // A row's \tag in a table that numbers none is the tag of the row around the table.
        const auto end_row = [&](float extra) {
            leading.push_back(extra + (jotted ? jot : 0));
            tags.push_back(numbered ? row_tag() : no_node);
        };
        rules_before();
        while (true) {
            auto cell = row(at_, false);
            if (!cell) return cell;
            rows.back().push_back(*cell);
            skip_space();
            if (at_ >= text_.size()) return fail(begin, std::format("\\begin{{{}}} never ended", name), std::format("end it: \\end{{{}}}", name));
            if (text_[at_] == '&') {
                ++at_;
                if (rows.back().size() >= most)
                    return fail(at_ - 1, std::format("more columns than {} has", name), std::format("{} takes {} a row", name, most));
                continue;
            }
            if (take_command("\\") || take_command("cr") || take_command("newline")) {
                float extra = 0;
                if (at_ < text_.size() && text_[at_] == '[') {
                    ++at_;
                    auto length = dimension();
                    if (!length) return std::unexpected(length.error());
                    skip_space();
                    if (at_ >= text_.size() || text_[at_] != ']') return fail(at_, "a row's space not closed", "close it: \\\\[4pt]");
                    ++at_;
                    extra = *length;
                }
                end_row(extra);
                rows.emplace_back();
                horizontals.push_back(Line::none);
                rules_before();
                continue;
            }
            if (take_command("end")) {
                skip_space();
                auto read_ended = word_in_braces("end");
                if (!read_ended) return std::unexpected(read_ended.error());
                const std::string ended = std::move(*read_ended);
                if (ended != name)
                    return fail(at_, std::format("\\end{{{}}} ends \\begin{{{}}}", ended, name), std::format("end it with \\end{{{}}}", name));
                break;
            }
            return fail(at_, std::format("a `}}` or \\right inside {}", name), std::format("close it first: \\end{{{}}}", name));
        }
        // A last row's line break leaves a row of nothing: no row, its rules the last one's below.
        if (rows.size() > 1 && rows.back().size() == 1 && out_.nodes[rows.back().front()].children.empty() && !(numbered && tag_)) {
            rows.pop_back();
            const Line below = horizontals.back();
            horizontals.pop_back();
            if (below != Line::none) horizontals.back() = below;
        } else {
            end_row(0);
        }
        if (jotted && !leading.empty()) leading.back() -= jot;  // amsmath's \jot is between rows
        if (!numbered && std::ranges::all_of(tags, [](std::uint32_t one) { return one == no_node; })) tags.clear();
        if (!tag_) tag_ = outer_tag;
        else if (outer_tag && *outer_tag != no_node && *tag_ != no_node) return fail(begin, "a second \\tag on one row", "give the row one tag");
        std::size_t columns = 0;
        for (const auto& one : rows) columns = std::max(columns, one.size());
        if (columns_from == Columns::given) {
            if (columns > table.align.size())
                return fail(begin, std::format("a row of {} cells in an array of {} columns", columns, table.align.size()),
                            "give the array more columns, or a row fewer cells");
            columns = table.align.size();
            table.verticals = std::move(given_rules);
        } else {
            table.align.clear();
            for (std::size_t column = 0; column < columns; ++column)
                table.align.push_back(columns_from == Columns::pairs ? (column % 2 == 0 ? 'r' : 'l') : fill);
            table.verticals.assign(columns + 1, Line::none);
        }
        table.gaps.assign(columns + 1, inner_gap);
        table.gaps.front() = table.gaps.back() = outer_gap;
        if (columns_from == Columns::pairs)
            for (std::size_t column = 1; column < columns; ++column) table.gaps[column] = column % 2 == 0 ? pair_gap : 0;
        table.horizontals = std::move(horizontals);
        table.leading = std::move(leading);
        table.tagged = !tags.empty();
        const std::uint32_t made = make(Kind::matrix, begin);
        for (auto& one : rows) {
            while (one.size() < columns) one.push_back(make(Kind::row, at_));
            for (const auto cell : one) out_.nodes[made].children.push_back(cell);
        }
        for (const auto one : tags) out_.nodes[made].children.push_back(one);
        out_.nodes[made].columns = static_cast<std::uint16_t>(columns);
        out_.nodes[made].table = std::move(table);
        if (open == 0 && close == 0) return made;
        const std::uint32_t fence = make(Kind::fenced, begin);
        out_.nodes[fence].children = {made};
        out_.nodes[fence].text = {open, close};
        out_.nodes[fence].atom = AtomClass::inner;
        return fence;
    }

    // A formula with a \tag outside every numbered table: the formula in a table of one cell, the tag beside it.
    std::uint32_t tagged_root(std::uint32_t root) {
        Table table;
        table.align = "c";
        table.gaps.assign(2, 0.0f);
        table.verticals.assign(2, Line::none);
        table.horizontals.assign(2, Line::none);
        table.leading.assign(1, 0.0f);
        table.stretch = 0;
        table.tagged = true;
        table.centred = false;
        const std::uint32_t made = make(Kind::matrix, 0);
        out_.nodes[made].children = {root, *std::exchange(tag_, std::nullopt)};
        out_.nodes[made].columns = 1;
        out_.nodes[made].table = std::move(table);
        return made;
    }

    std::string_view source_;                // the formula as given
    std::string      buffer_;                 // the formula with the macros read so far expanded
    std::string_view text_;                   // buffer_
    std::vector<std::uint32_t> from_, to_;    // each buffer byte's source span: [from, to)
    std::size_t      at_ = 0;
    Formula          out_;
    // The row's tag so far: none said (a numbered row takes the next number), no_node (\nonumber), or the node.
    std::optional<std::uint32_t> tag_;
    std::size_t      equations_ = 0;          // the numbers given
    std::vector<std::map<std::string, Macro, std::less<>>> scopes_{1};  // the macros defined, a scope a group
    std::size_t      expansions_ = 0;
    std::size_t      levels_ = 0;             // the groups and commands being read, one inside another
    Font             font_ = Font::normal;    // the math alphabet letters are set in
    Font             text_font_ = Font::normal;  // text's (\textbf …)
    int              in_text_ = 0;            // math inside text: `$` ends a row
};

// The nodes in the tree's order, the root first and each node before its children, dropping those it took
// apart (a group of one).
void compact(Formula& formula) {
    std::vector<std::uint32_t> order, renamed(formula.nodes.size(), no_node);
    std::vector<std::uint32_t> pending{formula.root};
    while (!pending.empty()) {
        const std::uint32_t index = pending.back();
        pending.pop_back();
        renamed[index] = static_cast<std::uint32_t>(order.size());
        order.push_back(index);
        const auto& children = formula.nodes[index].children;
        for (auto child = children.rbegin(); child != children.rend(); ++child)
            if (*child != no_node) pending.push_back(*child);
    }
    std::vector<Node> nodes;
    nodes.reserve(order.size());
    for (const auto index : order) {
        nodes.push_back(std::move(formula.nodes[index]));
        for (auto& child : nodes.back().children)
            if (child != no_node) child = renamed[child];
    }
    formula.nodes = std::move(nodes);
    formula.root = 0;
}

// Each node's address and id, from the root down; parents too.
void number(Formula& formula, std::uint32_t index, std::string address) {
    Node& node = formula.nodes[index];
    node.address = address;
    node.id = mlibs::hash::fnv1a32(address);
    const auto child = [&](std::size_t at, std::string role) {
        const std::uint32_t child_index = formula.nodes[index].children[at];
        if (child_index == no_node) return;
        formula.nodes[child_index].parent = index;
        number(formula, child_index, address.empty() ? role : address + "." + role);
    };
    const Kind kind = node.kind;
    const std::size_t count = node.children.size();
    const std::size_t columns = std::max<std::size_t>(node.columns, 1);
    const std::size_t cells = kind == Kind::matrix && node.table.tagged ? count / (columns + 1) * columns : count;
    for (std::size_t at = 0; at < count; ++at) {
        switch (kind) {
            case Kind::row: child(at, std::to_string(at)); break;
            case Kind::fraction: child(at, at == 0 ? "num" : "den"); break;
            case Kind::scripts: child(at, at == 0 ? "base" : at == 1 ? "sub" : "sup"); break;
            case Kind::radical: child(at, at == 0 ? "body" : "index"); break;
            case Kind::operator_: child(at, at == 0 ? "sub" : at == 1 ? "sup" : "name"); break;
            case Kind::fenced: child(at, at == 0 ? std::string("body") : std::format("part.{}", at)); break;
            case Kind::group: case Kind::enclose: case Kind::adjust: child(at, "body"); break;
            case Kind::stack: child(at, at == 0 ? "body" : at == 1 ? "over" : "under"); break;
            case Kind::choice: child(at, at == 0 ? "display" : at == 1 ? "text" : at == 2 ? "script" : "scriptscript"); break;
            case Kind::accent: child(at, "base"); break;
            case Kind::matrix:
                child(at, at < cells ? std::format("cell.{}.{}", at / columns, at % columns) : std::format("tag.{}", at - cells));
                break;
            default: break;
        }
    }
}

}  // namespace

void Formula::renumber() {
    compact(*this);
    number(*this, root, "");
}

const Node* Formula::find(std::string_view address) const noexcept {
    const auto found = std::ranges::find(nodes, address, &Node::address);
    return found == nodes.end() ? nullptr : &*found;
}

const Node* Formula::by_id(NodeId id) const noexcept {
    const auto found = std::ranges::find(nodes, id, &Node::id);
    return found == nodes.end() ? nullptr : &*found;
}

std::expected<Formula, ParseError> parse(std::string_view latex) { return Reader(latex).read(); }

}  // namespace mlibs::text::math
