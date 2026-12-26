module omui.ui.curve;

import std;
import omui.core;
import hanim.core;

namespace omui::curve {

namespace {

[[nodiscard]] std::string place(std::size_t curve, std::string_view rest = {}) {
    return std::format("curves[{}]{}{}", curve, rest.empty() ? "" : ".", rest);
}

[[nodiscard]] bool number(const Value* value) { return value && value->is_number(); }

}  // namespace

std::expected<std::vector<Curve>, std::string> read(const Value& curves) {
    std::vector<Curve> out;
    if (curves.is_null()) return out;
    const Value::List* list = curves.list();
    if (!list) return std::unexpected("curves: a list of curves is wanted");
    for (std::size_t index = 0; index < list->size(); ++index) {
        const Value& one = (*list)[index];
        if (!one.map()) return std::unexpected(place(index) + ": a curve is a map {id, keys}");
        Curve curve;
        const Value* id = one.get("id");
        if (!id || id->as_string().empty()) return std::unexpected(place(index, "id") + ": every curve has an id");
        curve.id = std::string(id->as_string());
        if (!std::ranges::all_of(curve.id, [](char letter) { return std::isalnum(static_cast<unsigned char>(letter)) || letter == '_' || letter == '-'; }) || curve.id.size() > 48)
            return std::unexpected(place(index, "id") + ": an id is letters, digits, `_` and `-` (at most 48): it is the first part of an item's address (`ease.k1`)");
        if (std::ranges::any_of(out, [&](const Curve& before) { return before.id == curve.id; }))
            return std::unexpected(place(index, "id") + std::format(": `{}` is the id of another curve", curve.id));
        if (const Value* name = one.get("name")) curve.name = std::string(name->as_string());
        if (const Value* color = one.get("color")) curve.color = std::string(color->as_string());
        if (const Value* locked = one.get("locked")) curve.locked = locked->as_bool(false);
        const Value* keys = one.get("keys");
        const Value::List* run = keys ? keys->list() : nullptr;
        if (!run || run->size() < 2) return std::unexpected(place(index, "keys") + ": a curve has two keys at least");
        for (std::size_t at = 0; at < run->size(); ++at) {
            const Value& item = (*run)[at];
            const std::string where = std::format("keys[{}]", at);
            if (!number(item.get("at")) || !number(item.get("value")))
                return std::unexpected(place(index, where) + ": a key is {at, value, ease?} with numbers");
            Key key;
            key.at = item.get("at")->as_double();
            key.value = item.get("value")->as_double();
            if (!std::isfinite(key.at) || !std::isfinite(key.value)) return std::unexpected(place(index, where) + ": a key's numbers are finite");
            if (const Value* ease = item.get("ease"); ease && !ease->is_null()) {
                const auto parsed = hanim::parse_ease(ease->as_string());
                if (!parsed) return std::unexpected(place(index, where + ".ease") + std::format(": cannot read `{}` as an easing (\"out_cubic\", \"cubic-bezier(0.2, 0, 0, 1)\" …)", ease->as_string()));
                key.ease = *parsed;
            }
            if (!curve.keys.empty() && key.at < curve.keys.back().at)
                return std::unexpected(place(index, where + ".at") + std::format(": {} is before the key above it ({}): keys go by time", key.at, curve.keys.back().at));
            curve.keys.push_back(key);
        }
        out.push_back(std::move(curve));
    }
    return out;
}

Value write(std::span<const Curve> curves) {
    Value::List list;
    for (const Curve& curve : curves) {
        Value one;
        one.set("id", curve.id);
        if (!curve.name.empty()) one.set("name", curve.name);
        if (!curve.color.empty()) one.set("color", curve.color);
        if (curve.locked) one.set("locked", true);
        Value::List keys;
        for (const Key& key : curve.keys) {
            Value item;
            item.set("at", key.at).set("value", key.value);
            if (!(key.ease == hanim::ease::linear)) item.set("ease", hanim::to_string(key.ease));
            keys.push_back(std::move(item));
        }
        one.set("keys", Value(std::move(keys)));
        list.push_back(std::move(one));
    }
    return Value(std::move(list));
}

// ── Addresses ──

std::optional<Address> parse_address(std::string_view text) {
    if (text.empty()) return std::nullopt;
    Address address;
    const auto dot = text.find('.');
    address.curve = std::string(text.substr(0, dot));
    if (address.curve.empty()) return std::nullopt;
    if (dot == std::string_view::npos) return address;
    std::string_view rest = text.substr(dot + 1);
    if (rest.size() < 2 || (rest[0] != 'k' && rest[0] != 'h')) return std::nullopt;
    const bool handle = rest[0] == 'h';
    rest.remove_prefix(1);
    const auto point = rest.find('.');
    if (handle != (point != std::string_view::npos)) return std::nullopt;
    const std::string_view digits = rest.substr(0, point);
    const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), address.key);
    if (parsed.ec != std::errc{} || parsed.ptr != digits.data() + digits.size()) return std::nullopt;
    if (handle) {
        const std::string_view which = rest.substr(point + 1);
        if (which != "1" && which != "2") return std::nullopt;
        address.handle = which == "1" ? 1 : 2;
    }
    address.kind = handle ? Address::Kind::handle : Address::Kind::key;
    return address;
}

