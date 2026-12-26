// The library of themes and overlays, and their composition.
module omui.theme;

import std;
import mcpplibs.os;
import mlibs.geom;
import mlibs.xdef;
import mlibs.error;
import mlibs.names;
import omui.core;
import omui.view;

namespace omui::theme {

namespace {

std::string names_of(const std::vector<Layer>& layers, bool overlay) {
    std::vector<std::string_view> names;
    for (const Layer& l : layers)
        if (l.overlay == overlay) names.push_back(l.name);
    std::ranges::sort(names);
    std::string out;
    for (std::string_view n : names) out += std::format("{}{}", out.empty() ? "" : ", ", n);
    return out.empty() ? std::string("none") : out;
}

// " (did you mean `x`?)" for the token nearest a name the theme does not have, when one is near.
template <class Map>
std::string closest(std::string_view name, const Map& tokens) {
    std::vector<std::string_view> options;
    for (const auto& [token, value] : tokens) options.emplace_back(token);
    const std::string said = mlibs::names::nearest(name, options);
    return said.starts_with("did you mean") ? std::format(" ({})", said) : std::string();
}

// Radii a theme need not have: where it has none, the component falls back
// to another (a button's corners are the theme's `medium` unless a pack gives
// buttons their own: Material's pill).
inline constexpr std::array<std::string_view, 1> optional_radii{"button"};
// And colours: a ghost button's text is the accent's unless a theme keeps the accent for what is chosen.
inline constexpr std::array<std::string_view, 1> optional_colors{"ghost"};
// And lengths: the room between a split view's panes.
inline constexpr std::array<std::string_view, 1> optional_spacings{"split"};

// Applies a layer's tokens. A layer over another (a theme that extends, an
// overlay) changes only tokens the theme already has, or the optional ones: a
// name it does not is a typo, not a new token.
std::expected<void, ThemeFailure> layer_onto(const Layer& l, Theme& t, bool over) {
    auto set = [&](auto& into, std::string_view kind, const auto& from, auto&& assign) -> std::expected<void, ThemeFailure> {
        for (const auto& [k, v] : from) {
            auto it = into.find(k);
            const bool optional = (kind == "radius" && std::ranges::contains(optional_radii, std::string_view(k))) ||
                                  (kind == "colour" && std::ranges::contains(optional_colors, std::string_view(k))) ||
                                  (kind == "spacing" && std::ranges::contains(optional_spacings, std::string_view(k)));
            if (over && it == into.end() && !optional)
                return std::unexpected(ThemeFailure{ThemeError::unknown_token,
                                                    std::format("`{}` sets the {} `{}`, which the theme under it does not have{}", l.name, kind, k, closest(k, into)), l.file});
            assign(into[k], v);
        }
        return {};
    };
    auto same = [](auto& to, const auto& from) { to = from; };
    if (l.dark) t.dark = *l.dark;
    if (l.density) t.density = *l.density;
    if (l.corner_smoothing) t.corner_smoothing = *l.corner_smoothing;
    if (auto r = set(t.colors, "colour", l.colors, same); !r) return r;
    if (auto r = set(t.spacing, "spacing", l.spacing, same); !r) return r;
    if (auto r = set(t.radius, "radius", l.radius, same); !r) return r;
    if (auto r = set(t.shadows, "shadow", l.shadows, same); !r) return r;
    if (auto r = set(t.motion, "motion token", l.motion, same); !r) return r;
    // A mark's part, or an override for one participant or a role, which starts from its part.
    for (const auto& [key, patch] : l.marks) {
        auto it = t.marks.find(key);
        if (it == t.marks.end()) {
            const std::string part = key.substr(0, key.find_first_of(":@"));
            const auto base = t.marks.find(part);
            if (base == t.marks.end())
                return std::unexpected(ThemeFailure{ThemeError::unknown_token,
                                                    std::format("`{}` sets the mark `{}`, whose part `{}` the theme does not have{}", l.name, key, part, closest(part, t.marks)), l.file});
            it = t.marks.emplace(key, base->second).first;
        }
        MarkStyle& style = it->second;
        if (patch.color) style.color = *patch.color;
        if (patch.width) style.width = *patch.width;
        if (patch.radius) style.radius = *patch.radius;
        if (patch.stay) style.stay = *patch.stay;
        if (patch.dash) style.dash = *patch.dash;
        if (patch.hidden) style.hidden = *patch.hidden;
        if (patch.path) style.figure.path = *patch.path, style.figure.picture.clear();
        if (patch.picture) style.figure.picture = *patch.picture, style.figure.path.clear();
        if (patch.box) style.figure.box = *patch.box;
        if (patch.hot) style.figure.hot = *patch.hot;
        if (patch.edge) style.figure.edge = *patch.edge;
        if (patch.edge_color) style.figure.edge_color = *patch.edge_color;
    }
    for (const auto& [key, icon] : l.icons) t.icons.insert_or_assign(key, icon);
    if (!l.acts.is_null())
        if (const auto put = put_acts(t, l.acts); !put) {
            const ActsProblem& first = put.error().front();
            return std::unexpected(ThemeFailure{ThemeError::unknown_token, std::format("`{}` shows acts as nothing can: {}: {}", l.name, first.pointer, first.message), l.file});
        }
    return set(t.text, "text style", l.text, [](TextToken& to, const TextPatch& p) {
        if (p.size) to.size = *p.size;
        if (p.weight) to.weight = *p.weight;
        if (p.line_height) to.line_height = *p.line_height;
        if (p.letter_spacing) to.letter_spacing = *p.letter_spacing;
        if (p.families) to.families = *p.families;
        if (p.tabular) to.tabular = *p.tabular;
    });
}

}  // namespace

std::expected<void, Diagnostics> Library::add(std::string_view source, std::string_view file) {
    auto read_ = read(source, file);
    if (!read_) return std::unexpected(std::move(read_.error()));
    std::scoped_lock lock(mutex_);
    Diagnostics clash;
    for (const Layer& l : *read_)
        for (const Layer& other : layers_)
            if (other.name == l.name && other.file != l.file)
                clash.push_back({std::string(file), 0, 0, std::format("`{}` is already declared by {}", l.name, other.file), "a theme's name is the program's"});
    if (!clash.empty()) return std::unexpected(std::move(clash));
    std::erase_if(layers_, [&](const Layer& l) { return l.file == file; });  // the file again: a saved edit
    for (Layer& l : *read_) layers_.push_back(std::move(l));
    return {};
}

std::expected<void, Diagnostics> Library::add_file(const std::filesystem::path& file) {
    const std::string name = mcpplibs::os::fs::generic_utf8(file);
    const auto text = mcpplibs::os::fs::read(file);
    if (!text)
        return std::unexpected(Diagnostics{{name, 0, 0, "cannot read the file", ""}});
    return add(*text, name);
}

std::vector<std::string> Library::themes() const {
    std::scoped_lock lock(mutex_);
    std::vector<std::string> out;
    for (const Layer& l : layers_)
        if (!l.overlay && !l.scheme) out.push_back(l.name);
    std::ranges::sort(out);
    return out;
}

std::vector<std::string> Library::schemes() const {
    std::scoped_lock lock(mutex_);
    std::vector<std::string> out;
    for (const Layer& l : layers_)
        if (l.scheme) out.push_back(l.name);
    std::ranges::sort(out);
    return out;
}

bool Library::follows(std::span<const std::string> names) const {
    std::scoped_lock lock(mutex_);
    return !names.empty() && std::ranges::any_of(layers_, [&](const Layer& l) { return l.scheme && l.name == names[0]; });
}

std::vector<std::string> Library::overlays() const {
    std::scoped_lock lock(mutex_);
    std::vector<std::string> out;
    for (const Layer& l : layers_)
        if (l.overlay) out.push_back(l.name);
    std::ranges::sort(out);
    return out;
}

std::optional<Layer> Library::find(std::string_view name) const {
    std::scoped_lock lock(mutex_);
    for (const Layer& l : layers_)
        if (l.name == name) return l;
    return std::nullopt;
}

std::expected<Theme, ThemeFailure> Library::compose(std::span<const std::string> names, bool dark) const {
    std::scoped_lock lock(mutex_);
    auto lookup = [&](std::string_view n) -> const Layer* {
        for (const Layer& l : layers_)
            if (l.name == n) return &l;
        return nullptr;
    };
    if (names.empty()) return std::unexpected(ThemeFailure{ThemeError::no_layers});
    const Layer* first = lookup(names[0]);
    if (first && first->scheme) {
        // A scheme: the theme it names for the person's preference stands in its place.
        const std::string& named = dark ? first->scheme->dark : first->scheme->light;
        const Layer* theme = lookup(named);
        if (!theme || theme->overlay || theme->scheme)
            return std::unexpected(ThemeFailure{ThemeError::scheme_theme, std::format("the scheme `{}` names `{}` for {}, which is {} (themes: {})", names[0], named, dark ? "dark" : "light",
                                                                                      !theme ? "no theme" : theme->overlay ? "an overlay" : "a scheme", names_of(layers_, false)),
                                                first->file});
        first = theme;
    }
    if (!first) return std::unexpected(ThemeFailure{ThemeError::unknown_theme, std::format("no theme is named `{}` (themes: {})", names[0], names_of(layers_, false)), names[0]});
    if (first->overlay) return std::unexpected(ThemeFailure{ThemeError::overlay_first, std::format("`{}` is an overlay: name a theme first, then it (themes: {})", names[0], names_of(layers_, false)), names[0]});
    std::vector<const Layer*> chain;
    for (const Layer* l = first;;) {
        if (std::ranges::find(chain, l) != chain.end()) return std::unexpected(ThemeFailure{ThemeError::cycle, std::format("`{}` extends itself through {}", names[0], l->name), names[0]});
        chain.push_back(l);
        if (l->extends.empty()) break;
        const Layer* base = lookup(l->extends);
        if (!base) return std::unexpected(ThemeFailure{ThemeError::unknown_base, std::format("`{}` extends `{}`, which no theme file declares", l->name, l->extends), l->file});
        if (base->scheme) return std::unexpected(ThemeFailure{ThemeError::scheme_theme, std::format("`{}` extends the scheme `{}`; a theme extends a theme", l->name, l->extends), l->file});
        if (base->overlay) return std::unexpected(ThemeFailure{ThemeError::extends_overlay, std::format("`{}` extends the overlay `{}`; a theme extends a theme", l->name, l->extends), l->file});
        l = base;
    }
    std::ranges::reverse(chain);
    Theme t;
    t.colors.clear();
    t.text.clear();
    t.spacing.clear();
    t.radius.clear();
    t.shadows.clear();
    t.motion.clear();
    for (const auto& token : spec::motion_tokens)  // the registry's, until a layer says otherwise
        if (auto tr = Transition::token(token.name)) t.motion[std::string(token.name)] = *tr;
    for (std::size_t i = 0; i < chain.size(); ++i)
        if (auto r = layer_onto(*chain[i], t, i > 0); !r) return std::unexpected(r.error());
    for (std::size_t i = 1; i < names.size(); ++i) {
        const Layer* o = lookup(names[i]);
        if (!o) return std::unexpected(ThemeFailure{ThemeError::unknown_overlay, std::format("no overlay is named `{}` (overlays: {})", names[i], names_of(layers_, true)), names[i]});
        if (!o->overlay) return std::unexpected(ThemeFailure{ThemeError::not_an_overlay, std::format("`{}` is a theme, not an overlay: compose one theme, then overlays", names[i]), names[i]});
        if (auto r = layer_onto(*o, t, true); !r) return std::unexpected(r.error());
    }
    t.name.clear();
    for (const std::string& n : names) t.name += (t.name.empty() ? "" : "+") + n;
    return t;
}

std::expected<void, Diagnostics> Library::add_styles(std::string_view source, std::string_view file) {
    auto read_ = read_styles(source, file);
    if (!read_) return std::unexpected(std::move(read_.error()));
    std::scoped_lock lock(mutex_);
    Diagnostics clash;
    for (const Style& st : *read_)
        for (const Style& other : styles_)
            if (other.name == st.name && other.file != st.file)
                clash.push_back({std::string(file), 0, 0, std::format("the style `{}` is already declared by {}", st.name, other.file), ""});
    if (!clash.empty()) return std::unexpected(std::move(clash));
    std::erase_if(styles_, [&](const Style& st) { return st.file == file; });
    for (Style& st : *read_) styles_.push_back(std::move(st));
    return {};
}

std::vector<std::string> Library::styles() const {
    std::scoped_lock lock(mutex_);
    std::vector<std::string> out;
    for (const Style& st : styles_) out.push_back(st.name);
    std::ranges::sort(out);
    return out;
}

std::optional<Style> Library::find_style(std::string_view name) const {
    std::scoped_lock lock(mutex_);
    for (const Style& st : styles_)
        if (st.name == name) return st;
    return std::nullopt;
}

std::expected<Theme, ThemeFailure> Library::compose_style(std::string_view name) const {
    const auto st = find_style(name);
    if (!st) {
        std::string all;
        for (const std::string& n : styles()) all += std::format("{}{}", all.empty() ? "" : ", ", n);
        return std::unexpected(ThemeFailure{ThemeError::unknown_style, std::format("no style is named `{}` (styles: {})", name, all.empty() ? std::string("none") : all), std::string(name)});
    }
    auto t = compose(st->layers);
    if (!t) return std::unexpected(ThemeFailure{ThemeError::style_base, std::format("the style `{}` starts from what cannot be composed", name), st->file}.because(t.error()));
    if (auto r = layer_onto(st->tokens, *t, true); !r) return std::unexpected(r.error());
    t->name = std::format("{}@{}", t->name, name);
    // Its motions over the framework's rules: the slots of every node they move first, then a type's or a role's.
    for (const bool targeted : {false, true})
        for (const StyleMotion& m : st->motions) {
            if (m.target.empty() == targeted) continue;
            auto specs = parse_motions(m.motion, *t);
            if (!specs || specs->empty())
                return std::unexpected(ThemeFailure{ThemeError::bad_motion, std::format("the style `{}`: `{}` is not a motion for {}{} (none, morph, {}or {{use, curve, …}})", name,
                                                   m.motion.json(), m.target.empty() ? "" : m.target + "'s ", m.slot, [&] {
                                                       std::string names;
                                                       for (const auto& [n, _] : t->motion_library) names += n + ", ";
                                                       return names;
                                                   }()), st->file});
            t->motion_rules.push_back({.target = m.target.empty() ? "*" : m.target, .slot = m.slot,
                                       .spec = specs->front(), .instead = {specs->begin() + 1, specs->end()},
                                       .layer = targeted ? MotionRule::Layer::style_targeted : MotionRule::Layer::style});
        }
    return t;
}

namespace {

// A float as the number it was written as (0.1f is 0.1, not 0.10000000149011612).
Value number(float v) {
    double out = 0;
    const std::string text = std::format("{}", v);
    std::from_chars(text.data(), text.data() + text.size(), out);
    return Value(out);
}

Value colour(Color c) {
    std::string out = mlibs::geom::hex_text(c, mlibs::geom::HexAlpha::never);
    if (c.a < 1) out += std::format(" / {}", c.a);
    return Value(out);
}

Value shadow_layer(Point offset, float blur, float spread, Color color) {
    return Value(Value::Map{}).set("x", number(offset.x)).set("y", number(offset.y)).set("blur", number(blur)).set("spread", number(spread)).set("color", colour(color));
}

}  // namespace

std::string write_style(const Style& st) {
    Value style(Value::Map{});
    if (!st.doc.empty()) style.set("doc", Value(st.doc));
    std::string layers;
    for (const std::string& l : st.layers) layers += (layers.empty() ? "" : "+") + l;
    style.set("theme", Value(layers));
    style.set("crossfade", Value(st.crossfade));
    const Layer& t = st.tokens;
    if (t.corner_smoothing) style.set("corner_smoothing", number(*t.corner_smoothing));
    auto section = [&](std::string_view name, const auto& map, auto&& write) {
        if (map.empty()) return;
        Value out(Value::Map{});
        for (const auto& [key, v] : map) out.set(key, write(v));
        style.set(name, std::move(out));
    };
    section("colors", t.colors, [](Color c) { return colour(c); });
    section("text", t.text, [](const TextPatch& p) {
        Value out(Value::Map{});
        if (p.size) out.set("size", number(*p.size));
        if (p.weight) out.set("weight", number(*p.weight));
        if (p.line_height) out.set("line_height", number(*p.line_height));
        if (p.letter_spacing) out.set("letter_spacing", number(*p.letter_spacing));
        if (p.tabular) out.set("tabular", Value(*p.tabular));
        if (p.families) {
            Value::List families;
            for (const std::string& family : *p.families) families.emplace_back(family);
            out.set("families", Value(std::move(families)));
        }
        return out;
    });
    section("marks", t.marks, [](const MarkPatch& p) {
        Value out(Value::Map{});
        if (p.color) out.set("color", Value(*p.color));
        if (p.width) out.set("width", number(*p.width));
        if (p.radius) out.set("radius", number(*p.radius));
        if (p.stay) out.set("stay", number(*p.stay));
        if (p.dash) {
            Value::List dashes;
            for (const float dash : *p.dash) dashes.push_back(number(dash));
            out.set("dash", Value(std::move(dashes)));
        }
        if (p.hidden) out.set("hidden", Value(*p.hidden));
        Value figure(Value::Map{});
        if (p.path) figure.set("path", Value(*p.path));
        if (p.picture) figure.set("picture", Value(*p.picture));
        if (p.box) figure.set("box", Value(Value::List{number(p.box->width), number(p.box->height)}));
        if (p.hot) figure.set("hot", Value(Value::List{number(p.hot->x), number(p.hot->y)}));
        if (p.edge) figure.set("edge", number(*p.edge));
        if (p.edge_color) figure.set("edge_color", Value(*p.edge_color));
        if (!figure.map()->empty()) out.set("figure", std::move(figure));
        return out;
    });
    if (!t.acts.is_null()) style.set("acts", t.acts);
    section("icons", t.icons, [](const IconStyle& icon) {
        if (!icon.filled && icon.width == IconStyle{}.width) return Value(icon.path);
        Value out(Value::Map{});
        out.set("path", Value(icon.path));
        if (icon.filled) out.set("filled", Value(true));
        else out.set("width", number(icon.width));
        return out;
    });
    section("spacing", t.spacing, [](float v) { return number(v); });
    section("radius", t.radius, [](float v) { return number(v); });
    section("shadows", t.shadows, [](const ShadowToken& sh) {
        Value out = shadow_layer(sh.offset, sh.blur, sh.spread, sh.color);
        if (sh.tint != 0) out.set("tint", number(sh.tint));
        if (const auto& a = sh.ambient) out.set("ambient", shadow_layer(a->offset, a->blur, a->spread, a->color));
        return out;
    });
    section("motion", t.motion, [](const Transition& m) {
        Value out(Value::Map{});
        if (m.kind == Transition::Kind::spring)
            out.set("stiffness", number(m.spring.stiffness)).set("damping", number(m.spring.damping)).set("mass", number(m.spring.mass));
        else
            out.set("duration", Value(m.duration.count() * 1000)).set("easing", Value(hanim::to_string(m.ease)));
        if (m.delay.count() > 0) out.set("delay", Value(m.delay.count() * 1000));
        return out;
    });
    if (!st.effects.empty()) {
        Value effects(Value::Map{});
        for (const EffectRule& r : st.effects) {
            Value rule = Value(Value::Map{}).set("effect", r.effect.get("name") ? *r.effect.get("name") : Value(""));
            if (const Value::Map* m = r.effect.map())
                for (const auto& [k, v] : *m)
                    if (k != "name") rule.set(k, v);
            effects.set(r.selector, std::move(rule));
        }
        style.set("effects", std::move(effects));
    }
    if (!st.motions.empty()) {
        Value motions(Value::Map{});
        for (const StyleMotion& m : st.motions)
            if (m.target.empty()) motions.set(m.slot, m.motion);
        for (const StyleMotion& m : st.motions) {
            if (m.target.empty()) continue;
            Value slots = motions.get(m.target) ? *motions.get(m.target) : Value(Value::Map{});
            motions.set(m.target, std::move(slots.set(m.slot, m.motion)));
        }
        style.set("motions", std::move(motions));
    }
    // Its format first (D-209): what a reader checks before it reads.
    return indented_json(Value(Value::Map{}).set(std::string(mlibs::xdef::format_key), Value(std::string("style@1"))).set("style", Value(Value::Map{}).set(st.name, std::move(style))));
}

std::expected<Theme, ThemeFailure> overlaid(Theme base, const Layer& overlay) {
    if (auto applied = layer_onto(overlay, base, true); !applied) return std::unexpected(applied.error());
    return base;
}

Library& library() {
    static Library l;
    return l;
}

std::expected<void, ThemeFailure> apply(Runtime& rt, std::span<const std::string> layers) { return apply(rt, layers, {}); }

std::expected<void, ThemeFailure> apply(Runtime& rt, std::span<const std::string> layers, std::string_view scope) {
    if (library().follows(layers)) {
        // A scheme: both of its themes compose, or neither is taken; then the theme is the one for the person's
        // preference, composed again when that changes (a theme file saved in between is read then).
        for (const bool dark : {false, true})
            if (auto t = library().compose(layers, dark); !t) return std::unexpected(t.error());
        auto chosen = [names = std::vector<std::string>(layers.begin(), layers.end())](bool dark) {
            auto t = library().compose(names, dark);
            return t ? std::move(*t) : dark ? Theme::dark_theme() : Theme::light();
        };
        if (scope.empty()) rt.set_theme_by_preference(std::move(chosen));
        else rt.set_scope_by_preference(scope, std::move(chosen));
        return {};
    }
    auto t = library().compose(layers);
    if (!t) return std::unexpected(t.error());
    if (scope.empty()) rt.set_theme(std::move(*t));
    else rt.set_scope(scope, std::move(*t));
    return {};
}

std::expected<void, ThemeFailure> apply_style(Runtime& rt, std::string_view name, bool crossfade) {
    auto t = library().compose_style(name);
    if (!t) return std::unexpected(t.error());
    const auto st = library().find_style(name);
    if (crossfade && st->crossfade > 0) rt.crossfade(seconds(st->crossfade));
    rt.set_theme(std::move(*t));
    rt.set_effect_rules(st->effects);
    return {};
}

std::expected<void, ThemeFailure> apply_style(Runtime& rt, std::string_view name, std::string_view scope, bool crossfade) {
    auto t = library().compose_style(name);
    if (!t) return std::unexpected(t.error());
    const auto st = library().find_style(name);
    if (crossfade && st->crossfade > 0) rt.crossfade(seconds(st->crossfade), scope);
    rt.set_scope(scope, std::move(*t), st->effects);
    return {};
}

}  // namespace omui::theme
