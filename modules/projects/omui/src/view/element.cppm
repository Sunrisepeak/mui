// omui.view:element — the view IR (contract ②, spec §4).
//
// An Element is a component type, an explicit id or none, properties,
// event handlers, transitions and children. Builders in every language,
// immediate mode and view documents all produce Elements; the runtime turns
// them into nodes. Elements are built once: a property bound to a signal or
// an expression updates its node by itself (fine-grained), and only
// `when` / `each` regions rebuild their children.
export module omui.view:element;

import std;
import omui.core;
import mlibs.layout;

export namespace omui {

struct ComponentType;  // :component

// ── values of properties ─────────────────────────────────────────────────

// Conversions between C++ property types and Values.
template <class T>
struct ValueOf;

template <>
struct ValueOf<Value> {
    static Value to(const Value& v) { return v; }
    static Value from(const Value& v) { return v; }
};
template <>
struct ValueOf<bool> {
    static Value to(bool v) { return Value(v); }
    static bool from(const Value& v) { return v.as_bool(); }
};
template <std::integral T>
    requires(!std::same_as<T, bool>)
struct ValueOf<T> {
    static Value to(T v) { return Value(static_cast<std::int64_t>(v)); }
    static T from(const Value& v) { return static_cast<T>(v.as_int(static_cast<std::int64_t>(v.as_double()))); }
};
template <std::floating_point T>
struct ValueOf<T> {
    static Value to(T v) { return Value(static_cast<double>(v)); }
    static T from(const Value& v) { return static_cast<T>(v.as_double()); }
};
template <>
struct ValueOf<std::string> {
    static Value to(const std::string& v) { return Value(v); }
    static std::string from(const Value& v) {
        if (v.type() == Value::Type::text) return std::string(v.as_string());
        if (v.is_null()) return {};
        return v.json();
    }
};
template <>
struct ValueOf<Color> {
    static Value to(const Color& c);
    static Color from(const Value& v);
};
template <>
struct ValueOf<std::vector<std::string>> {
    static Value to(const std::vector<std::string>& v) {
        Value::List l;
        for (const auto& s : v) l.emplace_back(s);
        return Value(std::move(l));
    }
    static std::vector<std::string> from(const Value& v) {
        std::vector<std::string> out;
        if (const Value::List* l = v.list())
            for (const Value& e : *l) out.emplace_back(e.as_string());
        return out;
    }
};

template <class T>
concept PropertyType = requires(const T& t, const Value& v) {
    { ValueOf<T>::to(t) } -> std::convertible_to<Value>;
    { ValueOf<T>::from(v) } -> std::convertible_to<T>;
};

// Where a property's value comes from: a constant, or a reactive reader
// (a signal, a computed value, an expression) re-read when what it reads
// changes, and for two-way bindings a writer.
struct Source {
    std::optional<Value>                     constant;
    std::function<Value()>                   read;   // reactive
    std::function<void(const Value&)>        write;  // two-way bindings only

    [[nodiscard]] bool reactive() const noexcept { return static_cast<bool>(read); }
    [[nodiscard]] Value current() const { return read ? read() : constant.value_or(Value{}); }
};

// A typed property of a builder option struct: a value, a signal (two-way
// where the property is bindable), a computed value, or any reactive source.
template <PropertyType T>
class Prop {
public:
    Prop() = default;
    Prop(T value) : source_{ValueOf<T>::to(value), {}, {}}, set_(true) {}  // NOLINT: implicit by design
    template <class U>
        requires std::constructible_from<T, const U&> && (!std::same_as<std::remove_cvref_t<U>, T>) &&
                 (!std::same_as<std::remove_cvref_t<U>, Prop>) && (!std::same_as<std::remove_cvref_t<U>, Source>) &&
                 (!requires { typename U::value_type; std::declval<const U&>().get(); })
    Prop(const U& value) : Prop(T(value)) {}  // NOLINT: "text" for std::string, 3 for float
    // A signal of T or of a type T converts from (a double for a float
    // property): bound two-way where the property is bindable.
    template <PropertyType U>
        requires std::convertible_to<U, T> || std::constructible_from<T, const U&>
    Prop(Signal<U> s)  // NOLINT
        : source_{std::nullopt, [s] { return ValueOf<U>::to(s.get()); }, [s](const Value& v) { s.set(ValueOf<U>::from(v)); }},
          set_(true) {}
    template <PropertyType U>
        requires std::convertible_to<U, T> || std::constructible_from<T, const U&>
    Prop(Computed<U> c)  // NOLINT
        : source_{std::nullopt, [c] { return ValueOf<U>::to(c.get()); }, {}}, set_(true) {}
    Prop(Source s) : source_(std::move(s)), set_(true) {}  // NOLINT: expressions and dynamic sources

