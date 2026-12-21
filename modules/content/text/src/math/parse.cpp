// The LaTeX subset read into a formula's tree: a recursive descent over the bytes, every node with its place
// (address), the bytes it came from and, at the end, its id. Each refusal names the byte and the way out.
module mlibs.text.math;

import std;
import mlibs.hash;

namespace mlibs::text::math {

namespace {

struct Symbol {
    std::string_view name;
    char32_t         code;
    AtomClass        atom;
};

// Commands that are one symbol: Greek (lower case italic, upper case upright as TeX sets them), relations,
// binary operators, arrows, the rest.
constexpr std::array symbols{
    Symbol{"alpha", U'\U0001D6FC', AtomClass::ord}, Symbol{"beta", U'\U0001D6FD', AtomClass::ord}, Symbol{"gamma", U'\U0001D6FE', AtomClass::ord},
    Symbol{"delta", U'\U0001D6FF', AtomClass::ord}, Symbol{"epsilon", U'\U0001D716', AtomClass::ord}, Symbol{"varepsilon", U'\U0001D700', AtomClass::ord},
    Symbol{"zeta", U'\U0001D701', AtomClass::ord}, Symbol{"eta", U'\U0001D702', AtomClass::ord}, Symbol{"theta", U'\U0001D703', AtomClass::ord},
    Symbol{"iota", U'\U0001D704', AtomClass::ord}, Symbol{"kappa", U'\U0001D705', AtomClass::ord}, Symbol{"lambda", U'\U0001D706', AtomClass::ord},
    Symbol{"mu", U'\U0001D707', AtomClass::ord}, Symbol{"nu", U'\U0001D708', AtomClass::ord}, Symbol{"xi", U'\U0001D709', AtomClass::ord},
    Symbol{"pi", U'\U0001D70B', AtomClass::ord}, Symbol{"rho", U'\U0001D70C', AtomClass::ord}, Symbol{"sigma", U'\U0001D70E', AtomClass::ord},
    Symbol{"tau", U'\U0001D70F', AtomClass::ord}, Symbol{"upsilon", U'\U0001D710', AtomClass::ord}, Symbol{"phi", U'\U0001D719', AtomClass::ord},
    Symbol{"varphi", U'\U0001D711', AtomClass::ord}, Symbol{"chi", U'\U0001D712', AtomClass::ord}, Symbol{"psi", U'\U0001D713', AtomClass::ord},
    Symbol{"omega", U'\U0001D714', AtomClass::ord}, Symbol{"Gamma", U'Γ', AtomClass::ord}, Symbol{"Delta", U'Δ', AtomClass::ord},
    Symbol{"Theta", U'Θ', AtomClass::ord}, Symbol{"Lambda", U'Λ', AtomClass::ord}, Symbol{"Xi", U'Ξ', AtomClass::ord}, Symbol{"Pi", U'Π', AtomClass::ord},
    Symbol{"Sigma", U'Σ', AtomClass::ord}, Symbol{"Phi", U'Φ', AtomClass::ord}, Symbol{"Psi", U'Ψ', AtomClass::ord}, Symbol{"Omega", U'Ω', AtomClass::ord},
    Symbol{"infty", U'∞', AtomClass::ord}, Symbol{"partial", U'\U0001D715', AtomClass::ord}, Symbol{"nabla", U'∇', AtomClass::ord},
    Symbol{"ell", U'ℓ', AtomClass::ord}, Symbol{"hbar", U'ℏ', AtomClass::ord}, Symbol{"emptyset", U'∅', AtomClass::ord},
    Symbol{"prime", U'′', AtomClass::ord}, Symbol{"ldots", U'…', AtomClass::inner}, Symbol{"cdots", U'⋯', AtomClass::inner},
    Symbol{"vdots", U'⋮', AtomClass::ord}, Symbol{"ddots", U'⋱', AtomClass::inner},
    Symbol{"leq", U'≤', AtomClass::rel}, Symbol{"le", U'≤', AtomClass::rel}, Symbol{"geq", U'≥', AtomClass::rel}, Symbol{"ge", U'≥', AtomClass::rel},
    Symbol{"neq", U'≠', AtomClass::rel}, Symbol{"ne", U'≠', AtomClass::rel}, Symbol{"approx", U'≈', AtomClass::rel}, Symbol{"equiv", U'≡', AtomClass::rel},
    Symbol{"sim", U'∼', AtomClass::rel}, Symbol{"simeq", U'≃', AtomClass::rel}, Symbol{"propto", U'∝', AtomClass::rel}, Symbol{"in", U'∈', AtomClass::rel},
    Symbol{"notin", U'∉', AtomClass::rel}, Symbol{"subset", U'⊂', AtomClass::rel}, Symbol{"subseteq", U'⊆', AtomClass::rel},
    Symbol{"supset", U'⊃', AtomClass::rel}, Symbol{"to", U'→', AtomClass::rel}, Symbol{"rightarrow", U'→', AtomClass::rel},
    Symbol{"leftarrow", U'←', AtomClass::rel}, Symbol{"Rightarrow", U'⇒', AtomClass::rel}, Symbol{"Leftrightarrow", U'⇔', AtomClass::rel},
    Symbol{"mapsto", U'↦', AtomClass::rel}, Symbol{"mid", U'∣', AtomClass::rel}, Symbol{"perp", U'⊥', AtomClass::rel},
    Symbol{"cdot", U'⋅', AtomClass::bin}, Symbol{"times", U'×', AtomClass::bin}, Symbol{"div", U'÷', AtomClass::bin}, Symbol{"pm", U'±', AtomClass::bin},
    Symbol{"mp", U'∓', AtomClass::bin}, Symbol{"cup", U'∪', AtomClass::bin}, Symbol{"cap", U'∩', AtomClass::bin}, Symbol{"circ", U'∘', AtomClass::bin},
    Symbol{"ast", U'∗', AtomClass::bin}, Symbol{"oplus", U'⊕', AtomClass::bin}, Symbol{"otimes", U'⊗', AtomClass::bin}, Symbol{"wedge", U'∧', AtomClass::bin},
    Symbol{"vee", U'∨', AtomClass::bin}, Symbol{"setminus", U'∖', AtomClass::bin},
    Symbol{"forall", U'∀', AtomClass::ord}, Symbol{"exists", U'∃', AtomClass::ord}, Symbol{"neg", U'¬', AtomClass::ord},
    Symbol{"langle", U'⟨', AtomClass::open}, Symbol{"rangle", U'⟩', AtomClass::close}, Symbol{"lbrace", U'{', AtomClass::open},
    Symbol{"rbrace", U'}', AtomClass::close}, Symbol{"lfloor", U'⌊', AtomClass::open}, Symbol{"rfloor", U'⌋', AtomClass::close},
    Symbol{"lceil", U'⌈', AtomClass::open}, Symbol{"rceil", U'⌉', AtomClass::close}, Symbol{"vert", U'|', AtomClass::ord},
    Symbol{"Vert", U'‖', AtomClass::ord}, Symbol{"{", U'{', AtomClass::open}, Symbol{"}", U'}', AtomClass::close},
    Symbol{"|", U'‖', AtomClass::ord}, Symbol{"&", U'&', AtomClass::ord}, Symbol{"#", U'#', AtomClass::ord},
    Symbol{"%", U'%', AtomClass::ord}, Symbol{"_", U'_', AtomClass::ord}, Symbol{"$", U'$', AtomClass::ord},
};

// A length's unit in ems, as KaTeX reads them: absolute units at 10 pt an em, an ex Latin Modern's x-height.
constexpr std::array<std::pair<std::string_view, float>, 15> units{{
    {"em", 1.0f}, {"ex", 0.431f}, {"mu", 1.0f / 18}, {"pt", 0.1f}, {"bp", 803.0f / 800 / 10}, {"px", 803.0f / 800 / 10},
    {"pc", 1.2f}, {"dd", 1238.0f / 1157 / 10}, {"cc", 14856.0f / 1157 / 10}, {"nd", 685.0f / 642 / 10}, {"nc", 1370.0f / 107 / 10},
    {"sp", 1.0f / 65536 / 10}, {"mm", 7227.0f / 2540 / 10}, {"cm", 7227.0f / 254 / 10}, {"in", 72.27f / 10},
}};

// amsmath's \jot (3 pt): added below every row of aligned, gathered and their display forms.
constexpr float jot = 0.3f;
// Large operators: their character and whether they take limits above and below in display style.
struct Operator {
    std::string_view name;
    char32_t         code;
    bool             limits;
};
constexpr std::array operators{Operator{"sum", U'∑', true},       Operator{"prod", U'∏', true},  Operator{"coprod", U'∐', true},
                               Operator{"bigcup", U'⋃', true},     Operator{"bigcap", U'⋂', true}, Operator{"int", U'∫', false},
                               Operator{"iint", U'∬', false},      Operator{"oint", U'∮', false}};
// Operator names set upright: those with limits below in display style (lim, max …), and functions.
constexpr std::array<std::string_view, 7> limit_names{"lim", "max", "min", "sup", "inf", "det", "gcd"};
constexpr std::array<std::string_view, 16> function_names{"sin", "cos", "tan", "cot", "sec", "csc", "log", "ln", "exp", "arcsin",
                                                          "arccos", "arctan", "sinh", "cosh", "tanh", "dim"};
struct Accent {
    std::string_view name;
    char32_t         mark;
};
constexpr std::array accents{Accent{"hat", U'̂'},   Accent{"widehat", U'̂'}, Accent{"bar", U'̄'},   Accent{"overline", U'̅'},
                             Accent{"vec", U'⃗'},   Accent{"dot", U'̇'},     Accent{"ddot", U'̈'},  Accent{"tilde", U'̃'},
                             Accent{"widetilde", U'̃'}, Accent{"check", U'̌'}, Accent{"breve", U'̆'}, Accent{"acute", U'́'},
                             Accent{"grave", U'̀'}};

// A letter as a formula sets it: math italic (h is ℎ, U+210E), digits and the rest as they are.
char32_t italic(char32_t letter) {
    if (letter == U'h') return U'ℎ';
    if (letter >= U'a' && letter <= U'z') return U'\U0001D44E' + (letter - U'a');
    if (letter >= U'A' && letter <= U'Z') return U'\U0001D434' + (letter - U'A');
    return letter;
}

AtomClass class_of(char32_t code) {
    switch (code) {
        case U'+': case U'-': case U'*': case U'/': return code == U'/' ? AtomClass::ord : AtomClass::bin;
        case U'=': case U'<': case U'>': case U':': return AtomClass::rel;
        case U'(': case U'[': return AtomClass::open;
        case U')': case U']': return AtomClass::close;
        case U',': case U';': return AtomClass::punct;
        default: return AtomClass::ord;
    }
}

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

class Reader {
public:
    explicit Reader(std::string_view text) : text_(text) {}

