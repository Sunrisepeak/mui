module omui.view;

import std;
import mlibs.geom;
import meng.agent;
import omui.core;

namespace omui {  // names this file uses unqualified, from their owner
using mlibs::log::Log;
}

namespace omui {

// Keep synthesis in the defining module: GCC 16 crashes when importing and
// instantiating the defaulted comparison with a cross-module PointPath member.
bool operator==(const MotionSpec&, const MotionSpec&) = default;

Color Theme::color(std::string_view token, Color fallback) const {
    if (token.empty()) return fallback;
    if (token.front() == '#') return spec::Color::parse(token).transform([](spec::Color c) { return Color{c.r, c.g, c.b, c.a}; }).value_or(fallback);
    auto it = colors.find(token);
    return it == colors.end() ? fallback : it->second;
}

const TextToken& Theme::text_style(std::string_view token) const {
    auto it = text.find(token);
    if (it != text.end()) return it->second;
    static const TextToken body{};
    auto b = text.find("body");
    return b == text.end() ? body : b->second;
}

float Theme::space(std::string_view token, float fallback) const {
    auto it = spacing.find(token);
    return it == spacing.end() ? fallback : it->second;
}

float Theme::corner(std::string_view token, float fallback) const {
    auto it = radius.find(token);
    return it == radius.end() ? fallback : it->second;
}

Transition Theme::transition(std::string_view token) const {
    auto it = motion.find(token);
    if (it != motion.end()) return it->second;
    return Transition::token(token).value_or(Transition::tween(hanim::seconds(0.2)));
}

namespace {

void common(Theme& t) {
    t.text["display"] = {40, 700, 1.15f, -0.5f, {"Inter"}};
    t.text["title"] = {28, 650, 1.2f, -0.3f, {"Inter"}};
    t.text["heading"] = {20, 600, 1.3f, -0.1f, {"Inter"}};
    t.text["body"] = {15, 400, 1.45f, 0, {"Inter"}};
    t.text["label"] = {14, 500, 1.3f, 0, {"Inter"}};
    t.text["caption"] = {12, 400, 1.35f, 0.1f, {"Inter"}};
    t.text["figures"] = {.size = 12, .weight = 400, .line_height = 1.35f, .letter_spacing = 0, .families = {"Inter"}, .tabular = true};
    t.text["code"] = {13, 400, 1.5f, 0, {"JetBrains Mono"}};
    for (auto [k, v] : {std::pair{"none", 0.0f}, {"xs", 4.0f}, {"s", 8.0f}, {"m", 12.0f}, {"l", 16.0f}, {"xl", 24.0f}, {"xxl", 32.0f}})
        t.spacing[k] = v;
    t.spacing["switch_press_stretch"] = 6;  // a pressed switch's thumb stretches along its travel
    t.spacing["switch_width"] = 40, t.spacing["switch_height"] = 22, t.spacing["switch_thumb_inset"] = 2;  // its track
    for (auto [k, v] : {std::pair{"none", 0.0f}, {"small", 4.0f}, {"medium", 8.0f}, {"large", 12.0f}, {"xl", 16.0f}, {"full", 9999.0f}})
        t.radius[k] = v;
    for (const auto& token : spec::motion_tokens)
        if (auto tr = Transition::token(token.name)) t.motion[std::string(token.name)] = *tr;
}

}  // namespace

namespace {
ShadowToken shadow(float y, float blur, float spread, Color color, float tint, ShadowLayer ambient) {
    ShadowToken token{{0, y}, blur, spread, color, ambient};
    token.tint = tint;
    return token;
}
}  // namespace

namespace {
Theme light_theme() {
    Theme t;
    t.name = "light";
    t.dark = false;
    auto c = [&](std::string_view k, std::uint32_t hex, float a = 1) { t.colors[std::string(k)] = Color::hex(hex, a); };
    c("background", 0xf8fafc);
    c("surface", 0xffffff);
    c("surface_variant", 0xf1f5f9);
    c("surface_pressed", 0xe2e8f0);
    c("text", 0x0f172a);
    c("text_muted", 0x64748b);
    c("text_disabled", 0x94a3b8);
    c("border", 0xcbd5e1);
    c("border_strong", 0x94a3b8);
    c("seam", 0xcbd5e1);
    c("accent", 0x4f46e5);
    c("accent_hover", 0x4338ca);
    c("accent_pressed", 0x3730a3);
    c("on_accent", 0xffffff);
    c("accent_subtle", 0xe0e7ff);
    c("bar", 0xf1f5f9);       // a bar of tabs (a segmented control, a floating tab bar)
    c("tab_lens", 0xffffff);  // the lens under its selected tab
    c("focus", 0x6366f1, 0.55f);
    c("danger", 0xdc2626);
    c("on_danger", 0xffffff);
    c("success", 0x16a34a);
    c("warning", 0xd97706);
    c("selection", 0x6366f1, 0.25f);
    c("scrim", 0x0f172a, 0.45f);
    c("track", 0xe2e8f0);
    c("thumb", 0xffffff);
    c("tooltip", 0x0f172a);
    c("on_tooltip", 0xf8fafc);
    // Corners of continuous curvature, iOS's (site plan §3.3).
    t.corner_smoothing = 0.6f;
    // Shadows in two layers; controls' depth by state (parts::depth).
    t.shadows["sm"] = shadow(1, 2, 0, Color::hex(0x0f172a, 0.06f), 0.0f, {{0, 0}, 1, 0.5, Color::hex(0x0f172a, 0.06f)});
    t.shadows["md"] = shadow(4, 10, -2, Color::hex(0x0f172a, 0.1f), 0.0f, {{0, 1}, 3, 0, Color::hex(0x0f172a, 0.06f)});
    t.shadows["lg"] = shadow(14, 32, -6, Color::hex(0x0f172a, 0.16f), 0.0f, {{0, 2}, 6, 0, Color::hex(0x0f172a, 0.07f)});
    t.shadows["control"] = shadow(1, 2, 0, Color::hex(0x0f172a, 0.06f), 0.0f, {{0, 0}, 0.5, 0.5, Color::hex(0x0f172a, 0.08f)});
    t.shadows["control:hovered"] = shadow(3, 6, -1, Color::hex(0x0f172a, 0.09f), 0.0f, {{0, 0}, 0.5, 0.5, Color::hex(0x0f172a, 0.08f)});
    t.shadows["control:pressed"] = shadow(0.5, 1, 0, Color::hex(0x0f172a, 0.08f), 0.0f, {{0, 0}, 0.5, 0.5, Color::hex(0x0f172a, 0.08f)});
    t.shadows["control_accent"] = shadow(2, 4, -1, Color::hex(0x0f172a, 0.22f), 0.6f, {{0, 0}, 0.5, 0.5, Color::hex(0x0f172a, 0.1f)});
    t.shadows["control_accent:hovered"] = shadow(5, 10, -2, Color::hex(0x0f172a, 0.28f), 0.6f, {{0, 0}, 0.5, 0.5, Color::hex(0x0f172a, 0.1f)});
    t.shadows["control_accent:pressed"] = shadow(1, 1.5, 0, Color::hex(0x0f172a, 0.22f), 0.6f, {{0, 0}, 0.5, 0.5, Color::hex(0x0f172a, 0.1f)});
    t.shadows["thumb"] = shadow(1.5, 3, 0, Color::hex(0x0f172a, 0.16f), 0.0f, {{0, 0}, 0.5, 0.5, Color::hex(0x0f172a, 0.1f)});
    t.shadows["thumb:hovered"] = shadow(2.5, 6, 0, Color::hex(0x0f172a, 0.18f), 0.0f, {{0, 0}, 0.5, 0.5, Color::hex(0x0f172a, 0.1f)});
    t.shadows["thumb:pressed"] = shadow(0.5, 1.5, 0, Color::hex(0x0f172a, 0.18f), 0.0f, {{0, 0}, 0.5, 0.5, Color::hex(0x0f172a, 0.1f)});
    t.shadows["switch_thumb"] = shadow(1.5, 3, 0, Color::hex(0x0f172a, 0.16f), 0.0f, {{0, 0}, 0.5, 0.5, Color::hex(0x0f172a, 0.1f)});
    t.shadows["switch_thumb:hovered"] = shadow(2, 5, 0, Color::hex(0x0f172a, 0.18f), 0.0f, {{0, 0}, 0.5, 0.5, Color::hex(0x0f172a, 0.1f)});
    t.shadows["switch_thumb:pressed"] = shadow(0.5, 1.5, 0, Color::hex(0x0f172a, 0.18f), 0.0f, {{0, 0}, 0.5, 0.5, Color::hex(0x0f172a, 0.1f)});
    // The state's halo round a switch's thumb, a checkbox, a slider's thumb, in the control's own colour (tint 1):
    // under the pointer, and larger and deeper pressed (the component checklist's B4 second pass).
    const auto halo = [](float spread, float alpha) { return ShadowToken{{0, 0}, 0, spread, Color::hex(0x4f46e5, alpha), std::nullopt, 1.0f}; };
    t.shadows["switch_halo:hovered"] = halo(7, 0.08f);
    t.shadows["switch_halo:pressed"] = halo(12, 0.24f);
    t.shadows["check_halo:hovered"] = halo(11, 0.08f);
    t.shadows["check_halo:pressed"] = halo(11, 0.16f);
    t.shadows["thumb_halo:hovered"] = halo(7, 0.08f);
    t.shadows["thumb_halo:pressed"] = halo(12, 0.22f);
    common(t);
    return t;
}
}  // namespace

// Built once a process and copied: a runtime begins with it, a host states it, a site's build makes a host a page.
Theme Theme::light() {
    static const Theme built = light_theme();
    return built;
}

Theme Theme::dark_theme() {
    Theme t = light();
    t.name = "dark";
    t.dark = true;
    auto c = [&](std::string_view k, std::uint32_t hex, float a = 1) { t.colors[std::string(k)] = Color::hex(hex, a); };
    c("background", 0x0b1120);
    c("surface", 0x111827);
    c("surface_variant", 0x1f2937);
    c("surface_pressed", 0x374151);
    c("text", 0xf1f5f9);
    c("text_muted", 0x94a3b8);
    c("text_disabled", 0x475569);
    c("border", 0x334155);
    c("border_strong", 0x475569);
    c("seam", 0x334155);
    c("accent", 0x818cf8);
    c("accent_hover", 0x6366f1);
    c("accent_pressed", 0x4f46e5);
    c("on_accent", 0x0b1120);
    c("accent_subtle", 0x312e81);
    c("bar", 0x1f2937);
    c("tab_lens", 0x374151);
    c("track", 0x334155);
    c("thumb", 0xf1f5f9);
    c("tooltip", 0xf1f5f9);
    c("on_tooltip", 0x0b1120);
    // On deep surfaces a shadow is black and stronger.
    t.shadows["sm"] = shadow(1, 2, 0, Color::hex(0x000000, 0.15f), 0.0f, {{0, 0}, 1, 0.5, Color::hex(0x000000, 0.18f)});
    t.shadows["md"] = shadow(4, 10, -2, Color::hex(0x000000, 0.25f), 0.0f, {{0, 1}, 3, 0, Color::hex(0x000000, 0.18f)});
    t.shadows["lg"] = shadow(14, 32, -6, Color::hex(0x000000, 0.4f), 0.0f, {{0, 2}, 6, 0, Color::hex(0x000000, 0.21f)});
    t.shadows["control"] = shadow(1, 2, 0, Color::hex(0x000000, 0.15f), 0.0f, {{0, 0}, 0.5, 0.5, Color::hex(0x000000, 0.24f)});
    t.shadows["control:hovered"] = shadow(3, 6, -1, Color::hex(0x000000, 0.22f), 0.0f, {{0, 0}, 0.5, 0.5, Color::hex(0x000000, 0.24f)});
    t.shadows["control:pressed"] = shadow(0.5, 1, 0, Color::hex(0x000000, 0.2f), 0.0f, {{0, 0}, 0.5, 0.5, Color::hex(0x000000, 0.24f)});
    t.shadows["control_accent"] = shadow(2, 4, -1, Color::hex(0x000000, 0.55f), 0.6f, {{0, 0}, 0.5, 0.5, Color::hex(0x000000, 0.3f)});
    t.shadows["control_accent:hovered"] = shadow(5, 10, -2, Color::hex(0x000000, 0.6f), 0.6f, {{0, 0}, 0.5, 0.5, Color::hex(0x000000, 0.3f)});
    t.shadows["control_accent:pressed"] = shadow(1, 1.5, 0, Color::hex(0x000000, 0.55f), 0.6f, {{0, 0}, 0.5, 0.5, Color::hex(0x000000, 0.3f)});
    t.shadows["thumb"] = shadow(1.5, 3, 0, Color::hex(0x000000, 0.4f), 0.0f, {{0, 0}, 0.5, 0.5, Color::hex(0x000000, 0.3f)});
    t.shadows["thumb:hovered"] = shadow(2.5, 6, 0, Color::hex(0x000000, 0.45f), 0.0f, {{0, 0}, 0.5, 0.5, Color::hex(0x000000, 0.3f)});
    t.shadows["thumb:pressed"] = shadow(0.5, 1.5, 0, Color::hex(0x000000, 0.45f), 0.0f, {{0, 0}, 0.5, 0.5, Color::hex(0x000000, 0.3f)});
    t.shadows["switch_thumb"] = shadow(1.5, 3, 0, Color::hex(0x000000, 0.4f), 0.0f, {{0, 0}, 0.5, 0.5, Color::hex(0x000000, 0.3f)});
    t.shadows["switch_thumb:hovered"] = shadow(2, 5, 0, Color::hex(0x000000, 0.45f), 0.0f, {{0, 0}, 0.5, 0.5, Color::hex(0x000000, 0.3f)});
    t.shadows["switch_thumb:pressed"] = shadow(0.5, 1.5, 0, Color::hex(0x000000, 0.45f), 0.0f, {{0, 0}, 0.5, 0.5, Color::hex(0x000000, 0.3f)});
    return t;
}

namespace {

constexpr std::pair<std::string_view, MotionPrimitive> primitive_names[]{
    {"match", MotionPrimitive::match_drawing}, {"glyphs", MotionPrimitive::match_glyphs},
    {"readable-text", MotionPrimitive::readable_text},
    {"fade", MotionPrimitive::fade}, {"lift", MotionPrimitive::lift}, {"panel-lift", MotionPrimitive::panel_lift},
    {"grow", MotionPrimitive::grow}, {"check-grow", MotionPrimitive::check_grow},
    {"stretch", MotionPrimitive::stretch}, {"stagger", MotionPrimitive::stagger}, {"distance", MotionPrimitive::distance},
    {"write", MotionPrimitive::write}, {"drop", MotionPrimitive::drop}, {"noise", MotionPrimitive::noise},
    {"reshape", MotionPrimitive::reshape}, {"press", MotionPrimitive::press}, {"arrivals", MotionPrimitive::arrivals},
    {"breathe", MotionPrimitive::breathe}, {"gather", MotionPrimitive::gather}
};

// A presence's name says what it became: "rise_in", "rise_in+settle_in".
void named(hanim::Presence& p, std::string_view part) {
    if (p.name == "fade_in" || p.name == "fade_out") p.name = std::string(part);
    else if (!p.name.contains(part)) p.name += "+" + std::string(part);
}
// What appears comes from `distance` lower and what vanishes goes there
// (rise_in, sink_out); about the middle, `scale` smaller (settle_in/out).
// The values are kept as the floats they always were.
void rise(MotionSpec& m, float distance) {
    m.appear.away.offset.y = m.vanish.away.offset.y = distance;
    named(m.appear, "rise_in"), named(m.vanish, "sink_out");
}
void settle(MotionSpec& m, float scale) {
    m.appear.away.scale = m.vanish.away.scale = hanim::Vec2{scale, scale};
    named(m.appear, "settle_in"), named(m.vanish, "settle_out");
}

void add_primitive(MotionSpec& m, MotionPrimitive part) {
    m.primitives |= static_cast<std::uint32_t>(part);
    switch (part) {
        case MotionPrimitive::match_drawing: m.kind = MotionSpec::Kind::morph; break;
        case MotionPrimitive::match_glyphs: m.glyphs = true; m.text = MotionSpec::TextTransition::glyphs; break;
        case MotionPrimitive::readable_text: m.glyphs = true; m.text = MotionSpec::TextTransition::automatic; break;
        case MotionPrimitive::fade: m.vanish.fade_to = 0.6; m.appear.fade_from = 0.3; break;
        case MotionPrimitive::lift: rise(m, 8); break;
        case MotionPrimitive::panel_lift: rise(m, 20); break;
        case MotionPrimitive::grow: settle(m, 0.96f); break;
        case MotionPrimitive::check_grow: settle(m, 0.72f); m.local_presence = true; break;
        case MotionPrimitive::stretch: m.stretch = 0.35f; break;
        case MotionPrimitive::stagger: m.order = MotionSpec::Order::document; m.stagger = 0.018; break;
        case MotionPrimitive::distance: m.order = MotionSpec::Order::distance; m.stagger = 0.012; break;
        case MotionPrimitive::write: m.appear.writes = m.vanish.writes = true; named(m.appear, "write_in"), named(m.vanish, "unwrite"); break;
        case MotionPrimitive::drop: m.appear.drop = 24; named(m.appear, "drop_in"); break;
        case MotionPrimitive::noise: m.translation_path = hanim::PointPath::jitter(3, 40, 7); break;
        case MotionPrimitive::reshape: m.reshape = true; break;
        case MotionPrimitive::press: m.press = 0.06f; break;
        // Staggered in the document's order over what arrives only, a part's pieces as one (a tree's rows opened).
        case MotionPrimitive::arrivals: m.order = MotionSpec::Order::document; m.stagger = 0.03; m.arrivals = true; break;
        case MotionPrimitive::breathe: m.breathe = true; break;
        case MotionPrimitive::gather: m.gather = true; break;
    }
}

} // namespace

std::optional<MotionPrimitive> motion_primitive(std::string_view name) {
    for (const auto& [key, part] : primitive_names) if (key == name) return part;
    return std::nullopt;
}

std::string_view motion_primitive_name(MotionPrimitive primitive) {
    for (const auto& [key, part] : primitive_names) if (part == primitive) return key;
    return {};
}

MotionSpec compose_motion(std::initializer_list<MotionPrimitive> parts, Transition timing) {
    MotionSpec m; m.curve = std::move(timing); m.glyphs = false;
    for (const auto part : parts) add_primitive(m, part);
    return m;
}

std::span<const ComponentMotionRecipe> default_component_motion_recipes() {
    static constexpr ComponentMotionRecipe recipes[]{
        {"button", "default.action", "default.press", "default.reveal", "default.reveal"},
        {"toggle", "default.toggle", "default.focus", "default.reveal", "default.reveal"},
        {"checkbox", "default.check", "default.focus", "default.reveal", "default.reveal"},
        {"radio", "default.check", "default.focus", "default.reveal", "default.reveal"},
        {"slider", "default.value", "default.focus", "default.reveal", "default.reveal"},
        {"range_slider", "default.value", "default.focus", "default.reveal", "default.reveal"},
        {"number_input", "default.count", "default.focus", "default.reveal", "default.reveal"},
        {"text_box", "none", "default.focus", "default.reveal", "default.reveal"},
        {"select", "default.selection", "default.focus", "default.reveal", "default.reveal"},
        {"tabs", "default.selection", "default.focus", "default.reveal", "default.reveal"},
        {"segmented", "default.selection", "default.focus", "default.reveal", "default.reveal"},
        {"breadcrumb", "default.structure", "default.focus", "default.reveal", "default.reveal"},
        {"pagination", "default.count", "default.focus", "default.reveal", "default.reveal"},
        {"progress", "default.value", "default.focus", "default.reveal", "default.reveal"},
        {"badge", "default.count", "default.focus", "default.check", "default.reveal"},
        {"avatar", "default.action", "default.focus", "default.check", "default.reveal"},
        {"card", "default.surface", "default.focus", "default.reveal", "default.reveal"},
        {"accordion", "default.structure", "default.focus", "default.reveal", "default.reveal"},
        {"skeleton", "default.surface", "default.focus", "default.reveal", "default.reveal"},
        {"tooltip", "default.notice", "default.focus", "default.notice", "default.notice"},
        {"popover", "default.panel", "default.focus", "default.panel", "default.panel"},
        {"toast", "default.notice", "default.focus", "default.notice", "default.notice"},
        {"dialog", "default.panel", "default.focus", "default.panel", "default.panel"},
        {"drawer", "default.panel", "default.focus", "default.panel", "default.panel"},
        {"chip", "default.check", "default.focus", "default.check", "default.reveal"},
        {"alert", "default.notice", "default.focus", "default.notice", "default.notice"},
        {"stepper", "default.steps", "default.focus", "default.reveal", "default.reveal"},
        {"date_picker", "default.selection", "default.focus", "default.panel", "default.panel"},
        {"time_picker", "default.count", "default.focus", "default.panel", "default.panel"},
        {"color_picker", "default.surface", "default.focus", "default.panel", "default.panel"},
        // Two panes and what divides them: what changes in a pane is the pane's, and the divider stands where it is put.
        {"split_view", "none", "default.focus", "default.reveal", "default.reveal"},
        {"tree_view", "default.rows", "default.focus", "default.reveal", "default.reveal"},
        {"data_grid", "default.structure", "default.focus", "default.reveal", "default.reveal"},
        {"combobox", "default.selection", "default.focus", "default.panel", "default.panel"},
        {"tag_input", "default.structure", "default.focus", "default.reveal", "default.reveal"},
        {"code_editor", "none", "default.focus", "default.reveal", "default.reveal"},
        {"actor_log", "default.structure", "default.focus", "default.reveal", "default.reveal"},
        // Who else is at work (D-160): what they do is drawn over time from what they did, by the theme's own table of acts
        // (Theme::acts, D-435) — a change between two drawings has nothing to add.
        {"agent_presence", "none", "none", "none", "none"},
        // A course of steps on any shape (G8): its playhead and the part played carried to the step.
        {"timeline", "default.value", "default.focus", "default.reveal", "default.reveal"},
        // A vector shape (G5): one shape becoming another (the site's mark becoming Mui) and its stroke drawn further,
        // matched and morphed as any drawing, at the structure's gentle pace.
        {"path", "default.structure", "default.focus", "default.reveal", "default.reveal"}
    };
    return recipes;
}

namespace {
std::vector<MotionRule> built_motion_rules() {
    const auto library = default_motion_library();
    auto preset = [&](std::string_view name) {
        if (name == "none") return MotionSpec{.kind = MotionSpec::Kind::none};
        const auto it = library.find(name);
        return it == library.end() ? MotionSpec{.kind = MotionSpec::Kind::none} : it->second;
    };
    std::vector<MotionRule> rules;
    // Roles are the fallback for application-defined controls; known
    // components below choose recipes for their shape and purpose.
    for (std::string_view role : {"button", "toggle_button", "checkbox", "radio", "switch", "slider", "spin_button", "progress", "meter", "combo_box",
                                  "option", "list_item", "menu_item", "menu_item_checkbox", "menu_item_radio", "tab", "tree_item", "link"})
        rules.push_back({std::format("role:{}", role), "update", preset("default.action")});
    rules.push_back({"role:tab_list", "update", preset("default.selection")});
    for (std::string_view role : {"dialog", "alert_dialog", "menu", "tooltip", "list_box"})
        rules.push_back({std::format("role:{}", role), "update", preset("default.panel")});
    for (const auto& recipe : default_component_motion_recipes())
        for (const auto& [slot, name] : {std::pair{"update", recipe.update}, std::pair{"state", recipe.state},
                                       std::pair{"enter", recipe.enter}, std::pair{"exit", recipe.exit}})
            if (!name.empty()) rules.push_back({std::string(recipe.component), slot, preset(name)});
    for (auto& rule : rules) rule.layer = MotionRule::Layer::framework;
    return rules;
}
}  // namespace

// Every Theme begins with them: built once a process (the library read, each rule named), then copied.
std::vector<MotionRule> default_motion_rules() {
    static const std::vector<MotionRule> rules = built_motion_rules();
    return rules;
}

namespace {
std::map<std::string, MotionSpec, std::less<>> built_motion_library() {
    std::map<std::string, MotionSpec, std::less<>> lib;
    MotionSpec morph;  // a spring, the runtime's standard one
    morph.name = "morph";
    lib.emplace("morph", morph);
    MotionSpec simple;
    simple.curve = Transition::tween(hanim::seconds(0.16));
    simple.name = "simple";
    lib.emplace("simple", simple);
    MotionSpec spring;
    spring.curve = Transition::token("motion.spring.gentle").value_or(Transition::spring_with());
    spring.name = "spring";
    lib.emplace("spring", spring);
    // A drop: pulled out along its way, the shapes it passes merging with it.
    MotionSpec liquid = spring;
    liquid.name = "liquid";
    liquid.stretch = 0.6f;
    liquid.travel = MotionSpec::Travel{.effect = "metaball", .params = {{"smoothness", 0}}, .param = "smoothness", .peak = 14, .color = "accent"};
    lib.emplace("liquid", liquid);
    // A brush: unhurried, the line wavering as it goes, the far pieces a little later.
    MotionSpec ink;
    ink.name = "ink";
    ink.curve = Transition::tween(hanim::seconds(0.42));
    ink.order = MotionSpec::Order::distance;
    ink.stagger = 0.015;
    ink.travel = MotionSpec::Travel{.effect = "wobble", .params = {{"amount", 0}, {"size", 14}, {"ink", 0.7f}}, .param = "amount", .peak = 3};
    lib.emplace("ink", ink);
    using P = MotionPrimitive;
    const auto quick = Transition::token("motion.spring.snappy").value_or(Transition::spring_with());
    const auto gentle = Transition::token("motion.spring.gentle").value_or(Transition::spring_with());
    auto add = [&](std::string name, MotionSpec spec) {
        spec.name = name;
        spec.placement = MotionSpec::PlacementPolicy::follow_layout;
        lib.emplace(std::move(name), std::move(spec));
    };
    add("default.action", compose_motion({P::match_drawing, P::readable_text, P::fade}, quick));
    add("default.focus", compose_motion({P::match_drawing, P::match_glyphs, P::fade}, Transition::tween(hanim::seconds(0.10))));
    add("default.toggle", compose_motion({P::match_drawing, P::match_glyphs, P::fade, P::stretch}, quick));
    add("default.check", compose_motion({P::match_drawing, P::match_glyphs, P::fade, P::check_grow}, quick));
    add("default.selection", compose_motion({P::match_drawing, P::match_glyphs, P::stretch}, quick));
    add("default.value", compose_motion({P::match_drawing, P::match_glyphs, P::fade}, quick));
    // A count's digits roll: the one replaced rises out, the new one rises in (component quality B6).
    add("default.count", [&] {
        MotionSpec count = compose_motion({P::match_drawing, P::match_glyphs, P::fade}, Transition::tween(hanim::seconds(0.22)));
        count.glyph_roll = 0.6f;
        return count;
    }());
    add("default.surface", compose_motion({P::match_drawing, P::match_glyphs, P::fade}, Transition::tween(hanim::seconds(0.18))));
    add("default.structure", compose_motion({P::match_drawing, P::match_glyphs, P::fade}, gentle));
    // Rows opened under a row arrive one after another, in the document's order, while those below move down at once
    // (a tree's children; component quality B6).
    add("default.rows", compose_motion({P::match_drawing, P::match_glyphs, P::fade, P::arrivals}, gentle));
    add("default.reveal", compose_motion({P::match_drawing, P::match_glyphs, P::fade, P::grow}, quick));
    add("default.panel", compose_motion({P::match_drawing, P::match_glyphs, P::fade, P::panel_lift, P::grow}, gentle));
    add("default.notice", compose_motion({P::match_drawing, P::match_glyphs, P::fade, P::lift, P::grow}, quick));
    // A step done writes its check in, stroke by stroke (component quality B6).
    add("default.steps", compose_motion({P::match_drawing, P::match_glyphs, P::fade, P::stretch, P::write}, quick));
    // The representations' recipes (convergence plan §6.8; universal motion §13.1).
    add("trace.focus", compose_motion({P::match_drawing, P::fade, P::write}, Transition::tween(hanim::seconds(0.32))));
    add("write.check", compose_motion({P::match_drawing, P::match_glyphs, P::write}, Transition::tween(hanim::seconds(0.26))));
    add("enter.drop", compose_motion({P::match_drawing, P::drop}, Transition::tween(hanim::seconds(0.7), hanim::ease::linear)));
    add("travel.noise", compose_motion({P::match_drawing, P::match_glyphs, P::fade, P::noise}, gentle));
    add("text.reshape", compose_motion({P::match_drawing, P::match_glyphs, P::fade, P::reshape}, gentle));
    // A button's states: hovered and focused fade quickly (default.focus's 0.10 s); pressed, it presses in about the
    // finger and rings back out over a course of its own, and springs a little on release (component quality B4).
    add("default.press", [&] {
        MotionSpec press = compose_motion({P::match_drawing, P::match_glyphs, P::fade, P::press}, Transition::tween(hanim::seconds(0.10)));
        press.press_length = 0.45;
        return press;
    }());
    add("press.squash", compose_motion({P::match_drawing, P::match_glyphs, P::fade, P::press}, Transition::tween(hanim::seconds(0.45), hanim::ease::linear)));
    // An ambient slot's: a breath in and out each 3.2 s while it is shown (the site's O while it waits).
    add("breathe", compose_motion({P::breathe}, Transition::tween(hanim::seconds(3.2), hanim::ease::linear)));
    // One drawing gathering into another (the gather design, 2026-11-21): the site's word becoming Mui — her pixels
    // out of its strokes, left to right, the strokes unwritten as they go; and back.
    add("gather", compose_motion({P::match_drawing, P::fade, P::gather}, Transition::tween(hanim::seconds(1.2), hanim::ease::standard)));
    return lib;
}
}  // namespace

std::map<std::string, MotionSpec, std::less<>> default_motion_library() {
    static const std::map<std::string, MotionSpec, std::less<>> library = built_motion_library();
    return library;
}

namespace {
// A presence from a theme or a style pack: its name, or a table of its name
// and options (and `also`, a second one at the same time).
std::optional<hanim::Presence> presence_of(const Value& v) {
    if (v.type() == Value::Type::text) {
        auto made = hanim::presence(v.as_string());
        return made ? std::optional(std::move(*made)) : std::nullopt;
    }
    if (!v.map()) return std::nullopt;
    const Value* name = v.get("presence");
    if (!name || name->type() != Value::Type::text) return std::nullopt;
    hanim::PresenceOptions options;
    const auto number = [&](std::string_view key, std::optional<double>& out) {
        if (const Value* x = v.get(key)) {
            if (!x->is_number() || !std::isfinite(x->as_double())) return false;
            out = x->as_double();
        }
        return true;
    };
    if (!number("distance", options.distance) || !number("scale", options.scale) || !number("radians", options.radians) ||
        !number("height", options.height) || !number("fade", options.fade))
        return std::nullopt;
    if (const Value* o = v.get("offset")) {
        if (!o->list() || o->list()->size() != 2 || !(*o->list())[0].is_number() || !(*o->list())[1].is_number()) return std::nullopt;
        options.offset = hanim::Vec2{(*o->list())[0].as_double(), (*o->list())[1].as_double()};
    }
    if (options.fade) options.fade = std::clamp(*options.fade, 0.0, 1.0);
    auto made = hanim::presence(name->as_string(), options);
    if (!made) return std::nullopt;
    if (const Value* also = v.get("also")) {
        const auto second = presence_of(*also);
        if (!second) return std::nullopt;
        auto both = hanim::together(*made, *second);
        if (!both) return std::nullopt;
        return std::move(*both);
    }
    return std::move(*made);
}
}  // namespace

std::optional<MotionSpec> parse_motion(const Value& v, const Theme& theme) {
    MotionSpec m;
    auto curve = [&](std::string_view token) -> bool {
        if (token.empty()) return true;
        if (auto it = theme.motion.find(token); it != theme.motion.end()) return m.curve = it->second, true;
        if (auto t = Transition::token(token)) return m.curve = *t, true;
        return false;
    };
    // "morph", or a library's motion, as the rest starts from.
    auto use = [&](std::string_view name) -> bool {
        if (name == "morph" && !theme.motion_library.contains("morph")) return true;
        const auto it = theme.motion_library.find(name);
        if (it == theme.motion_library.end()) return false;
        m = it->second;
        return true;
    };
    if (v.type() == Value::Type::text) {
        std::string_view s = v.as_string();
        const std::size_t space = s.find(' ');
        const std::string_view name = s.substr(0, space);
        if (name == "none") return MotionSpec{.kind = MotionSpec::Kind::none};
        if (!use(name)) return std::nullopt;
        if (space != std::string_view::npos && !curve(s.substr(space + 1))) return std::nullopt;
        return m;
    }
    if (!v.map()) return std::nullopt;
    if (const Value* u = v.get("use")) {
        if (u->as_string() == "none") return MotionSpec{.kind = MotionSpec::Kind::none};
        if (!use(u->as_string())) return std::nullopt;
    }
    if (const Value* parts = v.get("compose")) {
        if (!parts->list()) return std::nullopt;
        if (!v.get("use")) m.glyphs = false;
        for (const Value& name : *parts->list()) {
            const auto part = motion_primitive(name.as_string());
            if (!part) return std::nullopt;
            add_primitive(m, *part);
        }
    }
    // What appears and what vanishes: a presence by name (spec M-10), or
    // { presence = "rise_in", distance = 12, fade = 0.3, also = "settle_in" }.
    for (const auto& [key, destination] : {std::pair{"appear", &m.appear}, std::pair{"vanish", &m.vanish}})
        if (const Value* value = v.get(key)) {
            auto presence = presence_of(*value);
            if (!presence) return std::nullopt;
            *destination = std::move(*presence);
        }
    if (const Value* origin = v.get("origin")) {
        if (origin->as_string() == "piece") m.local_presence = true;
        else if (origin->as_string() == "container") m.local_presence = false;
        else return std::nullopt;
    }
    if (const Value* c = v.get("curve"); c && !curve(c->as_string())) return std::nullopt;
    if (const Value* o = v.get("order")) {
        const std::string_view order = o->as_string();
        if (order == "together") m.order = MotionSpec::Order::together;
        else if (order == "document") m.order = MotionSpec::Order::document;
        else if (order == "distance") m.order = MotionSpec::Order::distance;
        else if (order == "reverse") m.order = MotionSpec::Order::reverse;
        else return std::nullopt;
    }
    if (const Value* p = v.get("placement")) {
        if (p->as_string() == "automatic") m.placement = MotionSpec::PlacementPolicy::automatic;
        else if (p->as_string() == "animate") m.placement = MotionSpec::PlacementPolicy::animate;
        else if (p->as_string() == "follow_layout") m.placement = MotionSpec::PlacementPolicy::follow_layout;
        else return std::nullopt;
    }
    if (const Value* st = v.get("stagger")) m.stagger = std::max(0.0, st->as_double());
    if (const Value* arriving = v.get("arrivals")) m.arrivals = arriving->as_bool(false);
    if (const Value* t = v.get("text")) {
        if (t->as_string() == "glyphs") m.text = MotionSpec::TextTransition::glyphs;
        else if (t->as_string() == "replace") m.text = MotionSpec::TextTransition::replace;
        else if (t->as_string() == "auto") m.text = MotionSpec::TextTransition::automatic;
        else return std::nullopt;
        m.glyphs = true;
    }
    if (const Value* length = v.get("press_length")) {
        if (!length->is_number() || !std::isfinite(length->as_double())) return std::nullopt;
        m.press_length = std::clamp(length->as_double(), 0.0, 2.0);
    }
    if (const Value* roll = v.get("glyph_roll")) {
        if (!roll->is_number() || !std::isfinite(roll->as_double())) return std::nullopt;
        m.glyph_roll = static_cast<float>(std::clamp(roll->as_double(), 0.0, 2.0));
    }
    if (const Value* r = v.get("text_rise")) {
        if (!r->is_number() || !std::isfinite(r->as_double())) return std::nullopt;
        m.text_rise = static_cast<float>(std::clamp(r->as_double(), 0.0, 2.0));
    }
    if (const Value* r = v.get("text_contrast")) {
        if (!r->is_number() || !std::isfinite(r->as_double())) return std::nullopt;
        const double value = r->as_double();
        if (value > 4.5) {
            constexpr Log motion_log{"motion"};
            motion_log.warn("text_contrast: ink-only policy cannot guarantee higher contrast than 4.5; choose a background policy");
            return std::nullopt;
        }
        if (value != 0 && value < 1) return std::nullopt;
        m.minimum_text_contrast = value;
    }
    if (const Value* g = v.get("glyphs")) m.glyphs = g->as_bool(true);
    if (const Value* g = v.get("meaning")) m.meaning = g->as_bool(true);
    if (const Value* st = v.get("stretch")) m.stretch = static_cast<float>(std::clamp(st->as_double(), 0.0, 2.0));
    if (const Value* path = v.get("vertex_path")) {
        hanim::PointPath parsed;
        if (path->is_null() || path->as_string() == "linear") {
            m.vertex_path = parsed;
        } else {
            const auto* fields = path->map();
            if (!fields) return std::nullopt;
            if (const auto* bend = path->get("bend")) {
                if (fields->size() != 1 || !bend->is_number() || !std::isfinite(bend->as_double())) return std::nullopt;
                parsed = hanim::PointPath::bend(bend->as_double());
            } else {
                if (fields->size() != 2) return std::nullopt;
                auto point = [](const Value* value) -> std::optional<hanim::Vec2> {
                    if (!value || !value->list() || value->list()->size() != 2) return std::nullopt;
                    const auto& list = *value->list();
                    if (!list[0].is_number() || !list[1].is_number()) return std::nullopt;
                    return hanim::Vec2{list[0].as_double(), list[1].as_double()};
                };
                const auto a = point(path->get("control1")), b = point(path->get("control2"));
                if (!a || !b) return std::nullopt;
                parsed = {*a, *b};
            }
            if (!parsed.valid()) return std::nullopt;
            m.vertex_path = parsed;
        }
    }
    if (const Value* tr = v.get("travel")) {
        if (tr->is_null() || tr->as_string() == "none") {
            m.travel.reset();
        } else {
            const Value::Map* fields = tr->map();
            const Value* effect = tr->get("effect");
            if (!fields || !effect || effect->as_string().empty()) return std::nullopt;
            MotionSpec::Travel t{.effect = std::string(effect->as_string())};
            if (const Value* p = tr->get("param")) t.param = std::string(p->as_string());
            if (const Value* p = tr->get("peak")) t.peak = static_cast<float>(p->as_double());
            if (const Value* c = tr->get("color")) t.color = std::string(c->as_string());
            if (const Value* r = tr->get("rises")) t.rises = r->as_bool();
            for (const auto& [k, x] : *fields)
                if (k != "effect" && k != "param" && k != "peak" && k != "color" && k != "rises" && x.is_number()) t.params.emplace_back(k, static_cast<float>(x.as_double()));
            m.travel = std::move(t);
        }
    }
    // Its name, as a person chooses it: the library's it uses, unless it says its own.
    if (const Value* n = v.get("name")) m.name = std::string(n->as_string());
    return m;
}

std::optional<std::vector<MotionSpec>> parse_motions(const Value& v, const Theme& theme) {
    std::vector<MotionSpec> out;
    if (const Value::List* l = v.list()) {
        for (const Value& x : *l) {
            auto m = parse_motion(x, theme);
            if (!m) return std::nullopt;
            out.push_back(std::move(*m));
        }
        return out;
    }
    auto m = parse_motion(v, theme);
    if (!m) return std::nullopt;
    out.push_back(std::move(*m));
    return out;
}

void paint_shadow(mrender::DisplayList& list, const Rect& box, const CornerRadii& radii, const ShadowToken& shadow, float opacity,
                  Color object) {
    const float tint = object.a > 0 ? std::clamp(shadow.tint, 0.0f, 1.0f) : 0.0f;
    const auto shade = [&](Color color) {
        if (tint > 0) {
            const float keep = 1 - tint;
            color = {color.r * keep + object.r * tint, color.g * keep + object.g * tint, color.b * keep + object.b * tint, color.a};
        }
        return opacity == 1 ? color : color.with_alpha(color.a * opacity);
    };
    if (const auto& a = shadow.ambient) list.box_shadow(box, radii, a->offset, a->blur, a->spread, shade(a->color));
    list.box_shadow(box, radii, shadow.offset, shadow.blur, shadow.spread, shade(shadow.color));
}

bool operator==(const MarkFigure&, const MarkFigure&) noexcept = default;
bool operator==(const MarkStyle&, const MarkStyle&) noexcept = default;

std::map<std::string, MarkStyle, std::less<>> default_marks() {
    // The arrow's tip is at its hot spot; the hand's forefinger, with the knuckles cut into it for the edge to line.
    const MarkFigure arrow{.path = "M2 1 L2 16 L6 12.4 L8.6 18.4 L11.4 17.2 L8.8 11.3 L14 11.3 Z", .hot = {2, 1}};
    const MarkFigure hand{.path = "M5.2 3.3 C5.2 2.3 6 1.5 7 1.5 C8 1.5 8.8 2.3 8.8 3.3 L8.8 8.8 C9.3 8 10.2 7.8 10.9 8.2 C11.5 8.5 11.8 9 11.8 9.6 "
                                  "L11.8 12.2 L12.2 12.2 L12.2 9.4 C12.6 8.9 13.3 8.8 13.8 9.1 C14.3 9.5 14.5 10 14.5 10.6 L14.5 12.9 L14.9 12.9 L14.9 10.5 "
                                  "C15.3 10.1 15.9 10.1 16.4 10.5 C16.8 10.9 16.9 11.4 16.9 12 L16.9 13.6 C16.9 16.6 14.7 18.8 11.7 18.8 L10.4 18.8 "
                                  "C8.6 18.8 7.4 18 6.4 16.5 L3.6 12.2 C3 11.3 3.2 10.4 3.9 10 C4.4 9.7 4.9 9.9 5.2 10.4 Z",
                          .hot = {7, 1.5f}};
    return {{"pointer", {.stay = 3, .figure = arrow}},
            {"pointer.hand", {.stay = 3, .figure = hand}},
            {"selection", {.width = 1.5f, .radius = 4}},
            {"claim", {.width = 1.5f, .dash = {6, 4}, .radius = 4}},
            {"focus", {.width = 2, .radius = 6}},
            {"label", {.radius = 4}}};
}

bool operator==(const ActPiece&, const ActPiece&) noexcept = default;
bool operator==(const ActMotion&, const ActMotion&) noexcept = default;
bool operator==(const TravelStyle&, const TravelStyle&) noexcept = default;

std::string_view act_icon(std::string_view draw) noexcept {
    constexpr std::string_view prefix = "icon:";
    return draw.starts_with(prefix) ? draw.substr(prefix.size()) : std::string_view();
}

std::map<std::string, ActMotion, std::less<>> default_acts() {
    using Pieces = std::vector<ActPiece>;
    const auto motion = [](std::string hand, Pieces pieces) { return ActMotion{.hand = std::move(hand), .pieces = std::move(pieces)}; };
    std::map<std::string, ActMotion, std::less<>> out;
    // Where the way of moving does not tell the act by itself, an icon by the pointer does.
    const auto icon = [](std::string_view name, double stays) { return ActPiece{.draw = std::format("icon:{}", name), .play = "zoom_in", .amount = 0.5, .lasts = 0.18, .stays = stays}; };
    out["look"] = motion("", Pieces{icon("eye", 0.7), {.draw = "corners", .play = "zoom_in", .amount = 1.25, .lasts = 0.28, .stays = 0.2}});
    out["point"] = motion("press", Pieces{{.draw = "ring", .play = "zoom_out", .amount = 2.6, .lasts = 0.5}});
    out["select"] = motion("press", Pieces{{.draw = "frame", .play = "write_in", .lasts = 0.24}, {.draw = "handles", .play = "zoom_in", .amount = 1.3, .at = 0.16, .lasts = 0.18, .stays = 0.9}});
    out["hold"] = motion("", Pieces{icon("lock", 0.9), {.draw = "frame", .play = "write_in", .lasts = 0.45}});
    out["set"] = motion("press", Pieces{{.draw = "frame", .play = "flash", .amount = 1, .lasts = 0.36},
                                        {.draw = "words", .play = "rise_in", .amount = 8, .text = "{property} {before} → {after}", .lasts = 0.24, .stays = 0.9}});
    out["type"] = motion("", Pieces{icon("text", 0.8), {.draw = "underline", .play = "write_in", .lasts = 0.4, .stays = 0.3},
                                    {.draw = "words", .play = "rise_in", .amount = 8, .text = "{property}", .lasts = 0.24, .stays = 0.6}});
    out["insert"] = motion("drag", Pieces{{.draw = "frame"}, {.draw = "wash", .play = "fade_in", .lasts = 0.16, .stays = 0.24}});
    out["remove"] = motion("press", Pieces{{.draw = "frame", .play = "settle_out", .amount = 0.5, .lasts = 0.36}, {.draw = "wash", .play = "fade_out", .lasts = 0.36}});
    out["move"] = motion("carry", Pieces{{.draw = "ghost"}, {.draw = "frame", .play = "flash", .amount = 1, .lasts = 0.3}});
    out["run"] = motion("", Pieces{{.draw = "ring", .play = "spin"}});
    out["undo"] = ActMotion{.hand = "press", .reversed = true};
    // What needs a person, or may not be: said in colour and in the way it moves, then in words.
    out["ask"] = motion("bob", Pieces{{.draw = "frame", .play = "pulse", .amount = 1.08, .lasts = 0.7, .stays = 1, .color = "warning"},
                                      {.draw = "words", .play = "rise_in", .amount = 8, .text = "{intent|operation}?", .lasts = 0.24, .stays = 1.6, .color = "warning"}});
    out["refuse"] = motion("shake", Pieces{{.draw = "frame", .play = "shake", .amount = 5, .lasts = 0.36, .stays = 0.7, .color = "danger"},
                                           {.draw = "words", .play = "rise_in", .amount = 8, .text = "{text}", .lasts = 0.24, .stays = 1.6, .color = "danger"}});
    out["say"] = motion("", Pieces{icon("chat", 2.2), {.draw = "words", .play = "rise_in", .amount = 8, .text = "{text}", .lasts = 0.24, .stays = 2.2}});
    out["resolve"] = motion("press", Pieces{{.draw = "frame", .play = "flash", .amount = 1, .lasts = 0.5, .color = "success"}});
    out["approve"] = motion("press", Pieces{{.draw = "frame", .play = "flash", .amount = 1, .lasts = 0.5, .color = "success"},
                                             {.draw = "words", .play = "rise_in", .amount = 8, .text = "{intent|text}", .lasts = 0.24, .stays = 1.2, .color = "success"}});
    // The kernel's own requests that are not what their kind looks like: what is let go is gone to, its frame goes by itself.
    out["release"] = out["leave"] = motion("", {});
    out["begin"] = out["discard"] = ActMotion{.hidden = true, .hand = {}, .pieces = {}, .reversed = false, .sound = {}};
    // What a film hears of them (`mstudio work film --sound acts`, its bank beside it); at work nothing sounds. A look and
    // a participant leaving are silent.
    for (const auto& [kind, sound] : std::initializer_list<std::pair<const char*, const char*>>{
             {"point", "press"}, {"select", "press"}, {"run", "press"}, {"resolve", "press"}, {"approve", "press"}, {"hold", "draw"}, {"insert", "draw"}, {"remove", "let_go"},
             {"release", "let_go"}, {"move", "set_down"}, {"set", "tick"}, {"type", "tick"}, {"undo", "untick"}, {"refuse", "knock"}, {"ask", "ask"}, {"say", "word"}})
        out[kind].sound = sound;
    return out;
}

namespace {

// A table of acts read: each entry whole, every mistake at its pointer.
struct ActsReader {
    const Theme& theme;  // whose icons a piece may name
    std::vector<ActsProblem> problems;

