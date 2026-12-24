// omui.ui.timeline:dope (dope.cppm): rows of keys read and written; the chosen keys moved and scaled.
module omui.ui.timeline;

import std;
import omui.core;

namespace omui::dope {

namespace {

bool good_id(std::string_view id) { return !id.empty() && !id.contains('.') && !id.contains('/'); }

// The rows' keys with where each came from: what an edit moves and then puts back in order.
struct Placed {
    std::size_t row = 0, key = 0;
    bool        chosen = false;
};

// Each row's keys sorted again after their times changed, a key that moved after one that did not at the same
// time; the followed keys' addresses as they are now.
Moved settle(Rows rows, const std::vector<std::vector<bool>>& moved, const std::vector<std::vector<bool>>& followed) {
    Moved out;
    for (std::size_t index = 0; index < rows.size(); ++index) {
        Row& row = rows[index];
        struct Placed {
            Key  key;
            bool moved, followed;
        };
        std::vector<Placed> keys;
        for (std::size_t key = 0; key < row.keys.size(); ++key) keys.push_back({std::move(row.keys[key]), moved[index][key], followed[index][key]});
        std::ranges::stable_sort(keys, [](const Placed& a, const Placed& b) { return a.key.at < b.key.at || (a.key.at == b.key.at && !a.moved && b.moved); });
        row.keys.clear();
        for (std::size_t key = 0; key < keys.size(); ++key) {
            if (keys[key].followed) out.chosen.push_back({row.id, key});
            row.keys.push_back(std::move(keys[key].key));
        }
    }
    out.rows = std::move(rows);
    return out;
}

// Which keys of which rows are chosen, by position.
std::vector<std::vector<bool>> marks(const Rows& rows, std::span<const Address> chosen) {
    std::vector<std::vector<bool>> out;
    for (const Row& row : rows) out.emplace_back(row.keys.size(), false);
    for (const Address& address : chosen)
        for (std::size_t index = 0; index < rows.size(); ++index)
            if (rows[index].id == address.row && !rows[index].locked && address.key < rows[index].keys.size()) out[index][address.key] = true;
    return out;
}

}  // namespace

std::expected<Rows, std::string> read(const Value& value) {
    Rows out;
    if (value.is_null()) return out;
    const Value::List* rows = value.list();
    if (!rows) return std::unexpected(std::string("rows: a list of { id, name?, locked?, keys: [{ at, … }] }"));
    for (std::size_t index = 0; index < rows->size(); ++index) {
        const Value& one = (*rows)[index];
        const std::string where = std::format("rows[{}]", index);
        Row row;
        if (const Value* id = one.get("id")) row.id = std::string(id->as_string());
        if (!good_id(row.id)) return std::unexpected(std::format("{}.id: a row has an id, a word without `.` or `/`", where));
        if (std::ranges::contains(out, row.id, &Row::id)) return std::unexpected(std::format("{}.id: the row `{}` is named twice", where, row.id));
        if (const Value* name = one.get("name")) row.name = std::string(name->as_string());
        if (const Value* locked = one.get("locked")) row.locked = locked->as_bool(false);
        const Value* keys = one.get("keys");
        if (keys && !keys->is_null() && !keys->list()) return std::unexpected(std::format("{}.keys: a list of keys", where));
        for (std::size_t key = 0; keys && keys->list() && key < keys->list()->size(); ++key) {
            const Value& given = (*keys->list())[key];
            const Value* at = given.get("at");
            if (!at || !at->is_number() || !std::isfinite(at->as_double()) || at->as_double() < 0)
                return std::unexpected(std::format("{}.keys[{}].at: a time in seconds, 0 or more", where, key));
            if (!row.keys.empty() && at->as_double() < row.keys.back().at)
                return std::unexpected(std::format("{}.keys[{}].at: the keys are in time order ({} after {})", where, key, at->as_double(), row.keys.back().at));
            Key made{.at = at->as_double(), .rest = {}};
            if (const Value::Map* members = given.map())
                for (const auto& [name, member] : *members)
                    if (name != "at") made.rest.set(name, member);
            row.keys.push_back(std::move(made));
        }
        out.push_back(std::move(row));
    }
    return out;
}

Value write(const Rows& rows) {
    Value::List out;
    for (const Row& row : rows) {
        Value::List keys;
        for (const Key& key : row.keys) {
            Value one;
            one.set("at", key.at);
            if (const Value::Map* members = key.rest.map())
                for (const auto& [name, member] : *members) one.set(name, member);
            keys.push_back(std::move(one));
        }
        Value one;
        one.set("id", row.id);
        if (!row.name.empty()) one.set("name", row.name);
        if (row.locked) one.set("locked", true);
        one.set("keys", Value(std::move(keys)));
        out.push_back(std::move(one));
    }
    return Value(std::move(out));
}

std::optional<Address> parse_address(std::string_view text) {
    const auto dot = text.rfind(".k");
    if (dot == std::string_view::npos || dot == 0) return std::nullopt;
    std::size_t key = 0;
    const std::string_view digits = text.substr(dot + 2);
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), key);
    if (digits.empty() || error != std::errc{} || end != digits.data() + digits.size()) return std::nullopt;
    const std::string_view row = text.substr(0, dot);
    if (!good_id(row)) return std::nullopt;
    return Address{std::string(row), key};
}