    std::expected<Formula, ParseError> read() {
        out_.source = std::string(text_);
        auto root = row(0, false);
        if (!root) return std::unexpected(root.error());
        if (at_ < text_.size())
            return std::unexpected(ParseError{at_, std::format("`{}` closes nothing", text_[at_]), "remove it, or open the group it closes with `{`"});
        out_.root = tag_ && *tag_ != no_node ? tagged_root(*root) : *root;
        compact();
        number(out_.root, "");
        return std::move(out_);
    }

private:
    using Result = std::expected<std::uint32_t, ParseError>;

    std::uint32_t make(Kind kind, std::size_t begin) {
        Node node;
        node.kind = kind;
        node.source_begin = static_cast<std::uint32_t>(begin);
        node.source_end = static_cast<std::uint32_t>(at_);
        out_.nodes.push_back(std::move(node));
        return static_cast<std::uint32_t>(out_.nodes.size() - 1);
    }
    void skip_space() {
        while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == '\t' || text_[at_] == '\n' || text_[at_] == '\r')) ++at_;
    }
    std::unexpected<ParseError> fail(std::size_t at, std::string what, std::string way) const {
        return std::unexpected(ParseError{at, std::move(what), std::move(way)});
    }
    // A command's name after the backslash: letters, or one other character.
    std::string_view command_name() {
        const std::size_t begin = at_;
        while (at_ < text_.size() && std::isalpha(static_cast<unsigned char>(text_[at_]))) ++at_;
        if (at_ == begin && at_ < text_.size()) ++at_;
        return text_.substr(begin, at_ - begin);
    }

