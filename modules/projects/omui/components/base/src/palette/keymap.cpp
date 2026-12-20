module omui.ui.palette;

import std;
import omui.core;
import mlibs.json;
import mlibs.xdef;

namespace omui::palette {

namespace {

constexpr std::array<std::string_view, 2> keymap_keys{"name", "bindings"};
constexpr std::array<std::string_view, 4> binding_keys{"keys", "command", "when", "doc"};

void escape(std::string& out, std::string_view text) { spec::append_json_string(out, text); }

}  // namespace

std::expected<Keymap, std::vector<std::string>> Keymap::read(std::string_view json, std::string_view file) {
    auto document = mlibs::json::Document::parse(std::string(json), std::string(file));
    if (!document) return std::unexpected(std::vector<std::string>{document.error().text()});
    std::vector<std::string> problems;
    const auto say = [&](const mlibs::json::Node& at, std::string message, std::string hint = {}) { problems.push_back(document->problem(at, std::move(message), std::move(hint)).text()); };
    constexpr std::string_view shape = "{ \"$format\": \"keymap@1\", \"keymap\": { \"name\": …, \"bindings\": [{ \"keys\": \"Mod+K\", \"command\": …, \"when\"?: …, \"doc\"?: … }] } }";
    const mlibs::json::Node root = document->root();
    if (const auto wrong = mlibs::xdef::format_problem(root["$format"].text(), "keymap", 1)) {
        say(root["$format"] ? root["$format"] : root, *wrong, std::string(shape));
        return std::unexpected(std::move(problems));
    }
    for (const auto& [key, value] : root.members())
        if (key != "keymap" && key != "$format") say(value, std::format("a keymap file has no key `{}`", key), std::string(shape));
    const mlibs::json::Node map = root["keymap"];
    if (!map.is_object()) {
        say(map ? map : root, "a keymap file holds a keymap: an object", std::string(shape));
        return std::unexpected(std::move(problems));
    }
    for (const auto& [key, value] : map.members())
        if (std::ranges::find(keymap_keys, key) == keymap_keys.end()) say(value, std::format("a keymap has no key `{}`", key), "name, bindings");
    Keymap out;
    if (const auto name = map["name"].text()) out.name_ = std::string(*name);
    const mlibs::json::Node list = map["bindings"];
    if (list && !list.is_array()) say(list, "bindings are a list");
    for (std::size_t index = 0; list.is_array() && index < list.size(); ++index) {
        const mlibs::json::Node one = list[index];
        if (!one.is_object()) {
            say(one, "a binding is an object { keys, command }");
            continue;
        }
        for (const auto& [key, value] : one.members())
            if (std::ranges::find(binding_keys, key) == binding_keys.end()) say(value, std::format("a binding has no key `{}`", key), "keys, command, when, doc");
        Binding binding;
        const auto keys = one["keys"].text(), command = one["command"].text();
        if (!keys || keys->empty()) {
            say(one["keys"] ? one["keys"] : one, "a binding has `keys`: a chord such as \"Mod+Shift+P\"");
            continue;
        }
        if (!command || command->empty()) {
            say(one["command"] ? one["command"] : one, "a binding has a `command`: the id of an operation of a catalog");
            continue;
        }
        const auto chord = parse_chord(*keys);
        if (!chord) {
            say(one["keys"], std::format("`{}` is not a chord", *keys), "Ctrl, Alt, Shift, Meta or Mod, then a key, joined by +: \"Mod+Shift+P\", \"Alt+Down\", \"F5\"");
            continue;
        }
        binding.keys = std::string(*keys), binding.command = std::string(*command), binding.chord = *chord;
        if (const auto when = one["when"].text()) binding.when = std::string(*when);
        if (const auto doc = one["doc"].text()) binding.doc = std::string(*doc);
        binding.at = std::format("/keymap/bindings/{}", index);
        out.bindings_.push_back(std::move(binding));
    }
    if (!problems.empty()) return std::unexpected(std::move(problems));
    return out;
}

std::string Keymap::write() const {
    std::string out = "{\"$format\":\"keymap@1\",\"keymap\":{\"name\":";
    escape(out, name_);
    out += ",\"bindings\":[";
    for (std::size_t index = 0; index < bindings_.size(); ++index) {
        const Binding& binding = bindings_[index];
        out += index ? ",{\"keys\":" : "{\"keys\":";
        escape(out, binding.keys);
        out += ",\"command\":";
        escape(out, binding.command);
        if (!binding.when.empty()) out += ",\"when\":", escape(out, binding.when);
        if (!binding.doc.empty()) out += ",\"doc\":", escape(out, binding.doc);
        out += "}";
    }
    out += "]}}\n";
    return out;
}

bool Keymap::add(std::string keys, std::string command, std::string when, std::string doc) {
    const auto chord = parse_chord(keys);
    if (!chord || command.empty()) return false;
    bindings_.push_back({std::move(keys), std::move(command), std::move(when), std::move(doc), *chord, {}});
    return true;
}

std::vector<Conflict> Keymap::conflicts() const {
    std::vector<Conflict> out;
    std::vector<bool> taken(bindings_.size(), false);
    for (std::size_t first = 0; first < bindings_.size(); ++first) {
        if (taken[first]) continue;
        Conflict conflict{bindings_[first].keys, bindings_[first].when, {bindings_[first].command}, {bindings_[first].at}};
        for (std::size_t other = first + 1; other < bindings_.size(); ++other)
            if (!taken[other] && bindings_[other].chord == bindings_[first].chord && bindings_[other].when == bindings_[first].when) {
                taken[other] = true;
                conflict.commands.push_back(bindings_[other].command);
                conflict.at.push_back(bindings_[other].at);
            }
        if (conflict.commands.size() > 1) out.push_back(std::move(conflict));
    }
    return out;
}

const Binding* Keymap::find(Key key, Modifiers modifiers, std::span<const std::string> scopes) const noexcept {
    const Binding* everywhere = nullptr;
    for (const Binding& binding : bindings_) {
        if (!binding.chord.matches(key, modifiers)) continue;
        if (binding.when.empty()) {
            if (!everywhere) everywhere = &binding;
        } else if (std::ranges::contains(scopes, binding.when)) {
            return &binding;
        }
    }
    return everywhere;
}

std::vector<std::string> Keymap::keys_of(std::string_view command) const {
    std::vector<std::string> out;
    for (const Binding& binding : bindings_)
        if (binding.command == command) out.push_back(binding.keys);
    return out;
}

Keymap Keymap::overlaid(const Keymap& overlay) const {
    Keymap out = *this;
    for (const Binding& binding : overlay.bindings_) {
        std::erase_if(out.bindings_, [&](const Binding& own) { return own.chord == binding.chord && own.when == binding.when; });
        out.bindings_.push_back(binding);
    }
    if (!overlay.name_.empty()) out.name_ = overlay.name_;
    return out;
}

Keymap& keymap(std::string_view name) {
    static std::map<std::string, Keymap, std::less<>> maps;
    const auto at = maps.find(name);
    return at != maps.end() ? at->second : maps.emplace(std::string(name), Keymap{}).first->second;
}

}  // namespace omui::palette