    void wrong(std::string pointer, std::string message, std::string hint = {}) { problems.push_back({std::move(pointer), std::move(message), std::move(hint)}); }
    static std::string listed(std::span<const std::string_view> names) {
        std::string out;
        for (const std::string_view name : names) out += std::format("{}{}", out.empty() ? "" : ", ", name);
        return out;
    }
    template <std::size_t N>
    void only(const Value& value, const std::string& at, const std::array<std::string_view, N>& keys, std::string_view what) {
        for (const auto& [key, member] : *value.map())
            if (!std::ranges::contains(keys, key)) wrong(std::format("{}/{}", at, key), std::format("`{}` is not a key of {}", key, what), listed(keys));
    }
    void number(const Value& from, std::string_view key, const std::string& at, double low, double high, auto& into) {
        const Value* value = from.get(key);
        if (!value) return;
        if (!value->is_number() || !(value->as_double() >= low && value->as_double() <= high)) return wrong(std::format("{}/{}", at, key), std::format("`{}` is a number from {} to {}", key, low, high));
        into = static_cast<std::remove_reference_t<decltype(into)>>(value->as_double());
    }
    void words(const Value& from, std::string_view key, const std::string& at, std::string& into) {
        const Value* value = from.get(key);
        if (!value) return;
        if (value->type() != Value::Type::text) return wrong(std::format("{}/{}", at, key), std::format("`{}` is text", key));
        into = std::string(value->as_string());
    }