std::string address_of(const Address& address) { return std::format("{}.k{}", address.row, address.key); }

std::vector<Address> valid(const Rows& rows, std::span<const Address> chosen) {
    std::vector<Address> out;
    const auto marked = marks(rows, chosen);
    for (std::size_t index = 0; index < rows.size(); ++index)
        for (std::size_t key = 0; key < marked[index].size(); ++key)
            if (marked[index][key]) out.push_back({rows[index].id, key});
    return out;
}

std::optional<std::pair<double, double>> span_of(const Rows& rows, std::span<const Address> chosen) {
    std::optional<std::pair<double, double>> out;
    const auto marked = marks(rows, chosen);
    for (std::size_t index = 0; index < rows.size(); ++index)
        for (std::size_t key = 0; key < marked[index].size(); ++key) {
            if (!marked[index][key]) continue;
            const double at = rows[index].keys[key].at;
            out = out ? std::pair{std::min(out->first, at), std::max(out->second, at)} : std::pair{at, at};
        }
    return out;
}

Moved moved(const Rows& rows, std::span<const Address> chosen, double by) {
    const auto marked = marks(rows, chosen);
    // As a block: it stops at 0 rather than squeezing its earliest key.
    if (const auto span = span_of(rows, chosen); span && span->first + by < 0) by = -span->first;
    Rows out = rows;
    for (std::size_t index = 0; index < out.size(); ++index)
        for (std::size_t key = 0; key < out[index].keys.size(); ++key)
            if (marked[index][key]) out[index].keys[key].at += by;
    return settle(std::move(out), marked, marked);
}

Moved moved_alone(const Rows& rows, const Address& key, double by, std::span<const Address> followed) {
    const auto marked = marks(rows, std::span(&key, 1));
    Rows out = rows;
    for (std::size_t index = 0; index < out.size(); ++index)
        for (std::size_t at = 0; at < out[index].keys.size(); ++at)
            if (marked[index][at]) out[index].keys[at].at = std::max(0.0, out[index].keys[at].at + by);
    return settle(std::move(out), marked, marks(rows, followed));
}

Moved scaled(const Rows& rows, std::span<const Address> chosen, double factor, double about) {
    const auto marked = marks(rows, chosen);
    Rows out = rows;
    for (std::size_t index = 0; index < out.size(); ++index)
        for (std::size_t key = 0; key < out[index].keys.size(); ++key)
            if (marked[index][key]) out[index].keys[key].at = std::max(0.0, about + (out[index].keys[key].at - about) * factor);
    return settle(std::move(out), marked, marked);
}

std::vector<Address> within(const Rows& rows, double from, double to, std::size_t first, std::size_t last) {
    if (from > to) std::swap(from, to);
    if (first > last) std::swap(first, last);
    std::vector<Address> out;
    for (std::size_t index = first; index <= last && index < rows.size(); ++index) {
        if (rows[index].locked) continue;
        for (std::size_t key = 0; key < rows[index].keys.size(); ++key)
            if (rows[index].keys[key].at >= from && rows[index].keys[key].at <= to) out.push_back({rows[index].id, key});
    }
    return out;
}

double snap(double seconds, double rate) noexcept { return rate > 0 ? std::round(seconds * rate) / rate : seconds; }

}  // namespace omui::dope
