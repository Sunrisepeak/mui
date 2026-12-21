// meng.dynamics.design:behavior — a behaviour's `each` read as a restricted subset and compiled (see behavior.cppm).
module meng.dynamics.design;

import std;
import mlibs.json;
import mlibs.expr;
import :behavior;

namespace meng::dynamics::design {

namespace {

template <class Member>
std::size_t offset_of(Member Brain::* member) {
    const Brain value{};
    return static_cast<std::size_t>(reinterpret_cast<const std::byte*>(&(value.*member)) - reinterpret_cast<const std::byte*>(&value));
}

std::string_view trimmed(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '\n' || text.front() == '\r')) text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\n' || text.back() == '\r')) text.remove_suffix(1);
    return text;
}

bool is_word(std::string_view text) {
    return !text.empty() && !(text.front() >= '0' && text.front() <= '9') && std::ranges::all_of(text, [](char letter) {
        return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9') || letter == '_' || letter == '$';
    });
}

// What JavaScript spells otherwise than the expression language: `===`, `!==`, `Math.min`.
std::string as_expression(std::string_view text) {
    std::string out;
    for (std::size_t at = 0; at < text.size();) {
        if (text.substr(at).starts_with("===") || text.substr(at).starts_with("!==")) {
            out += text.substr(at, 2);
            at += 3;
        } else if (text.substr(at).starts_with("Math.") && (at == 0 || !is_word(text.substr(at - 1, 1)))) {
            at += 5;
        } else {
            out += text[at++];
        }
    }
    return out;
}

// The fields of `self` a tree reads (`e.at_x`).
void fields_read(const mlibs::expr::Node& node, std::string_view self, std::set<std::string, std::less<>>& out) {
    if (node.op == mlibs::expr::Op::member && node.args[0]->op == mlibs::expr::Op::ref && node.args[0]->name == self) out.insert(node.name);
    if (node.op == mlibs::expr::Op::ref) out.insert(node.name);
    for (const auto& argument : node.args) fields_read(*argument, self, out);
}

// Where an assignment's operator is: `=`, `+=`, `-=`, `*=` (not `==`, `!=`, `<=`, `>=`, `=>`). Its length too.
std::optional<std::pair<std::size_t, std::size_t>> assignment_in(std::string_view statement) {
    for (std::size_t at = 0; at < statement.size(); ++at) {
        if (statement[at] != '=') continue;
        const char before = at > 0 ? statement[at - 1] : '\0', after = at + 1 < statement.size() ? statement[at + 1] : '\0';
        if (after == '=' || after == '>' || before == '=' || before == '!' || before == '<' || before == '>') continue;
        if (before == '+' || before == '-' || before == '*') return std::pair{at - 1, std::size_t{2}};
        return std::pair{at, std::size_t{1}};
    }
    return std::nullopt;
}

}  // namespace

std::span<const mlibs::expr::Field> brain_fields() {
    using mlibs::expr::Kind;
    static const std::vector<mlibs::expr::Field> fields{
        {"time", Kind::f64, offset_of(&Brain::time)},           {"at_x", Kind::f64, offset_of(&Brain::at_x)},
        {"at_y", Kind::f64, offset_of(&Brain::at_y)},           {"at_z", Kind::f64, offset_of(&Brain::at_z)},
        {"velocity_x", Kind::f64, offset_of(&Brain::velocity_x)}, {"velocity_y", Kind::f64, offset_of(&Brain::velocity_y)},
        {"velocity_z", Kind::f64, offset_of(&Brain::velocity_z)}, {"near_x", Kind::f64, offset_of(&Brain::near_x)},
        {"near_y", Kind::f64, offset_of(&Brain::near_y)},       {"near_z", Kind::f64, offset_of(&Brain::near_z)},
        {"near_distance", Kind::f64, offset_of(&Brain::near_distance)}, {"move_x", Kind::f64, offset_of(&Brain::move_x)},
        {"move_z", Kind::f64, offset_of(&Brain::move_z)},       {"jump", Kind::boolean, offset_of(&Brain::jump)},
    };
    return fields;
}

