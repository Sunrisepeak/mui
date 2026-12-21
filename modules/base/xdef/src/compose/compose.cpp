// mlibs.xdef.compose — documents composed by id, each value with where it was written (see compose.cppm).
module mlibs.xdef.compose;

import std;
import mlibs.json;

namespace mlibs::xdef::compose {

namespace {

using Value = Composed::Value;
constexpr std::array<std::string_view, 4> composing{"$from", "$layers", "$override", "$variants"};

Value read_value(const mlibs::json::Node& node, const std::string& file, const std::string& how) {
    Value out;
    out.origin = {file, node.pointer(), how};
    if (node.is_object()) {
        out.kind = Value::Kind::object;
        for (const auto& [key, member] : node.members()) out.members.emplace_back(key, read_value(member, file, how));
    } else if (node.is_array()) {
        out.kind = Value::Kind::array;
        for (const auto& item : node.items()) out.items.push_back(read_value(item, file, how));
    } else if (node.is_null()) {
        out.kind = Value::Kind::null;
    } else {
        out.kind = Value::Kind::scalar;
        out.scalar = node.dump();
    }
    return out;
}

Value* member(Value& value, std::string_view key) {
    for (auto& [name, child] : value.members)
        if (name == key) return &child;
    return nullptr;
}

std::optional<std::string> id_of(const Value& value) {
    if (value.kind != Value::Kind::object) return std::nullopt;
    for (const auto& [name, child] : value.members)
        if (name == "id" && child.kind == Value::Kind::scalar && child.scalar.starts_with('"')) return child.scalar;
    return std::nullopt;
}

bool removes(const Value& value) {
    for (const auto& [name, child] : value.members)
        if (name == "$remove" && child.scalar == "true") return true;
    return false;
}

bool keyed(const Value& value) {
    return value.kind == Value::Kind::array && !value.items.empty() && std::ranges::all_of(value.items, [](const Value& item) { return id_of(item).has_value(); });
}

// `over` laid over `base`.
void merge(Value& base, const Value& over) {
    if (base.kind == Value::Kind::object && over.kind == Value::Kind::object) {
        for (const auto& [key, child] : over.members) {
            if (Value* there = member(base, key)) merge(*there, child);
            else base.members.emplace_back(key, child);
        }
        return;
    }
    if (keyed(base) && (keyed(over) || over.items.empty()) && over.kind == Value::Kind::array) {
        for (const Value& item : over.items) {
            const auto id = id_of(item);
            const auto found = std::ranges::find_if(base.items, [&](const Value& one) { return id_of(one) == id; });
            if (removes(item)) {
                if (found != base.items.end()) base.items.erase(found);
            } else if (found != base.items.end()) {
                merge(*found, item);
            } else {
                base.items.push_back(item);
            }
        }
        return;
    }
    base = over;
}

// The entry with `id` (as JSON text) in an id-keyed array anywhere under `value`, depth first.
Value* entry(Value& value, const std::string& id) {
    if (value.kind == Value::Kind::array)
        for (Value& item : value.items) {
            if (id_of(item) == id) return &item;
            if (Value* inner = entry(item, id)) return inner;
        }
    if (value.kind == Value::Kind::object)
        for (auto& [name, child] : value.members)
            if (Value* inner = entry(child, id)) return inner;
    return nullptr;
}

std::string serialized(const Value& value) {
    switch (value.kind) {
        case Value::Kind::null: return "null";
        case Value::Kind::scalar: return value.scalar;
        case Value::Kind::array: {
            std::string out = "[";
            for (std::size_t index = 0; index < value.items.size(); ++index) out += (index ? "," : "") + serialized(value.items[index]);
            return out + "]";
        }
        case Value::Kind::object: {
            std::string out = "{";
            for (std::size_t index = 0; index < value.members.size(); ++index)
                out += std::format("{}{}:{}", index ? "," : "", mlibs::json::quote(value.members[index].first), serialized(value.members[index].second));
            return out + "}";
        }
    }
    return "null";
}

std::vector<std::string> tokens_of(std::string_view pointer) {
    std::vector<std::string> out;
    if (pointer.empty()) return out;
    for (const auto part : std::views::split(pointer.substr(1), '/')) {
        std::string token;
        const std::string_view raw(part.begin(), part.end());
        for (std::size_t index = 0; index < raw.size(); ++index) {
            if (raw[index] == '~' && index + 1 < raw.size()) {
                token += raw[index + 1] == '1' ? '/' : '~';
                ++index;
            } else {
                token += raw[index];
            }
        }
        out.push_back(std::move(token));
    }
    return out;
}

Value* at(Value& value, std::string_view pointer) {
    Value* here = &value;
    for (const std::string& token : tokens_of(pointer)) {
        if (here->kind == Value::Kind::object) {
            here = member(*here, token);
        } else if (here->kind == Value::Kind::array) {
            std::size_t index = 0;
            const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), index);
            here = error == std::errc{} && end == token.data() + token.size() && index < here->items.size() ? &here->items[index] : nullptr;
        } else {
            here = nullptr;
        }
        if (!here) return nullptr;
    }
    return here;
}

