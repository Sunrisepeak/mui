// Reading an effect's description: the JSON a `*.effect.xdef.ts` evaluates
// to (D-139), every mistake at its JSON pointer, line and column.
module mrender.effect.api;

import std;
import mlibs.xdef;
import mlibs.json.reader;

namespace mrender::effect {

namespace {

using mlibs::json::Node;

constexpr std::array<std::string_view, 6> effect_keys{"name", "doc", "shader", "entry", "reach", "params"};
constexpr std::array<std::string_view, 5> param_keys{"name", "default", "min", "max", "doc"};
constexpr std::size_t max_params = 16;  // the template's params[4] of float4

// A name a view can write: lower case, digits and underscores, a letter first.
bool identifier(std::string_view s) {
    if (s.empty() || !(s[0] >= 'a' && s[0] <= 'z')) return false;
    return std::ranges::all_of(s, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
}

}  // namespace

std::expected<Declaration, Diagnostics> read(std::string_view source, std::string_view file) {
    auto doc = mlibs::json::Document::parse(source, std::string(file));
    if (!doc) return std::unexpected(Diagnostics{doc.error()});
    mlibs::json::Reader r(*doc);
    constexpr std::string_view shape = "{ \"$format\": \"effect@1\", \"effect\": { name, doc, reach, params: [ … ] } }, as defineEffect({ … }) evaluates";
    // A reader's first check (D-209): the snapshot names its format.
    if (const auto wrong = mlibs::xdef::format_problem(doc->root()["$format"].text(), "effect", 1)) {
        r.say(doc->root()["$format"] ? doc->root()["$format"] : doc->root(), *wrong, std::string(shape));
        return std::unexpected(std::move(r.problems));
    }
    for (const auto& [key, value] : doc->root().members())
        if (key != "effect" && key != "$format") r.say(value, std::format("an effect file has no key `{}`", key), std::string(shape));
    const Node root = doc->root()["effect"];
    if (!root.is_object()) {
        r.say(root, "an effect file is an effect: an object", std::string(shape));
        return std::unexpected(std::move(r.problems));
    }
    r.object(root, effect_keys, "an effect");
    Declaration d;
    if (auto name = r.text(root["name"], "`name`")) {
        if (!identifier(*name)) r.say(root["name"], std::format("`{}` is not an effect name", *name), "lower case, digits and _, a letter first: `scanlines`");
        d.name = *name;
    } else if (!root["name"]) {
        r.say(root, "the effect has no `name`", "name: \"scanlines\": what layers call it");
    }
    if (auto text = r.text(root["doc"], "`doc`")) d.doc = *text;
    d.shader = d.name + ".slang";
    if (auto shader = r.text(root["shader"], "`shader`")) d.shader = *shader;
    d.entry = d.name + "_fs";
    if (auto entry = r.text(root["entry"], "`entry`")) d.entry = *entry;

    if (const Node params = root["params"]) {
        if (!params.is_array() || !std::ranges::all_of(params.items(), [](const Node& n) { return n.is_object(); })) {
            r.say(params, "`params` is a list of objects", "params: [{ name: \"progress\", … }], one a parameter");
        } else {
            for (const Node& t : params.items()) {
                r.object(t, param_keys, "a parameter");
                Param p;
                if (auto name = r.text(t["name"], "a parameter's `name`")) {
                    if (!identifier(*name)) r.say(t["name"], std::format("`{}` is not a parameter name", *name), "lower case, digits and _, a letter first");
                    if (std::ranges::any_of(d.params, [&](const Param& q) { return q.name == *name; }))
                        r.say(t["name"], std::format("a second parameter named `{}`", *name));
                    p.name = *name;
                } else if (!t["name"]) {
                    r.say(t, "a parameter without a `name`");
                }
                if (auto v = r.number(t["min"], "`min`")) p.min = static_cast<float>(*v);
                if (auto v = r.number(t["max"], "`max`")) p.max = static_cast<float>(*v);
                p.value = p.min;
                if (auto v = r.number(t["default"], "`default`")) p.value = static_cast<float>(*v);
                if (auto text = r.text(t["doc"], "`doc`")) p.doc = *text;
                if (!(p.min < p.max)) r.say(t, std::format("`{}`: min {} is not below max {}", p.name, p.min, p.max));
                else if (p.value < p.min || p.value > p.max)
                    r.say(t["default"] ? t["default"] : t, std::format("`{}`: the default {} is outside [{}, {}]", p.name, p.value, p.min, p.max));
                d.params.push_back(std::move(p));
            }
            if (d.params.size() > max_params)
                r.say(params, std::format("{} parameters; an effect has at most {}", d.params.size(), max_params), "the template passes params[4] of float4");
        }
    }

    if (const Node reach = root["reach"]) {
        if (auto name = reach.text()) {
            if (std::ranges::none_of(d.params, [&](const Param& p) { return p.name == *name; }))
                r.say(reach, std::format("`reach` names `{}`, which is not a parameter", *name), "a number of logical pixels, or a parameter's name");
            d.reach_param = *name;
        } else if (auto v = r.number(reach, "`reach`")) {
            if (*v < 0) r.say(reach, "`reach` is a distance, 0 or more");
            d.reach = static_cast<float>(*v);
        }
    }
    if (!r.problems.empty()) return std::unexpected(std::move(r.problems));
    return d;
}

}  // namespace mrender::effect