    // `\name` here as a whole command: \right, not the start of \rightarrow.
    [[nodiscard]] bool at_command(std::string_view name) const {
        if (at_ >= text_.size() || text_[at_] != '\\' || text_.substr(at_ + 1, name.size()) != name) return false;
        const std::size_t after = at_ + 1 + name.size();
        return !std::isalpha(static_cast<unsigned char>(name.back())) || after >= text_.size() ||
               !std::isalpha(static_cast<unsigned char>(text_[after]));
    }
    // Takes `\name` when it is here.
    bool take_command(std::string_view name) {
        if (!at_command(name)) return false;
        at_ += 1 + name.size();
        return true;
    }

    // A length: a signed decimal and its unit (em ex mu pt mm cm in bp pc dd cc nd nc sp px), in ems.
    std::expected<float, ParseError> dimension() {
        skip_space();
        const std::size_t begin = at_;
        bool negative = false;
        while (at_ < text_.size() && (text_[at_] == '-' || text_[at_] == '+' || text_[at_] == ' ')) negative ^= text_[at_++] == '-';
        const std::size_t digits = at_;
        while (at_ < text_.size() && (std::isdigit(static_cast<unsigned char>(text_[at_])) || text_[at_] == '.')) ++at_;
        float value = 0;
        if (at_ == digits || std::from_chars(text_.data() + digits, text_.data() + at_, value).ec != std::errc{})
            return fail(begin, "a length without its number", "write one: 4pt, 0.5em, -3mu");
        skip_space();
        for (const auto& [unit, ems] : units)
            if (text_.substr(at_).starts_with(unit)) {
                at_ += unit.size();
                return (negative ? -value : value) * ems;
            }
        return fail(at_, "a length without its unit", "give it one: em ex mu pt mm cm in bp pc dd cc nd nc sp px");
    }

