module omui.view;

import std;
import hanim.engine;
import omui.core;
import mlibs.layout;
import mrender.vector;
import mlibs.text;
import mlibs.image;
import mrender.raster;
import mrender.text;
import mlibs.trace;
import mlibs.ascii;

namespace omui {  // names this file uses unqualified, from their owner
using mlibs::log::warn;
}

namespace omui {

// ── values ───────────────────────────────────────────────────────────────

Value ValueOf<Dim>::to(const Dim& d) {
    switch (d.length.unit) {
        case mlibs::layout::Length::Unit::points: return Value(static_cast<double>(d.length.value));
        case mlibs::layout::Length::Unit::percent: return Value(std::format("{}%", d.length.value));
        case mlibs::layout::Length::Unit::auto_: return Value("auto");
    }
    return Value("auto");
}

Dim ValueOf<Dim>::from(const Value& v) {
    if (v.is_number()) return Dim(static_cast<float>(v.as_double()));
    std::string_view s = v.as_string();
    float x = 0;
    if (s.ends_with('%')) {
        std::from_chars(s.data(), s.data() + s.size() - 1, x);
        return Dim(mlibs::layout::pct(x));
    }
    if (std::from_chars(s.data(), s.data() + s.size(), x).ec == std::errc{}) return Dim(x);
    return Dim(mlibs::layout::Length::automatic());
}

Value ValueOf<Edges>::to(const Edges& e) {
    const Insets& i = e.insets;
    return Value(Value::List{Value(i.top), Value(i.right), Value(i.bottom), Value(i.left)});
}

Edges ValueOf<Edges>::from(const Value& v) {
    if (const Value::List* l = v.list(); l && l->size() == 4)
        return Edges(Insets{static_cast<float>((*l)[0].as_double()), static_cast<float>((*l)[1].as_double()),
                            static_cast<float>((*l)[2].as_double()), static_cast<float>((*l)[3].as_double())});
    return Edges(static_cast<float>(v.as_double()));
}

Fill::Fill(Color c) : text(ValueOf<Color>::to(c).as_string()) {}

// ── track lists ──────────────────────────────────────────────────────────

namespace {

// Splits at top-level separators (spaces or commas outside parentheses).
std::vector<std::string_view> split_tracks(std::string_view s, bool commas) {
    std::vector<std::string_view> out;
    int depth = 0;
    std::size_t start = 0;
    for (std::size_t i = 0; i <= s.size(); ++i) {
        const bool end = i == s.size();
        const char c = end ? ' ' : s[i];
        if (c == '(') ++depth;
        else if (c == ')') --depth;
        const bool sep = depth == 0 && (commas ? c == ',' : (c == ' ' || c == ','));
        if (end || sep) {
            if (auto t = mlibs::ascii::trimmed(s.substr(start, i - start), " ,"); !t.empty()) out.push_back(t);
            start = i + 1;
        }
    }
    return out;
}

std::optional<mlibs::layout::Track> parse_track(std::string_view t) {
    using mlibs::layout::Track;
    t = mlibs::ascii::trimmed(t, " ,");
    if (t == "auto") return Track::automatic();
    if (t == "min-content" || t == "min_content") return Track::min_content();
    if (t == "max-content" || t == "max_content") return Track::max_content();
    if (t.starts_with("minmax(") && t.ends_with(')')) {
        auto parts = split_tracks(t.substr(7, t.size() - 8), true);
        if (parts.size() != 2) return std::nullopt;
        auto lo = parse_track(parts[0]), hi = parse_track(parts[1]);
        if (!lo || !hi) return std::nullopt;
        return Track::minmax(*lo, *hi);
    }
    float x = 0;
    auto r = std::from_chars(t.data(), t.data() + t.size(), x);
    if (r.ec != std::errc{}) return std::nullopt;
    std::string_view unit(r.ptr, static_cast<std::size_t>(t.data() + t.size() - r.ptr));
    if (unit.empty() || unit == "px") return Track::points(x);
    if (unit == "fr") return Track::fr(x);
    if (unit == "%") return Track::percent(x);
    return std::nullopt;
}

}  // namespace

std::vector<mlibs::layout::Track> parse_tracks(std::string_view text) {
    std::vector<mlibs::layout::Track> out;
    for (std::string_view tok : split_tracks(text, false)) {
        if (tok.starts_with("repeat(") && tok.ends_with(')')) {
            std::string_view inner = tok.substr(7, tok.size() - 8);
            auto comma = inner.find(',');
            int count = 0;
            std::string_view n = mlibs::ascii::trimmed(inner.substr(0, comma), " ,");
            std::from_chars(n.data(), n.data() + n.size(), count);
            if (comma == std::string_view::npos || count <= 0) {
                warn("bad track list '{}': repeat(count, tracks)", text);
                continue;
            }
            std::vector<mlibs::layout::Track> body = parse_tracks(inner.substr(comma + 1));
            for (int i = 0; i < count; ++i) out.insert(out.end(), body.begin(), body.end());
            continue;
        }
        if (auto t = parse_track(tok)) out.push_back(*t);
        else warn("bad track '{}' in '{}'", tok, text);
    }
    return out;
}

// ── components ───────────────────────────────────────────────────────────

namespace {

struct RootNode {
    static constexpr std::string_view name = "root";
    static constexpr Role role = Role::application;
    void style(const Theme&, mlibs::layout::Style& s) const {
        s.display = mlibs::layout::Display::stack;
        s.width = mlibs::layout::pct(100);
        s.height = mlibs::layout::pct(100);
    }
};

struct BoxNode {
    static constexpr std::string_view name = "box";
};
struct ColumnNode {
    static constexpr std::string_view name = "column";
    void style(const Theme&, mlibs::layout::Style& s) const { s.direction = mlibs::layout::Direction::column; }
};
struct RowNode {
    static constexpr std::string_view name = "row";
    void style(const Theme&, mlibs::layout::Style& s) const {
        s.direction = mlibs::layout::Direction::row;
        s.align_items = mlibs::layout::Align::center;
    }
};
struct StackNode {
    static constexpr std::string_view name = "stack";
    void style(const Theme&, mlibs::layout::Style& s) const { s.display = mlibs::layout::Display::stack; }
};
struct GridNode {
    static constexpr std::string_view name = "grid";
    void style(const Theme&, mlibs::layout::Style& s) const { s.display = mlibs::layout::Display::grid; }
};
struct SpacerNode {
    static constexpr std::string_view name = "spacer";
    static constexpr Role role = Role::none;
    void style(const Theme&, mlibs::layout::Style& s) const { s.grow = 1; }
};

mlibs::text::TextAlign parse_align(std::string_view s) {
    if (s == "center") return mlibs::text::TextAlign::center;
    if (s == "end") return mlibs::text::TextAlign::end;
    if (s == "left") return mlibs::text::TextAlign::left;
    if (s == "right") return mlibs::text::TextAlign::right;
    if (s == "justify") return mlibs::text::TextAlign::justify;
    return mlibs::text::TextAlign::start;
}

// A paragraph laid out at the width it is drawn: a hair over the box, so the
// width measured as the widest line never wraps that line.
constexpr float width_slack = 1.0f / 1024.0f;

struct TextNode {
    static constexpr std::string_view name = "text";
    static constexpr Role role = Role::text;
    static const spec::ContractInfo& contract() { return spec::catalog::text; }

