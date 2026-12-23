// Declarative behaviours: compiling a *.behavior.xdef.ts's JSON into an
// mlibs.statechart chart and its action table (every state, event, operation
// and name checked, with its line; conditions as inputs of the chart, D-399),
// and running it as a canvas behaviour on the kernel's `Run` (CV1.4–CV1.5).
module omui.ui.canvas.kit;

import std;
import mcpplibs.os;
import omui.core;
import omui.view;
import mrender.vector;
import omui.expr;
import mlibs.xdef;
import mlibs.statechart;
import mlibs.ascii;
import omui.ui.canvas;
import :parts;
import :chart;

namespace omui {  // names this file uses unqualified, from their owner
using mlibs::log::warn;
}

namespace omui::world {

}  // namespace omui::world

namespace omui::kit {

namespace {

// ── what a behaviour can do and read ────────────────────────────────────

struct OpSpec {
    world::BehaviorOperation info;
    std::size_t              least, most;  // arguments
};

constexpr std::array<OpSpec, 17> op_specs{{
    {{"capture", "capture()", "In pointer_down: take the pointer until it is released (a press not captured goes on to the next behaviour, or pans)."}, 0, 0},
    {{"move", "move(target, delta)", "Move a node, or each of a list of keys, by a {x, y} of world units."}, 2, 2},
    {{"move_to", "move_to(target, x, y)", "Move a node's top-left corner to a world point."}, 3, 3},
    {{"resize", "resize(target, width, height)", "Set a node's size, world units."}, 3, 3},
    {{"raise", "raise(target)", "Put a node, or each of a list, above every other."}, 1, 1},
    {{"select", "select(target)", "Choose a node, or a list of them, alone."}, 1, 1},
    {{"add_to_selection", "add_to_selection(target)", "Add a node, or a list, to the selection."}, 1, 1},
    {{"toggle_selection", "toggle_selection(target)", "Take a chosen node out of the selection, or add one that is not."}, 1, 1},
    {{"clear_selection", "clear_selection()", "Choose nothing."}, 0, 0},
    {{"connect", "connect(from, to)", "Connect two nodes with an edge."}, 2, 2},
    {{"disconnect", "disconnect(from, to)", "Remove the edges between two nodes."}, 2, 2},
    {{"remove", "remove(target)", "Remove a node, or each of a list, with its edges."}, 1, 1},
    {{"commit", "commit(event, value?)", "Tell the canvas's listeners: the event, with the value (what scripts save on)."}, 1, 2},
    {{"set", "set(name, value)", "Remember a value: vars.<name>, until the canvas makes its behaviours again."}, 2, 2},
    {{"fit", "fit(target)", "Move the camera to show a node, a list of them, or `'all'` the scene, whole (on a spring)."}, 1, 1},
    {{"preset", "preset(name)", "Move the camera to one of the scene's named views (on a spring)."}, 1, 1},
    {{"zoom_to", "zoom_to(zoom)", "Zoom about the view's centre to screen pixels per world unit: 1 is 1:1 (on a spring)."}, 1, 1},
}};

constexpr auto operation_list = [] {
    std::array<world::BehaviorOperation, op_specs.size()> out{};
    for (std::size_t i = 0; i < op_specs.size(); ++i) out[i] = op_specs[i].info;
    return out;
}();

// The names each place's expressions see.
constexpr std::array<std::string_view, 11> pointer_names{"pointer", "press", "delta", "travel", "hit", "over", "mods", "selection", "zoom", "vars", "state"};
constexpr std::array<std::string_view, 8>  tap_names{"pointer", "hit", "over", "mods", "selection", "zoom", "vars", "state"};
// A key during a gesture also sees the gesture (Esc puts a drag back); outside one, they are null.
constexpr std::array<std::string_view, 10> key_names{"key", "mods", "hit", "press", "delta", "travel", "selection", "zoom", "vars", "state"};
constexpr std::array<std::string_view, 12> entry_names{"pointer", "press", "delta", "travel", "hit", "over", "mods", "key", "selection", "zoom", "vars", "state"};
constexpr std::array<std::string_view, 5>  action_when_names{"node", "selection", "zoom", "vars", "state"};
constexpr std::array<std::string_view, 6>  action_names{"node", "args", "selection", "zoom", "vars", "state"};

constexpr std::array<std::string_view, 7> behavior_keys{"on", "initial", "priority", "doc", "vars", "states", "actions"};
constexpr std::array<std::string_view, 8> state_keys{"entry", "exit", "on", "states", "initial", "parallel", "doc", "at"};
constexpr std::array<std::string_view, 3> var_types{"number", "boolean", "choice(a, b, …)"};
constexpr std::array<std::string_view, 3> transition_keys{"when", "to", "do"};
constexpr std::array<std::string_view, 6> action_keys{"effect", "answer", "args", "when", "do", "doc"};
constexpr std::array<std::string_view, 12> arg_types{"f64", "f32", "i64", "i32", "bool", "string", "list<string>", "any", "point", "rect", "size", "color"};
constexpr std::array<std::string_view, 4> effect_names{"read", "reversible", "irreversible", "external"};

std::span<const std::string_view> names_for(Event e) {
    switch (e) {
        case Event::tap: return tap_names;
        case Event::key: return key_names;
        default: return pointer_names;
    }
}

// Edits from a to b, swaps of neighbours one edit (optimal string alignment).
std::size_t distance(std::string_view a, std::string_view b) {
    const std::size_t w = b.size() + 1;
    std::vector<std::size_t> d((a.size() + 1) * w);
    for (std::size_t i = 0; i <= a.size(); ++i) d[i * w] = i;
    for (std::size_t j = 0; j <= b.size(); ++j) d[j] = j;
    for (std::size_t i = 1; i <= a.size(); ++i)
        for (std::size_t j = 1; j <= b.size(); ++j) {
            std::size_t v = std::min({d[(i - 1) * w + j] + 1, d[i * w + j - 1] + 1, d[(i - 1) * w + j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1)});
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) v = std::min(v, d[(i - 2) * w + j - 2] + 1);
            d[i * w + j] = v;
        }
    return d[a.size() * w + b.size()];
}

template <class Range>
std::string did_you_mean(std::string_view name, const Range& options, std::string_view what) {
    std::string_view best;
    std::size_t d = std::min(std::max<std::size_t>(1, name.size() / 3) + 1, name.size());
    for (const auto& o : options)
        if (const std::size_t x = distance(name, o); x < d) {
            d = x;
            best = o;
        }
    if (!best.empty()) return std::format("did you mean `{}`?", best);
    std::string all;
    for (const auto& o : options) all += std::format("{}`{}`", all.empty() ? "" : ", ", std::string_view(o));
    return all.empty() ? std::string{} : std::format("the {} are {}", what, all);
}

// A behaviour's name: what `behaviors` lists (`name:args`), so no colon.
bool behavior_name(std::string_view s) {
    if (s.empty() || !(s[0] >= 'a' && s[0] <= 'z')) return false;
    return std::ranges::all_of(s, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'; });
}

std::string_view type_name(Tree::Type t) {
    switch (t) {
        case Tree::Type::table: return "a table";
        case Tree::Type::array: return "a list";
        case Tree::Type::text: return "a string";
        case Tree::Type::integer: return "an integer";
        case Tree::Type::real: return "a number";
        case Tree::Type::boolean: return "a boolean";
        default: return "a date";
    }
}

// ── compiling ────────────────────────────────────────────────────────────

struct Compiler {
    std::string              file;
    world::BehaviorProblems& out;
    const NativeKind*        native = nullptr;  // the behaviour's, when its name is a built-in's: its operations and fields

    void error(const Tree* n, std::string message, std::string hint = {}) {
        out.push_back({.file = file, .line = n ? static_cast<std::size_t>(n->line) : 0, .column = n ? static_cast<std::size_t>(n->column) : 0, .at = n ? n->pointer : std::string(), .message = std::move(message), .hint = std::move(hint)});
    }

    template <std::size_t N>
    void only(const Tree& t, const std::array<std::string_view, N>& keys, std::string_view where) {
        for (std::size_t i = 0; i < t.keys.size(); ++i)
            if (std::ranges::find(keys, t.keys[i]) == keys.end())
                error(&t.items[i], std::format("{} has no key `{}`", where, t.keys[i]), did_you_mean(t.keys[i], keys, "keys"));
    }

    const Tree* table(const Tree* n, std::string_view what) {
        if (!n) return nullptr;
        if (n->type == Tree::Type::table) return n;
        error(n, std::format("{} is a table, not {}", what, type_name(n->type)));
        return nullptr;
    }

    std::optional<std::string> text(const Tree* n, std::string_view what) {
        if (!n) return std::nullopt;
        if (n->type == Tree::Type::text) return n->text;
        error(n, std::format("{} is a string, not {}", what, type_name(n->type)));
        return std::nullopt;
    }

    // Every call in it is one of the expression language's functions, and
    // every name it reads is one the place offers.
    bool check(const mlibs::expr::Node& node, const Tree* at, std::span<const std::string_view> names, std::string_view where) {
        bool ok = true;
        if (node.op == mlibs::expr::Op::call && std::ranges::find(expr::functions(), node.name) == expr::functions().end()) {
            error(at, std::format("{}: `{}` is not a function of expressions", where, node.name), did_you_mean(node.name, expr::functions(), "functions"));
            ok = false;
        }
        const bool own_field = native && std::ranges::any_of(native->fields, [&](const FieldInfo& field) { return field.name == node.name; });
        if (node.op == mlibs::expr::Op::ref && std::ranges::find(names, node.name) == names.end() && !own_field) {
            error(at, std::format("{}: there is no `{}` here", where, node.name), did_you_mean(node.name, names, "names here"));
            ok = false;
        }
        for (const auto& a : node.args) ok = check(*a, at, names, where) && ok;
        return ok;
    }

    std::optional<mlibs::expr::Expr> parse(const Tree* n, std::string_view where) {
        auto e = mlibs::expr::parse(n->text);
        if (!e) {
            // The column inside the string, past its opening quote.
            out.push_back({.file = file, .line = static_cast<std::size_t>(n->line), .column = static_cast<std::size_t>(n->column + 1) + e.error().at, .at = n->pointer, .message = std::format("{}: {}", where, e.error().message), .hint = e.error().hint});
            return std::nullopt;
        }
        return std::move(*e);
    }

    std::optional<mlibs::expr::Expr> condition(const Tree* n, std::span<const std::string_view> names, std::string_view where) {
        auto s = text(n, where);
        if (!s) return std::nullopt;
        auto e = parse(n, where);
        if (!e || !check(e->node(), n, names, where)) return std::nullopt;
        return e;
    }

    // `do`: an operation, or a list of them.
    std::vector<Step> steps(const Tree* n, std::span<const std::string_view> names, std::string_view where, bool may_capture) {
        std::vector<Step> out_steps;
        if (!n) return out_steps;
        std::vector<const Tree*> items;
        if (n->type == Tree::Type::text) items.push_back(n);
        else if (n->type == Tree::Type::array)
            for (const Tree& i : n->items) items.push_back(&i);
        else {
            error(n, std::format("{} is an operation or a list of them, not {}", where, type_name(n->type)), "do: [\"capture()\", \"select(hit.node)\"]");
            return out_steps;
        }
        for (const Tree* item : items) {
            if (item->type != Tree::Type::text) {
                error(item, std::format("{}: an operation is a string, not {}", where, type_name(item->type)));
                continue;
            }
            auto e = parse(item, where);
            if (!e) continue;
            const mlibs::expr::Node& call = e->node();
            if (call.op != mlibs::expr::Op::call) {
                error(item, std::format("{}: `{}` is not an operation", where, item->text), "an operation is a call: `move(hit.node, delta.world)`");
                continue;
            }
            const auto found = std::ranges::find(op_specs, std::string_view(call.name), [](const OpSpec& o) { return o.info.name; });
            if (found == op_specs.end()) {
                // One of its native part's (a built-in's computations).
                if (native) {
                    const auto own = std::ranges::find(native->operations, std::string_view(call.name), [](const NativeOperation& o) { return o.info.name; });
                    if (own != native->operations.end()) {
                        if (call.args.size() < own->least || call.args.size() > own->most) {
                            error(item, std::format("{}: `{}` takes {} argument{}, not {}", where, call.name,
                                                    own->least == own->most ? std::format("{}", own->least) : std::format("{} to {}", own->least, own->most),
                                                    own->most == 1 ? "" : "s", call.args.size()),
                                  std::string(own->info.signature));
                            continue;
                        }
                        Step st{Op::capture, static_cast<std::uint16_t>(own - native->operations.begin()), {}, {}, item->text, item->line};
                        bool ok = true;
                        for (const auto& a : call.args) {
                            ok = check(*a, item, names, where) && ok;
                            st.args.emplace_back(a);
                            st.quick.push_back(quick_field(*a));
                        }
                        if (ok) out_steps.push_back(std::move(st));
                        continue;
                    }
                }
                std::vector<std::string_view> all;
                for (const OpSpec& o : op_specs) all.push_back(o.info.name);
                if (native)
                    for (const NativeOperation& o : native->operations) all.push_back(o.info.name);
                error(item, std::format("{}: `{}` is not an operation of a canvas behaviour", where, call.name), did_you_mean(call.name, all, "operations"));
                continue;
            }
            if (call.args.size() < found->least || call.args.size() > found->most) {
                error(item, std::format("{}: `{}` takes {} argument{}, not {}", where, call.name,
                                        found->least == found->most ? std::format("{}", found->least) : std::format("{} or {}", found->least, found->most),
                                        found->most == 1 ? "" : "s", call.args.size()),
                      std::string(found->info.signature));
                continue;
            }
            const Op op = static_cast<Op>(found - op_specs.begin());
            if (op == Op::capture && !may_capture) {
                error(item, std::format("{}: `capture()` is for a pointer_down transition", where), "a press is taken when it begins");
                continue;
            }
            Step st{op, std::nullopt, {}, {}, item->text, item->line};
            bool ok = true;
            for (const auto& a : call.args) {
                ok = check(*a, item, names, where) && ok;
                st.args.emplace_back(a);
                st.quick.push_back(quick_field(*a));
            }
            if (ok) out_steps.push_back(std::move(st));
        }
        return out_steps;
    }

    // ── conditions as the chart's inputs (D-399) ──

    // What the conditions read: the record's fields (a text field with the names it is compared with) and the
    // declared variables.
    struct Usage {
        std::vector<bool>                     used;   // by field: the record's, then the native part's
        std::vector<std::vector<std::string>> names;
    };
    Usage                                            usage;
    std::vector<std::pair<std::string, sc::InputId>> vars;  // declared, as `vars.<name>`
    sc::Builder*                                     builder = nullptr;

    static std::optional<std::string> dotted(const mlibs::expr::Node& node) {
        if (node.op == mlibs::expr::Op::ref) return node.name;
        if (node.op == mlibs::expr::Op::member)
            if (auto base = dotted(*node.args[0])) return *base + "." + node.name;
        return std::nullopt;
    }
    // A field by name — the record's, then the native part's past them — and what it is.
    std::optional<std::size_t> field_named(std::string_view name) const {
        for (std::size_t i = 0; i < fields.size(); ++i)
            if (fields[i].name == name) return i;
        if (native)
            for (std::size_t i = 0; i < native->fields.size(); ++i)
                if (native->fields[i].name == name) return fields.size() + i;
        return std::nullopt;
    }
    const FieldInfo& info(std::size_t field) const { return field < fields.size() ? fields[field] : native->fields[field - fields.size()]; }
    // An operation's argument that is one of the record's numbers or truths, by its field (read without a value built).
    std::optional<std::uint16_t> quick_field(const mlibs::expr::Node& node) const {
        const auto name = dotted(node);
        const auto field = name ? field_named(*name) : std::nullopt;
        if (!field || *field >= fields.size() || fields[*field].kind == sc::InputKind::choice) return std::nullopt;
        // `hit` and `over` alone are whether there is one in a condition, the thing itself in an argument.
        if (*field == static_cast<std::size_t>(Field::hit) || *field == static_cast<std::size_t>(Field::over)) return std::nullopt;
        return static_cast<std::uint16_t>(*field);
    }
    std::size_t field_count() const { return fields.size() + (native ? native->fields.size() : 0); }
    void use(std::size_t field, std::string_view name = {}, bool named = false) {
        usage.used[field] = true;
        if (named && !std::ranges::contains(usage.names[field], name)) usage.names[field].emplace_back(name);
    }
    static bool text_literal(const mlibs::expr::Node& node) { return node.op == mlibs::expr::Op::literal && node.value.type() == mlibs::expr::Scalar::Type::text; }
    static bool null_literal(const mlibs::expr::Node& node) { return node.op == mlibs::expr::Op::literal && node.value.type() == mlibs::expr::Scalar::Type::null; }

    // A condition as the chart reads it: each name a field of the event's record or a declared variable (`hit != null`
    // is `hit`, a text field alone is `<field> != ''`, `size(selection)` is `selection.count`). What a chart cannot
    // read is refused here, at the condition's line, with what to write instead.
    std::optional<mlibs::expr::Expr> record(const mlibs::expr::Node& node, bool truth, std::span<const std::string_view> names, const Tree* at, std::string_view where) {
        using mlibs::expr::Op;
        using mlibs::expr::Expr;
        const auto refuse = [&](std::string message, std::string hint = {}) -> std::optional<Expr> {
            error(at, std::format("{}: {}", where, std::move(message)), std::move(hint));
            return std::nullopt;
        };
        if (const auto name = dotted(node)) {
            // A field of the native part's (a built-in's own: `handle`, `panel`).
            if (const auto field = field_named(*name); field && *field >= fields.size()) {
                use(*field);
                return mlibs::expr::ref(*name);
            }
            const std::string_view root = std::string_view(*name).substr(0, name->find('.'));
            if (!std::ranges::contains(names, root)) return refuse(std::format("there is no `{}` here", root), did_you_mean(root, names, "names here"));
            if (root == "state") return refuse("a condition does not read `state`", "put the transition in the state it is for: a state's `on` holds in its children too");
            if (root == "vars" && *name != "vars.args") {
                const auto declared = std::ranges::find(vars, *name, [](const auto& one) { return "vars." + one.first; });
                if (declared == vars.end()) return refuse(std::format("`{}` is not declared", *name), std::format("a condition reads the variables `vars` declares: vars: {{ {}: \"number\" }}", name->size() > 5 ? name->substr(5) : "x"));
                if (truth && builder->kind(declared->second) == sc::InputKind::choice) return mlibs::expr::make(Op::ne, {mlibs::expr::ref(*name), Expr(std::int64_t{0})});
                return mlibs::expr::ref(*name);
            }
            const auto field = field_named(*name);
            if (!field) {
                std::vector<std::string_view> all;
                for (std::size_t i = 0; i < field_count(); ++i) all.push_back(info(i).name);
                return refuse(std::format("`{}` is not a field a condition reads", *name), did_you_mean(*name, all, "fields"));
            }
            use(*field);
            if (truth && info(*field).kind == sc::InputKind::choice) {
                use(*field, "", true);
                return mlibs::expr::make(Op::ne, {mlibs::expr::ref(*name), Expr(std::string())});
            }
            return mlibs::expr::ref(*name);
        }
        switch (node.op) {
            case Op::literal:
                if (node.value.type() == mlibs::expr::Scalar::Type::null) return refuse("`null` is compared with `hit` or `over`", "hit != null");
                return Expr(node.value);
            case Op::eq:
            case Op::ne: {
                // With null: whether there is a hit (a text field: whether it is empty).
                for (std::size_t side = 0; side < 2; ++side) {
                    if (!null_literal(*node.args[1 - side])) continue;
                    const auto name = dotted(*node.args[side]);
                    const auto field = name ? field_named(*name) : std::nullopt;
                    if (field && info(*field).kind == sc::InputKind::number)
                        return refuse("only `hit`, `over` and a text field are compared with `null`", "hit != null");
                    auto inner = record(*node.args[side], true, names, at, where);  // a name that is no field: said there
                    if (!inner) return std::nullopt;
                    return node.op == Op::ne ? std::move(*inner) : mlibs::expr::make(Op::not_, {std::move(*inner)});
                }
                // With a name: a text field's names are the ones it is compared with.
                for (std::size_t side = 0; side < 2; ++side) {
                    if (!text_literal(*node.args[1 - side])) continue;
                    const auto name = dotted(*node.args[side]);
                    const auto field = name ? field_named(*name) : std::nullopt;
                    if (!field || info(*field).kind != sc::InputKind::choice) continue;  // a variable's names are its own
                    std::string text(node.args[1 - side]->value.as_string());
                    if (*field == static_cast<std::size_t>(Field::key) && !text.empty()) {
                        // A key by its name as omui writes it (an alias the parser takes, `Esc`, is the same key).
                        const auto key = parse_key(text);
                        if (!key) return refuse(std::format("`{}` is not a key", text), "a key's name as omui writes it: `Escape`, `A`, `F5`, `PageUp`");
                        text = std::string(omui::name(*key));
                    }
                    auto inner = record(*node.args[side], false, names, at, where);
                    if (!inner) return std::nullopt;
                    use(*field, text, true);
                    return mlibs::expr::make(node.op, {side == 0 ? std::move(*inner) : Expr(text), side == 0 ? Expr(text) : std::move(*inner)});
                }
                break;
            }
            case Op::call: {
                if (node.name == "size" && node.args.size() == 1 && dotted(*node.args[0]) == "selection") {
                    if (!std::ranges::contains(names, std::string_view("selection"))) return refuse("there is no `selection` here");
                    use(static_cast<std::size_t>(Field::selection_count));
                    return mlibs::expr::ref("selection.count");
                }
                constexpr std::array<std::string_view, 9> computed{"min", "max", "clamp", "abs", "floor", "ceil", "round", "sqrt", "int"};
                if (!std::ranges::contains(computed, node.name))
                    return refuse(std::format("`{}()` is not read in a condition", node.name), "a condition compares the event's fields: `size(selection)`, `min`, `max`, `clamp`, `abs` and arithmetic");
                break;
            }
            case Op::list:
            case Op::map:
            case Op::index:
            case Op::in:
            case Op::has: return refuse("a condition compares the event's fields, not lists or maps", "size(selection) > 1");
            default: break;
        }
        const bool operands_are_truths = node.op == Op::and_ || node.op == Op::or_ || node.op == Op::not_;
        std::vector<Expr> args;
        for (std::size_t i = 0; i < node.args.size(); ++i) {
            auto one = record(*node.args[i], operands_are_truths || (node.op == Op::select && i == 0), names, at, where);
            if (!one) return std::nullopt;
            args.push_back(std::move(*one));
        }
        return mlibs::expr::make(node.op, std::move(args), node.name);
    }

    // ── a behaviour ──

    struct Pending {
        sc::StateId                      from{};
        std::optional<sc::StateId>       to;  // none: internal
        Event                            event = Event::tap;
        std::optional<mlibs::expr::Expr> when;
        std::string                      source;
        const Tree*                      at = nullptr;
        std::vector<Step>                steps;
    };
    struct Declared {
        std::string  name;
        sc::StateId  id{};
        const Tree*  tree = nullptr;
    };

    // The states under `parent` (a table of them), made on the builder, with their children; names unique in the behaviour.
    void declare(const Tree& table, sc::StateId parent, std::vector<Declared>& out) {
        for (std::size_t i = 0; i < table.keys.size(); ++i) {
            const std::string& name = table.keys[i];
            const Tree* st = this->table(&table.items[i], std::format("state `{}`", name));
            if (!mlibs::ascii::snake_name(name))
                error(&table.items[i], std::format("`{}` is not a state name", name),
                      "lower case, digits and _, a letter first");
            if (std::ranges::contains(out, name, &Declared::name)) {
                error(&table.items[i], std::format("the state `{}` is named twice", name), "a state's name is unique in its behaviour: transitions name it");
                continue;
            }
            const bool parallel = st && st->get("parallel") && st->get("parallel")->type == Tree::Type::boolean && st->get("parallel")->boolean;
            if (st && st->get("parallel") && st->get("parallel")->type != Tree::Type::boolean) error(st->get("parallel"), std::format("state `{}`'s `parallel` is true or false", name));
            const sc::StateId id = parallel ? builder->parallel(name, parent) : builder->state(name, parent);
            out.push_back({name, id, st});
            if (!st) continue;
            if (const Tree* children = this->table(st->get("states"), std::format("state `{}`'s `states`", name))) {
                const std::size_t first = out.size();
                declare(*children, id, out);
                if (const Tree* init = st->get("initial")) {
                    if (parallel) error(init, std::format("state `{}` is parallel: it enters all its children", name), "leave `initial` out");
                    else if (auto child = text(init, std::format("state `{}`'s `initial`", name))) {
                        std::vector<std::string_view> mine;
                        for (std::size_t k = first; k < out.size(); ++k)
                            if (builder->parent(out[k].id) == id) mine.push_back(out[k].name);
                        if (!std::ranges::contains(mine, std::string_view(*child)))
                            error(init, std::format("state `{}` begins in `{}`, which is not one of its children", name, *child), did_you_mean(*child, mine, "children"));
                        else builder->initial(id, std::ranges::find(out, *child, &Declared::name)->id);
                    }
                } else if (!parallel && first < out.size()) {
                    error(st, std::format("state `{}` has states but no `initial`", name), std::format("initial: \"{}\"", out[first].name));
                }
                if (parallel && first == out.size()) error(st, std::format("state `{}` is parallel without children", name), "give it the regions it runs side by side");
            } else if (st->get("initial")) {
                error(st->get("initial"), std::format("state `{}` has an `initial` but no `states`", name));
            } else if (parallel) {
                error(st, std::format("state `{}` is parallel without children", name), "give it `states`: the regions it runs side by side");
            }
        }
    }

    std::optional<Chart> behavior(std::string_view name, const Tree& t) {
        const std::size_t before = out.size();
        native = native_of(name);
        Chart c;
        c.name = std::string(name);
        c.file = file;
        const std::string where = std::format("behaviour `{}`", name);
        if (!behavior_name(name))
            error(&t, std::format("`{}` is not a behaviour name", name), "lower case, digits, `-`, `_` and `.`, a letter first: canvases name it in `behaviors`");
        only(t, behavior_keys, where);
        if (auto on = text(t.get("on"), std::format("{}'s `on`", where)); on && *on != "canvas")
            error(t.get("on"), std::format("{} is on `{}`: only canvases have behaviours", where, *on), "on: \"canvas\"");
        if (auto doc = text(t.get("doc"), "`doc`")) c.doc = *doc;
        if (const Tree* p = t.get("priority")) {
            if (p->type == Tree::Type::integer && std::abs(p->number) < 1e6) c.priority = static_cast<int>(p->number);
            else error(p, std::format("{}'s `priority` is a whole number", where), "presses are offered from the highest: canvas-kit's select is 30, drag 40, connect 50, resize 60, minimap 100");
        }
        sc::Builder chart;
        builder = &chart;
        usage = {std::vector<bool>(field_count()), std::vector<std::vector<std::string>>(field_count())};
        vars.clear();
        for (std::size_t e = 0; e < event_names.size(); ++e) c.events[e] = chart.event(event_names[e]);
        // Variables a condition reads: `vars: { mode: "choice(pan, draw)", step: "number", on: "boolean" }`.
        if (const Tree* declared = table(t.get("vars"), std::format("{}'s `vars`", where)))
            for (std::size_t i = 0; i < declared->keys.size(); ++i) {
                const std::string& var = declared->keys[i];
                auto type = text(&declared->items[i], std::format("variable `{}`", var));
                if (!mlibs::ascii::snake_name(var) || var == "args") {
                    error(&declared->items[i], std::format("`{}` is not a variable's name", var), var == "args" ? "`vars.args` holds what follows the behaviour's name in `behaviors`" : "lower case, digits and _, a letter first");
                    continue;
                }
                if (!type) continue;
                const std::string input = "vars." + var;
                if (*type == "number") vars.emplace_back(var, chart.number(input));
                else if (*type == "boolean") vars.emplace_back(var, chart.boolean(input));
                else if (type->starts_with("choice(") && type->ends_with(")")) {
                    std::vector<std::string> names;
                    for (auto part : std::views::split(std::string_view(*type).substr(7, type->size() - 8), ',')) {
                        std::string_view one(part.begin(), part.end());
                        while (!one.empty() && one.front() == ' ') one.remove_prefix(1);
                        while (!one.empty() && one.back() == ' ') one.remove_suffix(1);
                        if (!one.empty()) names.emplace_back(one);
                    }
                    if (names.empty()) error(&declared->items[i], std::format("variable `{}`: a choice names what it can be", var), "choice(pan, draw)");
                    else vars.emplace_back(var, chart.choice(input, std::move(names)));
                } else {
                    error(&declared->items[i], std::format("variable `{}`: `{}` is not a type", var, *type), did_you_mean(*type, var_types, "types"));
                }
            }
        // States: first their names (transitions name each other), then what they do.
        std::vector<Declared> states;
        const Tree* top = table(t.get("states"), std::format("{}'s `states`", where));
        if (top) declare(*top, sc::root, states);
        std::vector<std::string_view> state_names;
        for (const Declared& one : states) state_names.push_back(one.name);
        if (const Tree* init = t.get("initial")) {
            if (auto s = text(init, std::format("{}'s `initial`", where))) {
                const auto at = std::ranges::find(states, *s, &Declared::name);
                if (at == states.end() || chart.parent(at->id) != sc::root) {
                    std::vector<std::string_view> tops;
                    for (const Declared& one : states)
                        if (chart.parent(one.id) == sc::root) tops.push_back(one.name);
                    error(init, std::format("{} begins in `{}`, which is not one of its states", where, *s), did_you_mean(*s, tops, "states"));
                } else {
                    chart.initial(sc::root, at->id);
                }
            }
        } else if (!states.empty()) {
            error(&t, std::format("{} has states but no `initial`", where), std::format("initial: \"{}\"", states.front().name));
        }
        std::vector<Pending> pending;
        c.entry.resize(states.size() + 1);
        c.exit.resize(states.size() + 1);
        for (const Declared& state : states) {
            const Tree* st = state.tree;
            if (!st) continue;
            const std::string sw = std::format("state `{}`", state.name);
            only(*st, state_keys, sw);
            c.entry[state.id.index] = steps(st->get("entry"), entry_names, sw + "'s entry", false);
            c.exit[state.id.index] = steps(st->get("exit"), entry_names, sw + "'s exit", false);
            if (auto doc = st->get("doc")) (void)text(doc, sw + "'s `doc`");
            // Where a designer draws it: read by no canvas.
            if (const Tree* place = st->get("at"); place && !(place->type == Tree::Type::array && place->items.size() == 2 &&
                                                                std::ranges::all_of(place->items, [](const Tree& one) { return one.type == Tree::Type::integer || one.type == Tree::Type::real; })))
                error(place, sw + "'s `at` is two numbers: where a designer draws it", "at: [120, 40]");
            const Tree* on = table(st->get("on"), sw + "'s `on`");
            if (!on) continue;
            for (std::size_t k = 0; k < on->keys.size(); ++k) {
                const auto ev = std::ranges::find(event_names, on->keys[k]);
                if (ev == event_names.end()) {
                    error(&on->items[k], std::format("{} has no event `{}`", sw, on->keys[k]), did_you_mean(on->keys[k], event_names, "events"));
                    continue;
                }
                const auto e = static_cast<Event>(ev - event_names.begin());
                const std::string tw = std::format("{} on {}", sw, *ev);
                std::vector<const Tree*> list;
                const Tree& v = on->items[k];
                if (v.type == Tree::Type::table) list.push_back(&v);
                else if (v.type == Tree::Type::array)
                    for (const Tree& x : v.items) list.push_back(&x);
                for (const Tree* x : list) {
                    if (x->type != Tree::Type::table) {
                        error(x, std::format("{}: a transition is a table, not {}", tw, type_name(x->type)), "{ when: \"…\", to: \"…\", do: [\"…\"] }");
                        continue;
                    }
                    only(*x, transition_keys, tw);
                    Pending one{.from = state.id, .event = e};
                    if (const Tree* w = x->get("when")) {
                        const std::string ww = tw + "'s `when`";
                        if (auto s = text(w, ww)) {
                            if (auto parsed = parse(w, ww)) {
                                // A condition the chart cannot read is a problem; its transition is checked on.
                                one.when = record(parsed->node(), true, names_for(e), w, ww);
                                one.source = *s;
                                one.at = w;
                            }
                        }
                    }
                    if (auto to = text(x->get("to"), tw + "'s `to`")) {
                        const auto at = std::ranges::find(states, *to, &Declared::name);
                        if (at == states.end()) error(x->get("to"), std::format("{} goes to `{}`, which is not one of its states", tw, *to), did_you_mean(*to, state_names, "states"));
                        else one.to = at->id;
                    }
                    one.steps = steps(x->get("do"), names_for(e), tw, e == Event::pointer_down);
                    pending.push_back(std::move(one));
                }
                if (list.empty()) error(&v, std::format("{} is a transition or a list of them, not {}", tw, type_name(v.type)));
            }
        }
        if (const Tree* actions = table(t.get("actions"), std::format("{}'s `actions`", where)))
            for (std::size_t i = 0; i < actions->keys.size(); ++i) {
                const std::string aw = std::format("action `{}`", actions->keys[i]);
                const Tree* a = table(&actions->items[i], aw);
                if (!a) continue;
                only(*a, action_keys, aw);
                ActionDef d;
                d.name = actions->keys[i];
                if (!mlibs::ascii::snake_name(d.name))
                    error(&actions->items[i], std::format("`{}` is not an action name", d.name),
                          "lower case, digits and _, a letter first");
                if (d.name == "focus") error(&actions->items[i], "`focus` is the canvas's own action on every node", "name it after what it does");
                if (auto doc = text(a->get("doc"), aw + "'s `doc`")) d.doc = *doc;
                if (auto eff = text(a->get("effect"), aw + "'s `effect`")) {
                    if (auto parsed = spec::parse_effect(*eff)) d.effect = *parsed;
                    else error(a->get("effect"), std::format("{}: `{}` is not an effect", aw, *eff), did_you_mean(*eff, effect_names, "effects"));
                }
                if (auto ans = text(a->get("answer"), aw + "'s `answer`")) d.answer = *ans;
                if (spec::requires_answer(d.effect) && d.answer.empty())
                    error(&actions->items[i], std::format("{} is {}, so it states the answer that confirms it (S-1)", aw, spec::name(d.effect)), "answer: \"yes\"");
                if (const Tree* args = table(a->get("args"), aw + "'s `args`"))
                    for (std::size_t k = 0; k < args->keys.size(); ++k) {
                        auto type = text(&args->items[k], std::format("{}'s argument `{}`", aw, args->keys[k]));
                        if (!type) continue;
                        if (std::ranges::find(arg_types, *type) == arg_types.end())
                            error(&args->items[k], std::format("{}: `{}` is not a type", aw, *type), did_you_mean(*type, arg_types, "types"));
                        d.args.emplace_back(args->keys[k], *type);
                    }
                std::ranges::sort(d.args);  // by name, as the catalogue lists them
                if (const Tree* w = a->get("when")) d.when = condition(w, action_when_names, aw + "'s `when`");
                d.steps = steps(a->get("do"), action_names, aw, false);
                if (!a->get("do")) error(a, std::format("{} does nothing", aw), "do: [\"move(node.key, {'x': args.dx, 'y': args.dy})\"]");
                c.actions.push_back(std::move(d));
            }
        if (states.empty() && c.actions.empty()) error(&t, std::format("{} has neither states nor actions", where));
        if (out.size() != before) return std::nullopt;
        // The record's fields the conditions read, as inputs: a text field a choice among its names.
        for (std::size_t i = 0; i < field_count(); ++i) {
            if (!usage.used[i]) continue;
            const FieldInfo& one = info(i);
            const sc::InputId input = one.kind == sc::InputKind::boolean ? chart.boolean(one.name)
                                    : one.kind == sc::InputKind::choice  ? chart.choice(one.name, usage.names[i])
                                                                         : chart.number(one.name);
            c.reads.push_back({static_cast<std::uint16_t>(i), input});
        }
        // The transitions, in the file's order (each state's, the first that holds is taken), their conditions
        // lowered to comparisons where they are only that and compiled otherwise.
        for (Pending& one : pending) {
            sc::Transition transition{.from = one.from, .to = one.to.value_or(one.from), .on = c.events[static_cast<std::size_t>(one.event)], .internal = !one.to};
            if (one.when) {
                auto condition = chart.condition(*one.when, one.source);
                if (!condition) {
                    error(one.at, std::format("`when`: {}", condition.error().message), std::string(condition.error().way()));
                    continue;
                }
                transition.when = std::move(*condition);
            }
            chart.transition(std::move(transition));
            c.steps.push_back(std::move(one.steps));
        }
        if (out.size() != before) return std::nullopt;
        if (states.empty()) {
            // Actions alone: a chart of one state that answers nothing.
            (void)chart.state("idle");
            c.entry.resize(2);
            c.exit.resize(2);
        }
        auto built = chart.build();
        if (!built) {
            error(&t, std::format("{}: {}", where, built.error().message), std::string(built.error().way()));
            return std::nullopt;
        }
        c.chart = std::move(*built);
        c.vars = std::move(vars);
        if (native) c.native_fields = native->fields;
        return c;
    }
};

// ── running ──────────────────────────────────────────────────────────────

Value point(double x, double y) { return Value{}.set("x", Value(x)).set("y", Value(y)); }

Value pointer_value(const PointerInput& in) {
    std::string_view button = "none";
    switch (in.button) {
        case MouseButton::left: button = "left"; break;
        case MouseButton::right: button = "right"; break;
        case MouseButton::middle: button = "middle"; break;
        default: break;
    }
    return Value{}
        .set("x", Value(in.screen.x))
        .set("y", Value(in.screen.y))
        .set("world", point(in.world[0], in.world[1]))
        .set("button", Value(button))
        .set("clicks", Value(static_cast<int>(in.clicks)));
}

// What a pointer is over; with `inside`, the keys of the nodes lying wholly
// on it too, bottom to top (a frame dragged with what is on it), and `group`:
// its own key and theirs (what a drag of it moves).
Value hit_value(const Scene& s, const std::optional<world::Hit>& hit, bool inside = false) {
    if (!hit || !s.valid(hit->node)) return {};
    Value v = Value{}.set("node", Value(s.key(hit->node))).set("kind", Value(s.kind_name(hit->node))).set("title", Value(hit->title));
    if (inside) {
        const WorldRect r = s.rect(hit->node);
        std::vector<NodeRef> under;
        s.query(r, under);
        Value::List keys, group{Value(s.key(hit->node))};
        for (NodeRef n : under) {
            if (n == hit->node) continue;
            const WorldRect q = s.rect(n);
            if (q.x >= r.x && q.y >= r.y && q.right() <= r.right() && q.bottom() <= r.bottom()) keys.emplace_back(s.key(n)), group.emplace_back(s.key(n));
        }
        v.set("inside", Value(std::move(keys))).set("group", Value(std::move(group)));
    }
    return v;
}

Value mods_value(Modifiers m) {
    return Value{}
        .set("shift", Value(m.has(Modifier::shift)))
        .set("ctrl", Value(m.has(Modifier::ctrl)))
        .set("alt", Value(m.has(Modifier::alt)))
        .set("meta", Value(m.has(Modifier::meta)))
        .set("mod", Value(m.has(primary_modifier())));
}

Value node_value(const Scene& s, NodeRef n) {
    const WorldRect r = s.rect(n);
    return Value{}
        .set("key", Value(s.key(n)))
        .set("kind", Value(s.kind_name(n)))
        .set("x", Value(r.x))
        .set("y", Value(r.y))
        .set("width", Value(r.width))
        .set("height", Value(r.height));
}

// Where a behaviour's compiled file is, for every canvas running it: loaded again, the new one is put here.
struct Source {
    std::shared_ptr<const Chart> chart;
};

// The run keeps no taken list (its effects say what happened) and room for a gesture's effects.
constexpr sc::RunOptions run_options{.taken = 0, .effects = 256};

class Declarative final : public Behavior {
public:
    Declarative(std::shared_ptr<const Source> source, std::string_view args, std::unique_ptr<Native> native = nullptr)
        : source_(std::move(source)), chart_(source_->chart), native_(std::move(native)), run_(chart_->chart, 0, run_options) {
        vars_.set("args", Value(args));
        writes_.reserve(chart_->reads.size() + chart_->vars.size());
        // The initial configuration is where it begins: no canvas is there yet to act on.
        run_.clear_effects();
    }

    std::string_view name() const override { return chart_->name; }
    int priority() const override { return source_->chart->priority; }

    // Its active states, the innermost of each region, in document order (`omui.behaviors` on the canvas's node).
    Value state() const override {
        const sc::Chart& chart = chart_->chart;
        Value::List active;
        for (const sc::StateId at : chart.order())
            if (at != sc::root && run_.active(at) && chart.kind(at) == sc::StateKind::atomic) active.emplace_back(chart.name(at));
        return Value(std::move(active));
    }

    Claim pointer(Host& h, const PointerInput& in) override {
        follow();
        Env env{h};
        env.in = &in;
        switch (in.kind) {
            case PointerKind::down:
                press_ = pointer_value(in);
                press_hit_ = hit_value(h.scene(), in.hit, true);
                start_ = last_ = {in.screen, in.world};
                captured_ = false;
                env.hit = &press_hit_;
                dispatch(env, Event::pointer_down);
                if (!captured_) {
                    press_ = press_hit_ = Value{};
                    return Claim::pass;
                }
                return Claim::take;
            case PointerKind::move:
                env.hit = &press_hit_;
                dispatch(env, Event::pointer_move);
                last_ = {in.screen, in.world};
                return Claim::take;
            default:
                env.hit = &press_hit_;
                dispatch(env, in.kind == PointerKind::up ? Event::pointer_up : Event::pointer_cancel);
                captured_ = false;
                press_ = press_hit_ = Value{};
                return Claim::take;
        }
    }

    bool tap(Host& h, const PointerInput& in) override {
        follow();
        Env env{h};
        env.in = &in;
        const Value hit = hit_value(h.scene(), in.hit, true);
        env.hit = &hit;
        start_ = last_ = {in.screen, in.world};
        return dispatch(env, Event::tap);
    }

    bool key(Host& h, const KeyEvent& e) override {
        follow();
        Env env{h};
        env.key = &e;
        if (captured_) env.hit = &press_hit_;
        return dispatch(env, Event::key);
    }

    void paint_under(Host& h, mrender::DisplayList& list) override {
        if (native_) native_->paint_under(h, list, Gesture{chart_->chart, run_});
    }
    void paint_over(Host& h, mrender::DisplayList& list) override {
        if (native_) native_->paint_over(h, list, Gesture{chart_->chart, run_});
    }
    void unmounted(Host& h) override {
        if (native_) native_->unmounted(h);
    }

    void describe(Host& h, NodeRef n, spec::SemanticNode& node) override {
        follow();
        if (native_) native_->describe(h, n, node);
        for (const ActionDef& a : chart_->actions) {
            if (a.when) {
                Env env{h};
                env.node = n;
                const expr::Result r = evaluate(*a.when, env);
                if (!r.ok() || !r.value.as_bool(false)) continue;
            }
            node.actions.push_back({a.name, a.effect, {}, a.answer, a.args});
        }
    }

    std::optional<ActResult> act(Host& h, NodeRef n, std::string_view action, const Value& args) override {
        follow();
        if (native_)
            if (auto done = native_->act(h, n, action, args)) return done;
        const auto a = std::ranges::find(chart_->actions, action, &ActionDef::name);
        if (a == chart_->actions.end()) return std::nullopt;
        Env env{h};
        env.node = n;
        env.args = &args;
        const Busy busy(*this);
        for (const Step& s : a->steps)
            if (auto problem = run(env, s)) return ActResult::fail(std::format("{} ({}:{}): `{}`: {}", chart_->name, chart_->file, s.line, s.text, *problem));
        return ActResult::done();
    }

private:
    struct Env {
        Host&               h;
        const PointerInput* in = nullptr;
        const KeyEvent*     key = nullptr;
        const Value*        hit = nullptr;
        std::optional<NodeRef> node;
        const Value*        args = nullptr;
    };
    struct Where {
        Point                 screen;
        std::array<double, 2> world;
    };

    // Operations under way: what they tell the app may load the file again, or ask this behaviour something.
    struct Busy {
        explicit Busy(Declarative& of) noexcept : behavior(of) { ++behavior.busy_; }
        ~Busy() { --behavior.busy_; }
        Busy(const Busy&) = delete;
        Declarative& behavior;
    };

    // Its file loaded again since: the new chart from here on (never amid operations of the old one), the run carried
    // over to it — the states and variables it still has kept, a gesture going on where it was. The states this
    // enters run no operations: nothing the canvas was asked for happened.
    void follow() {
        if (source_->chart == chart_ || busy_) return;
        const std::shared_ptr<const Chart> before = std::exchange(chart_, source_->chart);  // read while `run_` is made
        run_ = sc::Run(chart_->chart, run_, run_options);
        run_.clear_effects();
        // A variable declared since holds what was `set` before; one whose value its type no longer has begins again.
        for (const auto& [name, input] : chart_->vars) {
            const Value* held = vars_.get(name);
            if (!held || held->is_null()) continue;
            if (const auto value = declared_value(name, input, *held)) run_.stage(input, *value);
            else vars_.set(name, Value{});
        }
        writes_.reserve(chart_->reads.size() + chart_->vars.size());
        complained_.clear();  // by the address of the old chart's operations
    }

    // A declared variable's value as the run's input, or why it is not one.
    std::expected<double, std::string> declared_value(std::string_view name, sc::InputId input, const Value& value) const {
        const sc::Chart& chart = chart_->chart;
        switch (chart.kind(input)) {
            case sc::InputKind::boolean: return value.as_bool() ? 1 : 0;
            case sc::InputKind::choice: {
                const double place = value.is_null() ? 0 : chart.choice(input, value.as_string());
                if (place != 0 || value.is_null()) return place;
                std::string all;
                for (const std::string& one : chart.choices(input)) all += std::format("{}`{}`", all.empty() ? "" : ", ", one);
                return std::unexpected(std::format("`vars.{}` is one of {}, not {}", name, all, expr::text_of(value)));
            }
            default:
                if (!value.is_number()) return std::unexpected(std::format("`vars.{}` is a number, not {}", name, expr::text_of(value)));
                return value.as_double();
        }
    }

    Value resolve(const Env& env, std::string_view name) const {
        Scene& s = env.h.scene();
        if (name == "pointer") return env.in ? pointer_value(*env.in) : Value{};
        if (name == "press") return press_.is_null() && env.in ? pointer_value(*env.in) : press_;  // null outside a gesture, for a key
        if (name == "delta" || name == "travel") {
            // Where the pointer is: this event's, or (a key during a gesture) its last.
            if (!env.in && !captured_) return {};
            const Where now = env.in ? Where{env.in->screen, env.in->world} : last_;
            const Where& from = name == "delta" ? last_ : start_;
            return point(now.screen.x - from.screen.x, now.screen.y - from.screen.y).set("world", point(now.world[0] - from.world[0], now.world[1] - from.world[1]));
        }
        if (name == "hit") return env.hit ? *env.hit : Value{};
        if (name == "over") return env.in ? hit_value(s, env.in->hit) : Value{};
        if (name == "mods") return env.in ? mods_value(env.in->mods) : env.key ? mods_value(env.key->mods) : Value{};
        if (name == "key") return env.key ? Value(omui::name(env.key->key)) : Value{};
        if (name == "selection") return keys_value(env.h.selection());
        if (name == "zoom") return Value(env.h.camera().zoom);
        if (name == "vars") return vars_;
        if (name == "state") return Value(state_name());
        if (name == "node") return env.node && s.valid(*env.node) ? node_value(s, *env.node) : Value{};
        if (name == "args") return env.args ? *env.args : Value{};
        // A field of the native part's (`handle`).
        if (native_)
            for (std::size_t i = 0; i < chart_->native_fields.size(); ++i)
                if (chart_->native_fields[i].name == name) {
                    const double value = native_->field(env.h, i, env.in);
                    return chart_->native_fields[i].kind == sc::InputKind::boolean ? Value(value != 0) : Value(value);
                }
        return {};
    }

    expr::Result evaluate(const mlibs::expr::Expr& e, const Env& env) const {
        return expr::evaluate(e, [&](std::string_view name) -> std::optional<Value> { return resolve(env, name); });
    }

    // Logged once a step: a behaviour that fails every move says so once.
    void complain(const void* what, int line, std::string_view text, std::string_view problem) {
        if (std::ranges::find(complained_, what) != complained_.end()) return;
        complained_.push_back(what);
        warn("canvas behaviour {} ({}:{}): `{}`: {}", chart_->name, chart_->file, line, text, problem);
    }

    // The text a field holds now (a null hit's are empty), and its place among the names it is compared with.
    double place(sc::InputId input, std::string_view text) const noexcept { return chart_->chart.choice(input, text); }

    // A field of the event's record, as the conditions read it.
    double field(const Read& read, const Env& env) const {
        Scene& s = env.h.scene();
        const auto from_value = [](const Value* v, std::string_view key) -> const Value* { return v && !v->is_null() ? v->get(key) : nullptr; };
        const auto over = [&]() -> std::optional<world::Hit> { return env.in && env.in->hit && s.valid(env.in->hit->node) ? env.in->hit : std::nullopt; };
        const auto button = [](MouseButton b) -> std::string_view {
            switch (b) {
                case MouseButton::left: return "left";
                case MouseButton::right: return "right";
                case MouseButton::middle: return "middle";
                default: return "none";
            }
        };
        // Where the pointer is now, and where it was at the last event and the press (a key during a gesture: its last).
        const bool moving = env.in || captured_;
        const Where now = env.in ? Where{env.in->screen, env.in->world} : last_;
        const Modifiers mods = env.in ? env.in->mods : env.key ? env.key->mods : Modifiers{};
        const Value* press = press_.is_null() ? nullptr : &press_;
        const auto press_number = [&](std::string_view key, std::string_view inner, double otherwise) {
            if (!press) return env.in ? otherwise : 0.0;
            const Value* v = press->get(key);
            if (v && !inner.empty()) v = v->get(inner);
            return v ? v->as_double() : 0.0;
        };
        if (read.field >= fields.size()) return native_ ? native_->field(env.h, read.field - fields.size(), env.in) : 0;
        const auto hit_node = [&]() -> std::optional<NodeRef> {
            const Value* key = from_value(env.hit, "node");
            return key ? s.find(key->as_string()) : std::nullopt;
        };
        switch (static_cast<Field>(read.field)) {
            case Field::hit: return env.hit && !env.hit->is_null() ? 1 : 0;
            case Field::hit_chosen: return from_value(env.hit, "node") && selected(env.h, from_value(env.hit, "node")->as_string()) ? 1 : 0;
            case Field::hit_bar: return hit_node() && s.kind_of(*hit_node()).title_bar > 0 ? 1 : 0;
            case Field::args: return place(read.input, vars_.get("args") ? vars_.get("args")->as_string() : std::string_view{});
            case Field::hit_title: return from_value(env.hit, "title") && from_value(env.hit, "title")->as_bool() ? 1 : 0;
            case Field::hit_kind: return place(read.input, from_value(env.hit, "kind") ? from_value(env.hit, "kind")->as_string() : std::string_view{});
            case Field::hit_node: return place(read.input, from_value(env.hit, "node") ? from_value(env.hit, "node")->as_string() : std::string_view{});
            case Field::over: return over() ? 1 : 0;
            case Field::over_title: return over() && over()->title ? 1 : 0;
            case Field::over_kind: return place(read.input, over() ? s.kind_name(over()->node) : std::string_view{});
            case Field::over_node: return place(read.input, over() ? s.key(over()->node) : std::string_view{});
            case Field::pointer_x: return env.in ? env.in->screen.x : 0;
            case Field::pointer_y: return env.in ? env.in->screen.y : 0;
            case Field::pointer_world_x: return env.in ? env.in->world[0] : 0;
            case Field::pointer_world_y: return env.in ? env.in->world[1] : 0;
            case Field::pointer_button: return place(read.input, env.in ? button(env.in->button) : std::string_view{});
            case Field::pointer_clicks: return env.in ? env.in->clicks : 0;
            case Field::press_x: return press_number("x", {}, env.in ? env.in->screen.x : 0);
            case Field::press_y: return press_number("y", {}, env.in ? env.in->screen.y : 0);
            case Field::press_world_x: return press_number("world", "x", env.in ? env.in->world[0] : 0);
            case Field::press_world_y: return press_number("world", "y", env.in ? env.in->world[1] : 0);
            case Field::press_button: return place(read.input, press ? press->get("button")->as_string() : env.in ? button(env.in->button) : std::string_view{});
            case Field::press_clicks: return press_number("clicks", {}, env.in ? env.in->clicks : 0);
            case Field::delta_x: return moving ? now.screen.x - last_.screen.x : 0;
            case Field::delta_y: return moving ? now.screen.y - last_.screen.y : 0;
            case Field::delta_world_x: return moving ? now.world[0] - last_.world[0] : 0;
            case Field::delta_world_y: return moving ? now.world[1] - last_.world[1] : 0;
            case Field::travel_x: return moving ? now.screen.x - start_.screen.x : 0;
            case Field::travel_y: return moving ? now.screen.y - start_.screen.y : 0;
            case Field::travel_world_x: return moving ? now.world[0] - start_.world[0] : 0;
            case Field::travel_world_y: return moving ? now.world[1] - start_.world[1] : 0;
            case Field::mods_shift: return mods.has(Modifier::shift) ? 1 : 0;
            case Field::mods_ctrl: return mods.has(Modifier::ctrl) ? 1 : 0;
            case Field::mods_alt: return mods.has(Modifier::alt) ? 1 : 0;
            case Field::mods_meta: return mods.has(Modifier::meta) ? 1 : 0;
            case Field::mods_mod: return mods.has(primary_modifier()) ? 1 : 0;
            case Field::key: return place(read.input, env.key ? omui::name(env.key->key) : std::string_view{});
            case Field::selection_count: return static_cast<double>(env.h.selection().size());
            case Field::zoom: return env.h.camera().zoom;
        }
        return 0;
    }

    // An event applied to the run (D-399): its record written, one step with the event (the first enabled transition
    // of each active state, or its nearest ancestor's), then what the effects say done in SCXML's order — exits,
    // the transitions' own operations, entries. True if a transition was taken (the event answered).
    bool dispatch(Env& env, Event e) {
        writes_.clear();
        for (const Read& read : chart_->reads) writes_.push_back({read.input, field(read, env)});
        const bool taken = run_.apply(writes_, chart_->events[static_cast<std::size_t>(e)]);
        if (!taken) return false;
        // What it did, for the canvas's node and the interaction recorder: the transitions, then what they ran.
        const bool changed = std::ranges::any_of(run_.effects(), [](const sc::Effect& effect) { return effect.kind != sc::Effect::Kind::transition; });
        const bool said_kept = env.h.services().records(changed ? RecordLevel::actions : RecordLevel::full);
        std::string said;
        if (said_kept) {
            // The transitions taken, then (as `perform` runs them) the operations, in the order they ran.
            const sc::Chart& chart = chart_->chart;
            said = std::format("{} on {}:", chart_->name, event_names[static_cast<std::size_t>(e)]);
            for (const sc::Effect& effect : run_.effects()) {
                if (effect.kind != sc::Effect::Kind::transition) continue;
                const sc::Transition& transition = chart.transitions()[effect.index];
                said += transition.internal ? std::format(" in {}", chart.name(transition.from)) : std::format(" {} → {}", chart.name(transition.from), chart.name(transition.to));
                if (!transition.when.source().empty()) said += std::format(" (when {})", transition.when.source());
            }
            said += ";";
        }
        perform(env, said_kept ? &said : nullptr);
        if (changed || said_kept) env.h.restated(std::move(said), changed);
        return true;
    }

    // The run's effects, each running its operations (each transition and operation said); a declared variable an
    // operation set is written to the run after them (its eventless steps then taken), at most a few rounds.
    void perform(Env& env, std::string* said) {
        const Busy busy(*this);
        for (int round = 0; round < 8; ++round) {
            for (const sc::Effect& effect : run_.effects()) {
                const std::vector<Step>* steps = nullptr;
                switch (effect.kind) {
                    case sc::Effect::Kind::exit: steps = &chart_->exit[effect.index]; break;
                    case sc::Effect::Kind::transition: steps = &chart_->steps[effect.index]; break;
                    case sc::Effect::Kind::enter: steps = &chart_->entry[effect.index]; break;
                }
                if (said)
                    for (const Step& step : *steps) *said += std::format(" {};", step.text);
                run_all(env, *steps);
            }
            run_.clear_effects();
            if (var_writes_.empty()) return;
            writes_.assign(var_writes_.begin(), var_writes_.end());
            var_writes_.clear();
            (void)run_.apply(writes_);
        }
    }

    // The active state a name in an operation reads as `state`: the first atomic one, in document order.
    std::string_view state_name() const {
        const sc::Chart& chart = chart_->chart;
        for (const sc::StateId at : chart.order())
            if (at != sc::root && run_.active(at) && chart.kind(at) == sc::StateKind::atomic) return chart.name(at);
        return {};
    }

    void run_all(Env& env, const std::vector<Step>& steps) {
        for (const Step& s : steps)
            if (auto problem = run(env, s)) complain(&s, s.line, s.text, *problem);
    }

    std::vector<NodeRef> targets(Scene& s, const Value& v, std::string& problem) const {
        std::vector<NodeRef> out;
        auto one = [&](const Value& k) {
            if (k.type() != Value::Type::text) {
                problem = std::format("a target is a node's key or a list of them, not {}", expr::text_of(k));
                return;
            }
            if (auto n = s.find(k.as_string())) out.push_back(*n);
            else problem = std::format("no node has the key `{}`", k.as_string());
        };
        if (v.is_null()) return out;  // nothing (no node was hit)
        if (const Value::List* l = v.list())
            for (const Value& k : *l) one(k);
        else one(v);
        return out;
    }

    // One operation; what went wrong, if something did.
    std::optional<std::string> run(Env& env, const Step& st) {
        // The arguments in storage kept between operations (a value of the record's read as the record is).
        std::vector<Value> a = std::move(arguments_);
        a.clear();
        struct Kept {  // handed back however the operation ends
            std::vector<Value>& into;
            std::vector<Value>& held;
            ~Kept() { into = std::move(held); }
        } kept{arguments_, a};
        for (std::size_t index = 0; index < st.args.size(); ++index) {
            if (const auto quick = index < st.quick.size() ? st.quick[index] : std::nullopt) {
                const double value = field({.field = *quick}, env);
                a.emplace_back(fields[*quick].kind == sc::InputKind::boolean ? Value(value != 0) : Value(value));
                continue;
            }
            expr::Result r = evaluate(st.args[index], env);
            if (!r.ok()) return r.errors.front().message;
            a.push_back(std::move(r.value));
        }
        if (st.native) return native_ ? native_->run(env.h, *st.native, a) : std::optional<std::string>("the behaviour has no native part");
        Host& h = env.h;
        Scene& s = h.scene();
        std::string problem;
        auto number = [&](const Value& v, std::string_view what) -> std::optional<double> {
            if (v.is_number() && std::isfinite(v.as_double())) return v.as_double();
            problem = std::format("{} is a number, not {}", what, expr::text_of(v));
            return std::nullopt;
        };
        auto keys_of = [&](const std::vector<NodeRef>& nodes) {
            std::vector<std::string> keys;
            for (NodeRef n : nodes) keys.emplace_back(s.key(n));
            return keys;
        };
        switch (st.op) {
            case Op::capture: captured_ = true; break;
            case Op::move: {
                const auto nodes = targets(s, a[0], problem);
                const Value* x = a[1].get("x");
                const Value* y = a[1].get("y");
                if (!x || !y) return std::format("the delta is a {{x, y}}, not {}", expr::text_of(a[1]));
                const auto dx = number(*x, "delta.x"), dy = number(*y, "delta.y");
                if (!dx || !dy) return problem;
                for (NodeRef n : nodes) {
                    const WorldRect r = s.rect(n);
                    s.move(n, r.x + *dx, r.y + *dy);
                }
                break;
            }
            case Op::move_to: {
                const auto nodes = targets(s, a[0], problem);
                const auto x = number(a[1], "x"), y = number(a[2], "y");
                if (!x || !y) return problem;
                for (NodeRef n : nodes) s.move(n, *x, *y);
                break;
            }
            case Op::resize: {
                const auto nodes = targets(s, a[0], problem);
                const auto w = number(a[1], "width"), hg = number(a[2], "height");
                if (!w || !hg) return problem;
                if (!(*w > 0) || !(*hg > 0)) return std::format("a size is above 0, not {} × {}", *w, *hg);
                for (NodeRef n : nodes) s.resize(n, static_cast<float>(*w), static_cast<float>(*hg));
                break;
            }
            case Op::raise:
                for (NodeRef n : targets(s, a[0], problem)) s.raise(n);
                break;
            case Op::select: h.select(keys_of(targets(s, a[0], problem))); break;
            case Op::add_to_selection:
            case Op::toggle_selection: {
                std::vector<std::string> keys = h.selection();
                for (const std::string& k : keys_of(targets(s, a[0], problem))) {
                    const auto at = std::ranges::find(keys, k);
                    if (at == keys.end()) keys.push_back(k);
                    else if (st.op == Op::toggle_selection) keys.erase(at);
                }
                h.select(std::move(keys));
                break;
            }
            case Op::clear_selection: h.select({}); break;
            case Op::connect:
            case Op::disconnect: {
                const auto from = targets(s, a[0], problem), to = targets(s, a[1], problem);
                if (!problem.empty()) return problem;
                if (from.size() != 1 || to.size() != 1) return std::string("connects one node to one node");
                const std::string f(s.key(from[0])), t(s.key(to[0]));
                if (f == t) return std::string("a node does not connect to itself");
                if (st.op == Op::connect) (void)s.connect({.from = f, .to = t});
                else {
                    std::vector<std::string> gone;
                    for (const world::Edge* e : s.edges_of(f))
                        if ((e->from == f && e->to == t) || (e->from == t && e->to == f)) gone.push_back(e->key);
                    for (const std::string& k : gone) s.disconnect(k);
                }
                break;
            }
            case Op::remove: {
                const auto nodes = targets(s, a[0], problem);
                const std::vector<std::string> keys = keys_of(nodes);
                for (NodeRef n : nodes) s.remove(n);
                std::vector<std::string> left = h.selection();
                std::erase_if(left, [&](const std::string& k) { return std::ranges::find(keys, k) != keys.end(); });
                h.select(std::move(left));
                break;
            }
            case Op::commit: {
                if (a[0].type() != Value::Type::text || a[0].as_string().empty()) return std::format("an event is a name, not {}", expr::text_of(a[0]));
                h.committed(a[0].as_string(), a.size() > 1 ? a[1] : Value{});
                break;
            }
            case Op::set: {
                    if (a[0].type() != Value::Type::text ||
                        !mlibs::ascii::snake_name(a[0].as_string()))
                        return std::format("a variable is a name, not {}", expr::text_of(a[0]));
                    if (a[0].as_string() == "args")
                        return std::string(
                            "`args` holds what follows the behaviour's name in `behaviors`");
                    // A declared variable is an input of the run too: its conditions read it.
                    if (const auto declared =
                            std::ranges::find(chart_->vars, a[0].as_string(),
                                              [](const auto& one) {
                                                  return std::string_view(one.first);
                                              });
                        declared != chart_->vars.end()) {
                        const auto value = declared_value(declared->first, declared->second, a[1]);
                        if (!value)
                            return value.error();
                        var_writes_.push_back({declared->second, *value});
                    }
                vars_.set(a[0].as_string(), std::move(a[1]));
                break;
            }
            case Op::fit: {
                if (a[0].type() == Value::Type::text && a[0].as_string() == "all") {
                    if (s.size()) h.animate_to(world::Camera::fit(s.bounds(), h.viewport(), 24, 1e-9, 1e9));
                    break;
                }
                const auto nodes = targets(s, a[0], problem);
                if (nodes.empty()) break;
                WorldRect r = s.rect(nodes.front());
                for (NodeRef n : nodes) r = r.united(s.rect(n));
                h.animate_to(world::Camera::fit(r, h.viewport(), 24, 1e-9, 1e9));
                break;
            }
            case Op::preset: {
                if (a[0].type() != Value::Type::text) return std::format("a view is a name, not {}", expr::text_of(a[0]));
                const auto p = s.preset(a[0].as_string());
                if (!p) return std::format("the scene has no view named `{}`", a[0].as_string());
                h.animate_to({p->x, p->y, p->zoom});
                break;
            }
            case Op::zoom_to: {
                const auto z = number(a[0], "zoom");
                if (!z) return problem;
                if (!(*z > 0)) return std::format("a zoom is above 0, not {}", *z);
                world::Camera c = h.camera();
                c.zoom = *z;
                h.animate_to(c);
                break;
            }
        }
        if (!problem.empty()) return problem;
        return std::nullopt;
    }

    std::shared_ptr<const Source> source_;
    std::shared_ptr<const Chart> chart_;  // what `run_` runs: the source's, but for an event's operations under way
    std::unique_ptr<Native>      native_;
    sc::Run                      run_;
    int                          busy_ = 0;
    std::vector<sc::Write>       writes_, var_writes_;
    std::vector<Value>           arguments_;  // an operation's, kept between them
    Value                        vars_;
    Value                        press_, press_hit_;
    Where                        start_{}, last_{};
    bool                         captured_ = false;
    std::vector<const void*>     complained_;
};

// The loaded files' behaviours, by name.
std::map<std::string, std::shared_ptr<Source>, std::less<>>& sources() {
    static std::map<std::string, std::shared_ptr<Source>, std::less<>> all;
    return all;
}

}  // namespace

std::expected<std::vector<Chart>, world::BehaviorProblems> compile_behaviors(std::string_view text, std::string_view file) {
    world::BehaviorProblems problems;
    auto root = parse_tree(text, file);
    if (!root) {
        problems.push_back(std::move(root.error()));
        return std::unexpected(std::move(problems));
    }
    Compiler c{std::string(file), problems};
    // A reader's first check (D-209): the snapshot names its format.
    const Tree* format = root->get(mlibs::xdef::format_key);
    const std::optional<std::string_view> named = format && format->type == Tree::Type::text ? std::optional<std::string_view>(format->text) : std::nullopt;
    if (const auto wrong = mlibs::xdef::format_problem(named, "behavior", 1)) {
        c.error(format ? format : &*root, *wrong, R"({"$format": "behavior@1", "behavior": { <name>: { on: "canvas", … } } }, as defineBehavior({ … }) evaluates)");
        return std::unexpected(std::move(problems));
    }
    constexpr std::array<std::string_view, 2> top{mlibs::xdef::format_key, "behavior"};
    c.only(*root, top, "a behaviour file");
    const Tree* behaviors = c.table(root->get("behavior"), "`behavior`");
    if (!behaviors && !root->get("behavior")) c.error(&*root, "the file declares no behaviour", "defineBehavior({ <name>: { on: \"canvas\", … } })");
    std::vector<Chart> charts;
    if (behaviors)
        for (std::size_t i = 0; i < behaviors->keys.size(); ++i) {
            const Tree* t = c.table(&behaviors->items[i], std::format("behaviour `{}`", behaviors->keys[i]));
            if (!t) continue;
            if (auto chart = c.behavior(behaviors->keys[i], *t)) charts.push_back(std::move(*chart));
        }
    if (!problems.empty()) {
        // In the file's order (the tree hands objects over sorted by key).
        std::ranges::stable_sort(problems, {}, [](const mlibs::json::Problem& p) { return std::pair{p.line, p.column}; });
        return std::unexpected(std::move(problems));
    }
    return charts;
}

}  // namespace omui::kit