std::string key_address(std::string_view curve, std::size_t key) { return std::format("{}.k{}", curve, key); }
std::string handle_address(std::string_view curve, std::size_t key, int handle) { return std::format("{}.h{}.{}", curve, key, handle); }

std::string address_of(const Address& address) {
    switch (address.kind) {
        case Address::Kind::curve: return address.curve;
        case Address::Kind::key: return key_address(address.curve, address.key);
        case Address::Kind::handle: return handle_address(address.curve, address.key, address.handle);
    }
    return address.curve;
}

// ── The Bézier controls ──

std::optional<std::array<double, 4>> bezier_of(const hanim::Ease& ease) noexcept {
    if (ease.kind != hanim::EaseKind::cubic_bezier) return std::nullopt;
    return ease.p;
}

hanim::Ease fit_bezier(const hanim::Ease& ease) noexcept {
    if (ease.kind == hanim::EaseKind::cubic_bezier) return ease;
    // Hermite's form: the time's control points a third and two thirds along, the change's from the slopes at both ends.
    const double start = ease.slope(0), end = ease.slope(1);
    return hanim::Ease::bezier(1.0 / 3.0, start / 3.0, 2.0 / 3.0, 1.0 - end / 3.0);
}

hanim::Ease with_handle(const hanim::Ease& ease, int handle, double x, double y) noexcept {
    std::array<double, 4> p = fit_bezier(ease).p;
    const std::size_t at = handle == 2 ? 2 : 0;
    p[at] = x, p[at + 1] = y;
    return hanim::Ease::bezier(p[0], p[1], p[2], p[3]);
}

std::optional<Vec> handle_position(const Key& from, const Key& to, int handle) noexcept {
    const auto bezier = bezier_of(from.ease);
    if (!bezier) return std::nullopt;
    const std::size_t at = handle == 2 ? 2 : 0;
    return Vec{from.at + (*bezier)[at] * (to.at - from.at), from.value + (*bezier)[at + 1] * (to.value - from.value)};
}

std::optional<Vec> handle_square(const Key& from, const Key& to, Vec position) noexcept {
    const double time = to.at - from.at, change = to.value - from.value;
    if (!(time > 1e-12) || !(std::abs(change) > 1e-12)) return std::nullopt;
    return Vec{(position.x - from.at) / time, (position.y - from.value) / change};
}