    [[nodiscard]] bool is_set() const noexcept { return set_; }
    [[nodiscard]] const Source& source() const noexcept { return source_; }

private:
    Source source_;
    bool   set_ = false;
};

// ── transitions ──────────────────────────────────────────────────────────

// How a property moves to a new value: a tween or a spring (hanim).
struct Transition {
    enum class Kind : std::uint8_t { tween, spring };
    Kind               kind = Kind::tween;
    hanim::seconds      duration{0.2};
    hanim::Ease         ease = hanim::ease::standard;
    hanim::SpringParams spring = hanim::springs::standard;
    hanim::seconds      delay{0};

    friend constexpr bool operator==(const Transition& a, const Transition& b) noexcept {
        return a.kind == b.kind && a.duration == b.duration && a.ease == b.ease && a.spring == b.spring && a.delay == b.delay;
    }

    [[nodiscard]] static Transition tween(hanim::seconds d, hanim::Ease e = hanim::ease::standard) {
        return {Kind::tween, d, e, {}, {}};
    }
    [[nodiscard]] static Transition spring_with(hanim::SpringParams p = hanim::springs::standard) {
        Transition t;
        t.kind = Kind::spring;
        t.spring = p;
        return t;
    }
    // A motion token of the registry ("motion.fast", "motion.spring.snappy").
    [[nodiscard]] static std::optional<Transition> token(std::string_view name);
};

// ── elements ──────────────────────────────────────────────────────────────

using Handler = std::function<void(const Value& args)>;

struct Element;

// Children that are rebuilt when what their builder reads changes: `when`
// and `each` (keyed, reconciled by key). A property put on a region is each of its elements', unless one says its own.
struct Region {
    std::function<std::vector<Element>()>       build;
    std::vector<std::pair<std::string, Source>> props = {};
    [[nodiscard]] std::vector<Element> made() const;  // built, with those properties
};

// What a node is asked when a place of a domain's may be drawn in it (component.cppm).
struct Showing;
struct DomainPlace;
struct NodeIn;  // a node and the services of its window (component.cppm)

struct Element {
    const ComponentType*                             type = nullptr;
    std::string                                      id;   // explicit id (S-8: never display text)
    bool                                             generated_id = false;  // an immediate-mode id (`type:i…`)
    std::string                                      key;  // identity among siblings of a region (defaults to id)
    std::vector<std::pair<std::string, Source>>      props;
    std::vector<std::pair<std::string, Handler>>     handlers;
    std::vector<std::pair<std::string, Transition>>  transitions;
    std::vector<Element>                             children;
    std::shared_ptr<Region>                          region;  // children from a reactive builder
    // Configures the component instance once, before it mounts: what is not
    // a Value (a painter's function, a model object) reaches it this way.
    std::function<void(void* instance)>              configure;
    // Where this node shows a place of a domain's (a subject's address, meng.agent's target): a rectangle in window
    // coordinates (without a size: a point of it); none where it does not show it. Who is at work there is marked at it.
    std::function<std::optional<Rect>(const Showing&)> shows;
    // The other way round: every place of a domain's this node shows now, with its box in the window — what a press on the
    // picture is of. In no order: of those at a point the smallest is meant.
    std::function<std::vector<DomainPlace>(const NodeIn&)> places;
    // Where this node draws words of its own (window coordinates), no node of theirs: a name of someone at work is laid
    // clear of them, as it is of a text's.
    std::function<std::vector<Rect>(const NodeIn&)>  written;
    std::source_location                             where = std::source_location::current();
    // Where a script built it, `file:line:column` (development mode: Live
    // Design maps a node to its source and back). Empty: built in C++, or not kept.
    std::string                                      built_at;
    // In a region: the node of this key that the region already has stays as it is — nothing of
    // it built, bound or configured again, only its place among its siblings taken from here —
    // and where there is none, `kept()` makes the element (`each`: a row whose item did not change).
    std::function<Element()>                         kept;

