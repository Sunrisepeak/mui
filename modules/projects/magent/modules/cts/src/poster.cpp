// The suite's sample domain: a poster of shapes on layers (meng.agent.cts's Poster). Its state is its one source,
// `poster.json`, read whole and written in one canonical form; every facet of meng.agent.design@1 is answered from it:
// its assets are patterns (two colours in a check) that shapes are filled with, and a write reaches the shape's span
// of time and its box.
module meng.agent.cts;

import std;
import openas;
import meng.agent.control;
import mlibs.json;
import mlibs.hash;

namespace meng::agent::cts {

namespace control = meng::agent::control;

struct Shape {
    std::string id, kind = "rect";  // rect or circle (the ellipse its box holds)
    double x = 0, y = 0, w = 16, h = 16;
    std::string fill = "#808080";
    double start = 0, length = 1;
    std::string pattern;  // an asset's id: filled with its check in place of `fill` ("" none)
};
// A pattern: two colours in a check of `cell` units, with where it came from and its licence.
struct Pattern {
    std::string id;
    std::array<std::string, 2> colors{"#ffffff", "#000000"};
    double cell = 4;
    std::string origin, license;
};
struct Layer {
    std::string id;
    bool visible = true;
    std::vector<Shape> shapes;
};
struct Poster::State {
    double width = 160, height = 96, duration = 2;
    std::vector<Pattern> patterns;
    std::vector<Layer> layers;
};

namespace {

using State = Poster::State;

std::string number(double value) { return std::format("{}", value); }

std::string write(const Shape& shape) {
    return std::format("{{\"id\":{},\"kind\":{},\"x\":{},\"y\":{},\"w\":{},\"h\":{},\"fill\":{},\"start\":{},\"length\":{}{}}}", json_text(shape.id), json_text(shape.kind),
                       number(shape.x), number(shape.y), number(shape.w), number(shape.h), json_text(shape.fill), number(shape.start), number(shape.length),
                       shape.pattern.empty() ? std::string() : std::format(",\"pattern\":{}", json_text(shape.pattern)));
}

// A layer whole, on one line: what a removal answers its undo with.
std::string write(const Layer& layer) {
    std::string out = std::format("{{\"id\":{},\"visible\":{},\"shapes\":[", json_text(layer.id), layer.visible);
    for (std::size_t at = 0; at < layer.shapes.size(); ++at) out += std::format("{}{}", at ? "," : "", write(layer.shapes[at]));
    return out + "]}";
}

// The canonical text: members in one order, numbers in their shortest form, a pattern and a shape a line; patterns
// and a shape's `pattern` only where there are any.
std::string write(const State& state) {
    std::string out = std::format("{{\"width\":{},\"height\":{},\"duration\":{},", number(state.width), number(state.height), number(state.duration));
    if (!state.patterns.empty()) {
        out += "\"patterns\":[\n";
        for (std::size_t index = 0; index < state.patterns.size(); ++index) {
            const Pattern& pattern = state.patterns[index];
            out += std::format("{{\"id\":{},\"colors\":[{},{}],\"cell\":{},\"origin\":{},\"license\":{}}}{}\n", json_text(pattern.id), json_text(pattern.colors[0]),
                               json_text(pattern.colors[1]), number(pattern.cell), json_text(pattern.origin), json_text(pattern.license),
                               index + 1 < state.patterns.size() ? "," : "");
        }
        out += "],";
    }
    out += "\"layers\":[\n";
    for (std::size_t index = 0; index < state.layers.size(); ++index) {
        const Layer& layer = state.layers[index];
        out += std::format("{{\"id\":{},\"visible\":{},\"shapes\":[\n", json_text(layer.id), layer.visible);
        for (std::size_t at = 0; at < layer.shapes.size(); ++at) {
            out += write(layer.shapes[at]) + (at + 1 < layer.shapes.size() ? ",\n" : "\n");
        }
        out += std::format("]}}{}\n", index + 1 < state.layers.size() ? "," : "");
    }
    return out + "]}\n";
}

bool word(std::string_view id) {
    return !id.empty() && std::ranges::all_of(id, [](char letter) { return std::isalnum(static_cast<unsigned char>(letter)) || letter == '-' || letter == '_'; });
}

bool color(std::string_view text) {
    return (text.size() == 7 || text.size() == 9) && text.front() == '#' &&
           std::ranges::all_of(text.substr(1), [](char letter) { return std::isxdigit(static_cast<unsigned char>(letter)) != 0; });
}

// What is wrong with a state, if anything: ids unique words, sizes and times not negative, colours #rrggbb[aa].
std::optional<std::string> wrong(const State& state) {
    if (!(state.width > 0 && state.height > 0 && state.width <= 4096 && state.height <= 4096)) return "the size is 1 … 4096 a side";
    if (!(state.duration >= 0)) return "the duration is not negative";
    std::set<std::string> patterns;
    for (const Pattern& pattern : state.patterns) {
        if (!word(pattern.id) || !patterns.insert(pattern.id).second) return std::format("a pattern's id is a word, once: `{}`", pattern.id);
        if (!color(pattern.colors[0]) || !color(pattern.colors[1])) return std::format("`{}`: its colours are #rrggbb or #rrggbbaa", pattern.id);
        if (!(pattern.cell > 0 && pattern.cell <= 1024)) return std::format("`{}`: its cell is above 0, at most 1024", pattern.id);
    }
    std::set<std::string> ids;
    for (const Layer& layer : state.layers) {
        if (!word(layer.id) || !ids.insert(layer.id).second) return std::format("a layer's id is a word, once: `{}`", layer.id);
        std::set<std::string> shapes;
        for (const Shape& shape : layer.shapes) {
            if (!word(shape.id) || !shapes.insert(shape.id).second) return std::format("a shape's id is a word, once in its layer: `{}`", shape.id);
            if (shape.kind != "rect" && shape.kind != "circle") return std::format("`{}`: a shape is a rect or a circle", shape.id);
            if (!(shape.w >= 0 && shape.h >= 0)) return std::format("`{}`: its size is not negative", shape.id);
            if (!(shape.start >= 0 && shape.length >= 0)) return std::format("`{}`: its start and length are not negative", shape.id);
            if (!color(shape.fill)) return std::format("`{}`: its fill is #rrggbb or #rrggbbaa", shape.id);
            if (!shape.pattern.empty() && !patterns.contains(shape.pattern)) return std::format("`{}`: no pattern `{}` is here", shape.id, shape.pattern);
        }
    }
    return std::nullopt;
}

Shape shape_of(const mlibs::json::Node& node) {
    Shape shape;
    shape.id = node["id"].text().value_or("");
    shape.kind = node["kind"].text().value_or(shape.kind);
    shape.x = node["x"].number().value_or(0);
    shape.y = node["y"].number().value_or(0);
    shape.w = node["w"].number().value_or(shape.w);
    shape.h = node["h"].number().value_or(shape.h);
    shape.fill = node["fill"].text().value_or(shape.fill);
    shape.start = node["start"].number().value_or(0);
    shape.length = node["length"].number().value_or(shape.length);
    shape.pattern = node["pattern"].text().value_or("");
    return shape;
}

Layer layer_of(const mlibs::json::Node& node) {
    Layer layer{.id = node["id"].text().value_or(""), .visible = node["visible"].boolean().value_or(true), .shapes = {}};
    for (const auto& each : node["shapes"].items()) layer.shapes.push_back(shape_of(each));
    return layer;
}

std::expected<State, std::string> read(std::string_view text) {
    auto parsed = mlibs::json::Document::parse(text, "poster.json");
    if (!parsed) return std::unexpected(parsed.error().text());
    const auto root = parsed->root();
    if (!root.is_object() || !root["layers"].is_array()) return std::unexpected(std::string("a poster is an object with `layers`"));
    State state;
    state.width = root["width"].number().value_or(state.width);
    state.height = root["height"].number().value_or(state.height);
    state.duration = root["duration"].number().value_or(state.duration);
    for (const auto& item : root["patterns"].items()) {
        Pattern pattern;
        pattern.id = item["id"].text().value_or("");
        const auto colors = item["colors"].items();
        if (colors.size() != 2) return std::unexpected(std::format("pattern `{}`: `colors` is two colours", pattern.id));
        pattern.colors = {colors[0].text().value_or(""), colors[1].text().value_or("")};
        pattern.cell = item["cell"].number().value_or(pattern.cell);
        pattern.origin = item["origin"].text().value_or("");
        pattern.license = item["license"].text().value_or("");
        state.patterns.push_back(std::move(pattern));
    }
    for (const auto& item : root["layers"].items()) state.layers.push_back(layer_of(item));
    if (auto problem = wrong(state)) return std::unexpected(*problem);
    return state;
}

State first_state() {
    State state;
    state.patterns.push_back({.id = "brick", .colors = {"#c0392b", "#8e2b20"}, .cell = 4, .origin = "drawn by hand for the suite", .license = "CC0-1.0"});
    state.layers.push_back({.id = "sky",
                            .visible = true,
                            .shapes = {{.id = "sun", .kind = "circle", .x = 112, .y = 8, .w = 32, .h = 32, .fill = "#ffcc33", .start = 0, .length = 2}}});
    state.layers.push_back({.id = "ground",
                            .visible = true,
                            .shapes = {{.id = "field", .kind = "rect", .x = 0, .y = 64, .w = 160, .h = 32, .fill = "#2e7d32", .start = 0, .length = 2},
                                       {.id = "house", .kind = "rect", .x = 24, .y = 40, .w = 40, .h = 32, .fill = "#c0392b", .start = 0.5, .length = 1.5, .pattern = "brick"}}});
    return state;
}

// A node by its address: a layer ("sky") or a shape in it ("sky/sun").
struct Found {
    Layer* layer = nullptr;
    Shape* shape = nullptr;
};
Found find(State& state, std::string_view address) {
    const auto slash = address.find('/');
    const std::string_view layer_id = address.substr(0, slash);
    const auto layer = std::ranges::find(state.layers, layer_id, &Layer::id);
    if (layer == state.layers.end()) return {};
    if (slash == std::string_view::npos) return {.layer = &*layer, .shape = nullptr};
    const std::string_view shape_id = address.substr(slash + 1);
    const auto shape = std::ranges::find(layer->shapes, shape_id, &Shape::id);
    return shape == layer->shapes.end() ? Found{} : Found{.layer = &*layer, .shape = &*shape};
}

// A shape by its address, read only.
const Shape* shape_at(const State& state, std::string_view address) {
    const auto slash = address.find('/');
    if (slash == std::string_view::npos) return nullptr;
    const auto layer = std::ranges::find(state.layers, address.substr(0, slash), &Layer::id);
    if (layer == state.layers.end()) return nullptr;
    const auto shape = std::ranges::find(layer->shapes, address.substr(slash + 1), &Shape::id);
    return shape == layer->shapes.end() ? nullptr : &*shape;
}

std::string write_of(std::string_view address, std::string_view property) {
    return std::format(R"({{"op":"poster.set","at":{},"property":{},"value":{{"$value":{{}}}}}})", json_text(address), json_text(property));
}

std::array<std::uint8_t, 4> rgba(std::string_view fill) {
    const auto byte = [&](std::size_t at) { return static_cast<std::uint8_t>(std::stoi(std::string(fill.substr(at, 2)), nullptr, 16)); };
    return {byte(1), byte(3), byte(5), fill.size() == 9 ? byte(7) : std::uint8_t{255}};
}

bool shown(const Shape& shape, double time) { return time >= shape.start && time < shape.start + shape.length; }

// A pattern's colour at a point: the check's cells counted from (0, 0).
std::string_view check(const Pattern& pattern, double x, double y) {
    const auto cell = [&](double at) { return static_cast<std::int64_t>(std::floor(at / pattern.cell)); };
    return pattern.colors[static_cast<std::size_t>((cell(x) + cell(y)) & 1)];
}

// The colour a shape gives a point: its pattern's there, or its fill.
std::string_view paint_at(const State& state, const Shape& shape, double x, double y) {
    if (!shape.pattern.empty())
        if (const auto pattern = std::ranges::find(state.patterns, shape.pattern, &Pattern::id); pattern != state.patterns.end()) return check(*pattern, x, y);
    return shape.fill;
}

bool covers(const Shape& shape, double x, double y) {
    if (x < shape.x || y < shape.y || x >= shape.x + shape.w || y >= shape.y + shape.h) return false;
    if (shape.kind == "rect") return true;
    const double rx = shape.w / 2, ry = shape.h / 2;
    if (!(rx > 0 && ry > 0)) return false;
    const double dx = (x - shape.x - rx) / rx, dy = (y - shape.y - ry) / ry;
    return dx * dx + dy * dy <= 1;
}

// The shape on top at a point of the poster at `time`, and its layer.
std::optional<std::pair<const Layer*, const Shape*>> on_top(const State& state, double x, double y, double time) {
    for (const Layer& layer : std::views::reverse(state.layers)) {
        if (!layer.visible) continue;
        for (const Shape& shape : std::views::reverse(layer.shapes))
            if (shown(shape, time) && covers(shape, x, y)) return std::pair{&layer, &shape};
    }
    return std::nullopt;
}

// ── the catalog ──

constexpr control::Parameter set_parameters[]{
    {.name = "at", .type = "string", .doc = "the node's address: a layer (`sky`) or a shape (`sky/sun`)"},
    {.name = "property", .type = "string", .doc = "the property's name, as `props` lists it"},
    {.name = "value", .type = "json", .doc = "its new value, of its type"},
};
constexpr control::Parameter insert_parameters[]{
    {.name = "parent", .type = "string", .doc = "a layer's address for a shape; empty for a layer"},
    {.name = "kind", .type = "string", .doc = "rect (none given), circle, or layer", .optional = true, .values = "rect circle layer"},
    {.name = "index", .type = "integer", .doc = "where among its siblings (0: first; none: last)", .optional = true},
    {.name = "id", .type = "string", .doc = "its id (a word); none: one is made", .optional = true},
    {.name = "node", .type = "json", .doc = "a shape or a layer whole, to put back as it was: what `poster.remove` is undone with", .optional = true},
    {.name = "from", .type = "string", .doc = "a node's address: a copy of it is what is added (its kind its own), under a name of its own", .optional = true},
};
constexpr control::Parameter remove_parameters[]{{.name = "at", .type = "string", .doc = "the node's address"}};
constexpr control::Parameter move_parameters[]{
    {.name = "at", .type = "string", .doc = "the node's address"},
    {.name = "parent", .type = "string", .doc = "the layer it goes into (a shape); empty (a layer)"},
    {.name = "index", .type = "integer", .doc = "before which of those there, as they are before the move"},
};
constexpr std::string_view set_examples[]{R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#3366ff"})"};
constexpr std::string_view insert_examples[]{R"({"op":"poster.insert","parent":"sky","kind":"circle","id":"moon"})"};
constexpr std::string_view remove_examples[]{R"({"op":"poster.remove","at":"ground/house"})"};
constexpr std::string_view move_examples[]{R"({"op":"poster.move","at":"ground/house","parent":"sky","index":0})"};
constexpr control::Way after_change[]{{.why = "the node's properties as they are now", .request = R"({"op":"props","subject":"poster","at":"sky/sun"})"}};

constexpr control::CatalogEntry catalog[]{
    {.operation = {.name = "poster.set", .effect = openas::Effect::reversible},
     .summary = "Set one property of a layer or a shape to a value of its type",
     .parameters = set_parameters,
     .result = "json",
     .undo = "poster.set with the value before (the answer's `before`)",
     .examples = set_examples,
     .keywords = "change edit colour color move resize retime show hide",
     .next = after_change},
    {.operation = {.name = "poster.insert", .effect = openas::Effect::reversible},
     .summary = "Add a shape to a layer, or a layer to the poster",
     .parameters = insert_parameters,
     .result = "json",
     .undo = "poster.remove of the address it answers",
     .examples = insert_examples,
     .keywords = "add new create copy duplicate"},
    {.operation = {.name = "poster.remove", .effect = openas::Effect::reversible},
     .summary = "Take a shape or a layer out",
     .parameters = remove_parameters,
     .result = "json",
     .undo = "poster.insert of what it answers",
     .examples = remove_examples,
     .keywords = "delete"},
    {.operation = {.name = "poster.move", .effect = openas::Effect::reversible},
     .summary = "Move a shape into a layer at an index, or a layer to an index",
     .parameters = move_parameters,
     .result = "json",
     .undo = "poster.move back to the parent and index it answers",
     .examples = move_examples,
     .keywords = "reorder raise lower"},
};
constexpr std::string_view task_steps[]{R"({"op":"tree","subject":"poster","depth":2})", R"({"op":"props","subject":"poster","at":"sky/sun"})",
                                        R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#3366ff"})",
                                        R"({"op":"preview","subject":"poster","time":0.5,"bytes":false})"};
constexpr control::Task tasks[]{{.name = "recolour-a-shape",
                                 .summary = "Find a shape, read its properties, set its fill, and see the picture change",
                                 .steps = task_steps,
                                 .doc = "the preview's hash differs from the one before"}};

// Its sources: the one text.
class PosterSources final : public Sources {
public:
    explicit PosterSources(State& state) : state_(state) {}
    std::map<std::string, std::string> texts() override { return {{"poster.json", write(state_)}}; }
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason) override {
        const auto text = texts.find("poster.json");
        if (text == texts.end() || texts.size() != 1) return std::unexpected(std::string("a poster's sources are `poster.json` alone"));
        auto state = read(text->second);
        if (!state) return std::unexpected(std::format("poster.json: {}", state.error()));
        const bool changed = write(*state) != write(state_);
        state_ = std::move(*state);
        return std::format(R"({{"changed":{}}})", changed ? R"(["poster.json"])" : "[]");
    }
    std::string state() override { return std::format("{:016x}", mlibs::hash::fnv1a(write(state_))); }
    // Three posters merged as a poster is made: layers and shapes by id, the rest member by member (mlibs.json's
    // three-way merge), written in its one form; a place changed apart is a conflict at its layer or shape, with the
    // `poster.set` that takes theirs where the place is a property.
    std::optional<std::expected<Merged, std::string>> merge(const std::map<std::string, std::string>& base, const std::map<std::string, std::string>& ours,
                                                            const std::map<std::string, std::string>& theirs) override {
        const auto text_of = [](const std::map<std::string, std::string>& texts) -> std::optional<std::string> {
            const auto found = texts.find("poster.json");
            if (found == texts.end() || texts.size() != 1) return std::nullopt;
            return found->second;
        };
        const auto was = text_of(base), mine = text_of(ours), yours = text_of(theirs);
        if (!mine || !yours) return std::unexpected(std::string("a poster's sources are `poster.json` alone, in each state"));
        auto first = mlibs::json::Document::parse(was.value_or("{}"), "poster.json");
        auto second = mlibs::json::Document::parse(*mine, "poster.json");
        auto third = mlibs::json::Document::parse(*yours, "poster.json");
        if (!first || !second || !third) return std::unexpected(std::string("poster.json does not read in each state"));
        const mlibs::json::ThreeWay three = mlibs::json::merge(first->root(), second->root(), third->root(), "id");
        auto text = mlibs::json::apply(*mine, three.edits);
        if (!text) return std::unexpected(text.error());
        auto state = read(*text);
        if (!state) return std::unexpected(std::format("poster.json merged: {}", state.error()));
        Merged out{.texts = {{"poster.json", write(*state)}}, .conflicts = {}};
        for (const mlibs::json::Conflict& conflict : three.conflicts) {
            // /layers/<i>[/shapes/<j>][/<property>], in the side that has the place.
            const auto root = conflict.in_theirs ? third->root() : second->root();
            std::vector<std::string> words;
            for (const auto part : std::views::split(std::string_view(conflict.pointer).substr(conflict.pointer.empty() ? 0 : 1), '/')) words.emplace_back(part.begin(), part.end());
            const auto index = [](const std::string& word) {
                std::size_t value = 0;
                (void)std::from_chars(word.data(), word.data() + word.size(), value);
                return value;
            };
            std::string address, property;
            std::size_t at = 0;
            if (words.size() >= 2 && words[0] == "layers") {
                const auto layer = root["layers"][index(words[1])];
                address = layer["id"].text().value_or(words[1]);
                at = 2;
                if (words.size() >= 4 && words[2] == "shapes") {
                    address += "/" + layer["shapes"][index(words[3])]["id"].text().value_or(words[3]);
                    at = 4;
                }
            }
            for (; at < words.size(); ++at) property += std::format("{}{}", property.empty() ? "" : "/", words[at]);
            const std::string value = conflict.theirs.empty() ? std::string("null") : conflict.theirs;
            const bool settable = !address.empty() && !property.empty() && !property.contains('/') && !conflict.in_theirs;
            out.conflicts.push_back({.address = address,
                                     .property = property,
                                     .base = conflict.base.empty() ? std::string("null") : conflict.base,
                                     .ours = conflict.ours.empty() ? std::string("null") : conflict.ours,
                                     .theirs = value,
                                     .take_theirs = settable ? std::format(R"({{"op":"poster.set","at":{},"property":{},"value":{}}})", json_text(address), json_text(property), value)
                                                             : std::string()});
        }
        return out;
    }

private:
    State& state_;
};

}  // namespace

Poster::Poster() : state_(std::make_unique<State>(first_state())) {}
Poster::Poster(std::unique_ptr<State> state) : state_(std::move(state)) {}
Poster::~Poster() = default;

std::span<const control::CatalogEntry> Poster::operations() const noexcept { return catalog; }
control::Guide Poster::guide() const noexcept {
    return {.about = "A poster of shapes on layers, each shape shown for a span of time: the agent contract suite's sample of a designed subject (meng.agent.design@1)",
            .tasks = tasks};
}
std::uint64_t Poster::state_hash() const { return mlibs::hash::fnv1a(write(*state_)); }
std::string Poster::text() const { return write(*state_); }

Facets Poster::facets() const noexcept {
    return {.sources = true, .operations = true, .structure = true, .properties = true, .preview = true, .time = true, .space = true, .diff = true, .reach = true, .assets = true};
}

// Made once, holding the state by reference: the texts are the state's.
Sources* Poster::sources() noexcept {
    if (!sources_) sources_ = std::make_unique<PosterSources>(*state_);
    return sources_.get();
}

std::expected<std::vector<DesignNode>, std::string> Poster::children(std::string_view address) {
    std::vector<DesignNode> out;
    if (address.empty()) {
        for (const Layer& layer : state_->layers)
            out.push_back({.address = layer.id, .kind = "layer", .label = std::format("{}{}", layer.id, layer.visible ? "" : " (hidden)"), .children = layer.shapes.size()});
        return out;
    }
    const Found found = find(*state_, address);
    if (!found.layer) return std::unexpected(std::format("no node is at `{}`", address));
    if (found.shape) return out;
    for (const Shape& shape : found.layer->shapes)
        out.push_back({.address = std::format("{}/{}", found.layer->id, shape.id), .kind = "shape", .label = std::format("{} ({})", shape.id, shape.kind), .children = 0});
    return out;
}

std::vector<NodeKind> Poster::kinds() const {
    return {{.kind = "", .summary = "the poster: its layers, drawn in order, the first at the bottom",
             .insert = R"({"op":"poster.insert","parent":{"$parent":{}},"kind":"layer","index":{"$index":{}}})", .remove = {}, .move = {}},
            {.kind = "layer",
             .summary = "a layer of shapes, drawn in order, the first at the bottom",
             .insert = R"({"op":"poster.insert","parent":{"$parent":{}},"kind":"rect","index":{"$index":{}}})",
             .remove = R"({"op":"poster.remove","at":{"$address":{}}})",
             .move = R"({"op":"poster.move","at":{"$address":{}},"parent":{"$parent":{}},"index":{"$index":{}}})",
             .duplicate = R"({"op":"poster.insert","parent":{"$parent":{}},"from":{"$address":{}},"index":{"$index":{}}})"},
            {.kind = "shape",
             .summary = "a rectangle or a circle, shown from its start for its length",
             .insert = {},
             .remove = R"({"op":"poster.remove","at":{"$address":{}}})",
             .move = R"({"op":"poster.move","at":{"$address":{}},"parent":{"$parent":{}},"index":{"$index":{}}})",
             .duplicate = R"({"op":"poster.insert","parent":{"$parent":{}},"from":{"$address":{}},"index":{"$index":{}}})"}};
}

std::expected<std::vector<DesignProperty>, std::string> Poster::properties(std::string_view address) {
    const Found found = find(*state_, address);
    if (!found.layer) return std::unexpected(std::format("no node is at `{}`", address));
    const std::string at(address);
    if (!found.shape)
        return std::vector<DesignProperty>{
            {.name = "id", .type = ValueType::text, .value = json_text(found.layer->id)},
            {.name = "visible", .type = ValueType::boolean, .value = found.layer->visible ? "true" : "false", .write = write_of(at, "visible")},
        };
    const Shape& shape = *found.shape;
    const auto length = [&](std::string_view name, double value, std::string_view unit) {
        return DesignProperty{.name = std::string(name), .type = ValueType::number, .value = number(value), .unit = std::string(unit), .write = write_of(at, name)};
    };
    std::vector<DesignProperty> out{
        {.name = "id", .type = ValueType::text, .value = json_text(shape.id)},
        {.name = "kind", .type = ValueType::choice, .value = json_text(shape.kind), .values = "rect circle", .write = write_of(at, "kind")},
        length("x", shape.x, "px"),
        length("y", shape.y, "px"),
        length("w", shape.w, "px"),
        length("h", shape.h, "px"),
        {.name = "fill", .type = ValueType::color, .value = json_text(shape.fill), .write = write_of(at, "fill")},
        {.name = "start", .type = ValueType::duration, .value = number(shape.start), .unit = "s", .minimum = 0.0, .write = write_of(at, "start")},
        {.name = "length", .type = ValueType::duration, .value = number(shape.length), .unit = "s", .minimum = 0.0, .write = write_of(at, "length")},
    };
    std::string patterns;
    for (const Pattern& pattern : state_->patterns) patterns += std::format("{}{}", patterns.empty() ? "" : " ", pattern.id);
    out.push_back({.name = "pattern",
                   .type = ValueType::choice,
                   .value = shape.pattern.empty() ? std::string("null") : json_text(shape.pattern),
                   .values = patterns,
                   .optional = true,
                   .write = write_of(at, "pattern")});
    out[4].minimum = 0.0;
    out[5].minimum = 0.0;
    return out;
}

std::expected<DesignTime, std::string> Poster::time(std::string_view at) {
    if (!at.empty() && !find(*state_, at).layer) return std::unexpected(std::format("no node is at `{}`", at));
    DesignTime out{.duration = state_->duration, .rate = 60, .markers = {}, .spans = {}};
    for (const Layer& layer : state_->layers) {
        out.rows.push_back({.address = layer.id, .label = layer.id, .kind = "layer"});
        for (const Shape& shape : layer.shapes) {
            const std::string address = std::format("{}/{}", layer.id, shape.id);
            out.spans.push_back({.address = address,
                                 .label = shape.id,
                                 .start = std::min(shape.start, state_->duration),
                                 .end = std::min(shape.start + shape.length, state_->duration),
                                 .write = write_of(address, "length"),
                                 .moves = write_of(address, "start"),
                                 .row = layer.id,
                                 .removes = std::format(R"({{"op":"poster.remove","at":{}}})", json_text(address))});
        }
    }
    return out;
}

std::vector<std::string> Poster::formats() const { return {std::string(rgba8), "image/svg+xml"}; }

std::expected<Picture, std::string> Poster::preview(const PreviewAsk& ask) {
    const State& state = *state_;
    const double scale = ask.scale > 0 ? ask.scale : 1;
    if (!ask.asset.empty()) {
        // A pattern's picture: four cells a side, RGBA8.
        const auto pattern = std::ranges::find(state.patterns, ask.asset, &Pattern::id);
        if (pattern == state.patterns.end()) return std::unexpected(std::format("no pattern `{}` is here (ask `assets`)", ask.asset));
        const auto side = static_cast<std::uint32_t>(std::max(1.0, std::ceil(pattern->cell * 4 * scale)));
        Picture picture{.format = std::string(rgba8), .width = side, .height = side, .bytes = {}};
        picture.bytes.resize(static_cast<std::size_t>(side) * side * 4);
        for (std::uint32_t row = 0; row < side; ++row)
            for (std::uint32_t column = 0; column < side; ++column)
                std::ranges::copy(rgba(check(*pattern, (column + 0.5) / scale, (row + 0.5) / scale)),
                                  reinterpret_cast<std::uint8_t*>(picture.bytes.data()) + (static_cast<std::size_t>(row) * side + column) * 4);
        return picture;
    }
    if (ask.format == "image/svg+xml") {
        std::string out = std::format(R"(<svg xmlns="http://www.w3.org/2000/svg" width="{}" height="{}" viewBox="0 0 {} {}"><rect width="{}" height="{}" fill="#101418"/>)",
                                      number(state.width * scale), number(state.height * scale), number(state.width), number(state.height), number(state.width),
                                      number(state.height));
        for (const Pattern& pattern : state.patterns)
            out += std::format(R"(<pattern id="pattern-{}" patternUnits="userSpaceOnUse" width="{}" height="{}"><rect width="{}" height="{}" fill="{}"/>)"
                               R"(<rect x="{}" width="{}" height="{}" fill="{}"/><rect y="{}" width="{}" height="{}" fill="{}"/><rect x="{}" y="{}" width="{}" height="{}" fill="{}"/></pattern>)",
                               pattern.id, number(pattern.cell * 2), number(pattern.cell * 2), number(pattern.cell), number(pattern.cell), pattern.colors[0],
                               number(pattern.cell), number(pattern.cell), number(pattern.cell), pattern.colors[1], number(pattern.cell), number(pattern.cell),
                               number(pattern.cell), pattern.colors[1], number(pattern.cell), number(pattern.cell), number(pattern.cell), number(pattern.cell),
                               pattern.colors[0]);
        for (const Layer& layer : state.layers) {
            if (!layer.visible) continue;
            for (const Shape& shape : layer.shapes) {
                if (!shown(shape, ask.time)) continue;
                const std::string fill = shape.pattern.empty() ? shape.fill : std::format("url(#pattern-{})", shape.pattern);
                if (shape.kind == "rect")
                    out += std::format(R"(<rect id="{}/{}" x="{}" y="{}" width="{}" height="{}" fill="{}"/>)", layer.id, shape.id, number(shape.x), number(shape.y),
                                       number(shape.w), number(shape.h), fill);
                else
                    out += std::format(R"(<ellipse id="{}/{}" cx="{}" cy="{}" rx="{}" ry="{}" fill="{}"/>)", layer.id, shape.id, number(shape.x + shape.w / 2),
                                       number(shape.y + shape.h / 2), number(shape.w / 2), number(shape.h / 2), fill);
            }
        }
        const auto width = static_cast<std::uint32_t>(std::ceil(state.width * scale)), height = static_cast<std::uint32_t>(std::ceil(state.height * scale));
        return Picture{.format = "image/svg+xml", .width = width, .height = height, .bytes = out + "</svg>"};
    }
    const auto width = static_cast<std::uint32_t>(std::max(1.0, std::ceil(state.width * scale)));
    const auto height = static_cast<std::uint32_t>(std::max(1.0, std::ceil(state.height * scale)));
    Picture picture{.format = std::string(rgba8), .width = width, .height = height, .bytes = {}};
    picture.bytes.resize(static_cast<std::size_t>(width) * height * 4);
    constexpr std::array<std::uint8_t, 4> background{0x10, 0x14, 0x18, 0xff};
    for (std::uint32_t row = 0; row < height; ++row)
        for (std::uint32_t column = 0; column < width; ++column) {
            const double x = (column + 0.5) / scale, y = (row + 0.5) / scale;
            const auto top = on_top(state, x, y, ask.time);
            const auto colour = top ? rgba(paint_at(state, *top->second, x, y)) : background;
            std::ranges::copy(colour, reinterpret_cast<std::uint8_t*>(picture.bytes.data()) + (static_cast<std::size_t>(row) * width + column) * 4);
        }
    return picture;
}

std::expected<std::vector<std::string>, std::string> Poster::at(std::string_view, double x, double y, double time) {
    const auto top = on_top(*state_, std::floor(x) + 0.5, std::floor(y) + 0.5, time);
    if (!top) return std::vector<std::string>{};
    return std::vector<std::string>{std::format("{}/{}", top->first->id, top->second->id), top->first->id};
}

// Each shape shown at the moment, bottom first: its box, moved by `x` and `y`, resized by `w` and `h`.
std::expected<std::vector<DesignBox>, std::string> Poster::boxes(std::string_view, double time) {
    std::vector<DesignBox> out;
    for (const Layer& layer : state_->layers) {
        if (!layer.visible) continue;
        for (const Shape& shape : layer.shapes)
            if (shown(shape, time))
                out.push_back({.address = std::format("{}/{}", layer.id, shape.id), .label = shape.id, .x = shape.x, .y = shape.y, .width = shape.w, .height = shape.h,
                               .moves = {"x", "y"}, .sizes = {"w", "h"}});
    }
    return out;
}

void Poster::operate(std::string_view operation, const Request& request, Answer& answer) {
    State next = *state_;
    std::string said;
    if (operation == "poster.set") {
        const std::string at = request["at"].text().value_or("");
        const std::string property = request["property"].text().value_or("");
        const mlibs::json::Node value = request["value"];
        Found found = find(next, at);
        if (!found.layer) return answer.fail(openas::error_code::not_found, std::format("no node is at `{}` (ask `tree`)", at));
        std::string before;
        const auto set_number = [&](double& field) -> bool {
            if (!value.number()) return false;
            before = number(field);
            field = *value.number();
            return true;
        };
        bool taken = false;
        if (!found.shape) {
            if (property == "visible" && value.boolean()) {
                before = found.layer->visible ? "true" : "false";
                found.layer->visible = *value.boolean();
                taken = true;
            }
        } else {
            Shape& shape = *found.shape;
            if (property == "x") taken = set_number(shape.x);
            else if (property == "y") taken = set_number(shape.y);
            else if (property == "w") taken = set_number(shape.w);
            else if (property == "h") taken = set_number(shape.h);
            else if (property == "start") taken = set_number(shape.start);
            else if (property == "length") taken = set_number(shape.length);
            else if (property == "fill" && value.text()) {
                before = json_text(shape.fill);
                shape.fill = *value.text();
                taken = true;
            } else if (property == "kind" && value.text()) {
                before = json_text(shape.kind);
                shape.kind = *value.text();
                taken = true;
            } else if (property == "pattern" && (value.text() || value.is_null())) {
                before = shape.pattern.empty() ? std::string("null") : json_text(shape.pattern);
                shape.pattern = value.text().value_or("");
                taken = true;
            }
        }
        if (!taken)
            return answer.fail(openas::error_code::invalid_argument,
                               std::format("`{}` has no writable property `{}` taking {} (ask `props`)", at, property, value ? value.dump() : std::string("nothing")));
        said = std::format(R"({{"at":{},"property":{},"before":{},"value":{}}})", json_text(at), json_text(property), before, value.dump());
        answer.changed(at, property, "set", value.dump());
        answer.undo(std::format(R"({{"op":"poster.set","at":{},"property":{},"value":{}}})", json_text(at), json_text(property), before));
    } else if (operation == "poster.insert") {
        const std::string parent = request["parent"].text().value_or("");
        std::string kind = request["kind"].text().value_or("rect");
        const mlibs::json::Node whole = request["node"];
        // A copy: the node at `from` as it is, its kind its own.
        std::optional<Layer> copied_layer;
        std::optional<Shape> copied_shape;
        if (const auto from = request["from"].text()) {
            const Found source = find(next, *from);
            if (!source.layer) return answer.fail(openas::error_code::not_found, std::format("no node is at `{}` (ask `tree`)", *from));
            if (source.shape) copied_shape = *source.shape, kind = source.shape->kind;
            else copied_layer = *source.layer, kind = "layer";
        }
        std::string id = request["id"].text().value_or(whole           ? whole["id"].text().value_or("")
                                                       : copied_shape  ? copied_shape->id
                                                       : copied_layer  ? copied_layer->id
                                                       : kind == "layer" ? "layer"
                                                                         : kind);
        const auto unique = [&](const auto& siblings) {
            const std::string base = id;
            for (int counter = 2; std::ranges::any_of(siblings, [&](const auto& sibling) { return sibling.id == id; }); ++counter) id = std::format("{}-{}", base, counter);
        };
        if (kind == "layer") {
            if (!parent.empty()) return answer.fail(openas::error_code::invalid_argument, "a layer goes into the poster itself: `parent` is empty");
            unique(next.layers);
            const auto index = std::clamp<std::int64_t>(request["index"].integer().value_or(static_cast<std::int64_t>(next.layers.size())), 0,
                                                        static_cast<std::int64_t>(next.layers.size()));
            Layer added = whole ? layer_of(whole) : copied_layer ? *copied_layer : Layer{.id = id, .visible = true, .shapes = {}};
            added.id = id;
            next.layers.insert(next.layers.begin() + index, std::move(added));
            said = std::format(R"({{"address":{}}})", json_text(id));
            answer.changed(id, {}, "insert");
            answer.undo(std::format(R"({{"op":"poster.remove","at":{}}})", json_text(id)));
        } else {
            Found found = find(next, parent);
            if (!found.layer || found.shape) return answer.fail(openas::error_code::not_found, std::format("a shape goes into a layer: `{}` is none", parent));
            unique(found.layer->shapes);
            auto& shapes = found.layer->shapes;
            const auto index = std::clamp<std::int64_t>(request["index"].integer().value_or(static_cast<std::int64_t>(shapes.size())), 0, static_cast<std::int64_t>(shapes.size()));
            Shape added = whole          ? shape_of(whole)
                          : copied_shape ? *copied_shape
                                         : Shape{.id = id, .kind = kind, .x = 8, .y = 8, .w = 24, .h = 24, .fill = "#808080", .start = 0, .length = next.duration};
            added.id = id;
            shapes.insert(shapes.begin() + index, std::move(added));
            said = std::format(R"({{"address":{}}})", json_text(std::format("{}/{}", parent, id)));
            answer.changed(std::format("{}/{}", parent, id), {}, "insert");
            answer.undo(std::format(R"({{"op":"poster.remove","at":{}}})", json_text(std::format("{}/{}", parent, id))));
        }
    } else if (operation == "poster.remove") {
        const std::string at = request["at"].text().value_or("");
        Found found = find(next, at);
        if (!found.layer) return answer.fail(openas::error_code::not_found, std::format("no node is at `{}` (ask `tree`)", at));
        const std::string parent = found.shape ? found.layer->id : std::string();
        const std::string kind = found.shape ? found.shape->kind : std::string("layer");
        const std::string whole = found.shape ? write(*found.shape) : write(*found.layer);
        const auto index = found.shape ? found.shape - found.layer->shapes.data() : found.layer - next.layers.data();
        if (found.shape) std::erase_if(found.layer->shapes, [&](const Shape& shape) { return &shape == found.shape; });
        else std::erase_if(next.layers, [&](const Layer& layer) { return &layer == found.layer; });
        said = std::format(R"({{"removed":{}}})", json_text(at));
        answer.changed(at, {}, "remove");
        answer.undo(std::format(R"({{"op":"poster.insert","parent":{},"kind":{},"index":{},"node":{}}})", json_text(parent), json_text(kind), index, whole));
    } else if (operation == "poster.move") {
        const std::string at = request["at"].text().value_or("");
        const std::string parent = request["parent"].text().value_or("");
        const std::int64_t index = request["index"].integer().value_or(0);
        Found found = find(next, at);
        if (!found.layer) return answer.fail(openas::error_code::not_found, std::format("no node is at `{}` (ask `tree`)", at));
        // One taken out of a list and put before a place of a list, that place as it was: where it was and where it is.
        const auto put = [index](auto& from, auto& into, auto held) -> std::pair<std::int64_t, std::int64_t> {
            const std::int64_t was = held - from.begin();
            auto moved = std::move(*held);
            from.erase(held);
            const std::int64_t now = std::clamp<std::int64_t>(static_cast<const void*>(&from) == static_cast<const void*>(&into) && index > was ? index - 1 : index, 0,
                                                              static_cast<std::int64_t>(into.size()));
            into.insert(into.begin() + now, std::move(moved));
            return {was, now};
        };
        std::string now_at = at, was_in;
        std::pair<std::int64_t, std::int64_t> places;
        if (found.shape) {
            const std::string id = found.shape->id;
            was_in = found.layer->id;
            now_at = std::format("{}/{}", parent, id);
            Found into = find(next, parent);
            if (!into.layer || into.shape) return answer.fail(openas::error_code::not_found, std::format("a shape moves into a layer: `{}` is none", parent));
            if (into.layer != found.layer && std::ranges::contains(into.layer->shapes, id, &Shape::id))
                return answer.fail(openas::error_code::invalid_argument, std::format("`{}` already has a shape `{}`", parent, id));
            places = put(found.layer->shapes, into.layer->shapes, std::ranges::find(found.layer->shapes, id, &Shape::id));
        } else {
            if (!parent.empty()) return answer.fail(openas::error_code::invalid_argument, "a layer moves within the poster: `parent` is empty");
            places = put(next.layers, next.layers, std::ranges::find(next.layers, at, &Layer::id));
        }
        said = std::format(R"({{"address":{}}})", json_text(now_at));
        answer.changed(at, {}, "move", now_at == at ? std::string() : json_text(now_at));
        // Back before the place it had, as the list there is now.
        answer.undo(std::format(R"({{"op":"poster.move","at":{},"parent":{},"index":{}}})", json_text(now_at), json_text(was_in),
                                was_in == parent && places.second < places.first ? places.first + 1 : places.first));
    }
    if (auto problem = wrong(next)) return answer.fail(openas::error_code::invalid_argument, *problem);
    *state_ = std::move(next);
    answer.data(said);
    answer.result();
}

// A write's place: the node and property, and for a shape its span of time and its box — before and after a write
// of its place, size, start or length.
std::optional<Design::Place> Poster::place_of(const Request& request) const {
    const auto at = request["at"].text();
    if (!at || request.op == "poster.insert") return std::nullopt;
    Place place{.address = *at, .property = request["property"].text().value_or(""), .reach = {}};
    if (const Shape* shape = shape_at(*state_, *at)) {
        Shape after = *shape;
        if (const auto value = request["value"].number(); value && request.op == "poster.set") {
            const std::string& property = place.property;
            if (property == "x") after.x = *value;
            else if (property == "y") after.y = *value;
            else if (property == "w") after.w = std::max(0.0, *value);
            else if (property == "h") after.h = std::max(0.0, *value);
            else if (property == "start") after.start = std::max(0.0, *value);
            else if (property == "length") after.length = std::max(0.0, *value);
        }
        const double start = std::min(shape->start, after.start), end = std::max(shape->start + shape->length, after.start + after.length);
        const double left = std::min(shape->x, after.x), top = std::min(shape->y, after.y);
        const double right = std::max(shape->x + shape->w, after.x + after.w), bottom = std::max(shape->y + shape->h, after.y + after.h);
        place.reach.span = std::array{start, end};
        place.reach.region = std::array{left, top, right - left, bottom - top};
    }
    return place;
}

std::expected<std::unique_ptr<Design>, std::string> Poster::version(const std::map<std::string, std::string>& texts) {
    for (const auto& [path, text] : texts)
        if (path != "poster.json") return std::unexpected(std::format("a poster's sources are `poster.json` alone, not `{}`", path));
    const auto given = texts.find("poster.json");
    auto state = read(given == texts.end() ? write(*state_) : given->second);
    if (!state) return std::unexpected(std::format("poster.json: {}", state.error()));
    return std::unique_ptr<Design>(new Poster(std::make_unique<State>(std::move(*state))));
}

// Its patterns, each with the shapes filled with it.
std::expected<std::vector<DesignAsset>, std::string> Poster::assets() {
    std::vector<DesignAsset> out;
    for (const Pattern& pattern : state_->patterns) {
        DesignAsset asset{.id = pattern.id,
                          .kind = "pattern",
                          .label = std::format("{} ({} and {})", pattern.id, pattern.colors[0], pattern.colors[1]),
                          .hash = std::format("sha256:{}", mlibs::hash::sha256_hex(std::format("{} {} {}", pattern.colors[0], pattern.colors[1], number(pattern.cell)))),
                          .origin = pattern.origin,
                          .license = pattern.license,
                          .uses = {},
                          .used_by = {}};
        for (const Layer& layer : state_->layers)
            for (const Shape& shape : layer.shapes)
                if (shape.pattern == pattern.id) asset.used_by.push_back(std::format("{}/{}", layer.id, shape.id));
        out.push_back(std::move(asset));
    }
    return out;
}

DesignProbe Poster::probe() {
    return {.make = [] { return std::make_unique<Poster>(); },
            .address = "sky/sun",
            .property = "fill",
            .value = R"("#3366ff")",
            .x = 128,
            .y = 24,
            .time = 0.5,
            .drawn = "sky/sun"};
}

}  // namespace meng::agent::cts
