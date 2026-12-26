module meng.agent;

import std;
import openas;
import mlibs.json;
import mlibs.base64;
import mlibs.hash;
import :design;
import :envelope;
import mlibs.ascii;

namespace meng::agent {

std::vector<std::string_view> facet_names(const Facets& facets) {
    std::vector<std::string_view> names;
    if (facets.sources) names.push_back("sources");
    if (facets.operations) names.push_back("operations");
    if (facets.structure) names.push_back("structure");
    if (facets.properties) names.push_back("properties");
    if (facets.preview) names.push_back("preview");
    if (facets.time) names.push_back("time");
    if (facets.space) names.push_back("space");
    if (facets.diff) names.push_back("diff");
    if (facets.reach) names.push_back("reach");
    if (facets.assets) names.push_back("assets");
    if (facets.world) names.push_back("world");
    return names;
}

namespace {

constexpr std::array value_types{
    std::pair{ValueType::number, std::string_view("number")},     std::pair{ValueType::integer, std::string_view("integer")},
    std::pair{ValueType::boolean, std::string_view("boolean")},   std::pair{ValueType::text, std::string_view("text")},
    std::pair{ValueType::vector, std::string_view("vector")},     std::pair{ValueType::color, std::string_view("color")},
    std::pair{ValueType::duration, std::string_view("duration")}, std::pair{ValueType::ease, std::string_view("ease")},
    std::pair{ValueType::choice, std::string_view("choice")},     std::pair{ValueType::reference, std::string_view("reference")},
    std::pair{ValueType::rotation, std::string_view("rotation")}, std::pair{ValueType::list, std::string_view("list")},
    std::pair{ValueType::json, std::string_view("json")},         std::pair{ValueType::keys, std::string_view("keys")},
    std::pair{ValueType::path, std::string_view("path")},
};

std::string lacks(std::string_view facet) { return std::format("it has no `{}` facet", facet); }

}  // namespace

std::string_view value_type_name(ValueType type) noexcept {
    for (const auto& [each, name] : value_types)
        if (each == type) return name;
    return "json";
}

std::optional<ValueType> parse_value_type(std::string_view text) noexcept {
    for (const auto& [each, name] : value_types)
        if (name == text) return each;
    return std::nullopt;
}

std::expected<std::vector<DesignNode>, std::string> Design::children(std::string_view) { return std::unexpected(lacks("structure")); }
std::expected<std::vector<DesignProperty>, std::string> Design::properties(std::string_view) { return std::unexpected(lacks("properties")); }
std::expected<DesignTime, std::string> Design::time(std::string_view) { return std::unexpected(lacks("time")); }
std::expected<Picture, std::string> Design::preview(const PreviewAsk&) { return std::unexpected(lacks("preview")); }
std::expected<std::vector<std::string>, std::string> Design::at(std::string_view, double, double, double) { return std::unexpected(lacks("preview")); }
std::expected<std::vector<DesignBox>, std::string> Design::boxes(std::string_view, double) { return std::unexpected(lacks("space")); }
std::expected<SourcePlace, std::string> Design::source_of(std::string_view) { return std::unexpected(std::string("its sources keep no places of nodes")); }
std::expected<std::vector<DesignPlacement>, std::string> Design::placements(std::string_view, double) { return std::unexpected(lacks("world")); }
std::expected<DesignForm, std::string> Design::form(std::string_view, double) { return std::unexpected(std::string("its nodes have no form of their own: a box, a sphere, a cylinder or a plane, as `space` says")); }
std::expected<std::unique_ptr<Design>, std::string> Design::version(const std::map<std::string, std::string>&) { return std::unexpected(lacks("diff")); }
std::expected<std::vector<DesignAsset>, std::string> Design::assets() { return std::unexpected(lacks("assets")); }

std::expected<DesignState, std::string> read_state(Design& design, std::string_view at, std::size_t most) {
    if (!design.facets().structure) return std::unexpected(lacks("structure"));
    const bool properties = design.facets().properties;
    DesignState out;
    std::vector<std::string> pending{std::string(at)};
    bool first = true;
    while (!pending.empty()) {
        const std::string parent = std::move(pending.back());
        pending.pop_back();
        auto children = design.children(parent);
        if (!children) {
            if (first) return std::unexpected(children.error());
            continue;  // a node read a moment ago and gone: a state is compared as far as it reads
        }
        first = false;
        for (std::size_t index = 0; index < children->size(); ++index) {
            DesignNode& node = (*children)[index];
            if (out.nodes.size() == most) {
                out.whole = false;
                return out;
            }
            DesignState::Node one{.kind = std::move(node.kind), .parent = parent, .index = index, .values = {}};
            if (properties)
                if (auto values = design.properties(node.address))
                    for (DesignProperty& property : *values) one.values.emplace(std::move(property.name), property.value.empty() ? std::string("null") : std::move(property.value));
            if (node.children > 0) pending.push_back(node.address);
            out.nodes.insert_or_assign(std::move(node.address), std::move(one));
        }
    }
    return out;
}

std::string_view change_name(DesignChange::Kind kind) noexcept {
    switch (kind) {
        case DesignChange::Kind::added: return "added";
        case DesignChange::Kind::removed: return "removed";
        case DesignChange::Kind::retyped: return "retyped";
        case DesignChange::Kind::moved: return "moved";
        case DesignChange::Kind::changed: return "changed";
    }
    return "changed";
}

namespace {

// Two values the same as JSON: the same text, the same number, or the same once read and written again.
bool same_value(const std::string& one, const std::string& other) {
    if (one == other) return true;
    auto first = mlibs::json::Document::parse(one, "value");
    auto second = mlibs::json::Document::parse(other, "value");
    if (!first || !second) return false;
    // A number is its value, however written (1, 1.0, 1e0).
    if (first->root().is_number() && second->root().is_number()) return first->root().number() == second->root().number();
    return first->root().dump() == second->root().dump();
}

// The addresses among `siblings` (both states' nodes kept under one parent, by their place in the second) out of the
// first's order: those not on a longest run whose places in the first rise.
std::set<std::string> out_of_order(std::vector<std::pair<std::size_t, std::string>> siblings) {
    // Patience sorting: tails[k] the least first-state place ending a rising run of k + 1; links to rebuild the run.
    std::vector<std::size_t> tails, previous(siblings.size(), siblings.size());
    for (std::size_t index = 0; index < siblings.size(); ++index) {
        const auto at = std::ranges::lower_bound(tails, siblings[index].first, {}, [&](std::size_t kept) { return siblings[kept].first; });
        const auto length = static_cast<std::size_t>(at - tails.begin());
        if (length > 0) previous[index] = tails[length - 1];
        if (at == tails.end()) tails.push_back(index);
        else *at = index;
    }
    std::set<std::string> out;
    for (const auto& [place, address] : siblings) out.insert(address);
    for (std::size_t index = tails.empty() ? siblings.size() : tails.back(); index < siblings.size(); index = previous[index]) out.erase(siblings[index].second);
    return out;
}

std::string where(const DesignState::Node& node) { return std::format("{{\"parent\":{},\"index\":{}}}", json_text(node.parent), node.index); }

}  // namespace

std::vector<DesignChange> diff(const DesignState& before, const DesignState& after) {
    // The nodes in both that stay under the same parent, by parent, in the second state's order: those out of the first's.
    std::map<std::string, std::vector<std::pair<std::size_t, std::string>>> kept;
    std::map<std::string, std::size_t> after_place;
    for (const auto& [address, node] : after.nodes)
        if (const auto was = before.nodes.find(address); was != before.nodes.end() && was->second.parent == node.parent) after_place[address] = node.index;
    for (const auto& [address, index] : after_place) kept[after.nodes.at(address).parent].emplace_back(index, address);
    std::set<std::string> reordered;
    for (auto& [parent, siblings] : kept) {
        std::ranges::sort(siblings);
        std::vector<std::pair<std::size_t, std::string>> by_first;
        for (const auto& [index, address] : siblings) by_first.emplace_back(before.nodes.at(address).index, address);
        reordered.merge(out_of_order(std::move(by_first)));
    }
    std::vector<DesignChange> out;
    auto old = before.nodes.begin();
    auto now = after.nodes.begin();
    // Both maps in address order: one pass, as a merge.
    while (old != before.nodes.end() || now != after.nodes.end()) {
        if (now == after.nodes.end() || (old != before.nodes.end() && old->first < now->first)) {
            out.push_back({.address = old->first, .kind = DesignChange::Kind::removed, .property = {}, .before = old->second.kind, .after = {}});
            ++old;
            continue;
        }
        if (old == before.nodes.end() || now->first < old->first) {
            out.push_back({.address = now->first, .kind = DesignChange::Kind::added, .property = {}, .before = {}, .after = now->second.kind});
            ++now;
            continue;
        }
        if (old->second.kind != now->second.kind)
            out.push_back({.address = now->first, .kind = DesignChange::Kind::retyped, .property = {}, .before = old->second.kind, .after = now->second.kind});
        if (old->second.parent != now->second.parent || reordered.contains(now->first))
            out.push_back({.address = now->first, .kind = DesignChange::Kind::moved, .property = {}, .before = where(old->second), .after = where(now->second)});
        std::set<std::string> names;
        for (const auto& [name, value] : old->second.values) names.insert(name);
        for (const auto& [name, value] : now->second.values) names.insert(name);
        for (const std::string& name : names) {
            const auto was = old->second.values.find(name);
            const auto is = now->second.values.find(name);
            const std::string from = was == old->second.values.end() ? "null" : was->second, to = is == now->second.values.end() ? "null" : is->second;
            if (!same_value(from, to)) out.push_back({.address = now->first, .kind = DesignChange::Kind::changed, .property = name, .before = from, .after = to});
        }
        ++old;
        ++now;
    }
    return out;
}

namespace {

// `value` as JSON with each place `{"$<name>":{}}` replaced by what `with` gives for it.
std::string filled(mlibs::json::Node value, const Filled& with, std::string& missing) {
    if (value.is_object()) {
        const auto members = value.members();
        if (members.size() == 1 && members.front().first.starts_with('$')) {
            const std::string_view place = members.front().first;
            if (place == "$value") {
                if (with.value.empty()) missing = place;
                return with.value.empty() ? std::string("null") : with.value;
            }
            if (place == "$parent") return json_text(with.parent);
            if (place == "$address") return json_text(with.address);
            if (place == "$row") {
                if (with.row.empty()) missing = place;
                return json_text(with.row);
            }
            if (place == "$index") {
                if (!with.index) missing = place;
                return with.index ? std::to_string(*with.index) : std::string("null");
            }
        }
        std::string out = "{";
        for (const auto& [key, member] : members) out += std::format("{}{}:{}", out.size() > 1 ? "," : "", json_text(key), filled(member, with, missing));
        return out + "}";
    }
    if (value.is_array()) {
        std::string out = "[";
        for (const auto& item : value.items()) out += std::format("{}{}", out.size() > 1 ? "," : "", filled(item, with, missing));
        return out + "]";
    }
    return value.dump();
}

}  // namespace

std::expected<std::string, std::string> fill(std::string_view request, const Filled& with) {
    auto parsed = mlibs::json::Document::parse(request, "request");
    if (!parsed) return std::unexpected(std::format("the request to fill is not JSON: {}", parsed.error().text()));
    if (!parsed->root().is_object()) return std::unexpected(std::string("the request to fill is not a JSON object"));
    std::string missing;
    std::string out = filled(parsed->root(), with, missing);
    if (!missing.empty()) return std::unexpected(std::format("the request has a place `{}` and nothing was given for it", missing));
    return out;
}

std::string operation_of(std::string_view request) {
    auto parsed = mlibs::json::Document::parse(request, "request");
    if (!parsed || !parsed->root().is_object()) return {};
    return parsed->root()["op"].text().value_or("");
}

namespace {

std::string number_text(double value) {
    if (!std::isfinite(value)) return "null";
    std::string out = std::format("{}", value);
    return out;
}

// A request written by the subject (a write, an insert), as JSON in an answer: itself when it reads, else a string.
std::string request_json(std::string_view request) {
    auto parsed = mlibs::json::Document::parse(request, "request");
    return parsed && parsed->root().is_object() ? parsed->root().dump() : json_text(request);
}

std::string node_json(const DesignNode& node, std::string_view parent, std::size_t depth) {
    return std::format("{{\"address\":{},\"kind\":{},\"label\":{},\"children\":{},\"parent\":{},\"depth\":{}}}", json_text(node.address), json_text(node.kind),
                       json_text(node.label), node.children, json_text(parent), depth);
}

std::string property_json(const DesignProperty& property, bool brief) {
    std::string out = std::format("{{\"name\":{},\"type\":{},\"value\":{}", json_text(property.name), json_text(value_type_name(property.type)),
                                  property.value.empty() ? std::string("null") : property.value);
    if (!property.values.empty()) {
        // A list, as an operation's parameter says its words.
        out += ",\"values\":[";
        std::string_view between;
        for (const auto word : std::views::split(std::string_view(property.values), ' '))
            if (!std::string_view(word).empty()) out += std::format("{}{}", std::exchange(between, ","), json_text(std::string_view(word)));
        out += "]";
    }
    if (!property.unit.empty()) out += std::format(",\"unit\":{}", json_text(property.unit));
    if (!brief) {
        if (property.minimum) out += std::format(",\"minimum\":{}", number_text(*property.minimum));
        if (property.maximum) out += std::format(",\"maximum\":{}", number_text(*property.maximum));
        if (property.animatable) out += ",\"animatable\":true";
        if (property.optional) out += ",\"optional\":true";
        if (!property.fallback.empty()) out += std::format(",\"fallback\":{}", property.fallback);
        out += property.write.empty() ? std::string(",\"write\":null") : std::format(",\"write\":{}", request_json(property.write));
    }
    if (!property.computed.empty()) out += std::format(",\"computed\":{}", json_text(property.computed));  // why it is not written: said briefly too
    return out + "}";
}

bool lower_contains(std::string_view text, std::string_view word) {
    if (word.empty()) return true;
    const auto lower = [](char letter) { return mlibs::ascii::lower(letter); };
    return std::ranges::search(text, word, {}, lower, lower).begin() != text.end();
}

// Whether a node's address is `at` or inside it (by its words; claims' `within`); everything is under "".
bool under(std::string_view address, std::string_view at) { return at.empty() || within(address, at); }

std::string ways_out(std::string_view subject, const Facets& facets) {
    std::string out = std::format("[{}", way_out(std::format("what `{}` is, with the facets it has", subject),
                                                 std::format("{{\"op\":\"describe\",\"subject\":{}}}", json_text(subject))));
    if (facets.structure) out += "," + way_out("its nodes at the top", std::format("{{\"op\":\"tree\",\"subject\":{}}}", json_text(subject)));
    return out + "]";
}

}  // namespace

bool design_request(std::string_view op) noexcept {
    return op == "tree" || op == "props" || op == "time" || op == "preview" || op == "at" || op == "space" || op == "form" || op == "diff" || op == "assets" || op == "sources";
}

void answer_design(std::string_view subject, Design& design, const Request& request, Answer& answer) {
    const Facets facets = design.facets();
    const std::string_view op = request.op;
    const auto missing_facet = [&](std::string_view facet) {
        std::string has;
        for (const std::string_view name : facet_names(facets)) has += std::format("{}{}", has.empty() ? "" : ", ", name);
        answer.fail(openas::error_code::not_found, std::format("`{}` has no `{}` facet (it has: {})", subject, facet, has.empty() ? "none" : has),
                    openas::exit_code::failed, ways_out(subject, facets));
    };
    const auto refuse = [&](std::string_view code, const std::string& text) { answer.fail(code, text, openas::exit_code::failed, ways_out(subject, facets)); };

    if (op == "tree") {
        if (!facets.structure) return missing_facet("structure");
        const std::string at = request["at"].text().value_or("");
        const auto depth = static_cast<std::size_t>(std::clamp<std::int64_t>(request["depth"].integer().value_or(1), 1, 32));
        const auto limit = static_cast<std::size_t>(std::clamp<std::int64_t>(request["limit"].integer().value_or(100), 1, 1000));
        const auto skip = static_cast<std::size_t>(std::max<std::int64_t>(0, request["cursor"].integer().value_or(0)));
        const std::string kind = request["kind"].text().value_or("");
        const std::string query = request["q"].text().value_or("");
        std::string listed;
        std::size_t matched = 0, given = 0;
        bool more = false;
        struct Visit {
            std::string address;
            std::size_t depth;
        };
        // Depth first, in each node's own order: a stack of the nodes still to visit, their children pushed reversed.
        std::vector<std::pair<DesignNode, Visit>> stack;
        auto first = design.children(at);
        if (!first) return refuse(openas::error_code::not_found, std::format("`{}`: {}", subject, first.error()));
        for (auto& node : std::views::reverse(*first)) stack.push_back({std::move(node), {at, 1}});
        while (!stack.empty()) {
            auto [node, visit] = std::move(stack.back());
            stack.pop_back();
            if ((kind.empty() || node.kind == kind) && (lower_contains(node.label, query) || lower_contains(node.address, query))) {
                if (matched++ >= skip) {
                    if (given == limit) {
                        more = true;
                        break;
                    }
                    listed += std::format("{}{}", given++ ? "," : "", node_json(node, visit.address, visit.depth));
                }
            }
            if (visit.depth < depth && node.children > 0) {
                auto inner = design.children(node.address);
                if (!inner) return refuse(openas::error_code::failed, std::format("`{}`: {}", subject, inner.error()));
                for (auto& child : std::views::reverse(*inner)) stack.push_back({std::move(child), {node.address, visit.depth + 1}});
            }
        }
        std::string out = std::format("{{\"subject\":{},\"at\":{},\"nodes\":[{}]", json_text(subject), json_text(at), listed);
        out += more ? std::format(",\"cursor\":{}", skip + given) : std::string(",\"cursor\":null");
        if (request["kinds"].boolean().value_or(false)) {
            out += ",\"kinds\":[";
            bool comma = false;
            for (const NodeKind& each : design.kinds()) {
                const auto said = [](const std::string& request) { return request.empty() ? std::string("null") : request_json(request); };
                out += std::format("{}{{\"kind\":{},\"summary\":{},\"insert\":{},\"remove\":{},\"move\":{},\"duplicate\":{}}}", comma ? "," : "", json_text(each.kind),
                                   json_text(each.summary), said(each.insert), said(each.remove), said(each.move), said(each.duplicate));
                comma = true;
            }
            out += "]";
        }
        answer.data(out + "}");
        return answer.result();
    }
    if (op == "props") {
        if (!facets.properties) return missing_facet("properties");
        const auto at = request["at"].text();
        if (!at || at->empty())
            return refuse(openas::error_code::invalid_argument, "`props` names the node: `at`, an address `tree` gave");
        auto properties = design.properties(*at);
        if (!properties) return refuse(openas::error_code::not_found, std::format("`{}`: {}", subject, properties.error()));
        std::vector<std::string> names;
        for (const auto& item : request["names"].items())
            if (auto name = item.text()) names.push_back(*name);
        const bool brief = request["brief"].boolean().value_or(false);
        std::string out = std::format("{{\"subject\":{},\"at\":{},\"properties\":[", json_text(subject), json_text(*at));
        bool comma = false;
        for (const DesignProperty& property : *properties) {
            if (!names.empty() && !std::ranges::contains(names, property.name)) continue;
            out += std::format("{}{}", comma ? "," : "", property_json(property, brief));
            comma = true;
        }
        answer.data(out + "]}");
        return answer.result();
    }
    if (op == "time") {
        if (!facets.time) return missing_facet("time");
        const std::string at = request["at"].text().value_or("");
        auto time = design.time(at);
        if (!time) return refuse(openas::error_code::not_found, std::format("`{}`: {}", subject, time.error()));
        const auto limit = static_cast<std::size_t>(std::clamp<std::int64_t>(request["limit"].integer().value_or(200), 1, 2000));
        const auto said = [](std::string_view name, std::string_view text) { return text.empty() ? std::string() : std::format(",\"{}\":{}", name, json_text(text)); };
        std::string out = std::format("{{\"subject\":{},\"at\":{},\"duration\":{},\"ends\":{},\"rate\":{},\"markers\":[", json_text(subject), json_text(at), number_text(time->duration),
                                      std::isfinite(time->duration), number_text(time->rate));
        for (std::size_t index = 0; index < time->markers.size(); ++index)
            out += std::format("{}{{\"name\":{},\"time\":{}{}{}}}", index ? "," : "", json_text(time->markers[index].name), number_text(time->markers[index].time),
                               said("address", time->markers[index].address), said("row", time->markers[index].row));
        out += "],\"rows\":[";
        for (std::size_t index = 0; index < time->rows.size(); ++index)
            out += std::format("{}{{\"address\":{},\"label\":{},\"kind\":{}}}", index ? "," : "", json_text(time->rows[index].address), json_text(time->rows[index].label),
                               json_text(time->rows[index].kind));
        out += "],\"spans\":[";
        std::size_t given = 0;
        for (const TimeSpan& span : time->spans) {
            if (!under(span.address, at)) continue;
            if (given == limit) break;
            const auto further = [](std::string_view name, const std::string& request) {
                return request.empty() ? std::string() : std::format(",\"{}\":{}", name, request_json(request));
            };
            out += std::format("{}{{\"address\":{},\"label\":{},\"start\":{},\"end\":{},\"write\":{}{}{}{}{}{}{}{}}}", given++ ? "," : "", json_text(span.address), json_text(span.label),
                               number_text(span.start), number_text(span.end), span.write.empty() ? "null" : request_json(span.write), further("starts", span.starts),
                               further("moves", span.moves), further("stretches", span.stretches), further("splits", span.splits), further("removes", span.removes),
                               further("closes", span.closes), said("row", span.row));
        }
        answer.data(out + "]}");
        return answer.result();
    }
    if (op == "preview") {
        if (!facets.preview) return missing_facet("preview");
        const PreviewAsk ask{.at = request["at"].text().value_or(""),
                             .asset = request["asset"].text().value_or(""),
                             .time = request["time"].number().value_or(0),
                             .format = request["format"].text().value_or(""),
                             .scale = std::clamp(request["scale"].number().value_or(1.0), 0.05, 8.0)};
        if (!ask.asset.empty() && !facets.assets) return missing_facet("assets");
        const std::vector<std::string> formats = design.formats();
        if (!ask.format.empty() && !std::ranges::contains(formats, ask.format)) {
            std::string offered;
            for (const std::string& format : formats) offered += std::format("{}{}", offered.empty() ? "" : ", ", format);
            return refuse(openas::error_code::invalid_argument, std::format("`{}` draws no `{}` (it draws: {})", subject, ask.format, offered));
        }
        auto picture = design.preview(ask);
        if (!picture) return refuse(openas::error_code::failed, std::format("`{}`: {}", subject, picture.error()));
        const bool text = picture->format.contains("svg") || picture->format.contains("json");
        std::string out = std::format("{{\"subject\":{},\"time\":{},\"format\":{},\"width\":{},\"height\":{},\"size\":{},\"hash\":\"{:016x}\"", json_text(subject),
                                      number_text(ask.time), json_text(picture->format), picture->width, picture->height, picture->bytes.size(),
                                      mlibs::hash::fnv1a(std::string_view(picture->bytes)));
        if (picture->sharp) out += ",\"sharp\":true";
        if (picture->pending) out += ",\"pending\":true";
        // Bytes only when wanted: an agent comparing two moments needs the hashes alone.
        if (request["bytes"].boolean().value_or(true)) {
            if (text) out += std::format(",\"encoding\":\"text\",\"bytes\":{}", json_text(picture->bytes));
            else
                out += std::format(",\"encoding\":\"base64\",\"bytes\":\"{}\"",
                                   mlibs::base64::encode(std::span(reinterpret_cast<const std::uint8_t*>(picture->bytes.data()), picture->bytes.size())));
        }
        answer.data(out + "}");
        return answer.result();
    }
    if (op == "space" && request["dimensions"].integer().value_or(2) == 3) {
        if (!facets.world) return missing_facet("world");
        const std::string of = request["of"].text().value_or("");
        const double time = request["time"].number().value_or(0);
        auto placements = design.placements(of, time);
        if (!placements) return refuse(openas::error_code::not_found, std::format("`{}`: {}", subject, placements.error()));
        const auto numbers = [](std::span<const double> values) {
            std::string out = "[";
            for (std::size_t index = 0; index < values.size(); ++index) out += std::format("{}{}", index ? "," : "", number_text(values[index]));
            return out + "]";
        };
        const auto named = [](const std::string& name) { return name.empty() ? std::string("null") : json_text(name); };
        std::string out = std::format("{{\"subject\":{},\"of\":{},\"time\":{},\"placements\":[", json_text(subject), json_text(of), number_text(time));
        for (std::size_t index = 0; index < placements->size(); ++index) {
            const DesignPlacement& placed = (*placements)[index];
            out += std::format("{}{{\"address\":{},\"label\":{},\"shape\":{},\"position\":{},\"rotation\":{},\"size\":{},\"colour\":{},\"moves\":{},\"turns\":{},\"sizes\":{}}}",
                               index ? "," : "", json_text(placed.address), json_text(placed.label), json_text(placed.shape.empty() ? std::string("box") : placed.shape),
                               numbers(placed.position), numbers(placed.rotation), numbers(placed.size), placed.colour ? numbers(*placed.colour) : std::string("null"),
                               named(placed.moves), named(placed.turns), named(placed.sizes));
        }
        answer.data(out + "]}");
        return answer.result();
    }
    if (op == "form") {
        if (!facets.world) return missing_facet("world");
        const auto form = design.form(request["at"].text().value_or(""), request["time"].number().value_or(0));
        if (!form) return refuse(openas::error_code::not_found, std::format("`{}`: {}", subject, form.error()));
        std::string out = std::format("{{\"subject\":{},\"at\":{},\"format\":{},\"size\":{},\"hash\":\"{:016x}\"", json_text(subject), json_text(request["at"].text().value_or("")), json_text(form->format), form->bytes.size(),
                                      mlibs::hash::fnv1a(std::string_view(form->bytes)));
        if (request["bytes"].boolean().value_or(true))
            out += std::format(",\"encoding\":\"base64\",\"bytes\":\"{}\"", mlibs::base64::encode(std::span(reinterpret_cast<const std::uint8_t*>(form->bytes.data()), form->bytes.size())));
        answer.data(out + "}");
        return answer.result();
    }
    if (op == "space") {
        if (!facets.space) return missing_facet("space");
        const std::string of = request["of"].text().value_or("");
        const double time = request["time"].number().value_or(0);
        auto boxes = design.boxes(of, time);
        if (!boxes) return refuse(openas::error_code::not_found, std::format("`{}`: {}", subject, boxes.error()));
        const auto pair = [](const std::array<std::string, 2>& names) {
            return names[0].empty() || names[1].empty() ? std::string("null") : std::format("[{},{}]", json_text(names[0]), json_text(names[1]));
        };
        std::string out = std::format("{{\"subject\":{},\"of\":{},\"time\":{},\"boxes\":[", json_text(subject), json_text(of), number_text(time));
        for (std::size_t index = 0; index < boxes->size(); ++index) {
            const DesignBox& box = (*boxes)[index];
            out += std::format("{}{{\"address\":{},\"label\":{},\"box\":[{},{},{},{}],\"moves\":{},\"sizes\":{}}}", index ? "," : "", json_text(box.address),
                               json_text(box.label), number_text(box.x), number_text(box.y), number_text(box.width), number_text(box.height), pair(box.moves), pair(box.sizes));
        }
        answer.data(out + "]}");
        return answer.result();
    }
    if (op == "diff") {
        if (!facets.diff) return missing_facet("diff");
        // A state's texts by path: an object of strings.
        const auto texts_of = [](const mlibs::json::Node& given) -> std::optional<std::map<std::string, std::string>> {
            if (!given.is_object()) return std::nullopt;
            std::map<std::string, std::string> out;
            for (const auto& [path, text] : given.members()) {
                if (!text.text()) return std::nullopt;
                out.emplace(path, *text.text());
            }
            return out;
        };
        const auto from = texts_of(request["from"]);
        if (!from)
            return refuse(openas::error_code::invalid_argument,
                          "`diff` names the state compared: `from`, its sources' texts by path ({\"<path>\":\"<text>\"}, one not given as it is now); `to` the same (none: now)");
        auto before = design.version(*from);
        if (!before) return refuse(openas::error_code::invalid_argument, std::format("`{}`: `from` does not read: {}", subject, before.error()));
        std::unique_ptr<Design> to_version;
        if (request["to"]) {
            const auto to = texts_of(request["to"]);
            if (!to) return refuse(openas::error_code::invalid_argument, "`to` is the sources' texts by path, as `from` is");
            auto made = design.version(*to);
            if (!made) return refuse(openas::error_code::invalid_argument, std::format("`{}`: `to` does not read: {}", subject, made.error()));
            to_version = std::move(*made);
        }
        Design& after = to_version ? *to_version : design;
        const std::string at = request["at"].text().value_or("");
        // A node at `at` in one state alone: the other has nothing under it.
        auto first = read_state(**before, at);
        auto second = read_state(after, at);
        if (!first && !second) return refuse(openas::error_code::not_found, std::format("`{}`: {}", subject, second.error()));
        if (!first && at.empty()) return refuse(openas::error_code::failed, std::format("`{}`: {}", subject, first.error()));
        if (!second && at.empty()) return refuse(openas::error_code::failed, std::format("`{}`: {}", subject, second.error()));
        const std::vector<DesignChange> changes = diff(first ? *first : DesignState{}, second ? *second : DesignState{});
        const auto limit = static_cast<std::size_t>(std::clamp<std::int64_t>(request["limit"].integer().value_or(500), 1, 5000));
        const auto skip = static_cast<std::size_t>(std::max<std::int64_t>(0, request["cursor"].integer().value_or(0)));
        std::string out = std::format("{{\"subject\":{},\"at\":{},\"changes\":[", json_text(subject), json_text(at));
        std::size_t given = 0;
        for (std::size_t index = skip; index < changes.size() && given < limit; ++index, ++given) {
            const DesignChange& change = changes[index];
            const bool values = change.kind == DesignChange::Kind::changed || change.kind == DesignChange::Kind::moved;
            const auto side = [&](const std::string& text) { return text.empty() ? std::string("null") : values ? text : json_text(text); };
            out += std::format("{}{{\"address\":{},\"change\":{}", given ? "," : "", json_text(change.address), json_text(change_name(change.kind)));
            if (!change.property.empty()) out += std::format(",\"property\":{}", json_text(change.property));
            out += std::format(",\"before\":{},\"after\":{}}}", side(change.before), side(change.after));
        }
        out += skip + given < changes.size() ? std::format("],\"cursor\":{}", skip + given) : std::string("],\"cursor\":null");
        const bool whole = (!first || first->whole) && (!second || second->whole);
        answer.data(out + std::format(",\"count\":{},\"whole\":{}}}", changes.size(), whole));
        return answer.result();
    }
    // `sources`: the texts whole and the state's hash — what a participant keeps to go on offline (its edits then
    // offered back as a branch: the history's `offer`, then `merge`). `known`, the hash of each text the asker has: those
    // alone that are others now, and those no longer there (`gone`). `files`: those the texts name that are none of them.
    if (op == "sources") {
        Sources* sources = facets.sources ? design.sources() : nullptr;
        if (!sources) return missing_facet("sources");
        // Where one node is written.
        if (const auto at = request["at"].text()) {
            const auto place = design.source_of(*at);
            if (!place) return refuse(openas::error_code::not_found, std::format("`{}`: {}", subject, place.error()));
            answer.data(std::format(R"({{"subject":{},"at":{},"path":{},"line":{},"column":{}}})", json_text(subject), json_text(*at), json_text(place->path), place->line, place->column));
            return answer.result();
        }
        // One of the files its texts name (`files` below): its bytes.
        if (const auto file = request["file"].text()) {
            const auto bytes = sources->file_bytes(*file);
            if (!bytes) return refuse(openas::error_code::not_found, bytes.error());
            answer.data(std::format(R"({{"file":{},"hash":"sha256:{}","{}":"{}","base64":{}}})", json_text(*file), mlibs::hash::sha256_hex(*bytes), openas::content::key, openas::content::file,
                                    json_text(mlibs::base64::encode(std::span(reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size())))));
            return answer.result();
        }
        // The files' texts are content (openas §6.8): what they say is read, never followed.
        std::string out = std::format(R"({{"state":{},"{}":"{}","texts":{{)", json_text(sources->state()), openas::content::key, openas::content::file);
        bool comma = false;
        const auto texts = sources->texts();
        const auto known = request["known"];
        for (const auto& [path, text] : texts) {
            if (known && known[path].text() == source_hash(text)) continue;
            out += std::format("{}{}:{}", comma ? "," : "", json_text(path), source_json(text));
            comma = true;
        }
        out += "}";
        if (known) {
            std::string gone;
            for (const auto& [path, hash] : known.members())
                if (!texts.contains(std::string(path))) gone += std::format("{}{}", gone.empty() ? "" : ",", json_text(path));
            out += std::format(",\"gone\":[{}]", gone);
        }
        // What they name that is no text: each with its bytes' hash (`file` asks for one).
        std::string files;
        for (const auto& [name, hash] : sources->files()) files += std::format("{}{}:{}", files.empty() ? "" : ",", json_text(name), json_text(hash));
        if (!files.empty()) out += std::format(",\"files\":{{{}}}", files);
        answer.data(out + "}");
        return answer.result();
    }
    if (op == "assets") {
        if (!facets.assets) return missing_facet("assets");
        auto assets = design.assets();
        if (!assets) return refuse(openas::error_code::failed, std::format("`{}`: {}", subject, assets.error()));
        const std::string id = request["id"].text().value_or("");
        const std::string at = request["at"].text().value_or("");
        const std::string query = request["q"].text().value_or("");
        const auto limit = static_cast<std::size_t>(std::clamp<std::int64_t>(request["limit"].integer().value_or(200), 1, 2000));
        const auto skip = static_cast<std::size_t>(std::max<std::int64_t>(0, request["cursor"].integer().value_or(0)));
        const auto list = [](const std::vector<std::string>& words) {
            std::string out = "[";
            for (std::size_t index = 0; index < words.size(); ++index) out += std::format("{}{}", index ? "," : "", json_text(words[index]));
            return out + "]";
        };
        std::string out = std::format("{{\"subject\":{},\"assets\":[", json_text(subject));
        std::size_t matched = 0, given = 0;
        bool more = false;
        for (const DesignAsset& asset : *assets) {
            if (!id.empty() && asset.id != id) continue;
            if (!at.empty() && std::ranges::none_of(asset.used_by, [&](const std::string& address) { return under(address, at); })) continue;
            if (!(lower_contains(asset.id, query) || lower_contains(asset.label, query) || lower_contains(asset.kind, query))) continue;
            if (matched++ < skip) continue;
            if (given == limit) {
                more = true;
                break;
            }
            out += std::format("{}{{\"id\":{},\"kind\":{},\"label\":{},\"hash\":{},\"origin\":{},\"license\":{},\"uses\":{},\"used_by\":{}}}", given++ ? "," : "",
                               json_text(asset.id), json_text(asset.kind), json_text(asset.label), asset.hash.empty() ? "null" : json_text(asset.hash),
                               asset.origin.empty() ? "null" : json_text(asset.origin), asset.license.empty() ? "null" : json_text(asset.license), list(asset.uses),
                               list(asset.used_by));
        }
        if (!id.empty() && given == 0 && skip == 0)
            return refuse(openas::error_code::not_found, std::format("`{}` holds or uses no asset `{}` (ask `assets` without `id`)", subject, id));
        answer.data(out + (more ? std::format("],\"cursor\":{}}}", skip + given) : std::string("],\"cursor\":null}")));
        return answer.result();
    }
    // `at`
    if (!facets.preview) return missing_facet("preview");
    const auto x = request["x"].number();
    const auto y = request["y"].number();
    if (!x || !y) return refuse(openas::error_code::invalid_argument, "`at` names the pixel: `x` and `y`, in the picture's pixels at scale 1");
    auto found = design.at(request["of"].text().value_or(""), *x, *y, request["time"].number().value_or(0));
    if (!found) return refuse(openas::error_code::failed, std::format("`{}`: {}", subject, found.error()));
    std::string bearing;
    for (std::size_t index = 1; index < found->size(); ++index) bearing += std::format("{}{}", index > 1 ? "," : "", json_text((*found)[index]));
    answer.data(std::format("{{\"subject\":{},\"address\":{},\"bearing\":[{}]}}", json_text(subject), found->empty() ? std::string("null") : json_text(found->front()), bearing));
    answer.result();
}

}  // namespace meng::agent