    ActPiece piece(const Value& value, const std::string& at) {
        ActPiece out;
        if (value.type() == Value::Type::text) {
            out.draw = std::string(value.as_string());
        } else if (!value.map()) {
            wrong(at, "a piece is { draw, play, … }, or what it draws alone");
            return out;
        } else {
            constexpr std::array<std::string_view, 9> keys{"draw", "play", "amount", "text", "at", "lasts", "stays", "color", "width"};
            only(value, at, keys, "a piece");
            words(value, "draw", at, out.draw), words(value, "play", at, out.play), words(value, "text", at, out.text), words(value, "color", at, out.color);
            number(value, "amount", at, -10000, 10000, out.amount), number(value, "at", at, 0, 10, out.at), number(value, "lasts", at, 0, 10, out.lasts);
            number(value, "stays", at, 0, 30, out.stays), number(value, "width", at, 0, 40, out.width);
        }
        constexpr std::array<std::string_view, 8> drawn{"frame", "handles", "corners", "wash", "underline", "ring", "words", "ghost"};
        if (const std::string_view icon = act_icon(out.draw); !icon.empty()) {
            if (!theme.icon(icon)) wrong(std::format("{}/draw", at), std::format("no icon is called `{}`", icon), listed(icon_names())), problems.back().unnamed_icon = true;
        } else if (!std::ranges::contains(drawn, out.draw))
            if (const auto path = mlibs::geom::parse_path_data(out.draw); !path || path->verbs.empty())
                wrong(std::format("{}/draw", at), std::format("`{}` is nothing a piece draws", out.draw), std::format("{}, an icon by the pointer (`icon:eye`), or SVG path data in the place's box, 0 to 1", listed(drawn)));
        if (!out.play.empty())
            if (const auto made = hanim::Recipe::named(out.play, out.amount, hanim::seconds(out.lasts)); !made) {
                const bool known = made.error() != hanim::PresenceError::unknown_presence;
                wrong(std::format("{}/{}", at, known ? "amount" : "play"), known ? std::format("`{}` takes no such amount or length", out.play) : std::format("no recipe is called `{}`", out.play),
                      std::format("{}, {}", listed(hanim::presence_names()), listed(hanim::cue_names())));
            }
        return out;
    }

