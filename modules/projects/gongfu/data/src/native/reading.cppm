// gongfu.data.toml — what gongfu's TOML files are read with (a fighter, a system, baked boxes; a look): each value
// checked where it is written, every problem with its line and column.
export module gongfu.data.toml;

import std;
export import gongfu.data;
import tomlplusplus;

export namespace gongfu::data {

// A file's tables; a malformed file is one problem, where toml++ found it.
std::optional<toml::table> parse_toml(std::string_view source, std::string_view file, std::vector<Diagnostic>& out) {
    try {
        return toml::parse(source, std::string(file));
    } catch (const toml::parse_error& e) {
        const auto s = e.source();
        out.push_back({std::string(file), static_cast<int>(s.begin.line), static_cast<int>(s.begin.column), std::string(e.description()), ""});
        return std::nullopt;
    }
}

struct TomlReader {
    std::string              file;
    std::vector<Diagnostic>& out;

    [[nodiscard]] std::pair<int, int> at(const toml::node* n) const {
        if (!n) return {0, 0};
        const auto s = n->source();
        return {static_cast<int>(s.begin.line), static_cast<int>(s.begin.column)};
    }
    void error(const toml::node* n, std::string message, std::string hint = {}) {
        const auto [line, column] = at(n);
        out.push_back({file, line, column, std::move(message), std::move(hint)});
    }
    // A key no table of this kind has: at the key, with the nearest that is.
    void only(const toml::table& t, std::span<const std::string_view> keys, std::string_view what) {
        for (const auto& [k, v] : t)
            if (std::ranges::find(keys, k.str()) == keys.end())
                out.push_back({file, static_cast<int>(k.source().begin.line), static_cast<int>(k.source().begin.column), std::format("{} has no key `{}`", what, k.str()),
                               nearest_hint(k.str(), keys)});
    }
    const toml::table* table_of(const toml::node* n, std::string_view what) {
        if (!n) return nullptr;
        if (const toml::table* t = n->as_table()) return t;
        error(n, std::format("{} is a table", what));
        return nullptr;
    }
    std::optional<std::string> text(const toml::node* n, std::string_view what) {
        if (!n) return std::nullopt;
        if (auto s = n->value<std::string>()) return *s;
        error(n, std::format("{} is text", what));
        return std::nullopt;
    }
    std::optional<std::int32_t> integer(const toml::node* n, std::string_view what, std::int64_t lo = 0, std::int64_t hi = 1'000'000'000) {
        if (!n) return std::nullopt;
        const auto v = n->as_integer();
        if (!v) {
            error(n, std::format("{} is a whole number", what));
            return std::nullopt;
        }
        if (v->get() < lo || v->get() > hi) {
            error(n, std::format("{} is {} … {}, not {}", what, lo, hi, v->get()));
            return std::nullopt;
        }
        return static_cast<std::int32_t>(v->get());
    }
    // A number, whole or not, from `lo` to `hi`.
    std::optional<double> real(const toml::node* n, std::string_view what, double lo, double hi) {
        if (!n) return std::nullopt;
        double v = 0;
        if (auto i = n->as_integer()) v = static_cast<double>(i->get());
        else if (auto f = n->as_floating_point()) v = f->get();
        else {
            error(n, std::format("{} is a number", what));
            return std::nullopt;
        }
        if (!std::isfinite(v) || v < lo || v > hi) {
            error(n, std::format("{} is {} … {}, not {}", what, lo, hi, v));
            return std::nullopt;
        }
        return v;
    }
    std::optional<bool> boolean(const toml::node* n, std::string_view what) {
        if (!n) return std::nullopt;
        if (auto b = n->value<bool>()) return *b;
        error(n, std::format("{} is true or false", what));
        return std::nullopt;
    }
};

}  // namespace gongfu::data