bool is_lazy(const Value& value) {
    return value.kind == Value::Kind::object && value.members.size() == 1 && value.members[0].first == "$lazy" && value.members[0].second.scalar.starts_with('"');
}

void find_lazy(const Value& value, const std::string& pointer, std::vector<std::string>& out) {
    if (is_lazy(value)) return out.push_back(pointer);
    if (value.kind == Value::Kind::object)
        for (const auto& [name, child] : value.members) find_lazy(child, pointer + "/" + mlibs::json::escape(name), out);
    if (value.kind == Value::Kind::array)
        for (std::size_t index = 0; index < value.items.size(); ++index) find_lazy(value.items[index], std::format("{}/{}", pointer, index), out);
}

class Composer {
public:
    explicit Composer(const Options& options) : options_(options) {}

    // A document's value composed, and its snapshot's wrapper (`$format`, the kind's key) when it has one.
    std::expected<Value, std::string> document(std::string_view file, const std::string& how, std::string* format = nullptr, std::string* kind = nullptr) {
        if (std::ranges::find(open_, file) != open_.end()) return std::unexpected(std::format("`{}` is composed of itself ({} names it again)", file, open_.back()));
        const auto text = options_.read ? options_.read(file) : std::nullopt;
        if (!text) return std::unexpected(open_.empty() ? std::format("`{}` cannot be read", file) : std::format("`{}` cannot be read (named by {})", file, open_.back()));
        auto parsed = mlibs::json::Document::parse(*text, std::string(file));
        if (!parsed) return std::unexpected(parsed.error().text());
        documents_.push_back(std::make_unique<mlibs::json::Document>(std::move(*parsed)));
        mlibs::json::Node node = documents_.back()->root();
        // A snapshot: `{"$format": "<kind>@<major>", "<kind>": value}` — its value is composed.
        if (node.is_object() && node["$format"].is_string() && node.size() == 2) {
            for (const auto& [key, child] : node.members())
                if (key != "$format") {
                    if (format) *format = *node["$format"].text();
                    if (kind) *kind = key;
                    node = child;
                }
        }
        open_.emplace_back(file);
        auto composed = value(node, std::string(file), how);
        open_.pop_back();
        return composed;
    }

