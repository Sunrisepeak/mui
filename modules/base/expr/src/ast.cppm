// mlibs.expr:ast — the expression tree and the combinators that build it.
//
// An Expr is an immutable tree of nodes; combinators share their arguments'
// subtrees, so building is cheap and an expression can be reused anywhere.
// A literal is a scalar (null, a boolean, an integer, a double, a string);
// a list and a map are nodes of the tree. The operators and functions are
// registry/expr.json's; their C++ spellings are the registry's
// `combinators.cpp` names (`not_`, `and_`, `fmt` …).
//
//     using namespace mlibs::expr;
//     Expr e = fmt("{} of {} done", ref("done"), size(ref("tasks")));
//     Expr f = select(ref("count") > 0, "some", "none");
export module mlibs.expr:ast;

import std;

export namespace mlibs::expr {

// A literal: CEL's scalars. Two are the same when their types and values are (a NaN is the same as a NaN: the
// tree is data, compared as written).
class Scalar {
public:
    enum class Type : std::uint8_t { null, boolean, integer, real, text };

    Scalar() = default;
    Scalar(bool value) : value_(value) {}
    Scalar(int value) : value_(static_cast<std::int64_t>(value)) {}
    Scalar(std::int64_t value) : value_(value) {}
    Scalar(double value) : value_(value) {}
    Scalar(const char* value) : value_(std::string(value)) {}
    Scalar(std::string value) : value_(std::move(value)) {}
    Scalar(std::string_view value) : value_(std::string(value)) {}

    [[nodiscard]] Type type() const noexcept { return static_cast<Type>(value_.index()); }
    [[nodiscard]] bool is_number() const noexcept { return type() == Type::integer || type() == Type::real; }
    [[nodiscard]] bool as_bool() const noexcept { return std::get<bool>(value_); }
    [[nodiscard]] std::int64_t as_int() const noexcept { return std::get<std::int64_t>(value_); }
    [[nodiscard]] double as_double() const noexcept { return std::get<double>(value_); }
    [[nodiscard]] const std::string& as_string() const noexcept { return std::get<std::string>(value_); }
    [[nodiscard]] bool operator==(const Scalar& other) const noexcept;

private:
    std::variant<std::monostate, bool, std::int64_t, double, std::string> value_;
};

enum class Op : std::uint8_t {
    literal,   // value
    ref,       // name: a value of the environment (a signal, a property)
    member,    // args[0].name
    index,     // args[0][args[1]]
    neg, not_, mul, div, mod, add, sub, lt, le, gt, ge, eq, ne, in, and_, or_,
    select,    // args[0] ? args[1] : args[2]
    call,      // name(args…)
    list,      // [args…]
    map,       // {args[0]: args[1], …}
    has,       // has(args[0].name): whether the field is there
};

[[nodiscard]] std::string_view name(Op op) noexcept;

struct Node {
    Op                                       op = Op::literal;
    Scalar                                   value;  // literal
    std::string                              name;   // ref, member, call, has
    std::vector<std::shared_ptr<const Node>> args;
    std::uint32_t                            at = 0;  // byte offset in the text it was parsed from
    std::uint32_t                            height = 1;  // of the tree: 1 for a leaf

    Node() = default;
    Node(const Node&) = default;
    Node(Node&&) = default;
    Node& operator=(const Node&) = default;
    Node& operator=(Node&&) = default;
    ~Node();  // the tree under it let go one after another, not one inside another: a tree built in code has any height
};

class Expr {
public:
    Expr() : Expr(Scalar{}) {}
    Expr(Scalar value);  // a literal
    Expr(bool value) : Expr(Scalar(value)) {}
    Expr(int value) : Expr(Scalar(value)) {}
    Expr(std::int64_t value) : Expr(Scalar(value)) {}
    Expr(double value) : Expr(Scalar(value)) {}
    Expr(const char* value) : Expr(Scalar(value)) {}
    Expr(std::string value) : Expr(Scalar(std::move(value))) {}
    Expr(std::string_view value) : Expr(Scalar(value)) {}
    explicit Expr(std::shared_ptr<const Node> n) : node_(std::move(n)) {}

    [[nodiscard]] const Node& node() const noexcept { return *node_; }
    [[nodiscard]] const std::shared_ptr<const Node>& ptr() const noexcept { return node_; }

    // The CEL text that parses back to this expression.
    [[nodiscard]] std::string text() const;
    // The names it reads from its environment, sorted, each once.
    [[nodiscard]] std::vector<std::string> references() const;
    // The same tree (literals, names, shapes; not positions).
    [[nodiscard]] bool same(const Expr& other) const noexcept;

