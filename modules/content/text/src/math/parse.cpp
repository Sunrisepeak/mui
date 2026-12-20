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
    Symbol{"|", U'‖', AtomClass::ord},
};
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
        out_.root = *root;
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

    // Items until the end, a closing brace (consumed when `braced`), `&`, `\\`, `\right` or `\end`.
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
            if (text_.substr(at_).starts_with("\\\\") || text_.substr(at_).starts_with("\\right") || text_.substr(at_).starts_with("\\end")) break;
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
        constexpr std::array<std::pair<std::string_view, float>, 7> spaces{
            {{",", 3.0f / 18}, {":", 4.0f / 18}, {">", 4.0f / 18}, {";", 5.0f / 18}, {"!", -3.0f / 18}, {"quad", 1.0f}, {"qquad", 2.0f}}};
        for (const auto& [space_name, width] : spaces)
            if (space_name == name) {
                const std::uint32_t made = make(Kind::space, begin);
                out_.nodes[made].space = width;
                return made;
            }
        if (name == "begin") return matrix(begin);
        return fail(begin, std::format("\\{} is not in the subset", name), "write it with the commands the subset has (mlibs.text.math's parse lists them), or as characters");
    }

    Result matrix(std::size_t begin) {
        const std::string environment = word_in_braces("begin");
        constexpr std::array<std::pair<std::string_view, std::pair<char32_t, char32_t>>, 7> kinds{
            {{"matrix", {0, 0}}, {"pmatrix", {U'(', U')'}}, {"bmatrix", {U'[', U']'}}, {"Bmatrix", {U'{', U'}'}}, {"vmatrix", {U'|', U'|'}},
             {"Vmatrix", {U'‖', U'‖'}}, {"cases", {U'{', 0}}}};
        const auto kind = std::ranges::find(kinds, std::string_view(environment), &std::pair<std::string_view, std::pair<char32_t, char32_t>>::first);
        if (kind == kinds.end())
            return fail(begin, std::format("the environment `{}` is not in the subset", environment), "use matrix, pmatrix, bmatrix, Bmatrix, vmatrix, Vmatrix or cases");
        std::vector<std::vector<std::uint32_t>> rows(1);
        while (true) {
            auto cell = row(at_, false);
            if (!cell) return cell;
            rows.back().push_back(*cell);
            skip_space();
            if (at_ >= text_.size()) return fail(begin, std::format("\\begin{{{}}} never ended", environment), std::format("end it: \\end{{{}}}", environment));
            if (text_[at_] == '&') {
                ++at_;
                continue;
            }
            if (text_.substr(at_).starts_with("\\\\")) {
                at_ += 2;
                rows.emplace_back();
                continue;
            }
            if (text_.substr(at_).starts_with("\\end")) {
                at_ += 4;
                const std::string ended = word_in_braces("end");
                if (ended != environment)
                    return fail(at_, std::format("\\end{{{}}} ends \\begin{{{}}}", ended, environment), std::format("end it with \\end{{{}}}", environment));
                break;
            }
            return fail(at_, "a `}` or \\right inside a matrix", std::format("close the matrix first: \\end{{{}}}", environment));
        }
        if (rows.size() > 1 && rows.back().size() == 1 && out_.nodes[rows.back().front()].children.empty()) rows.pop_back();  // after a last row's line break
        std::size_t columns = 0;
        for (const auto& one : rows) columns = std::max(columns, one.size());
        const std::uint32_t made = make(Kind::matrix, begin);
        for (auto& one : rows) {
            while (one.size() < columns) one.push_back(make(Kind::row, at_));
            for (const auto cell : one) out_.nodes[made].children.push_back(cell);
        }
        out_.nodes[made].columns = static_cast<std::uint16_t>(columns);
        if (kind->second.first == 0 && kind->second.second == 0) return made;
        const std::uint32_t fence = make(Kind::fenced, begin);
        out_.nodes[fence].children = {made};
        out_.nodes[fence].text = {kind->second.first, kind->second.second};
        out_.nodes[fence].atom = AtomClass::inner;
        return fence;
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
        const std::uint16_t columns = node.columns;
        for (std::size_t at = 0; at < count; ++at) {
            switch (kind) {
                case Kind::row: child(at, std::to_string(at)); break;
                case Kind::fraction: child(at, at == 0 ? "num" : "den"); break;
                case Kind::scripts: child(at, at == 0 ? "base" : at == 1 ? "sub" : "sup"); break;
                case Kind::radical: child(at, at == 0 ? "body" : "index"); break;
                case Kind::operator_: child(at, at == 0 ? "sub" : "sup"); break;
                case Kind::fenced: child(at, "body"); break;
                case Kind::accent: child(at, "base"); break;
                case Kind::matrix: child(at, std::format("cell.{}.{}", at / columns, at % columns)); break;
                default: break;
            }
        }
    }

    std::string_view text_;
    std::size_t      at_ = 0;
    Formula          out_;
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