    std::string          text;
    std::string          style_token = "body";
    std::string          color;
    std::string          align = "start";
    bool                 wrap = true;
    int                  max_lines = 0;
    // A page's words a person can select and copy (as on any web page); a
    // node that sets it says so to agents too (its set_selection action).
    bool                 selectable = true, advertised = false;
    std::string          origin;
    std::optional<float> size, weight;

    Services* services = nullptr;
    NodeId    node;
    mutable std::optional<mlibs::text::Paragraph> paragraph;
    mutable float laid = -1;
    // Its size at the widths it was last measured at: a layout asks at a few (its max-content, the width it is given,
    // in a measuring pass and again when placed), each answered by one paragraph layout.
    struct Measured {
        float width = -1;
        Size  size;
    };
    mutable std::array<Measured, 4> measured;
    mutable std::uint8_t measured_next = 0;
    mutable Point drawn_at;  // where its paragraph was drawn in its box
    mutable float drawn_laid = -1;  // the width it was laid out at when drawn

    void mount(Services& s, NodeId id) { services = &s; node = id; }
    void restyle() { paragraph.reset(); }

    bool set_prop(std::string_view k, const Value& v) {
        if (k == "text") text = ValueOf<std::string>::from(v);
        else if (k == "style") style_token = v.is_null() ? "body" : std::string(v.as_string("body"));
        else if (k == "color") color = std::string(v.as_string());
        else if (k == "align") align = std::string(v.as_string("start"));
        else if (k == "wrap") wrap = v.as_bool(true);
        else if (k == "max_lines") max_lines = static_cast<int>(v.as_int());
        else if (k == "selectable") {
            selectable = v.as_bool(true);
            advertised = selectable;
            return true;
        } else if (k == "origin") {
            origin = std::string(v.as_string());
            return true;
        } else if (k == "size") size = v.is_null() ? std::nullopt : std::optional<float>(static_cast<float>(v.as_double()));
        else if (k == "weight") weight = v.is_null() ? std::nullopt : std::optional<float>(static_cast<float>(v.as_double()));
        else return false;
        paragraph.reset();
        return true;
    }
    Value get_prop(std::string_view k) const {
        if (k == "text") return Value(text);
        return {};
    }

    mlibs::text::Paragraph& shaped(Services& s) const {
        if (!paragraph || paragraph->stale()) {
            mlibs::trace::Span span("text.shape", "view");
            const Theme& theme = s.theme();
            const TextToken& tok = theme.text_style(style_token);
            mlibs::text::ParagraphStyle ps;
            ps.style.families = tok.families;
            ps.style.size = size.value_or(tok.size);
            ps.style.weight = weight.value_or(tok.weight);
            ps.style.line_height = tok.line_height;
            ps.style.letter_spacing = tok.letter_spacing;
            if (tok.tabular) ps.style.features.push_back(mlibs::text::Feature::on("tnum"));
            ps.style.color = theme.color(color.empty() ? std::string_view("text") : std::string_view(color), Color::black());
            ps.align = parse_align(align);
            ps.wrap = wrap;
            ps.max_lines = max_lines;
            paragraph.emplace(s.fonts(), text, std::move(ps));
            laid = std::numeric_limits<float>::infinity();  // a paragraph is made laid out on one line
            measured = {};
        }
        return *paragraph;
    }
    void lay(mlibs::text::Paragraph& p, float width) const {
        // On one line, at its start and with room for all of it (or none asked for): as it is made. So too in a box that is
        // as wide as it is: to share out the slack would move it by a part of a pixel.
        const bool at_start = align.empty() || align == "start", no_room = p.max_intrinsic_width() <= width && width - p.max_intrinsic_width() <= 2 * width_slack;
        if (!wrap && ((at_start && (max_lines == 0 || p.max_intrinsic_width() <= width)) || no_room)) width = std::numeric_limits<float>::infinity();
        if (width != laid) {
            mlibs::trace::Span span("text.layout", "view");
            p.layout(width);
            laid = width;
        }
    }