    [[nodiscard]] Expr operator[](Expr key) const;
    [[nodiscard]] Expr field(std::string name) const;

private:
    std::shared_ptr<const Node> node_;
};

[[nodiscard]] Expr make(Op op, std::vector<Expr> args, std::string name = {});

// ── combinators (registry/expr.json) ──

[[nodiscard]] Expr ref(std::string name);
[[nodiscard]] Expr lit(Scalar value);
[[nodiscard]] Expr neg(Expr a);
[[nodiscard]] Expr not_(Expr a);
[[nodiscard]] Expr mul(Expr a, Expr b);
[[nodiscard]] Expr div(Expr a, Expr b);
[[nodiscard]] Expr mod(Expr a, Expr b);
[[nodiscard]] Expr add(Expr a, Expr b);
[[nodiscard]] Expr sub(Expr a, Expr b);
[[nodiscard]] Expr lt(Expr a, Expr b);
[[nodiscard]] Expr le(Expr a, Expr b);
[[nodiscard]] Expr gt(Expr a, Expr b);
[[nodiscard]] Expr ge(Expr a, Expr b);
[[nodiscard]] Expr eq(Expr a, Expr b);
[[nodiscard]] Expr ne(Expr a, Expr b);
[[nodiscard]] Expr in(Expr a, Expr b);
[[nodiscard]] Expr and_(Expr a, Expr b);
[[nodiscard]] Expr or_(Expr a, Expr b);
[[nodiscard]] Expr select(Expr cond, Expr then, Expr otherwise);
[[nodiscard]] Expr has(Expr object, std::string field);
[[nodiscard]] Expr list(std::vector<Expr> items);
[[nodiscard]] Expr map(std::vector<std::pair<Expr, Expr>> entries);
// A function of the registry by name: call("clamp", {x, 0, 1}).
[[nodiscard]] Expr call(std::string function, std::vector<Expr> args);

template <class... A>
[[nodiscard]] Expr fmt(Expr pattern, A&&... args) {
    return call("format", {std::move(pattern), Expr(std::forward<A>(args))...});
}
// A message of the person's language (MessageFormat 2), its arguments by
// name: tr("inbox.count", {{"count", ref("count")}}) is tr('inbox.count', {'count': count}).
[[nodiscard]] inline Expr tr(Expr key, std::vector<std::pair<std::string, Expr>> args = {}) {
    if (args.empty()) return call("tr", {std::move(key)});
    std::vector<std::pair<Expr, Expr>> entries;
    for (auto& [k, v] : args) entries.emplace_back(Expr(k), std::move(v));
    return call("tr", {std::move(key), map(std::move(entries))});
}
[[nodiscard]] inline Expr lookup(Expr container, Expr key) { return call("lookup", {std::move(container), std::move(key)}); }
[[nodiscard]] inline Expr lookup(Expr container, Expr key, Expr fallback) {
    return call("lookup", {std::move(container), std::move(key), std::move(fallback)});
}
[[nodiscard]] inline Expr size(Expr x) { return call("size", {std::move(x)}); }
[[nodiscard]] inline Expr interpolate(Expr x, Expr input, Expr output) { return call("interpolate", {std::move(x), std::move(input), std::move(output)}); }
[[nodiscard]] inline Expr interpolate(Expr x, Expr input, Expr output, Expr ease) {
    return call("interpolate", {std::move(x), std::move(input), std::move(output), std::move(ease)});
}
[[nodiscard]] inline Expr spring(Expr t, Expr from, Expr to) { return call("spring", {std::move(t), std::move(from), std::move(to)}); }

// Operators, for C++ that reads like the text.
[[nodiscard]] inline Expr operator-(Expr a) { return neg(std::move(a)); }
[[nodiscard]] inline Expr operator!(Expr a) { return not_(std::move(a)); }
[[nodiscard]] inline Expr operator*(Expr a, Expr b) { return mul(std::move(a), std::move(b)); }
[[nodiscard]] inline Expr operator/(Expr a, Expr b) { return div(std::move(a), std::move(b)); }
[[nodiscard]] inline Expr operator%(Expr a, Expr b) { return mod(std::move(a), std::move(b)); }
[[nodiscard]] inline Expr operator+(Expr a, Expr b) { return add(std::move(a), std::move(b)); }
[[nodiscard]] inline Expr operator-(Expr a, Expr b) { return sub(std::move(a), std::move(b)); }
[[nodiscard]] inline Expr operator<(Expr a, Expr b) { return lt(std::move(a), std::move(b)); }
[[nodiscard]] inline Expr operator<=(Expr a, Expr b) { return le(std::move(a), std::move(b)); }
[[nodiscard]] inline Expr operator>(Expr a, Expr b) { return gt(std::move(a), std::move(b)); }
[[nodiscard]] inline Expr operator>=(Expr a, Expr b) { return ge(std::move(a), std::move(b)); }
[[nodiscard]] inline Expr operator&&(Expr a, Expr b) { return and_(std::move(a), std::move(b)); }
[[nodiscard]] inline Expr operator||(Expr a, Expr b) { return or_(std::move(a), std::move(b)); }

}  // namespace mlibs::expr
