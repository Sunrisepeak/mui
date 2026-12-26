// mstudio.editors: what the window looks like (editors.cppm; D-446) — its theme, the icons of the editors and of what
// documents are made of, its small buttons. Every measure of the window's own is here, at the theme's density.
module mstudio.editors;

import std;
import mlibs.json;
import omui.ui.base;
import omui.theme;
import omui.theme.compact;
import omui.theme.default_theme;
import omui.theme.neutral;

namespace mstudio::editors {
namespace {

using Pair = std::pair<std::string_view, std::string_view>;

// The editors built in, by type: the icon each is known by.
constexpr std::array editor_icons = std::to_array<Pair>({
    {"activity", "clock"},    {"annotations", "chat"}, {"assets", "folder"},   {"canvas", "group"},     {"commits", "branch"},   {"console", "console"},
    {"curves", "curve"},      {"history", "history"},  {"keys", "step"},       {"operations", "command"}, {"outline", "list"},   {"participants", "people"},
    {"plugins", "plug"},      {"preview", "picture"},  {"properties", "sliders"}, {"source", "code"},   {"timeline", "timeline"}, {"viewport", "box"},
});

// Kinds of nodes whose word is not an icon's, by the icon they are drawn with. Any other is drawn with the style's icon
// of its own word, where it has one.
constexpr std::array kind_icons = std::to_array<Pair>({
    {"act", "command"}, {"assets", "folder"}, {"attachment", "picture"}, {"axes", "formula"},
    {"bank", "folder"}, {"binding", "sliders"}, {"bindings", "sliders"}, {"bones", "person"},
    {"card", "plane"}, {"circle", "sphere"}, {"clip", "animation"}, {"clips", "animation"},
    {"cue", "sound"}, {"cues", "sound"}, {"cut", "film"}, {"directory", "folder"},
    {"document", "file"}, {"drawing", "shape"}, {"effect", "sliders"}, {"effects", "sliders"},
    {"entities", "group"}, {"entity", "shape"}, {"envelope", "curve"}, {"export", "box"},
    {"filter", "curve"}, {"font", "text"}, {"function", "formula"}, {"image", "picture"},
    {"input", "sliders"}, {"inputs", "sliders"}, {"joint", "person"}, {"joints", "person"},
    {"layer", "plane"}, {"look", "material"}, {"looks", "material"}, {"machine", "state"},
    {"module", "code"}, {"music", "sound"}, {"node", "shape"}, {"object", "shape"},
    {"objects", "group"}, {"part", "box"}, {"participant", "person"}, {"path", "curve"},
    {"paths", "curve"}, {"pattern", "sequence"}, {"piece", "sound"}, {"pieces", "sound"},
    {"play", "animation"}, {"plays", "animation"}, {"plugin", "plug"}, {"record", "history"},
    {"rect", "plane"}, {"rig", "person"}, {"row", "list"}, {"rule", "formula"}, {"scene", "film"},
    {"set", "group"}, {"shot", "film"}, {"skin", "person"}, {"skins", "person"},
    {"states", "state"}, {"steps", "sequence"}, {"table", "list"}, {"term", "formula"},
    {"tile", "plane"}, {"track", "timeline"}, {"transforms", "sliders"}, {"transition", "curve"},
    {"transitions", "curve"}, {"video", "film"}, {"world", "box"},
});

// What the designed subjects built in hold: the icon each is known by.
constexpr std::array subject_icons = std::to_array<Pair>({
    {"asset", "folder"}, {"behavior", "state"}, {"code", "code"}, {"document", "animation"}, {"film", "film"}, {"machine", "state"}, {"part", "box"}, {"replay", "history"},
    {"rig", "person"},   {"sound", "sound"}, {"timeline", "film"},  {"view", "picture"},       {"work", "history"}, {"world", "group"},
});

std::string_view found_in(std::span<const Pair> table, std::string_view word) {
    const auto at = std::ranges::lower_bound(table, word, {}, &Pair::first);
    return at == table.end() || at->first != word ? std::string_view() : at->second;
}

static_assert(std::ranges::is_sorted(editor_icons, {}, &Pair::first) && std::ranges::is_sorted(kind_icons, {}, &Pair::first) && std::ranges::is_sorted(subject_icons, {}, &Pair::first));

}  // namespace

std::expected<void, std::string> set_appearance(omui::Runtime& runtime, std::string_view appearance) {
    for (const auto add : {omui::themes::add_default, omui::themes::add_compact, omui::themes::add_neutral})
        if (const auto added = add(); !added) return std::unexpected(added.error().front().text());
    const std::string_view theme = appearance == "light" ? "neutral_light" : appearance == "dark" ? "neutral_dark" : "neutral";
    const std::vector<std::string> layers{std::string(theme), "compact"};
    if (const auto put = omui::theme::apply(runtime, layers); !put) return std::unexpected(put.error().text());
    // The bar over the window in its own (the theme scope `bar`): what the window says, told from what is worked on.
    const std::vector<std::string> over{std::string(appearance == "light" ? "neutral_bar_light" : appearance == "dark" ? "neutral_bar_dark" : "neutral_bar"), "compact"};
    if (const auto put = omui::theme::apply(runtime, over, "bar"); !put) return std::unexpected(put.error().text());
    return {};
}

std::string editor_name(std::string_view editor) {
    if (!found_in(editor_icons, editor).empty()) return words(std::format("editor.{}", editor));
    std::string named = plugin_editor_name(editor);
    return named.empty() ? std::string(editor) : named;
}

std::string editor_icon(std::string_view editor) {
    const std::string_view icon = found_in(editor_icons, editor);
    return std::string(icon.empty() ? "plug" : icon);
}

std::string kind_icon(std::string_view kind) {
    if (std::ranges::contains(omui::icon_names(), kind)) return std::string(kind);
    const std::string_view icon = found_in(kind_icons, kind);
    return std::string(icon.empty() ? kind : icon);
}

std::string subject_name(std::string_view subject) { return found_in(subject_icons, subject).empty() ? std::string(subject) : words(std::format("subject.{}", subject)); }

std::string subject_icon(std::string_view subject) {
    const std::string_view icon = found_in(subject_icons, subject);
    return std::string(icon.empty() ? "plug" : icon);
}

omui::Element tool(std::string id, std::string_view icon, omui::Source label, std::function<void()> pressed, omui::Prop<bool> disabled) {
    omui::Element button = omui::button({.id = std::move(id), .disabled = std::move(disabled), .icon = std::string(icon), .variant = omui::ButtonVariant::ghost, .on_activated = std::move(pressed), .width = measures::tool});
    button.prop("label", label);
    // What it does, said by its picture alone: in words too, as it is pointed at.
    omui::Element said = omui::tooltip({});
    said.prop("text", std::move(label));
    return omui::row({.align = "center", .shrink = 0.0f}, {low(std::move(button), measures::tool, measures::tool_padding), std::move(said)});
}

omui::Element low(omui::Element button, float height, float padding) {
    for (const char* size : {"height", "min_height", "min_width"}) button.prop(size, omui::Source(omui::Value(static_cast<double>(height))));
    button.prop("padding", omui::Prop<omui::Edges>(omui::Edges(0, padding)).source());
    return button;
}

omui::Element leaving(omui::Element what, int priority) {
    what.prop("priority", omui::Source(omui::Value(static_cast<std::int64_t>(priority))));
    return what;
}

omui::Element quiet_text(std::string id, omui::Prop<std::string> text) {
    return omui::text({.id = std::move(id), .text = std::move(text), .style = "caption", .color = "text_muted", .wrap = false, .max_lines = 1});
}

omui::Element read_column(Studio& studio, const Area& area, std::string_view editor,
                          std::function<std::vector<omui::Element>(const std::string&, const std::vector<std::string>&)> shown) {
    return omui::column({.id = std::format("{}.{}", editor, id_of(area.id)), .padding = omui::Edges(8), .gap = 6, .grow = 1},
                        {omui::dynamic([&studio, area, shown = std::move(shown)] {
                            const std::string domain = studio.reads(area);
                            return shown(domain, studio.chosen(domain));
                        })});
}

omui::Element told(std::string_view editor, std::string_view area, std::string_view why, std::string what) {
    return omui::text({.id = std::format("{}.{}.{}", editor, id_of(area), why), .text = std::move(what), .style = "caption", .color = "text_muted"});
}

std::expected<mlibs::json::Document, std::string> answered(Studio& studio, const std::string& request, std::string_view name) {
    const auto reply = studio.ask(request);
    auto parsed = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), std::string(name));
    if (!reply.done || !parsed) return std::unexpected(reply.text.empty() ? words("properties.error") : reply.text);
    return std::move(*parsed);
}

}  // namespace mstudio::editors