    Size measure(MeasureContext& m, std::optional<float> w, std::optional<float>, mlibs::layout::Available aw, mlibs::layout::Available) {
        mlibs::text::Paragraph& p = shaped(m.services);
        float width = std::numeric_limits<float>::infinity();
        if (w) width = *w + width_slack;
        else if (!wrap || aw.kind == mlibs::layout::Available::Kind::max_content) width = std::numeric_limits<float>::infinity();
        else if (aw.kind == mlibs::layout::Available::Kind::min_content) width = p.min_intrinsic_width() + width_slack;
        else width = aw.value + width_slack;
        Size s;
        if (const auto known = std::ranges::find(measured, width, &Measured::width); known != measured.end()) {
            s = known->size;
        } else {
            lay(p, width);
            s = p.size();
            measured[measured_next] = {width, s};
            measured_next = static_cast<std::uint8_t>((measured_next + 1) % measured.size());
        }
        return {w ? *w : s.width, s.height};
    }
    float baseline(MeasureContext& m, Size content) {
        mlibs::text::Paragraph& p = shaped(m.services);
        lay(p, content.width + width_slack);
        return p.first_baseline();
    }
    void paint(PaintContext& ctx) const {
        mlibs::text::Paragraph& p = shaped(ctx.services);
        lay(p, ctx.content.width + width_slack);
        drawn_at = ctx.content.origin();
        drawn_laid = laid;
        // The part of it selected, under its glyphs.
        if (const auto range = ctx.services.text_selection(node)) {
            const Color ink = ctx.theme.color("selection", ctx.theme.color("accent").with_alpha(0.28f));
            for (const Rect& r : p.selection(range->first, range->second))
                ctx.list.fill_rect({drawn_at.x + r.x, drawn_at.y + r.y, r.width, r.height}, ink);
        }
        mrender::text::paint(p, ctx.list, drawn_at);
    }
    std::optional<std::size_t> text_offset(Point local) const {
        if (!selectable || !paragraph || laid < 0) return std::nullopt;
        return paragraph->offset_at({local.x - drawn_at.x, local.y - drawn_at.y});
    }
    std::string_view text_of() const { return text; }
    // Its lines as drawn: none while the paragraph is not laid out as it was last painted.
    std::vector<TextLineBox> text_lines() const {
        if (!paragraph || !services || drawn_laid < 0 || laid != drawn_laid) return {};
        const Rect at = services->bounds(node);
        return text_line_boxes(*paragraph, {at.x + drawn_at.x, at.y + drawn_at.y});
    }
    ActResult act(ActContext& ctx, std::string_view action) {
        if (action != "set_selection") return ActResult::fail(std::format("text has no action `{}`", action));
        const Value* anchor = ctx.args.get("anchor");
        const Value* focus = ctx.args.get("focus");
        if (!anchor || !focus || !anchor->is_number() || !focus->is_number() || anchor->as_int() < 0 || focus->as_int() < 0)
            return ActResult::fail("set_selection takes byte offsets: anchor, focus");
        ctx.services.select_text(ctx.node, static_cast<std::size_t>(anchor->as_int()), static_cast<std::size_t>(focus->as_int()));
        return ActResult::done();
    }
    void semantics(SemanticsContext&, spec::SemanticNode& n) const {
        if (n.name.empty()) n.name = text;  // S-6: text is its own name
        if (!origin.empty())
            if (auto o = spec::parse_origin(origin)) n.origin = *o;
        if (advertised) n.actions.push_back({"set_selection", Effect::read, {}, {}, {{"anchor", "i64"}, {"focus", "i64"}}});
    }
};

struct ImageNode {
    static constexpr std::string_view name = "image";
    static constexpr Role role = Role::image;
    static constexpr bool clips = true;
    static const spec::ContractInfo& contract() { return spec::catalog::image; }

    std::string source;
    std::string alt;
    std::string fit = "contain";
    Services*   services = nullptr;
    NodeId      node;
    mrender::ImageRef ref;
    bool        owned = false;
    int         width = 0, height = 0;

    ImageNode() = default;
    ImageNode(const ImageNode&) = delete;
    ImageNode& operator=(const ImageNode&) = delete;
    ~ImageNode() { release(); }

    void mount(Services& s, NodeId n) {
        services = &s;
        node = n;
        if (!source.empty()) load();
    }

    void release() {
        if (owned && services) services->images().remove(ref);
        ref = {};
        owned = false;
        width = height = 0;
    }

    void load() {
        release();
        if (!services || source.empty()) return;
        if (source.starts_with("image:")) {
            std::uint32_t id = 0;
            std::from_chars(source.data() + 6, source.data() + source.size(), id);
            ref = {id};
            if (const mrender::raster::Surface* s = services->images().get(ref)) {
                width = s->width();
                height = s->height();
                services->emit(node, "loaded", Value{}.set("width", width).set("height", height));
            } else {
                services->emit(node, "failed", Value{}.set("reason", std::format("no stored image {}", id)));
            }
            return;
        }
        // The host's own, where it has the picture (a page's, a site's): its pixels as they are.
        if (auto own = services->read_picture(source)) {
            if (!*own) {
                services->emit(node, "failed", Value{}.set("reason", own->error()));
                return;
            }
            Picture& given = **own;
            const std::size_t count = static_cast<std::size_t>(std::max(given.width, 0)) * static_cast<std::size_t>(std::max(given.height, 0));
            if (count == 0 || given.rgba.size() < count * 4) {
                services->emit(node, "failed", Value{}.set("reason", std::format("the picture {} has no pixels", source)));
                return;
            }
            if (!given.premultiplied)
                for (std::size_t at = 0; at < count; ++at) {
                    const unsigned alpha = given.rgba[at * 4 + 3];
                    for (std::size_t channel = 0; channel < 3; ++channel)
                        given.rgba[at * 4 + channel] = static_cast<std::uint8_t>((given.rgba[at * 4 + channel] * alpha + 127) / 255);
                }
            std::vector<mrender::raster::Rgba8> px(count);
            std::memcpy(px.data(), given.rgba.data(), count * 4);
            width = given.width;
            height = given.height;
            ref = services->images().add(width, height, std::move(px));
            owned = true;
            services->emit(node, "loaded", Value{}.set("width", width).set("height", height));
            return;
        }
        // Read by the decoder the program installed (mlibs.image's slot): a terminal shows no pictures, and says so.
        const mlibs::image::Decoder* decoder = mlibs::image::decoder();
        if (!decoder || !decoder->load) {
            services->emit(node, "failed", Value{}.set("reason", std::format("this program reads no pictures: nothing is installed at {} ({})",
                                                                             mlibs::image::decoder_slot.info.id, mlibs::image::decoder_slot.info.absent)));
            return;
        }
        auto img = decoder->load(source);
        if (!img) {
            services->emit(node, "failed", Value{}.set("reason", img.error()));
            return;
        }
        if (img->alpha == mlibs::image::Alpha::straight) mlibs::image::premultiply(*img);
        std::vector<mrender::raster::Rgba8> px(static_cast<std::size_t>(img->width) * static_cast<std::size_t>(img->height));
        std::memcpy(px.data(), img->rgba.data(), px.size() * 4);
        width = img->width;
        height = img->height;
        ref = services->images().add(width, height, std::move(px));
        owned = true;
        services->emit(node, "loaded", Value{}.set("width", width).set("height", height));
    }

