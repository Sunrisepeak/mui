// omui.viewdoc.design: what a state of a document is — its fixture —, and the document as it is shown: each element
// naming its address.
module omui.viewdoc.design;

import std;
import mcpplibs.os;
import mlibs.json;
import mlibs.ts;
import meng.agent;
import meng.agent.documents;
import omui.lang.ts;

namespace omui::viewdoc::design {

namespace {

namespace os = mcpplibs::os;
using meng::agent::json_text;
using mlibs::json::escape;
using mlibs::json::Node;

constexpr std::array<std::string_view, 2> fixture_suffixes{".fixture.xdef.ts", ".fixture.xdef.json"};

// How a state is looked at: its theme, its language, its size — what a variant of it has of its own.
void look_of(Fixture& out, const Node& value) {
    if (const Node theme = value["theme"]) {
        out.theme.clear();
        if (theme.is_array()) {
            for (const Node& one : theme.items()) out.theme.push_back(one.text().value_or(""));
        } else {
            out.theme.push_back(theme.text().value_or(""));
        }
    }
    out.language = value["language"].text().value_or(out.language);
    out.width = std::clamp(value["width"].number().value_or(out.width), 16.0, 4096.0);
    out.height = std::clamp(value["height"].number().value_or(out.height), 16.0, 4096.0);
    out.scale = std::clamp(value["scale"].number().value_or(out.scale), 0.25, 4.0);
}

constexpr std::array<std::string_view, 8> fixture_members{"theme", "language", "width", "height", "scale", "signals", "models", "variants"};
constexpr std::size_t looks = 5;  // of them, those a variant may have

// The state a fixture is, then its variants: the same data looked at otherwise.
std::expected<std::vector<Fixture>, std::string> fixture_of(const Node& value, std::string name, std::string_view file) {
    if (!value.is_object()) return std::unexpected(std::format("{}: a fixture is an object: {{ theme, language, width, height, scale, signals, models, variants }}", file));
    for (const auto& [key, one] : value.members())
        if (!std::ranges::contains(fixture_members, key))
            return std::unexpected(std::format("{}: a fixture has no `{}` (theme, language, width, height, scale, signals, models, variants)", file, key));
    std::vector<Fixture> out{{.name = std::move(name), .theme = {}, .language = {}}};
    look_of(out.front(), value);
    out.front().data = std::format(R"({{"signals":{},"models":{}}})", value["signals"] ? value["signals"].dump() : "{}", value["models"] ? value["models"].dump() : "{}");
    if (value["variants"] && !value["variants"].is_object()) return std::unexpected(std::format("{}: `variants` is an object, each state's name to its theme, language, width, height or scale", file));
    for (const auto& [variant, look] : value["variants"].members()) {
        for (const auto& [key, one] : look.members())
            if (!std::ranges::contains(std::span(fixture_members).first(looks), key))
                return std::unexpected(std::format("{}: the variant `{}` has no `{}` (theme, language, width, height, scale; its data are the fixture's)", file, variant, key));
        Fixture made = out.front();
        made.name = variant;
        look_of(made, look);
        out.push_back(std::move(made));
    }
    return out;
}

std::expected<std::vector<Fixture>, std::string> read_fixture(const std::filesystem::path& file, std::string_view text, std::string name) {
    const std::string named = os::fs::generic_utf8(file);
    std::string json(text);
    if (named.ends_with(".ts")) {
        constexpr std::array<mlibs::ts::DefinedKind, 1> kinds{mlibs::ts::DefinedKind{"fixture", 1}};
        auto data = omui::lang::ts::evaluate_source(text, named, {.modules = {{"omui/viewdoc", mlibs::ts::define_module(kinds)}}});
        if (!data) return std::unexpected(data.error().text());
        if (data->kind != "fixture") return std::unexpected(std::format("{} defines `{}`, not a fixture: export default defineFixture({{ … }})", named, data->kind));
        json = std::move(data->json);
    }
    const auto parsed = mlibs::json::Document::parse(json, named);
    if (!parsed) return std::unexpected(parsed.error().text());
    const Node root = parsed->root();
    return fixture_of(root["$format"] ? root["fixture"] : root, std::move(name), named);
}

// The fixtures of a document: `fixtures/<stem>.<state>.fixture.xdef.{ts,json}` beside it, by their states' names.
std::map<std::string, std::filesystem::path> fixture_files(const std::filesystem::path& directory, std::string_view stem) {
    std::map<std::string, std::filesystem::path> out;
    std::error_code error;
    for (std::filesystem::directory_iterator one(directory / "fixtures", error), end; !error && one != end; one.increment(error)) {
        const std::string file = os::fs::utf8(one->path().filename());
        for (const std::string_view suffix : fixture_suffixes) {
            if (!file.ends_with(suffix) || !file.starts_with(std::string(stem) + ".")) continue;
            const std::string state = file.substr(stem.size() + 1, file.size() - stem.size() - 1 - suffix.size());
            if (!state.empty() && !state.contains('.')) out.emplace(state, one->path());
        }
    }
    return out;
}

}  // namespace

std::uint64_t fixtures_hash(const std::filesystem::path& directory, std::string_view stem) {
    std::uint64_t out = 0;
    for (const auto& [name, file] : fixture_files(directory, stem)) {
        const auto text = meng::agent::documents::disk_texts().text(file);
        out = (out ^ (meng::agent::documents::text_hash(name) + (text ? text->hash : 0))) * 1099511628211ull;
    }
    return out;
}

std::expected<std::vector<Fixture>, std::string> states_of(const std::filesystem::path& directory, std::string_view stem, std::string_view asked,
                                                           meng::agent::documents::Kept<std::vector<Fixture>>& kept) {
    const auto files = fixture_files(directory, stem);
    // A file's state and its variants.
    const auto read = [&](const std::string& name, const std::filesystem::path& file) -> std::expected<const std::vector<Fixture>*, std::string> {
        const std::string named = os::fs::generic_utf8(file);
        const auto text = meng::agent::documents::disk_texts().text(file);
        if (!text) return std::unexpected(std::format("{} does not read", named));
        if (const std::vector<Fixture>* known = kept.find(named, text->text)) return known;
        auto made = read_fixture(file, text->text, name);
        if (!made) return std::unexpected(made.error());
        return &kept.keep(named, text->text, std::move(*made));
    };
    std::vector<Fixture> out;
    // (Each once: a file of a variant's name is the state of that name.)
    const auto take = [&](const Fixture& state, bool variant) {
        if (!(variant && files.contains(state.name)) && !std::ranges::contains(out, state.name, &Fixture::name)) out.push_back(state);
    };
    std::vector<std::string> names;
    if (asked == "*") {
        for (const auto& [name, file] : files) {
            const auto states = read(name, file);
            if (!states) return std::unexpected(states.error());
            for (const Fixture& state : **states) take(state, &state != &(*states)->front());
        }
        if (!out.empty()) return out;
    } else {
        for (const auto part : std::views::split(asked, ','))
            if (!std::ranges::empty(part)) names.emplace_back(std::string_view(part));
    }
    if (names.empty()) names.emplace_back("default");
    for (const std::string& name : names) {
        if (const auto found = files.find(name); found != files.end()) {
            const auto states = read(name, found->second);
            if (!states) return std::unexpected(states.error());
            out.push_back((*states)->front());
            continue;
        }
        std::string have = "light, dark";
        std::optional<Fixture> variant;
        for (const auto& [one, file] : files) {
            const auto states = read(one, file);
            if (!states) return std::unexpected(states.error());
            for (const Fixture& state : **states) {
                have += ", " + state.name;
                if (state.name == name && !variant) variant = state;
            }
        }
        if (variant) out.push_back(std::move(*variant));
        else if (name == "default") out.push_back({.name = name, .theme = {}, .language = {}});
        else if (name == "light" || name == "dark") out.push_back({.name = name, .theme = {name}, .language = {}});
        else return std::unexpected(std::format("`{}` has no state `{}` (it has: {}; a state is fixtures/{}.<state>.fixture.xdef.ts, or one of another's `variants`)", stem, name, have, stem));
    }
    return out;
}

std::string with_addresses(const Node& root, std::string_view stem) {
    std::map<std::string, std::string, std::less<>> elements;  // address by pointer
    const auto walk = [&](this const auto& self, const Item& item, const std::string& address) -> void {
        if (is_element(item.kind)) elements.emplace(item.pointer, address);
        for (const Item& one : item.items) self(one, address + "/" + one.word);
    };
    walk(outline(root, stem), std::string(stem));
    std::string out;
    const auto write = [&](this const auto& self, const Node& value, const std::string& pointer) -> void {
        if (value.is_object()) {
            const auto element = elements.find(pointer);
            out += '{';
            bool first = true;
            for (const auto& [key, one] : value.members()) {
                if (element != elements.end() && key == "built_at") continue;
                out += std::format("{}{}:", std::exchange(first, false) ? "" : ",", json_text(key));
                self(one, std::format("{}/{}", pointer, escape(key)));
            }
            if (element != elements.end()) out += std::format("{}\"built_at\":{}", first ? "" : ",", json_text(element->second));
            out += '}';
        } else if (value.is_array()) {
            out += '[';
            std::size_t index = 0;
            for (const Node& one : value.items()) {
                if (index) out += ',';
                self(one, std::format("{}/{}", pointer, index++));
            }
            out += ']';
        } else {
            out += value.dump();
        }
    };
    write(root, "");
    return out;
}

}  // namespace omui::viewdoc::design