    Element& prop(std::string name, Source s);
    template <PropertyType T>
    Element& prop(std::string name, const Prop<T>& p) {
        if (p.is_set()) prop(std::move(name), p.source());
        return *this;
    }
    Element& on(std::string event, Handler h);
    Element& animate(std::string property, Transition t);
    Element& child(Element e);
};

// The view type of builders: an element tree.
using View = Element;

// What a reactive argument reads: a signal's or a computed value's value, or
// a plain value as it is.
template <class A>
struct Read {
    using type = A;
    static const A& get(const A& a) { return a; }
};
template <class T>
struct Read<Signal<T>> {
    using type = T;
    static const T& get(const Signal<T>& s) { return s.get(); }
};
template <class T>
struct Read<Computed<T>> {
    using type = T;
    static const T& get(const Computed<T>& c) { return c.get(); }
};

// A text property formatted from signals, checked at compile time like
// std::format: `omui::fmt("clicked {} times", count)` re-formats when
// `count` changes.
template <class... A>
[[nodiscard]] Source fmt(std::format_string<const typename Read<A>::type&...> format, A... args) {
    return Source{std::nullopt,
                  [f = format.get(), sources = std::tuple<A...>(std::move(args)...)] {
                      return std::apply(
                          [&](const A&... a) {
                              std::tuple<typename Read<A>::type...> values{Read<A>::get(a)...};
                              return Value(std::apply([&](auto&... v) { return std::vformat(f, std::make_format_args(v...)); }, values));
                          },
                          sources);
                  },
                  {}};
}

// A property computed from signals by a function, re-read when they change.
template <class F>
    requires std::invocable<F&>
[[nodiscard]] Source derive(F f) {
    using R = std::remove_cvref_t<std::invoke_result_t<F&>>;
    return Source{std::nullopt, [f = std::move(f)]() mutable { return ValueOf<R>::to(f()); }, {}};
}

// A region of children rebuilt when what `build` reads changes.
[[nodiscard]] Element dynamic(std::function<std::vector<Element>()> build,
                              std::source_location where = std::source_location::current());

// `then` when cond() is true, else `otherwise`.
[[nodiscard]] Element when(std::function<bool()> cond, std::function<View()> then,
                           std::function<View()> otherwise = {},
                           std::source_location where = std::source_location::current());

// One element per item of a list signal, reconciled by `key`.
//
// An item's element is made from the item (`item(value)`), or from the item and its place
// (`item(value, index)`): what else a row shows, it binds. So a row whose item compares equal to
// what it was (and, for the second form, stands where it stood) is not built again when the list
// changes — its node is kept and only moved: a swap, a removal or an append costs the rows that
// changed, not the list. Write `item(value)` unless the row shows its index.
template <class T, class KeyFn, class ItemFn>
[[nodiscard]] Element each(Signal<std::vector<T>> items, KeyFn key, ItemFn item,
                           std::source_location where = std::source_location::current()) {
    constexpr bool by_item_alone = std::invocable<const ItemFn&, const T&>;
    struct Made {
        T           item;
        std::size_t index = 0;
        std::string key;  // its node's: the element's own where it names one
    };
    auto made = std::make_shared<std::unordered_map<std::string, Made>>();
    return dynamic(
        [items, key, item, made] {
            std::vector<Element> out;
            const auto& list = items.get();
            out.reserve(list.size());
            std::unordered_map<std::string, Made> now;
            now.reserve(list.size());
            // Only the list is a dependency: what an item reads binds its own
            // properties, so changing one item's text does not rebuild the list.
            untracked([&] {
                for (std::size_t index = 0; index < list.size(); ++index) {
                    std::string name = std::format("{}", key(list[index]));
                    auto build = [item, name, value = list[index], index] {
                        Element element = [&] {
                            if constexpr (by_item_alone) return item(value);
                            else return item(value, index);
                        }();
                        if (element.key.empty()) element.key = name;
                        return element;
                    };
                    const auto before = made->find(name);
                    Element    element;
                    if (before != made->end() && before->second.item == list[index] && (by_item_alone || before->second.index == index)) {
                        element.key = before->second.key;
                        element.kept = std::move(build);
                    } else {
                        element = build();
                    }
                    std::string node_key = element.key.empty() ? element.id : element.key;
                    now.insert_or_assign(std::move(name), Made{list[index], index, std::move(node_key)});
                    out.push_back(std::move(element));
                }
            });
            *made = std::move(now);
            return out;
        },
        where);
}

}  // namespace omui