    bool set_prop(std::string_view k, const Value& v) {
        if (k == "source") {
            source = std::string(v.as_string());
            load();
        } else if (k == "alt") alt = std::string(v.as_string());
        else if (k == "fit") fit = v.is_null() ? "contain" : std::string(v.as_string("contain"));
        else return false;
        return true;
    }

    Size measure(MeasureContext&, std::optional<float> w, std::optional<float> h, mlibs::layout::Available aw, mlibs::layout::Available) {
        if (width <= 0 || height <= 0) return {w.value_or(0), h.value_or(0)};
        const float ratio = static_cast<float>(width) / static_cast<float>(height);
        if (w && h) return {*w, *h};
        if (w) return {*w, *w / ratio};
        if (h) return {*h * ratio, *h};
        float iw = static_cast<float>(width);
        if (aw.is_definite() && iw > aw.value) iw = aw.value;  // shrink to fit, keeping the ratio
        return {iw, iw / ratio};
    }

    void paint(PaintContext& ctx) const {
        if (width <= 0 || height <= 0 || ctx.content.empty()) return;
        const Rect box = ctx.content;
        const float iw = static_cast<float>(width), ih = static_cast<float>(height);
        Rect dest = box;
        if (fit != "fill") {
            float sx = box.width / iw, sy = box.height / ih;
            float s = fit == "cover" ? std::max(sx, sy) : fit == "none" ? 1.0f : std::min(sx, sy);
            if (fit == "scale_down") s = std::min(1.0f, std::min(sx, sy));
            dest = {box.x + (box.width - iw * s) / 2, box.y + (box.height - ih * s) / 2, iw * s, ih * s};
        }
        ctx.list.draw_image(ref, {0, 0, iw, ih}, dest, mrender::Sampling::linear, 1.0f);
    }

    void semantics(SemanticsContext&, spec::SemanticNode& n) const {
        if (alt.empty() && n.name.empty()) n.role = Role::none;  // decorative
        else if (n.name.empty()) n.name = alt;
        // Where the picture is from, as its element says it (S-16); one drawn from memory (`image:<id>`) has no address.
        if (n.role == Role::image && !source.empty() && !source.starts_with("image:")) n.properties.set("source", Value(source));
    }
};

struct ScrollNode {
    static constexpr std::string_view name = "scroll_view";
    static constexpr Role role = Role::scroll_view;
    static constexpr bool clips = true;
    static const spec::ContractInfo& contract() { return spec::catalog::scroll_view; }

    bool      horizontal = false;
    bool      vertical = true;
    Point     target;  // where the offset is going
    Services* services = nullptr;
    NodeId    node;
    // The offset's lanes on the host's Engine; a glide past an edge is turned
    // back (or stopped) as it is drawn, so they change while painting.
    mutable std::optional<hanim::Drive<double>> cx, cy;
    // touch drags
    bool      dragging = false;
    Point     last;
    seconds   last_time{0};
    Point     velocity;
    Point     pull;  // where the finger would have the offset, past the edges too (a stretch shows less)

    void mount(Services& s, NodeId n) {
        services = &s;
        node = n;
        static constexpr auto offset_x = hanim::ch::define<double>("ui.scroll.x"), offset_y = hanim::ch::define<double>("ui.scroll.y");
        const hanim::DriveKey key = n.bits();
        if (auto x = s.engine().drive(key, offset_x)) cx = *x;
        if (auto y = s.engine().drive(key, offset_y)) cy = *y;
    }
    ~ScrollNode() = default;

    void style(const Theme&, mlibs::layout::Style& s) const {
        s.overflow_x = horizontal ? mlibs::layout::Overflow::scroll : mlibs::layout::Overflow::clip;
        s.overflow_y = vertical ? mlibs::layout::Overflow::scroll : mlibs::layout::Overflow::clip;
        s.direction = horizontal && !vertical ? mlibs::layout::Direction::row : mlibs::layout::Direction::column;
    }

    [[nodiscard]] Size viewport() const {
        const Rect b = services->bounds(node);
        const Insets in = services->content_insets(node);
        return {std::max(0.0f, b.width - in.horizontal()), std::max(0.0f, b.height - in.vertical())};
    }
    [[nodiscard]] Point max_offset() const {
        const Size c = services->content_size(node), v = viewport();
        return {horizontal ? std::max(0.0f, c.width - v.width) : 0.0f, vertical ? std::max(0.0f, c.height - v.height) : 0.0f};
    }
    [[nodiscard]] Point clamp(Point p) const {
        const Point m = max_offset();
        return {std::clamp(p.x, 0.0f, m.x), std::clamp(p.y, 0.0f, m.y)};
    }

    // Past an edge, where the platform stretches (Apple's): the content follows
    // the finger less the further it is pulled, never more than the viewport
    // (UIScrollView's rubber band: d·(1 − 1/(x·0.55/d + 1))). `unstretch` is
    // its inverse: grabbed while springing back, the finger takes it where it is.
    static constexpr float resistance = 0.55f;
    [[nodiscard]] static float stretch(float past, float extent) {
        return extent <= 0 ? 0 : (1 - 1 / (past * resistance / extent + 1)) * extent;
    }
    [[nodiscard]] static float unstretch(float shown, float extent) {
        if (extent <= 0) return 0;
        const float part = std::min(shown / extent, 0.999f);
        return (1 / (1 - part) - 1) * extent / resistance;
    }
    [[nodiscard]] Point stretched(Point raw) const {
        const Point m = max_offset();
        const Size v = viewport();
        auto axis = [](float value, float end, float extent) {
            if (value < 0) return -stretch(-value, extent);
            if (value > end) return end + stretch(value - end, extent);
            return value;
        };
        return {horizontal ? axis(raw.x, m.x, v.width) : 0.0f, vertical ? axis(raw.y, m.y, v.height) : 0.0f};
    }
    [[nodiscard]] Point unstretched(Point shown) const {
        const Point m = max_offset();
        const Size v = viewport();
        auto axis = [](float value, float end, float extent) {
            if (value < 0) return -unstretch(-value, extent);
            if (value > end) return end + unstretch(value - end, extent);
            return value;
        };
        return {axis(shown.x, m.x, v.width), axis(shown.y, m.y, v.height)};
    }