std::optional<Split> split_bezier(const hanim::Ease& ease, double along) noexcept {
    const auto bezier = bezier_of(ease);
    if (!bezier || !(along > 0) || !(along < 1)) return std::nullopt;
    const auto time_at = [&](double t) {  // x(t): monotone for controls within 0 to 1
        const double u = 1 - t;
        return 3 * u * u * t * (*bezier)[0] + 3 * u * t * t * (*bezier)[2] + t * t * t;
    };
    double low = 0, high = 1;
    for (int step = 0; step < 64; ++step) {
        const double middle = (low + high) / 2;
        (time_at(middle) < along ? low : high) = middle;
    }
    const double t = (low + high) / 2;
    const auto lerp = [&](Vec a, Vec b) { return Vec{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}; };
    const Vec p0{0, 0}, p1{(*bezier)[0], (*bezier)[1]}, p2{(*bezier)[2], (*bezier)[3]}, p3{1, 1};
    const Vec p01 = lerp(p0, p1), p12 = lerp(p1, p2), p23 = lerp(p2, p3), p012 = lerp(p01, p12), p123 = lerp(p12, p23), cut = lerp(p012, p123);
    const double rest_x = 1 - cut.x, rest_y = 1 - cut.y;
    if (!(std::abs(cut.y) > 1e-9) || !(std::abs(rest_y) > 1e-9) || !(cut.x > 1e-9) || !(rest_x > 1e-9)) return std::nullopt;
    Split out;
    out.before = hanim::Ease::bezier(p01.x / cut.x, p01.y / cut.y, p012.x / cut.x, p012.y / cut.y);
    out.after = hanim::Ease::bezier((p123.x - cut.x) / rest_x, (p123.y - cut.y) / rest_y, (p23.x - cut.x) / rest_x, (p23.y - cut.y) / rest_y);
    out.progress = cut.y;
    return out;
}

// ── Reading ──

double value_at(const Curve& curve, double time) noexcept {
    if (curve.keys.empty()) return 0;
    if (time <= curve.keys.front().at) return curve.keys.front().value;
    if (time >= curve.keys.back().at) return curve.keys.back().value;
    for (std::size_t at = 1; at < curve.keys.size(); ++at) {
        const Key& to = curve.keys[at];
        if (time >= to.at) continue;
        const Key& from = curve.keys[at - 1];
        return from.value + (to.value - from.value) * from.ease((time - from.at) / (to.at - from.at));
    }
    return curve.keys.back().value;
}

void Extent::include(Vec point) noexcept {
    low = {std::min(low.x, point.x), std::min(low.y, point.y)};
    high = {std::max(high.x, point.x), std::max(high.y, point.y)};
}

Extent extent_of(const Curve& curve) noexcept {
    Extent out;
    for (std::size_t at = 0; at < curve.keys.size(); ++at) {
        const Key& key = curve.keys[at];
        out.include({key.at, key.value});
        if (at + 1 == curve.keys.size()) break;
        const Key& next = curve.keys[at + 1];
        for (const int handle : {1, 2})
            if (const auto position = handle_position(key, next, handle)) out.include(*position);
        constexpr int samples = 24;  // an easing that overshoots (back, elastic) goes beyond its keys
        for (int step = 1; step < samples; ++step) {
            const double along = static_cast<double>(step) / samples;
            out.include({key.at + (next.at - key.at) * along, key.value + (next.value - key.value) * key.ease(along)});
        }
    }
    return out;
}

// ── Snapping ──

double snap(double value, double step) noexcept {
    if (!(step > 0)) return value;
    const double snapped = std::round(value / step) * step;
    // 0.15 and not 0.15000000000000002: a snapped number is what a person would write.
    return std::abs(snapped) < 1e9 ? std::round(snapped * 1e10) / 1e10 : snapped;
}

double grid_step(double span, int count) noexcept {
    if (!(span > 0) || count < 1) return 1;
    const double raw = span / count, power = std::pow(10.0, std::floor(std::log10(raw))), unit = raw / power;
    return (unit < 1.5 ? 1.0 : unit < 3.5 ? 2.0 : unit < 7.5 ? 5.0 : 10.0) * power;
}

}  // namespace omui::curve