namespace omui::world {

std::expected<std::vector<std::string>, BehaviorProblems> load_behaviors(std::string_view text, std::string_view file) {
    auto charts = kit::compile_behaviors(text, file);
    if (!charts) return std::unexpected(std::move(charts.error()));
    // All or nothing: a file with a problem registers none of its behaviours.
    std::vector<std::string> names;
    for (kit::Chart& chart : *charts) {
        names.push_back(chart.name);
        std::shared_ptr<kit::Source>& source = kit::sources()[names.back()];
        if (!source) source = std::make_shared<kit::Source>();
        source->chart = std::make_shared<const kit::Chart>(std::move(chart));
        const kit::NativeKind* native = kit::native_of(names.back());
        register_behavior(names.back(), [source, native](std::string_view args) -> std::unique_ptr<Behavior> {
            return std::make_unique<kit::Declarative>(source, args, native ? native->make(args) : nullptr);
        });
    }
    return names;
}

std::expected<std::vector<std::string>, BehaviorProblems> check_behaviors(std::string_view text, std::string_view file) {
    auto charts = kit::compile_behaviors(text, file);
    if (!charts) return std::unexpected(std::move(charts.error()));
    return *charts | std::views::transform(&kit::Chart::name) | std::ranges::to<std::vector>();
}

std::expected<std::vector<std::string>, BehaviorProblems> load_behavior_file(const std::filesystem::path& file) {
    const auto text = mcpplibs::os::fs::read(file);
    if (!text)
        return std::unexpected(
            BehaviorProblems{{.file = utf8(file), .message = "cannot read the file"}});
    return load_behaviors(*text, utf8(file));
}

std::span<const BehaviorOperation> behavior_operations() noexcept { return kit::operation_list; }
std::span<const std::string_view> behavior_events() noexcept { return kit::event_names; }

}  // namespace omui::world