    // Laid out again: content that shrank (a shorter page shown) leaves no
    // offset past its end — what is shown and what the tree states agree.
    void laid_out() {
        if (!services) return;
        if (const Point c = clamp(target); c.x != target.x || c.y != target.y) (void)scroll(c, false);
    }

    // Moves toward `to`; `smooth` glides there (wheel notches, keys, actions).
    bool scroll(Point to, bool smooth) {
        to = clamp(to);
        if (to.x == target.x && to.y == target.y) return false;
        target = to;
        const seconds now = services->now();
        if (cx && cy) {
            if (smooth) {
                static_cast<void>(cx->tween_to(to.x, seconds(0.14), hanim::ease::out_cubic, now));
                static_cast<void>(cy->tween_to(to.y, seconds(0.14), hanim::ease::out_cubic, now));
            } else {
                static_cast<void>(cx->jump(to.x));
                static_cast<void>(cy->jump(to.y));
            }
        }
        // Its x and y written back, its node new to readers — and only it: what it moves is where things are.
        services->scrolled(node, to);
        services->emit(node, "scrolled", Value{}.set("x", static_cast<double>(to.x)).set("y", static_cast<double>(to.y)));
        services->invalidate_paint(node);
        return true;
    }

    bool set_prop(std::string_view k, const Value& v) {
        if (k == "horizontal") horizontal = v.as_bool(false);
        else if (k == "vertical") vertical = v.is_null() || v.as_bool(true);
        else if (k == "x" || k == "y") {
            // From outside (a binding, a script): go there without gliding.
            float value = static_cast<float>(v.as_double());
            Point to = k == "x" ? Point{value, target.y} : Point{target.x, value};
            if (services) {
                target = to;
                if (auto& c = k == "x" ? cx : cy) static_cast<void>(c->jump(k == "x" ? to.x : to.y));
            } else {
                target = to;
            }
            return true;
        } else return false;
        return true;
    }

    [[nodiscard]] Point scroll_offset() const {
        if (!services) return target;
        const seconds now = services->now();
        if (!cx || !cy) return target;
        Point p{static_cast<float>(cx->value(now).value_or(target.x)), static_cast<float>(cy->value(now).value_or(target.y))};
        // Where the platform stretches, the offset may be past an edge for a while (pulled, or bouncing back).
        return platform_conventions().overscroll_bounce ? p : clamp(p);
    }

    // A glide that reaches an edge: turned back by a spring that keeps its
    // speed (it runs on past the edge a little and returns: Apple's bounce), or
    // stopped there. And a stretch let go: back to the edge.
    void at_edges(seconds now) const {
        const bool bounce = platform_conventions().overscroll_bounce;
        const Point m = max_offset();
        auto axis = [&](std::optional<hanim::Drive<double>>& lane, float end) {
            if (!lane) return;
            const double at = lane->value(now).value_or(0);
            const double going = lane->target().value_or(at);
            const double edge = at < 0 ? 0 : end;
            if (at >= 0 && at <= end) return;          // inside
            if (going == edge) return;                 // already on its way back
            if (bounce) static_cast<void>(lane->spring_to(edge, hanim::SpringParams::response(0.4), now));
            else static_cast<void>(lane->jump(edge));
        };
        axis(cx, m.x);
        axis(cy, m.y);
    }

    bool on_event(EventContext& ctx, const InputEvent& e) {
        if (const auto* w = std::get_if<WheelEvent>(&e)) {
            Point d = w->delta;
            if (!vertical && horizontal && d.x == 0) d = {d.y, 0};  // a plain wheel scrolls a horizontal view
            if (scroll({target.x + d.x, target.y + d.y}, !w->precise)) return true;
            // At its end, a view that scrolls along the wheel's way keeps the
            // wheel (CSS's overscroll-behavior: contain): what holds it — a
            // canvas that zooms, a page that scrolls — does not move under a
            // reader who scrolled one stroke too far.
            const Point m = max_offset();
            return std::abs(d.y) >= std::abs(d.x) ? m.y > 0 : m.x > 0;
        }
        if (const auto* p = std::get_if<PointerEvent>(&e); p && p->type == PointerType::touch) {
            const seconds now = services->now();
            switch (p->kind) {
                case PointerKind::down: {
                    dragging = true;
                    last = p->position;
                    last_time = now;
                    velocity = {};
                    // Caught mid-glide or mid-bounce: it stays where it is shown, under the finger.
                    const Point shown = scroll_offset();
                    pull = platform_conventions().overscroll_bounce ? unstretched(shown) : clamp(shown);
                    if (cx && cy) {
                        static_cast<void>(cx->jump(stretched(pull).x));
                        static_cast<void>(cy->jump(stretched(pull).y));
                    }
                    services->capture_pointer(ctx.node);
                    return false;
                }
                case PointerKind::move:
                    if (!dragging) return false;
                    {
                        const Point d{last.x - p->position.x, last.y - p->position.y};
                        const double dt = (now - last_time).count();
                        if (dt > 0) velocity = {static_cast<float>(d.x / dt), static_cast<float>(d.y / dt)};
                        last = p->position;
                        last_time = now;
                        if (!platform_conventions().overscroll_bounce) {
                            scroll({target.x + d.x, target.y + d.y}, false);
                            return true;
                        }
                        // Past an edge it stretches; what the tree states stays inside.
                        pull = {horizontal ? pull.x + d.x : 0.0f, vertical ? pull.y + d.y : 0.0f};
                        const Point shown = stretched(pull);
                        if (cx && cy) {
                            static_cast<void>(cx->jump(shown.x));
                            static_cast<void>(cy->jump(shown.y));
                        }
                        if (const Point inside = clamp(pull); inside.x != target.x || inside.y != target.y) {
                            target = inside;
                            services->write_back(node, "x", Value(static_cast<double>(target.x)));
                            services->write_back(node, "y", Value(static_cast<double>(target.y)));
                            services->emit(node, "scrolled", Value{}.set("x", static_cast<double>(target.x)).set("y", static_cast<double>(target.y)));
                            services->invalidate_semantics(node);
                        }
                        services->invalidate_paint(node);
                        services->request_frame();
                    }
                    return true;
                case PointerKind::up:
                case PointerKind::cancel:
                    if (!dragging) return false;
                    dragging = false;
                    // A finger that stopped before it lifted throws nothing (the last move too long ago).
                    if ((now - last_time).count() > 0.05) velocity = {};
                    {
                        // Momentum: the offset decays from the release velocity (from where it is
                        // shown: a stretch let go springs back to its edge, at_edges).
                        const Point shown = platform_conventions().overscroll_bounce ? stretched(pull) : target;
                        auto glide = [&](std::optional<hanim::Drive<double>>& c, float from, float v) {
                            if (!c) return;
                            static_cast<void>(c->jump(from));
                            if (v != 0) static_cast<void>(c->glide(v, {}, now));
                        };
                        glide(cx, shown.x, horizontal ? velocity.x : 0);
                        glide(cy, shown.y, vertical ? velocity.y : 0);
                        at_edges(now);
                        target = clamp({cx ? static_cast<float>(cx->target().value_or(target.x)) : target.x,
                                        cy ? static_cast<float>(cy->target().value_or(target.y)) : target.y});
                        services->write_back(node, "x", Value(static_cast<double>(target.x)));
                        services->write_back(node, "y", Value(static_cast<double>(target.y)));
                        services->invalidate_paint(node);
                    }
                    return true;
                default: return false;
            }
        }
        if (const auto* k = std::get_if<KeyEvent>(&e); k && k->kind == KeyKind::down && k->mods.bits == 0) {
            constexpr float line = 40;
            switch (k->key) {
                case Key::down: return vertical && scroll({target.x, target.y + line}, true);
                case Key::up: return vertical && scroll({target.x, target.y - line}, true);
                case Key::right: return horizontal && scroll({target.x + line, target.y}, true);
                case Key::left: return horizontal && scroll({target.x - line, target.y}, true);
                default: return false;
            }
        }
        return false;
    }

