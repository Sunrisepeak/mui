module meng.agent;

import std;
import openas;
import mlibs.json;
import mlibs.base64;
import mlibs.hash;
import :design;
import :envelope;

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
    if (!property.values.empty()) out += std::format(",\"values\":{}", json_text(property.values));
    if (!property.unit.empty()) out += std::format(",\"unit\":{}", json_text(property.unit));
    if (!brief) {
        if (property.minimum) out += std::format(",\"minimum\":{}", number_text(*property.minimum));
        if (property.maximum) out += std::format(",\"maximum\":{}", number_text(*property.maximum));
        if (property.animatable) out += ",\"animatable\":true";
        if (property.optional) out += ",\"optional\":true";
        out += property.write.empty() ? std::string(",\"write\":null") : std::format(",\"write\":{}", request_json(property.write));
    }
    return out + "}";
}

bool lower_contains(std::string_view text, std::string_view word) {
    if (word.empty()) return true;
    const auto lower = [](char letter) { return static_cast<char>(std::tolower(static_cast<unsigned char>(letter))); };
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

bool design_request(std::string_view op) noexcept { return op == "tree" || op == "props" || op == "time" || op == "preview" || op == "at" || op == "space"; }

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
                out += std::format("{}{{\"kind\":{},\"summary\":{},\"insert\":{},\"remove\":{},\"move\":{}}}", comma ? "," : "", json_text(each.kind), json_text(each.summary),
                                   each.insert.empty() ? "null" : request_json(each.insert), each.remove.empty() ? "null" : request_json(each.remove),
                                   each.move.empty() ? "null" : request_json(each.move));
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
        std::string out = std::format("{{\"subject\":{},\"at\":{},\"duration\":{},\"ends\":{},\"rate\":{},\"markers\":[", json_text(subject), json_text(at), number_text(time->duration),
                                      std::isfinite(time->duration), number_text(time->rate));
        for (std::size_t index = 0; index < time->markers.size(); ++index)
            out += std::format("{}{{\"name\":{},\"time\":{}}}", index ? "," : "", json_text(time->markers[index].name), number_text(time->markers[index].time));
        out += "],\"spans\":[";
        std::size_t given = 0;
        for (const TimeSpan& span : time->spans) {
            if (!under(span.address, at)) continue;
            if (given == limit) break;
            out += std::format("{}{{\"address\":{},\"label\":{},\"start\":{},\"end\":{},\"write\":{}}}", given++ ? "," : "", json_text(span.address), json_text(span.label),
                               number_text(span.start), number_text(span.end), span.write.empty() ? "null" : request_json(span.write));
        }
        answer.data(out + "]}");
        return answer.result();
    }
    if (op == "preview") {
        if (!facets.preview) return missing_facet("preview");
        const PreviewAsk ask{.at = request["at"].text().value_or(""),
                             .time = request["time"].number().value_or(0),
                             .format = request["format"].text().value_or(""),
                             .scale = std::clamp(request["scale"].number().value_or(1.0), 0.05, 8.0)};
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