    // Items until the end, a closing brace (consumed when `braced`), `&`, `\\`, `\cr`, `\right` or `\end`. A row's
    // \tag, \nonumber and \notag are taken for the table that numbers it.
    Result row(std::size_t begin, bool braced) {
        std::vector<std::uint32_t> items;
        while (true) {
            skip_space();
            if (at_ >= text_.size()) {
                if (braced) return fail(begin, "a `{` never closed", "close the group with `}`");
                break;
            }
            const char here = text_[at_];
            if (here == '}') {
                if (!braced) break;
                ++at_;
                break;
            }
            if (here == '&') break;
            if (at_command("\\") || at_command("cr") || at_command("right") || at_command("end")) break;
            if (take_command("nonumber") || take_command("notag")) {
                tag_ = no_node;
                continue;
            }
            if (at_command("tag")) {
                auto tagged = tag();
                if (!tagged) return tagged;
                continue;
            }
            auto item = scripted();
            if (!item) return item;
            items.push_back(*item);
        }
        const std::uint32_t made = make(Kind::row, begin);
        out_.nodes[made].children = std::move(items);
        return made;
    }

    // An atom and the scripts after it.
    Result scripted() {
        const std::size_t begin = at_;
        auto base = atom();
        if (!base) return base;
        std::uint32_t below = no_node, above = no_node;
        while (true) {
            skip_space();
            if (at_ >= text_.size() || (text_[at_] != '^' && text_[at_] != '_' && text_[at_] != '\'')) break;
            const char mark = text_[at_];
            const std::size_t at_mark = at_++;
            if (mark == '\'') {  // a prime: a superscript ′
                if (above != no_node) return fail(at_mark, "a prime after a superscript", "write the prime inside the superscript: x^{2\\prime}");
                const std::uint32_t prime = make(Kind::atom, at_mark);
                out_.nodes[prime].text = U"′";
                above = prime;
                continue;
            }
            std::uint32_t& slot = mark == '^' ? above : below;
            if (slot != no_node)
                return fail(at_mark, std::format("a second `{}` on one base", mark), "group them: x^{ab}, or give the second its own base: {x^a}^b");
            auto script = argument();
            if (!script) return script;
            slot = *script;
        }
        if (below == no_node && above == no_node) return base;
        Node& node_of_base = out_.nodes[*base];
        if (node_of_base.kind == Kind::operator_) {  // an operator's scripts are its own
            node_of_base.children = {below, above};
            node_of_base.source_end = static_cast<std::uint32_t>(at_);
            return base;
        }
        const std::uint32_t made = make(Kind::scripts, begin);
        out_.nodes[made].children = {*base, below, above};
        return made;
    }