    // Arguments are numbers or the symbols of the contract's keys: end, page, -page.
    float resolve(const Value* v, float current, float page, float end) const {
        if (!v) return current;
        if (v->is_number()) return static_cast<float>(v->as_double());
        std::string_view s = v->as_string();
        if (s == "end") return end;
        if (s == "page") return page;
        if (s == "-page") return -page;
        return current;
    }

    ActResult act(ActContext& ctx, std::string_view action) {
        const Size v = viewport();
        const Point m = max_offset();
        if (action == "scroll_to") {
            const float x = resolve(ctx.args.get("x"), target.x, v.width, m.x);
            const float y = resolve(ctx.args.get("y"), target.y, v.height, m.y);
            scroll({x, y}, true);
            return ActResult::done(Value{}.set("x", static_cast<double>(target.x)).set("y", static_cast<double>(target.y)));
        }
        if (action == "scroll_by") {
            const float dx = resolve(ctx.args.get("dx"), 0, v.width * 0.9f, m.x);
            const float dy = resolve(ctx.args.get("dy"), 0, v.height * 0.9f, m.y);
            scroll({target.x + dx, target.y + dy}, true);
            return ActResult::done(Value{}.set("x", static_cast<double>(target.x)).set("y", static_cast<double>(target.y)));
        }
        return ActResult::fail(std::format("scroll_view has no action '{}'", action));
    }

    void paint_over(PaintContext& ctx) const {
        const seconds now = services->now();
        if (!dragging) at_edges(now);
        if ((cx && !cx->settled(now).value_or(true)) || (cy && !cy->settled(now).value_or(true))) {
            services->invalidate_paint(node);
            services->request_frame();
            services->moving(node);
        }
        const Size c = services->content_size(node), view = viewport();
        const Point off = scroll_offset();
        const Color thumb = ctx.theme.color("border_strong", Color::hex(0x94a3b8)).with_alpha(0.7f);
        constexpr float bar = 6, inset = 2;
        if (vertical && c.height > view.height && view.height > 0) {
            const float h = std::max(24.0f, view.height * view.height / c.height);
            const float y = (view.height - h) * (off.y / std::max(1.0f, c.height - view.height));
            ctx.list.fill_round_rect({ctx.size.width - bar - inset, y + ctx.content.y, bar, h}, CornerRadii::all(bar / 2),
                                     mrender::Paint::solid(thumb));
        }
        if (horizontal && c.width > view.width && view.width > 0) {
            const float w = std::max(24.0f, view.width * view.width / c.width);
            const float x = (view.width - w) * (off.x / std::max(1.0f, c.width - view.width));
            ctx.list.fill_round_rect({x + ctx.content.x, ctx.size.height - bar - inset, w, bar}, CornerRadii::all(bar / 2),
                                     mrender::Paint::solid(thumb));
        }
    }

    void semantics(SemanticsContext&, spec::SemanticNode& n) const {
        const Point m = max_offset();
        n.value = Value{}
                      .set("x", static_cast<double>(target.x))
                      .set("y", static_cast<double>(target.y))
                      .set("max_x", static_cast<double>(m.x))
                      .set("max_y", static_cast<double>(m.y));
    }
};

struct PainterNode {
    static constexpr std::string_view name = "paint";
    static constexpr Role role = Role::canvas;
    std::function<void(PaintContext&)>                    draw;
    std::function<bool(EventContext&, const InputEvent&)> handle;
    std::function<void()>                                 leaves;

