module omui.ui.palette;

import std;
import omui.core;
import mlibs.json.reader;
import mlibs.xdef;

namespace omui::palette {

namespace {


void escape(std::string& out, std::string_view text) { spec::append_json_string(out, text); }

}  // namespace

std::expected<Keymap, std::vector<std::string>> Keymap::read(std::string_view json, std::string_view file) {
    auto document = mlibs::json::Document::parse(std::string(json), std::string(file));
    if (!document) return std::unexpected(std::vector<std::string>{document.error().text()});
    mlibs::json::Reader read(*document);
    const auto refused = [&] {
        std::vector<std::string> out;
        for (const auto& problem : read.problems) out.push_back(problem.text());
        return std::unexpected(std::move(out));
    };
    constexpr std::string_view shape = "{ \"$format\": \"keymap@1\", \"keymap\": { \"name\": …, \"bindings\": [{ \"keys\": \"Mod+K\", \"command\": …, \"when\"?: …, \"doc\"?: … }] } }";
    const mlibs::json::Node root = document->root();
    if (const auto wrong = mlibs::xdef::format_problem(root["$format"].text(), "keymap", 1)) {
        read.say(root["$format"] ? root["$format"] : root, *wrong, std::string(shape));
        return refused();
    }
    read.object(root, {"$format", "keymap"}, "a keymap file");
    const mlibs::json::Node map = root["keymap"];
    if (!map.is_object()) {
        read.say(map ? map : root, "a keymap file holds a keymap: an object", std::string(shape));
        return refused();
    }
    read.object(map, {"name", "bindings"}, "a keymap");
    Keymap out;
    if (const auto name = read.text(map["name"], "a keymap's `name`")) out.name_ = *name;
    for (const mlibs::json::Node& one : read.list(map["bindings"], "`bindings`")) {
        if (!read.object(one, {"keys", "command", "when", "doc"}, "a binding", "{ keys, command }")) continue;
        Binding binding;
        const auto keys = one["keys"].text(), command = one["command"].text();
        if (!keys || keys->empty()) {
            read.say(one["keys"] ? one["keys"] : one, "a binding has `keys`: a chord such as \"Mod+Shift+P\"");
            continue;
        }
        if (!command || command->empty()) {
            read.say(one["command"] ? one["command"] : one, "a binding has a `command`: the id of an operation of a catalog");
            continue;
        }
        const auto chord = parse_chord(*keys);
        if (!chord) {
            read.say(one["keys"], std::format("`{}` is not a chord", *keys), "Ctrl, Alt, Shift, Meta or Mod, then a key, joined by +: \"Mod+Shift+P\", \"Alt+Down\", \"F5\"");
            continue;
        }
        binding.keys = *keys, binding.command = *command, binding.chord = *chord;
        binding.when = read.text(one["when"], "a binding's `when`").value_or("");
        binding.doc = read.text(one["doc"], "a binding's `doc`").value_or("");
        binding.at = one.pointer();
        out.bindings_.push_back(std::move(binding));
    }
    if (!read.problems.empty()) return refused();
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