    ActMotion motion(const Value& value, const std::string& at) {
        ActMotion out;
        if (value.type() == Value::Type::text) {
            if (value.as_string() == "none") out.hidden = true;
            else wrong(at, "an act's motion is { hand, pieces, … }, or \"none\"");
            return out;
        }
        if (!value.map()) {
            wrong(at, "an act's motion is { hand, pieces, … }, or \"none\"");
            return out;
        }
        constexpr std::array<std::string_view, 4> keys{"hand", "pieces", "reversed", "sound"};
        only(value, at, keys, "an act's motion");
        words(value, "hand", at, out.hand), words(value, "sound", at, out.sound);
        if (const Value* hand = value.get("hand"); hand && hand->as_string() == "none") out.hand.clear();
        if (!out.hand.empty() && out.hand != "press" && out.hand != "drag" && out.hand != "carry" && !std::ranges::contains(hanim::cue_names(), out.hand))
            wrong(std::format("{}/hand", at), std::format("a hand does no `{}`", out.hand), std::format("press, drag, carry, none, or a cue: {}", listed(hanim::cue_names())));
        if (const Value* reversed = value.get("reversed")) {
            if (reversed->type() == Value::Type::boolean) out.reversed = reversed->as_bool();
            else wrong(std::format("{}/reversed", at), "`reversed` is true or false");
        }
        if (const Value* pieces = value.get("pieces")) {
            if (!pieces->list() || pieces->list()->size() > 8) wrong(std::format("{}/pieces", at), "`pieces` is a list of at most 8");
            else
                for (std::size_t index = 0; index < pieces->list()->size(); ++index) out.pieces.push_back(piece((*pieces->list())[index], std::format("{}/pieces/{}", at, index)));
        }
        return out;
    }

