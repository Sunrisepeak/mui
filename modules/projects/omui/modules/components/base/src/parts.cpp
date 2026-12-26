module omui.ui.base;

import std;
import omui.core;
import omui.view;
import mlibs.log;
import mrender.text;

namespace omui::parts {

std::string segment(const Services& services, NodeId node) {
    const std::string p = services.path(node);
    const auto slash = p.rfind('/');
    return slash == std::string::npos ? p : p.substr(slash + 1);
}

bool Icon::set(const Theme& theme, std::string_view text) {
    const auto named = theme.icon(text);
    const std::string_view data = named ? named->path : text;
    width_ = named && !named->filled ? named->width : 0;
    if (of_ != data) of_ = data, path_ = data.empty() ? std::nullopt : shape_of(data);
    return drawn();
}

void Icon::paint(PaintContext& ctx, const Rect& square, Color color) const {
    if (!path_ || square.empty()) return;
    ctx.list.push_transform(fitted({0, 0, 24, 24}, square));
    if (width_ > 0)
        ctx.list.stroke_path(*path_, {.width = width_, .cap = mrender::LineCap::round, .join = mrender::LineJoin::round}, mrender::Paint::solid(color));
    else
        ctx.list.fill_path(*path_, mrender::FillRule::nonzero, mrender::Paint::solid(color));
    ctx.list.pop_transform();
}

void chevron(PaintContext& ctx, Point c, float size, Color color) {
    mrender::Path p;
    p.move_to({c.x - size / 2, c.y - size / 4}).line_to({c.x, c.y + size / 4}).line_to({c.x + size / 2, c.y - size / 4});
    mrender::StrokeStyle st;
    st.width = 1.5f;
    st.cap = mrender::LineCap::round;
    st.join = mrender::LineJoin::round;
    ctx.list.stroke_path(p, st, mrender::Paint::solid(color));
}

void focus_ring(PaintContext& ctx, const Rect& r, const CornerRadii& radii) {
    constexpr float gap = 2, width = 2;
    const float out = gap + width / 2;
    CornerRadii ring = radii;
    for (float* x : {&ring.top_left, &ring.top_right, &ring.bottom_right, &ring.bottom_left}) *x += out;
    ctx.list.stroke_round_rect({r.x - out, r.y - out, r.width + 2 * out, r.height + 2 * out}, ring, width,
                               mrender::Paint::solid(ctx.theme.color("focus", Color::hex(0x6366f1, 0.55f))));
}

std::optional<Rect> view_box(std::string_view text) noexcept {
    std::array<float, 4> numbers{};
    std::size_t found = 0;
    while (found < numbers.size() && !text.empty()) {
        const auto start = text.find_first_not_of(" ,\t");
        if (start == std::string_view::npos) break;
        text.remove_prefix(start);
        const auto [end, failure] = std::from_chars(text.data(), text.data() + text.size(), numbers[found]);
        if (failure != std::errc{}) break;
        text.remove_prefix(static_cast<std::size_t>(end - text.data()));
        ++found;
    }
    if (found != 4 || !(numbers[2] > 0) || !(numbers[3] > 0)) return std::nullopt;
    return Rect{numbers[0], numbers[1], numbers[2], numbers[3]};
}

mlibs::geom::Affine fitted(const Rect& view_box, const Rect& into) noexcept {
    const float scale = std::min(into.width / view_box.width, into.height / view_box.height);
    const float left = into.x + (into.width - view_box.width * scale) / 2 - view_box.x * scale;
    const float top = into.y + (into.height - view_box.height * scale) / 2 - view_box.y * scale;
    return mlibs::geom::Affine::translate(left, top) * mlibs::geom::Affine::scale(scale, scale);
}

std::optional<mrender::Path> shape_of(std::string_view data) {
    const auto parsed = mlibs::geom::parse_path_data(data);
    if (!parsed || parsed->verbs.empty()) return std::nullopt;
    mrender::Path made;
    std::size_t at = 0;
    for (const mlibs::geom::PathVerb verb : parsed->verbs) {
        switch (verb) {
            case mlibs::geom::PathVerb::move: made.move_to(parsed->points[at++]); break;
            case mlibs::geom::PathVerb::line: made.line_to(parsed->points[at++]); break;
            case mlibs::geom::PathVerb::quad:
                made.quad_to(parsed->points[at], parsed->points[at + 1]);
                at += 2;
                break;
            case mlibs::geom::PathVerb::cubic:
                made.cubic_to(parsed->points[at], parsed->points[at + 1], parsed->points[at + 2]);
                at += 3;
                break;
            case mlibs::geom::PathVerb::close: made.close(); break;
        }
    }
    return made;
}

void agent_corners(mrender::DisplayList& list, const Rect& box, Color ink, float arm, float width) {
    mrender::Path corners;
    const auto corner = [&](Point p, float dx, float dy) { corners.move_to({p.x + dx * arm, p.y}).line_to(p).line_to({p.x, p.y + dy * arm}); };
    corner({box.x, box.y}, 1, 1);
    corner({box.right(), box.y}, -1, 1);
    corner({box.x, box.bottom()}, 1, -1);
    corner({box.right(), box.bottom()}, -1, -1);
    list.stroke_path(corners, {.width = width, .cap = mrender::LineCap::round, .join = mrender::LineJoin::round}, mrender::Paint::solid(ink));
}

void cross(PaintContext& ctx, Point c, float size, Color color) {
    mrender::Path p;
    p.move_to({c.x - size / 2, c.y - size / 2}).line_to({c.x + size / 2, c.y + size / 2});
    p.move_to({c.x + size / 2, c.y - size / 2}).line_to({c.x - size / 2, c.y + size / 2});
    mrender::StrokeStyle st;
    st.width = 1.5f;
    st.cap = mrender::LineCap::round;
    ctx.list.stroke_path(p, st, mrender::Paint::solid(color));
}

void check_mark(PaintContext& ctx, Point c, float size, Color color, float width) {
    mrender::Path p;
    p.move_to({c.x - size / 2, c.y}).line_to({c.x - size / 8, c.y + size * 0.35f}).line_to({c.x + size / 2, c.y - size * 0.35f});
    mrender::StrokeStyle st;
    st.width = width;
    st.cap = mrender::LineCap::round;
    st.join = mrender::LineJoin::round;
    ctx.list.stroke_path(p, st, mrender::Paint::solid(color));
}

void shadow(PaintContext& ctx, std::string_view token, const Rect& box, const CornerRadii& r) {
    if (auto it = ctx.theme.shadows.find(token); it != ctx.theme.shadows.end())
        paint_shadow(ctx.list, box, r, it->second);
}

void depth(PaintContext& ctx, std::string_view token, const Rect& box, const CornerRadii& radii, bool hovered, bool pressed,
           std::optional<ShadowToken> fallback, Color object) {
    const auto& shadows = ctx.theme.shadows;
    const auto named = [&](std::string_view state) -> const ShadowToken* {
        const auto it = shadows.find(state.empty() ? std::string(token) : std::format("{}:{}", token, state));
        return it == shadows.end() ? nullptr : &it->second;
    };
    const ShadowToken* shown = pressed ? named("pressed") : nullptr;
    if (!shown && (hovered || pressed)) shown = named("hovered");
    if (!shown) shown = named("");
    if (!shown && fallback) shown = &*fallback;
    const auto seen = [](const ShadowToken& s) { return s.color.a > 0 || (s.ambient && s.ambient->color.a > 0); };
    if (shown && seen(*shown)) paint_shadow(ctx.list, box, radii, *shown, 1, object);
}

void Label::set_text(std::string text) {
    if (text == text_) return;
    text_ = std::move(text);
    dirty_ = true;
}

void Label::set_style(std::string token) {
    if (token == style_) return;
    style_ = std::move(token);
    dirty_ = true;
}

void Label::set_max_lines(int lines) {
    if (lines == max_lines_) return;
    max_lines_ = lines;
    dirty_ = true;
}

mlibs::text::Paragraph& Label::shaped(Services& services, Color color, float width) {
    if (dirty_ || !paragraph_ || !(color == color_) || paragraph_->stale()) {
        const Theme& theme = services.theme();
        const TextToken& tok = theme.text_style(style_);
        mlibs::text::ParagraphStyle ps;
        ps.style.families = tok.families;
        ps.style.size = tok.size;
        ps.style.weight = tok.weight;
        ps.style.line_height = tok.line_height;
        ps.style.letter_spacing = tok.letter_spacing;
        if (tok.tabular) ps.style.features.push_back(mlibs::text::Feature::on("tnum"));
        ps.style.color = color;
        ps.max_lines = max_lines_;
        ps.wrap = true;  // whatever width it is first shaped at: an infinite one does not wrap, a later finite one does
        paragraph_.emplace(services.fonts(), text_, std::move(ps));
        color_ = color;
        width_ = -1;
        dirty_ = false;
    }
    if (width != width_) {
        paragraph_->layout(width);
        width_ = width;
    }
    return *paragraph_;
}

Size Label::measure(Services& services, Color color, float max_width) {
    if (text_.empty()) {
        const TextToken& tok = services.theme().text_style(style_);
        return {0, tok.size * tok.line_height};
    }
    return shaped(services, color, max_width).size();
}

float Label::min_content(Services& services, Color color) {
    if (text_.empty()) return 0;
    return shaped(services, color, width_ < 0 ? std::numeric_limits<float>::infinity() : width_).min_intrinsic_width();
}

float Label::baseline(Services& services, Color color) {
    if (text_.empty()) return 0;
    return shaped(services, color, width_ < 0 ? std::numeric_limits<float>::infinity() : width_).first_baseline();
}

void Label::paint(PaintContext& ctx, Point origin, Color color) {
    painted_at_.reset();
    if (text_.empty()) return;
    mrender::text::paint(shaped(ctx.services, color, width_ < 0 ? std::numeric_limits<float>::infinity() : width_), ctx.list, origin);
    painted_at_ = origin;
}

std::vector<TextLineBox> Label::lines(Point node_at) const {
    if (!painted_at_ || !paragraph_ || dirty_) return {};
    return text_line_boxes(*paragraph_, {node_at.x + painted_at_->x, node_at.y + painted_at_->y});
}

Pressed::Pressed(PaintContext& ctx, const Rect& box, float pressed) : ctx_(ctx) {
    const float scale = 1 - press_scale * pressed;
    if (scale == 1) return;
    const Point center = box.center();
    ctx.list.push_transform(Affine::translate(center.x, center.y) * Affine::scale(scale, scale) * Affine::translate(-center.x, -center.y));
    pushed_ = true;
}

Pressed::~Pressed() {
    if (pushed_) ctx_.list.pop_transform();
}

float rubber_band(float past, float limit) noexcept {
    if (limit <= 0 || past == 0) return 0;
    const float shown = limit * (1 - 1 / (1 + std::abs(past) / limit));
    return past < 0 ? -shown : shown;
}

double magnetic(double raw, double snapped, double half) noexcept {
    if (half <= 0) return raw;
    const double away = std::clamp((raw - snapped) / half, -1.0, 1.0);
    // Cubed: flat at the tick (held), steep towards the middle (let go), reaching the pointer's half-way mark.
    return snapped + away * away * away * half;
}

spec::Rect in_window(const Rect& node, const Rect& part) noexcept { return {node.x + part.x, node.y + part.y, part.width, part.height}; }

Value bounds_value(const Rect& box) {
    return Value(Value::List{Value(static_cast<double>(box.x)), Value(static_cast<double>(box.y)), Value(static_cast<double>(box.width)), Value(static_cast<double>(box.height))});
}

std::optional<spec::Rect> stated_bounds(const Value& answered) {
    const Value::List* l = answered.list();
    if (!l || l->size() != 4) return std::nullopt;
    return spec::Rect{static_cast<float>((*l)[0].as_double()), static_cast<float>((*l)[1].as_double()), static_cast<float>((*l)[2].as_double()), static_cast<float>((*l)[3].as_double())};
}

bool primary(const PointerEvent& p) noexcept { return p.type != PointerType::mouse || p.button == MouseButton::left; }

int under(std::span<const Rect> places, Point at) noexcept {
    int over = -1;
    for (std::size_t i = 0; i < places.size(); ++i)
        if (places[i].contains(at)) over = static_cast<int>(i);
    return over;
}

int hovered(EventContext& ctx, const PointerEvent& p, int over, int& hover) {
    if (p.kind == PointerKind::leave) over = -1;
    if (over != hover) hover = over, ctx.repaint();
    return over;
}

std::size_t stepped(Key key, std::size_t index, std::size_t count) noexcept {
    if (key == Key::home) return 0;
    if (key == Key::end) return count - 1;
    return key == Key::down ? (index + 1) % count : (index + count - 1) % count;
}

void choice_semantics(spec::SemanticNode& node, std::string_view label, const std::string& value, std::span<const std::string> options, bool expanded) {
    if (node.name.empty()) node.name = label;
    Value::List listed;
    for (const std::string& o : options) listed.emplace_back(o);
    node.value = Value{}.set("value", value).set("options", Value(std::move(listed)));
    node.states.set(State::expanded, expanded).set(State::collapsible);
}

void arrowhead(PaintContext& ctx, Point c, bool right, Color color) {
    const float s = 5, d = right ? 1.0f : -1.0f;
    mrender::Path p;
    p.move_to({c.x - d * s / 2, c.y - s}).line_to({c.x + d * s / 2, c.y}).line_to({c.x - d * s / 2, c.y + s});
    mrender::StrokeStyle st;
    st.width = 1.75f;
    st.cap = mrender::LineCap::round;
    st.join = mrender::LineJoin::round;
    ctx.list.stroke_path(p, st, mrender::Paint::solid(color));
}

void raised(PaintContext& ctx, std::string_view corner, float fallback, float shadow_opacity) {
    const Theme& theme = ctx.theme;
    const Rect box{0, 0, ctx.size.width, ctx.size.height};
    const CornerRadii corners = CornerRadii::all(theme.corner(corner, fallback)).fitted(ctx.size);
    if (auto it = theme.shadows.find("lg"); it != theme.shadows.end()) paint_shadow(ctx.list, box, corners, it->second, shadow_opacity);
    ctx.list.fill_round_rect(box, corners, mrender::Paint::solid(theme.color("surface")));
    ctx.list.stroke_round_rect({0.5f, 0.5f, box.width - 1, box.height - 1}, corners, 1, mrender::Paint::solid(theme.color("border")), mrender::PixelAlign::device);
}

bool plain(const KeyEvent& key) noexcept { return !key.mods.has(Modifier::ctrl) && !key.mods.has(Modifier::alt) && !key.mods.has(Modifier::meta); }

const KeyEvent* key_down(const InputEvent& e) noexcept {
    const auto* key = std::get_if<KeyEvent>(&e);
    return key && key->kind == KeyKind::down ? key : nullptr;
}

std::optional<int> tab_step(const KeyEvent& key) noexcept {
    if (key.key != Key::tab || key.mods.has(Modifier::ctrl) || key.mods.has(Modifier::alt)) return std::nullopt;
    return key.mods.has(Modifier::shift) ? -1 : 1;
}

std::optional<Point> arrow_direction(Key key) noexcept {
    switch (key) {
        case Key::left: return Point{-1, 0};
        case Key::right: return Point{1, 0};
        case Key::up: return Point{0, -1};
        case Key::down: return Point{0, 1};
        default: return std::nullopt;
    }
}

bool give_words(std::string_view of, std::initializer_list<std::pair<std::string_view, std::string_view>> messages) {
    for (const auto& [tag, json] : messages)
        if (const auto locale = mlibs::i18n::Locale::parse(tag))
            if (const auto read = languages().add_messages(*locale, json, std::format("omui.ui.base.{}.{}.messages.xdef.json", of, tag)); !read)
                for (const auto& problem : read.error()) mlibs::log::warn("{}", problem.text());
    return true;
}

void caption(PaintContext& ctx, const std::string& words, Point at, Color color) {
    Label label;
    label.set_style("caption");
    label.set_text(words);
    label.paint(ctx, at, color);
}

namespace {

[[nodiscard]] float commands_height(std::size_t commands) noexcept { return std::min(command_rows, static_cast<float>(commands)) * command_row; }

}  // namespace

void palette_style(mlibs::layout::Style& s, bool open, float width, std::size_t commands, bool said) {
    s.display = open ? mlibs::layout::Display::flex : mlibs::layout::Display::none;
    s.direction = mlibs::layout::Direction::column;
    s.width = mlibs::layout::pt(width);
    s.padding = {8, 8, 8 + commands_height(commands) + (said ? said_row : 0.0f), 8};
    s.border = Insets::all(1);
}

float palette_surface(PaintContext& ctx, std::size_t commands, bool said) {
    raised(ctx, "large", 12);
    const float top = ctx.size.height - 8 - commands_height(commands) - (said ? said_row : 0.0f);
    ctx.list.fill_rect({8, top - 4, ctx.size.width - 16, 1}, ctx.theme.color("border"), mrender::PixelAlign::device);
    return top;
}

void command_entry(PaintContext& ctx, const Rect& row, bool chosen, std::string_view role, std::string_view reference, Label& title, float beside) {
    const Theme& theme = ctx.theme;
    if (chosen)
        ctx.part({.role = role, .reference = reference, .allocation = row, .kind = mrender::PartKind::box},
                 [&] { ctx.list.fill_round_rect(row, CornerRadii::all(6), mrender::Paint::solid(theme.color("accent").with_alpha(0.12f))); });
    const Color ink = chosen ? theme.color("accent") : theme.color("text");
    title.set_max_lines(1);
    const Size text = title.measure(ctx.services, ink, std::max(0.0f, row.width - 20 - (beside > 0 ? beside + 12 : 0)));
    title.paint(ctx, {row.x + 10, row.y + (row.height - text.height) / 2}, ink);
}

bool move_choice(std::string_view key, std::size_t& chosen, std::size_t count) noexcept {
    if (key == "Down") chosen = count == 0 ? 0 : std::min(chosen + 1, count - 1);
    else if (key == "Up") chosen = chosen > 0 ? chosen - 1 : 0;
    else return false;
    return true;
}

}  // namespace omui::parts