    void paint(PaintContext& ctx) const {
        if (draw) draw(ctx);
    }
    void device_leaves() {
        if (leaves) leaves();
    }
    bool on_event(EventContext& ctx, const InputEvent& e) { return handle ? handle(ctx, e) : false; }
};

// Read while views are built and written as packages register their
// components, by runtimes on any thread (a video's frames drawn at once):
// under a lock that readers share. It holds what was registered: the
// primitives too only when asked (register_primitives), so a program that
// names none carries only those it builds.
struct Registry {
    std::shared_mutex                                        lock;
    std::map<std::string, const ComponentType*, std::less<>> types;
    std::set<std::string, std::less<>>                       left_out;  // by the application's closure
};

Registry& registry() {
    static Registry r;
    return r;
}

void put(Element& e, std::string_view name, std::string_view value) {
    if (!value.empty()) e.prop(std::string(name), Source{Value(value), {}, {}});
}

void common(Element& e, const BoxOptions& o) {
    e.id = o.id;
    e.prop("width", o.width).prop("height", o.height);
    e.prop("min_width", o.min_width).prop("min_height", o.min_height);
    e.prop("max_width", o.max_width).prop("max_height", o.max_height);
    e.prop("padding", o.padding).prop("margin", o.margin).prop("gap", o.gap);
    put(e, "justify", o.justify);
    put(e, "align", o.align);
    put(e, "align_self", o.align_self);
    put(e, "wrap", o.wrap);
    e.prop("grow", o.grow).prop("shrink", o.shrink);
    e.prop("background", o.background).prop("border_color", o.border_color);
    e.prop("border_width", o.border_width).prop("radius", o.radius);
    put(e, "shadow", o.shadow);
    e.prop("opacity", o.opacity).prop("translate_x", o.translate_x).prop("translate_y", o.translate_y);
    e.prop("scale", o.scale).prop("rotation", o.rotation);
    if (o.clip) e.prop("clip", Source{Value(true), {}, {}});
    if (!o.overflow.empty()) e.prop("overflow", Source{Value(o.overflow), {}, {}});
    if (o.priority > 0) e.prop("priority", Source{Value(static_cast<std::int64_t>(o.priority)), {}, {}});
    if (o.when_folded) e.prop("when_folded", Source{Value(true), {}, {}});
    e.prop("visible", o.visible).prop("disabled", o.disabled);
    put(e, "label", o.label);
    put(e, "description", o.description);
    for (const auto& [k, h] : o.on) e.on(k, h);
    for (const auto& [k, t] : o.animate) e.animate(k, t);
}

Element boxed(const ComponentType& type, BoxOptions o, std::vector<Element> children, std::source_location where) {
    Element e;
    e.type = &type;
    e.where = where;
    common(e, o);
    e.children = std::move(children);
    return e;
}

}  // namespace

const ComponentType& root_type() { return component_type<RootNode>(); }
const ComponentType& box_type() { return component_type<BoxNode>(); }

template <Primitive Kind>
const ComponentType& primitive_type() {
    if constexpr (Kind == Primitive::box) return component_type<BoxNode>();
    else if constexpr (Kind == Primitive::column) return component_type<ColumnNode>();
    else if constexpr (Kind == Primitive::row) return component_type<RowNode>();
    else if constexpr (Kind == Primitive::stack) return component_type<StackNode>();
    else if constexpr (Kind == Primitive::grid) return component_type<GridNode>();
    else if constexpr (Kind == Primitive::spacer) return component_type<SpacerNode>();
    else if constexpr (Kind == Primitive::text) return component_type<TextNode>();
    else if constexpr (Kind == Primitive::image) return component_type<ImageNode>();
    else if constexpr (Kind == Primitive::scroll_view) return component_type<ScrollNode>();
    else return component_type<PainterNode>();
}
// Each kind its own function: a program names one without carrying the others.
template const ComponentType& primitive_type<Primitive::box>();
template const ComponentType& primitive_type<Primitive::column>();
template const ComponentType& primitive_type<Primitive::row>();
template const ComponentType& primitive_type<Primitive::stack>();
template const ComponentType& primitive_type<Primitive::grid>();
template const ComponentType& primitive_type<Primitive::spacer>();
template const ComponentType& primitive_type<Primitive::text>();
template const ComponentType& primitive_type<Primitive::image>();
template const ComponentType& primitive_type<Primitive::scroll_view>();
template const ComponentType& primitive_type<Primitive::paint>();

void register_primitives() {
    // Once: a reader asks before each lookup. A name already taken (a program's own type) keeps its type.
    static const bool registered = [] {
        auto& r = registry();
        std::unique_lock g(r.lock);
        for (const ComponentType* t :
             {&root_type(), &primitive_type<Primitive::box>(), &primitive_type<Primitive::column>(), &primitive_type<Primitive::row>(),
              &primitive_type<Primitive::stack>(), &primitive_type<Primitive::grid>(), &primitive_type<Primitive::spacer>(),
              &primitive_type<Primitive::text>(), &primitive_type<Primitive::image>(), &primitive_type<Primitive::scroll_view>(),
              &primitive_type<Primitive::paint>()}) {
            r.types.emplace(std::string(t->name), t);
            if (const auto out = r.left_out.find(t->name); out != r.left_out.end()) r.left_out.erase(out);
        }
        return true;
    }();
    static_cast<void>(registered);
}

const ComponentType* find_type(std::string_view name) {
    auto& r = registry();
    std::shared_lock g(r.lock);
    auto it = r.types.find(name);
    return it == r.types.end() ? nullptr : it->second;
}

void register_type(const ComponentType& type) {
    auto& r = registry();
    std::unique_lock g(r.lock);
    r.types.insert_or_assign(std::string(type.name), &type);
    if (const auto out = r.left_out.find(type.name); out != r.left_out.end()) r.left_out.erase(out);
}

void leave_out(std::string_view name) {
    auto& r = registry();
    std::unique_lock g(r.lock);
    if (!r.types.contains(name)) r.left_out.emplace(name);
}

std::string left_out(std::string_view name) {
    {
        auto& r = registry();
        std::shared_lock g(r.lock);
        if (!r.left_out.contains(name)) return {};
    }
    std::string builder;  // the script's name for it: `date_picker` → `datePicker`
    for (std::size_t at = 0; at < name.size(); ++at)
        if (name[at] == '_' && at + 1 < name.size()) builder += static_cast<char>(std::toupper(static_cast<unsigned char>(name[++at])));
        else builder += name[at];
    if (std::ranges::contains(primitive_type_names, name))
        return std::format("`{}` is a primitive this program does not carry: it registered only the primitives it names "
                           "(omui::register_primitives_named, or its scripts' imports: closure.json says which). Name it there — "
                           "in a script, import {{ {} }} from \"openmui\" — and build again; a program that reads view documents "
                           "registers them all (omui::register_primitives())",
                           name, builder);
    return std::format("`{}` is a component this program does not carry: its build keeps the components its scripts name "
                       "(closure.json beside the build's outputs says which, and from where). Name it in a script — "
                       "import {{ {} }} from \"openmui\" — and build again, or list it in omui.config.ts's generation.components",
                       name, builder);
}

std::vector<const ComponentType*> registered_types() {
    std::vector<const ComponentType*> out;
    auto& r = registry();
    std::shared_lock g(r.lock);
    for (const auto& [name, type] : r.types) out.push_back(type);
    std::ranges::sort(out, {}, &ComponentType::name);
    return out;
}

Value component_catalog() {
    Value components(Value::Map{});
    for (const ComponentType* t : registered_types()) {
        if (t->name == "root") continue;
        Value c(Value::Map{});
        c.set("role", spec::name(t->contract ? t->contract->role : t->role));
        Value props(Value::Map{}), events(Value::Map{}), actions(Value::Map{});
        if (const spec::ContractInfo* k = t->contract) {
            for (const spec::PropInfo& p : k->props) {
                Value x(Value::Map{});
                x.set("type", spec::name(p.type)).set("bindable", p.bindable);
                if (!p.values.empty()) {
                    Value::List values;
                    for (std::string_view v : p.values) values.emplace_back(v);
                    x.set("values", Value(std::move(values)));
                }
                if (!p.doc.empty()) x.set("doc", p.doc);
                props.set(p.name, std::move(x));
            }
            for (const spec::EventInfo& e : k->events) {
                Value args(Value::Map{});
                for (const spec::ArgInfo& a : e.args) args.set(a.name, a.type);
                events.set(e.name, Value(Value::Map{}).set("args", std::move(args)));
            }
            for (const spec::ActionSpec& a : k->actions) actions.set(a.name, Value(Value::Map{}).set("effect", spec::name(a.effect)));
            if (!k->doc.empty()) c.set("doc", k->doc);
        }
        // `spec`: its contract is the spec's registry's (a Core component), so a script using it is portable (D-157).
        const bool core = t->contract && std::ranges::contains(spec::catalog::core, t->contract);
        c.set("contract", t->contract != nullptr).set("spec", core).set("props", std::move(props)).set("events", std::move(events)).set("actions", std::move(actions));
        components.set(t->name, std::move(c));
    }
    Value common(Value::List{}), common_events(Value::List{});
    for (std::string_view p : runtime_properties()) common.list()->emplace_back(p);
    for (std::string_view e : runtime_events()) common_events.list()->emplace_back(e);
    Value out(Value::Map{});
    out.set("components", std::move(components)).set("properties", std::move(common)).set("events", std::move(common_events));
    return out;
}

Element box(BoxOptions o, std::vector<Element> children, std::source_location where) {
    return boxed(component_type<BoxNode>(), std::move(o), std::move(children), where);
}
Element column(BoxOptions o, std::vector<Element> children, std::source_location where) {
    return boxed(component_type<ColumnNode>(), std::move(o), std::move(children), where);
}
Element row(BoxOptions o, std::vector<Element> children, std::source_location where) {
    return boxed(component_type<RowNode>(), std::move(o), std::move(children), where);
}
Element stack(BoxOptions o, std::vector<Element> children, std::source_location where) {
    return boxed(component_type<StackNode>(), std::move(o), std::move(children), where);
}
Element grid(BoxOptions o, std::string columns, std::vector<Element> children, std::source_location where) {
    Element e = boxed(component_type<GridNode>(), std::move(o), std::move(children), where);
    put(e, "columns", columns);
    return e;
}
Element spacer(float grow, std::source_location where) {
    Element e;
    e.type = &component_type<SpacerNode>();
    e.where = where;
    if (grow != 1) e.prop("grow", Source{Value(grow), {}, {}});
    return e;
}

Element text(TextOptions o, std::source_location where) {
    Element e;
    e.type = &component_type<TextNode>();
    e.where = where;
    e.id = o.id;
    e.prop("text", o.text);
    if (o.style != "body") put(e, "style", o.style);
    if (o.heading > 0) e.prop("role", Source{Value("heading"), {}, {}}).prop("level", Source{Value(std::clamp(o.heading, 1, 6)), {}, {}});
    e.prop("color", o.color);
    put(e, "align", o.align);
    if (!o.wrap) e.prop("wrap", Source{Value(false), {}, {}});
    if (o.max_lines) e.prop("max_lines", Source{Value(o.max_lines), {}, {}});
    if (o.selectable) e.prop("selectable", Source{Value(*o.selectable), {}, {}});
    put(e, "origin", o.origin);
    e.prop("size", o.size).prop("weight", o.weight);
    e.prop("width", o.width).prop("max_width", o.max_width);
    e.prop("grow", o.grow).prop("opacity", o.opacity);
    for (const auto& [k, t] : o.animate) e.animate(k, t);
    return e;
}

Element image(ImageOptions o, std::source_location where) {
    Element e;
    e.type = &component_type<ImageNode>();
    e.where = where;
    e.id = o.id;
    put(e, "source", o.source);
    put(e, "alt", o.alt);
    if (o.fit != "contain") put(e, "fit", o.fit);
    e.prop("width", o.width).prop("height", o.height);
    e.prop("radius", o.radius).prop("opacity", o.opacity);
    return e;
}

Element scroll(ScrollOptions o, std::vector<Element> children, std::source_location where) {
    Element e;
    e.type = &component_type<ScrollNode>();
    e.where = where;
    e.id = o.id;
    if (o.horizontal) e.prop("horizontal", Source{Value(true), {}, {}});
    if (!o.vertical) e.prop("vertical", Source{Value(false), {}, {}});
    e.prop("x", o.x).prop("y", o.y);
    e.prop("width", o.width).prop("height", o.height).prop("max_height", o.max_height);
    e.prop("grow", o.grow).prop("gap", o.gap).prop("padding", o.padding).prop("background", o.background);
    put(e, "label", o.label);
    e.children = std::move(children);
    return e;
}

Element painter(PaintOptions o, std::source_location where) {
    Element e;
    e.type = &component_type<PainterNode>();
    e.where = where;
    e.id = o.id;
    e.prop("width", o.width).prop("height", o.height).prop("grow", o.grow);
    if (o.role != Role::canvas) put(e, "role", spec::name(o.role));
    put(e, "label", o.label);
    if (o.focusable) e.prop("focusable", Source{Value(true), {}, {}});
    for (const auto& [k, h] : o.on) e.on(k, h);
    e.configure = [draw = std::move(o.paint), handle = std::move(o.on_event), leaves = std::move(o.device_leaves)](void* p) {
        auto* node = static_cast<PainterNode*>(p);
        node->draw = draw;
        node->handle = handle;
        node->leaves = leaves;
    };
    return e;
}

}  // namespace omui