    TravelStyle travel(const Value& value, TravelStyle out) {
        const std::string at = "/travel";
        if (value.type() == Value::Type::text && value.as_string() == "straight") return out.bend = 0, out;
        if (!value.map()) {
            wrong(at, "`travel` is { bend, least, most, trail, lasts, width }, or \"straight\"");
            return out;
        }
        constexpr std::array<std::string_view, 6> keys{"bend", "least", "most", "trail", "lasts", "width"};
        only(value, at, keys, "`travel`");
        number(value, "bend", at, -1, 1, out.bend), number(value, "least", at, 0, 5, out.least), number(value, "most", at, 0, 5, out.most);
        number(value, "lasts", at, 0, 3, out.lasts), number(value, "width", at, 0, 40, out.width), words(value, "trail", at, out.trail);
        constexpr std::array<std::string_view, 4> trails{"line", "shadow", "both", "none"};
        if (!std::ranges::contains(trails, out.trail)) wrong(at + "/trail", std::format("no trail is called `{}`", out.trail), listed(trails));
        if (out.most < out.least) wrong(at + "/most", "`most` is no less than `least`");
        return out;
    }
};

}  // namespace

std::expected<void, std::vector<ActsProblem>> put_acts(Theme& theme, const Value& table) {
    ActsReader reader{.theme = theme, .problems = {}};
    if (!table.map()) return std::unexpected(std::vector<ActsProblem>{{"", "a table of acts is an object: a kind of act or an operation, and its motion", ""}});
    std::vector<std::pair<std::string, ActMotion>> read;
    TravelStyle travel = theme.travel;
    for (const auto& [name, value] : *table.map()) {
        if (name == "travel") {
            travel = reader.travel(value, travel);
            continue;
        }
        // A kind, or an operation or a family of them; for anyone, a role or a participant. Or one act, by its number.
        const std::string_view of = std::string_view(name).substr(0, name.find_first_of(":@"));
        const bool alone = name.size() > 1 && name.starts_with('#') && std::ranges::all_of(name.substr(1), [](char digit) { return digit >= '0' && digit <= '9'; });
        if (!alone && !of.contains('.') && !meng::agent::parse_act_kind(of) && !meng::agent::session_request(of))
            reader.wrong("/" + name, std::format("`{}` is no kind of act", of), std::format("{}; or an operation (`align.run`, `align.*`)", ActsReader::listed(meng::agent::act_kind_names())));
        read.emplace_back(name, reader.motion(value, "/" + name));
    }
    if (!reader.problems.empty()) return std::unexpected(std::move(reader.problems));
    for (auto& [name, motion] : read) theme.acts.insert_or_assign(std::move(name), std::move(motion));
    theme.travel = std::move(travel);
    return {};
}

const ActMotion& Theme::act(std::string_view kind, std::string_view operation, std::string_view participant, std::string_view role, std::uint64_t number) const {
    if (number)
        if (const auto alone = acts.find(std::format("#{}", number)); alone != acts.end()) return alone->second;
    // One name for one participant, else their role, else anyone.
    const auto of = [&](std::string_view name) -> const ActMotion* {
        const auto at = [this](std::string_view key) -> const ActMotion* {
            const auto found = acts.find(key);
            return found == acts.end() ? nullptr : &found->second;
        };
        if (!participant.empty())
            if (const ActMotion* own = at(std::format("{}:{}", name, participant))) return own;
        if (!role.empty())
            if (const ActMotion* of_role = at(std::format("{}@{}", name, role))) return of_role;
        return at(name);
    };
    // (An operation's own motion is of it done: what waits, or was refused, is shown as that.)
    if (!operation.empty() && kind != "ask" && kind != "refuse") {
        if (const ActMotion* whole = of(operation)) return *whole;
        for (auto dot = operation.rfind('.'); dot != std::string_view::npos && dot > 0; dot = operation.rfind('.', dot - 1))
            if (const ActMotion* family = of(std::format("{}.*", operation.substr(0, dot)))) return *family;
    }
    if (const ActMotion* found = of(kind)) return *found;
    static const ActMotion plain;
    return plain;
}

const MarkStyle& Theme::mark(std::string_view part, std::string_view participant, std::string_view role) const {
    const auto at = [this](std::string_view key) -> const MarkStyle* {
        const auto found = marks.find(key);
        return found == marks.end() ? nullptr : &found->second;
    };
    if (!participant.empty())
        if (const MarkStyle* own = at(std::format("{}:{}", part, participant))) return *own;
    if (!role.empty())
        if (const MarkStyle* of_role = at(std::format("{}@{}", part, role))) return *of_role;
    if (const MarkStyle* whole = at(part)) return *whole;
    static const MarkStyle plain;
    return plain;
}

Value Theme::describe() const {
    Value colours(Value::Map{}), lengths(Value::Map{}), corners(Value::Map{});
    for (const auto& [token, colour] : colors)
        colours.set(token, mlibs::geom::hex_text(colour, mlibs::geom::HexAlpha::always));
    for (const auto& [token, length] : spacing) lengths.set(token, static_cast<double>(length));
    for (const auto& [token, corner] : radius) corners.set(token, static_cast<double>(corner));
    const auto names = [](const auto& table) {
        Value::List out;
        for (const auto& entry : table) out.emplace_back(entry.first);
        return Value(std::move(out));
    };
    Value out(Value::Map{});
    out.set("name", name).set("dark", dark).set("density", static_cast<double>(density)).set("colors", std::move(colours));
    out.set("spacing", std::move(lengths)).set("radius", std::move(corners)).set("text", names(text)).set("shadows", names(shadows));
    out.set("motion", names(motion)).set("motions", names(motion_library)).set("marks", names(marks)).set("acts", names(acts));
    Value::List drawn;
    for (const std::string_view icon_name : icon_names()) drawn.emplace_back(std::string(icon_name));
    for (const auto& [icon_name, own] : icons)
        if (!std::ranges::contains(icon_names(), icon_name)) drawn.emplace_back(icon_name);
    out.set("icons", Value(std::move(drawn)));
    return out;
}

}  // namespace omui