    const std::set<std::string, std::less<>>& declared() const { return declared_; }

private:
    // A value composed: an object may be an instance (`$from`), laid over (`$layers`), and set by id (`$override`,
    // `$variants`), at any depth; a part to load later (`$lazy`) is kept as it is.
    std::expected<Value, std::string> value(const mlibs::json::Node& node, const std::string& file, const std::string& how) {
        if (node.is_array()) {
            Value out;
            out.kind = Value::Kind::array;
            out.origin = {file, node.pointer(), how};
            for (const auto& item : node.items()) {
                auto made = value(item, file, how);
                if (!made) return made;
                out.items.push_back(std::move(*made));
            }
            return out;
        }
        if (!node.is_object() || node["$lazy"]) return read_value(node, file, how);
        Value base;
        base.kind = Value::Kind::object;
        base.origin = {file, node.pointer(), how};
        if (const auto from = node["$from"]) {
            if (!from.is_string()) return std::unexpected(std::format("{}: {} names a document", file, from.pointer()));
            auto made = document(*from.text(), "from");
            if (!made) return made;
            base = std::move(*made);
            base.origin = {file, node.pointer(), how};
        }
        if (const auto layers = node["$layers"]) {
            for (const auto& layer : layers.items()) {
                if (!layer.is_string()) return std::unexpected(std::format("{}: {} names a document", file, layer.pointer()));
                auto made = document(*layer.text(), "layer");
                if (!made) return made;
                merge(base, *made);
            }
        }
        Value own;
        own.kind = Value::Kind::object;
        own.origin = base.origin;
        for (const auto& [key, child] : node.members()) {
            if (std::ranges::find(composing, key) != composing.end()) continue;
            auto made = value(child, file, how);
            if (!made) return made;
            own.members.emplace_back(key, std::move(*made));
        }
        merge(base, own);
        if (node["$from"]) {
            // An instance reads as written: its own members first, in its order, then what it takes from its document.
            std::ranges::stable_partition(base.members, [&](const auto& entry) {
                return std::ranges::any_of(own.members, [&](const auto& written) { return written.first == entry.first; });
            });
            std::ranges::stable_sort(base.members, std::less{}, [&](const auto& entry) {
                const auto written = std::ranges::find_if(own.members, [&](const auto& one) { return one.first == entry.first; });
                return written == own.members.end() ? own.members.size() : static_cast<std::size_t>(written - own.members.begin());
            });
        }
        if (const auto list = node["$override"])
            if (auto applied = overrides(base, list, file, "override"); !applied) return std::unexpected(applied.error());
        if (const auto variants = node["$variants"]) {
            for (const auto& [name, set] : variants.members()) declared_.insert(name);
            for (const std::string& chosen : options_.variants)
                if (const auto set = variants[chosen])
                    if (auto applied = overrides(base, set, file, "variant:" + chosen); !applied) return std::unexpected(applied.error());
        }
        return base;
    }

    std::expected<void, std::string> overrides(Value& into, const mlibs::json::Node& list, const std::string& file, const std::string& how) {
        for (const auto& one : list.items()) {
            const auto id = one["id"].text();
            if (!id) return std::unexpected(std::format("{}: {} names the entry it sets by `id`", file, one.pointer()));
            Value* target = entry(into, mlibs::json::quote(*id));
            if (!target) return std::unexpected(std::format("{}: {} names `{}`, which no entry has", file, one.pointer(), *id));
            Value fields = read_value(one, file, how);
            std::erase_if(fields.members, [](const auto& field) { return field.first == "id"; });
            merge(*target, fields);
        }
        return {};
    }

    const Options& options_;
    std::vector<std::string> open_;
    std::vector<std::unique_ptr<mlibs::json::Document>> documents_;
    std::set<std::string, std::less<>> declared_;
};

}  // namespace

std::expected<Composed, std::string> Composed::of(std::string_view file, const Options& options) {
    Composed out;
    out.options_ = options;
    Composer composer(out.options_);
    auto root = composer.document(file, "document", &out.format_, &out.kind_);
    if (!root) return std::unexpected(root.error());
    for (const std::string& chosen : options.variants)
        if (!composer.declared().contains(chosen)) return std::unexpected(std::format("the variant `{}` is declared by no document of `{}`", chosen, file));
    out.root_ = std::make_shared<Value>(std::move(*root));
    return out;
}

std::string Composed::json() const {
    const std::string value = serialized(*root_);
    if (kind_.empty()) return value;
    return std::format("{{\"$format\":{},{}:{}}}", mlibs::json::quote(format_), mlibs::json::quote(kind_), value);
}

std::optional<Origin> Composed::origin(std::string_view pointer) const {
    const Value* found = at(*root_, pointer);
    if (!found) return std::nullopt;
    return found->origin;
}

std::vector<std::string> Composed::lazy() const {
    std::vector<std::string> out;
    find_lazy(*root_, "", out);
    return out;
}

std::expected<void, std::string> Composed::expand(std::string_view pointer) {
    Value* part = at(*root_, pointer);
    if (!part || !is_lazy(*part)) return std::unexpected(std::format("nothing is left to load at `{}`", pointer));
    auto named = mlibs::json::Document::parse(part->members[0].second.scalar, "lazy");
    const std::string file = named ? named->root().text().value_or("") : std::string();
    Composer composer(options_);
    auto loaded = composer.document(file, "lazy");
    if (!loaded) return std::unexpected(loaded.error());
    *part = std::move(*loaded);
    return {};
}

}  // namespace mlibs::xdef::compose