    // A script's or a command's argument: a group, a command, or one character.
    Result argument() {
        skip_space();
        if (at_ >= text_.size()) return fail(at_, "an argument missing at the end", "give it one: x^2, x^{n+1}");
        if (text_[at_] == '{') {
            const std::size_t begin = at_++;
            auto group = row(begin, true);
            // A group of one is that one: x^{2} has the tree and the addresses of x^2.
            if (group && out_.nodes[*group].children.size() == 1) return out_.nodes[*group].children.front();
            return group;
        }
        return atom();
    }

    std::string word_in_braces(std::string_view command) {
        skip_space();
        if (at_ >= text_.size() || text_[at_] != '{') return {};
        const std::size_t close = text_.find('}', at_);
        if (close == std::string_view::npos) return {};
        std::string word(text_.substr(at_ + 1, close - at_ - 1));
        at_ = close + 1;
        (void)command;
        return word;
    }

    // Letters set upright, as one atom (a function's name, \mathrm, \text).
    std::uint32_t upright_word(std::u32string word, std::size_t begin, AtomClass atom_class) {
        const std::uint32_t made = make(Kind::atom, begin);
        out_.nodes[made].text = std::move(word);
        out_.nodes[made].upright = true;
        out_.nodes[made].atom = atom_class;
        return made;
    }

    // A delimiter after \left, \right or \big: a character or a command (a dot: none).
    std::expected<char32_t, ParseError> delimiter() {
        skip_space();
        if (at_ >= text_.size()) return fail(at_, "a delimiter missing", "give one: ( [ \\{ | . (none)");
        if (text_[at_] == '\\') {
            const std::size_t begin = at_++;
            const auto name = command_name();
            for (const auto& symbol : symbols)
                if (symbol.name == name) return symbol.code;
            return fail(begin, std::format("\\{} is no delimiter", name), "use ( ) [ ] \\{ \\} | \\| \\langle \\rangle \\lfloor \\rfloor \\lceil \\rceil or .");
        }
        const char32_t code = next_code(text_, at_);
        return code == U'.' ? char32_t{0} : code;
    }

    Result atom() {
        skip_space();
        const std::size_t begin = at_;
        if (at_ >= text_.size()) return fail(at_, "something missing at the end", "finish the formula");
        const char here = text_[at_];
        if (here == '{') {
            ++at_;
            return row(begin, true);
        }
        if (here == '^' || here == '_') return fail(at_, std::format("`{}` with no base", here), std::format("give it a base: x{}2, or {{}}{}2", here, here));
        if (here == '}') return fail(at_, "`}` closes nothing", "remove it, or open the group it closes with `{`");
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
        // As TeX's math codes: a hyphen is the minus sign, an asterisk the asterisk operator.
        const char32_t shown = code == U'-' ? U'−' : code == U'*' ? U'∗' : italic(code);
        out_.nodes[made].text = std::u32string(1, shown);
        out_.nodes[made].atom = class_of(code);
        return made;
    }