std::expected<Behavior, std::vector<std::string>> read_behavior(const mlibs::json::Node& value) {
    std::vector<std::string> problems;
    Behavior out;
    out.name = value["name"].text().value_or("");
    if (!is_word(out.name)) problems.push_back(std::format("{}/name: a behaviour's name is a word (`patrol`), as an entity's `behavior` names it", value.pointer()));
    const auto fields = brain_fields();
    const auto known = [&](std::string_view name) { return std::ranges::contains(fields, name, &mlibs::expr::Field::name); };
    for (const auto& one : value["reads"].items()) {
        out.reads.emplace_back(one.text().value_or(""));
        if (!known(out.reads.back())) problems.push_back(std::format("{}: `{}` is no field of an entity's brain", one.pointer(), out.reads.back()));
    }
    for (const auto& one : value["writes"].items()) {
        out.writes.emplace_back(one.text().value_or(""));
        if (!std::ranges::contains(brain_outputs, out.writes.back())) problems.push_back(std::format("{}: a behaviour writes what its entity does: move_x, move_z, jump", one.pointer()));
    }
    const auto each = value["each"];
    out.each = std::string(each["$function"].text().value_or(each.text().value_or("")));
    if (out.each.empty()) problems.push_back(std::format("{}/each: what it does each step: `each(e) {{ e.move_x = … }}`", value.pointer()));
    if (!problems.empty()) return std::unexpected(std::move(problems));

    // Its parameter and its body: `each(e) { … }`, `function (e) { … }`, `(e) => { … }`.
    const std::string_view source = out.each;
    const std::size_t open = source.find('{'), close = source.rfind('}'), arrow = source.find("=>");
    if (open == std::string_view::npos || close == std::string_view::npos || close < open)
        return std::unexpected(std::vector<std::string>{"each: a function with a body in braces: `each(e) { e.move_x = 1; }`"});
    std::string_view head = source.substr(0, arrow != std::string_view::npos && arrow < open ? arrow : open);
    if (const auto left = head.find('('); left != std::string_view::npos) head = head.substr(left + 1, head.find(')', left) == std::string_view::npos ? 0 : head.find(')', left) - left - 1);
    const std::string self(trimmed(head));
    if (!is_word(self)) return std::unexpected(std::vector<std::string>{std::format("each: one parameter, the entity (`each(e)`), not `{}`", self)});
    const std::string_view body = source.substr(open + 1, close - open - 1);
    if (body.find('{') != std::string_view::npos || body.find('}') != std::string_view::npos)
        return std::unexpected(std::vector<std::string>{"each: assignments only — no blocks, `if`, loops or functions: choose with `?:`"});

    std::vector<mlibs::expr::Assignment> assignments;
    std::set<std::string, std::less<>> written;
    std::size_t start = 0;
    for (std::size_t at = 0; at <= body.size(); ++at) {
        if (at < body.size() && body[at] != ';') continue;  // a statement ends with `;` (an expression may span lines)
        const std::string_view statement = trimmed(body.substr(start, at - start));
        start = at + 1;
        if (statement.empty()) continue;
        for (const std::string_view word : {"const ", "let ", "var ", "if", "for", "while", "return", "function"})
            if (statement.starts_with(word))
                return std::unexpected(std::vector<std::string>{std::format("each: `{}`: assignments to `{}`'s outputs only, each an expression of its fields", statement, self)});
        const auto assigned = assignment_in(statement);
        const std::string_view target = assigned ? trimmed(statement.substr(0, assigned->first)) : std::string_view{};
        if (!assigned || !target.starts_with(self + ".") || !is_word(target.substr(self.size() + 1)))
            return std::unexpected(std::vector<std::string>{std::format("each: `{}`: an assignment to a field of `{}` (`{}.move_x = …`)", statement, self, self)});
        const std::string field(target.substr(self.size() + 1));
        std::string right(trimmed(statement.substr(assigned->first + assigned->second)));
        if (assigned->second == 2) right = std::format("{} {} ({})", target, statement[assigned->first], right);
        auto tree = mlibs::expr::parse(as_expression(right));
        if (!tree) return std::unexpected(std::vector<std::string>{std::format("each: `{}`: {}", statement, tree.error().text())});
        std::set<std::string, std::less<>> read;
        fields_read(tree->node(), self, read);
        for (const std::string& name : read)
            if (written.contains(name))
                return std::unexpected(std::vector<std::string>{std::format("each: `{}` reads `{}` after writing it: every assignment reads the entity as it was", statement, name)});
        if (written.contains(field)) return std::unexpected(std::vector<std::string>{std::format("each: `{}` is written twice", field)});
        written.insert(field);
        assignments.push_back({field, std::move(*tree)});
    }
    if (assignments.empty()) return std::unexpected(std::vector<std::string>{"each: it assigns nothing: `e.move_x = …`"});
    auto program = mlibs::expr::Program::compile(fields, assignments, self);
    if (!program) return std::unexpected(std::vector<std::string>{std::format("each: {}", program.error().text())});
    out.program = std::move(*program);
    for (const std::string& name : out.program.writes())
        if (!std::ranges::contains(brain_outputs, name)) problems.push_back(std::format("each: `{}` is read, never written: a behaviour writes move_x, move_z, jump", name));
    for (const std::string& name : out.program.writes())
        if (!std::ranges::contains(out.writes, name)) problems.push_back(std::format("each writes `{}`, which `writes` does not say", name));
    for (const std::string& name : out.program.reads())
        if (!std::ranges::contains(out.reads, name) && !std::ranges::contains(out.writes, name))
            problems.push_back(std::format("each reads `{}`, which `reads` does not say", name));
    if (!problems.empty()) return std::unexpected(std::move(problems));
    out.reads_near = std::ranges::any_of(out.program.reads(), [](const std::string& name) { return name.starts_with("near_"); });
    return out;
}

}  // namespace meng::dynamics::design