    Result command(std::size_t begin) {
        const auto name = command_name();
        if (name.empty()) return fail(begin, "a backslash at the end", "remove it, or finish the command");
        for (const auto& symbol : symbols)
            if (symbol.name == name) {
                const std::uint32_t made = make(Kind::atom, begin);
                out_.nodes[made].text = std::u32string(1, symbol.code);
                out_.nodes[made].atom = symbol.atom;
                return made;
            }
        for (const auto& op : operators)
            if (op.name == name) {
                const std::uint32_t made = make(Kind::operator_, begin);
                out_.nodes[made].text = std::u32string(1, op.code);
                out_.nodes[made].atom = AtomClass::op;
                out_.nodes[made].limits = op.limits;
                out_.nodes[made].grows = true;
                out_.nodes[made].children = {no_node, no_node};
                return made;
            }
        const auto spelled = [](std::string_view word) { return std::u32string(word.begin(), word.end()); };
        if (std::ranges::contains(limit_names, name)) {
            const std::uint32_t made = upright_word(spelled(name), begin, AtomClass::op);
            out_.nodes[made].kind = Kind::operator_;
            out_.nodes[made].limits = true;
            out_.nodes[made].children = {no_node, no_node};
            return made;
        }
        if (std::ranges::contains(function_names, name)) return upright_word(spelled(name), begin, AtomClass::op);
        if (name == "mathrm" || name == "text" || name == "operatorname" || name == "mathrm") {
            const auto word = word_in_braces(name);
            if (word.empty()) return fail(at_, std::format("\\{} wants letters in braces", name), std::format("write \\{}{{name}}", name));
            std::u32string letters;
            for (std::size_t at = 0; at < word.size();) letters.push_back(next_code(word, at));
            return upright_word(std::move(letters), begin, name == "operatorname" ? AtomClass::op : AtomClass::ord);
        }
        if (name == "frac" || name == "dfrac" || name == "tfrac") {
            auto top = argument();
            if (!top) return top;
            auto bottom = argument();
            if (!bottom) return bottom;
            const std::uint32_t made = make(Kind::fraction, begin);
            out_.nodes[made].children = {*top, *bottom};
            if (name != "frac") out_.nodes[made].style = name == "dfrac" ? Style::display : Style::text;
            return made;
        }
        if (name == "sqrt") {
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
                    items.push_back(*item);
                }
                if (items.size() == 1) {
                    index = items.front();
                } else {
                    index = make(Kind::row, open);
                    out_.nodes[index].children = std::move(items);
                }
            }
            auto body = argument();
            if (!body) return body;
            const std::uint32_t made = make(Kind::radical, begin);
            out_.nodes[made].children = {*body, index};
            return made;
        }
        if (name == "left") {
            auto open = delimiter();
            if (!open) return std::unexpected(open.error());
            auto body = row(at_, false);
            if (!body) return body;
            if (!text_.substr(at_).starts_with("\\right"))
                return fail(begin, "a \\left without its \\right", "close it: \\left( … \\right), or \\right. for none");
            at_ += 6;
            auto close = delimiter();
            if (!close) return std::unexpected(close.error());
            const std::uint32_t made = make(Kind::fenced, begin);
            out_.nodes[made].children = {*body};
            out_.nodes[made].text = {*open, *close};
            out_.nodes[made].atom = AtomClass::inner;
            return made;
        }
        if (name == "right") return fail(begin, "a \\right without its \\left", "open it: \\left( … \\right)");
        for (const auto& accent : accents)
            if (accent.name == name) {
                auto base = argument();
                if (!base) return base;
                const std::uint32_t made = make(Kind::accent, begin);
                out_.nodes[made].children = {*base};
                out_.nodes[made].text = std::u32string(1, accent.mark);
                return made;
            }
        constexpr std::array<std::pair<std::string_view, float>, 8> spaces{
            {{",", 3.0f / 18}, {":", 4.0f / 18}, {">", 4.0f / 18}, {";", 5.0f / 18}, {"!", -3.0f / 18}, {"quad", 1.0f}, {"qquad", 2.0f}, {" ", 1.0f / 3}}};
        for (const auto& [space_name, width] : spaces)
            if (space_name == name) {
                const std::uint32_t made = make(Kind::space, begin);
                out_.nodes[made].space = width;
                return made;
            }
        if (name == "begin") return environment(begin);
        return fail(begin, std::format("\\{} is not in the subset", name), "write it with the commands the subset has (mlibs.text.math's parse lists them), or as characters");
    }

    // `\tag{…}` (in parentheses) or `\tag*{…}` (as written): the tag of the row it is in.
    Result tag() {
        const std::size_t begin = at_;
        take_command("tag");
        const bool bare = at_ < text_.size() && text_[at_] == '*';
        if (bare) ++at_;
        skip_space();
        if (at_ >= text_.size() || text_[at_] != '{') return fail(at_, "\\tag wants its text in braces", "write \\tag{1a}, or \\tag*{1a} without parentheses");
        const std::string word = word_in_braces("tag");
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
        const std::string spec = word_in_braces(environment);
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

    // An environment: every one is a table (Kind::matrix) set as Table says, some in a fence.
    Result environment(std::size_t begin) {
        skip_space();
        const std::string name = word_in_braces("begin");
        if (name.empty()) return fail(begin, "\\begin wants an environment's name", "write \\begin{pmatrix} … \\end{pmatrix}");
        const bool starred = name.ends_with('*');
        const std::string_view base = std::string_view(name).substr(0, name.size() - (starred ? 1 : 0));
        const auto any = [&](std::initializer_list<std::string_view> names) { return std::ranges::contains(names, base); };
        Table table;
        table.stretch = arraystretch_;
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
            table.cells = Style::script;
            table.stretch = 0.5f;
            inner_gap = 2 * 5.0f / 18 / 0.7f;  // \thickspace each side, in the script's ems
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
                const std::string count = word_in_braces(name);
                std::size_t pairs = 0;
                if (count.empty() || std::from_chars(count.data(), count.data() + count.size(), pairs).ec != std::errc{} || pairs == 0)
                    return fail(at_, std::format("{} wants its number of column pairs", name), std::format("write \\begin{{{}}}{{2}}", name));
                most = 2 * pairs;
                pair_gap = 0;
            }
        } else if (any({"gathered", "gather", "equation"})) {
            if (base == "gathered" && starred) return fail(begin, "gathered has no starred form", "write \\begin{gathered}");
            table.cells = Style::display;
            numbered = base != "gathered" && !starred;
            if (base == "equation") most = 1;
        } else {
            return fail(begin, std::format("the environment `{}` is not in the subset", name),
                        "use matrix pmatrix bmatrix Bmatrix vmatrix Vmatrix (starred too), smallmatrix, array darray subarray, cases dcases rcases "
                        "drcases, aligned alignedat gathered split, align alignat gather equation (starred too)");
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
            if (take_command("\\") || take_command("cr")) {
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
                const std::string ended = word_in_braces("end");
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

    // The nodes in the tree's order, the root first and each node before its children, dropping those it took
    // apart (a group of one).
    void compact() {
        std::vector<std::uint32_t> order, renamed(out_.nodes.size(), no_node);
        std::vector<std::uint32_t> pending{out_.root};
        while (!pending.empty()) {
            const std::uint32_t index = pending.back();
            pending.pop_back();
            renamed[index] = static_cast<std::uint32_t>(order.size());
            order.push_back(index);
            const auto& children = out_.nodes[index].children;
            for (auto child = children.rbegin(); child != children.rend(); ++child)
                if (*child != no_node) pending.push_back(*child);
        }
        std::vector<Node> nodes;
        nodes.reserve(order.size());
        for (const auto index : order) {
            nodes.push_back(std::move(out_.nodes[index]));
            for (auto& child : nodes.back().children)
                if (child != no_node) child = renamed[child];
        }
        out_.nodes = std::move(nodes);
        out_.root = 0;
    }

    // Each node's address and id, from the root down; parents too.
    void number(std::uint32_t index, std::string address) {
        Node& node = out_.nodes[index];
        node.address = address;
        node.id = mlibs::hash::fnv1a32(address);
        const auto child = [&](std::size_t at, std::string role) {
            const std::uint32_t child_index = out_.nodes[index].children[at];
            if (child_index == no_node) return;
            out_.nodes[child_index].parent = index;
            number(child_index, address.empty() ? role : address + "." + role);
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
                case Kind::operator_: child(at, at == 0 ? "sub" : "sup"); break;
                case Kind::fenced: child(at, "body"); break;
                case Kind::accent: child(at, "base"); break;
                case Kind::matrix:
                    child(at, at < cells ? std::format("cell.{}.{}", at / columns, at % columns) : std::format("tag.{}", at - cells));
                    break;
                default: break;
            }
        }
    }

    std::string_view text_;
    std::size_t      at_ = 0;
    Formula          out_;
    // The row's tag so far: none said (a numbered row takes the next number), no_node (\nonumber), or the node.
    std::optional<std::uint32_t> tag_;
    std::size_t      equations_ = 0;     // the numbers given
    float            arraystretch_ = 1;  // \arraystretch
};

}  // namespace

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
