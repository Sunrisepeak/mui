module omui.ui.base;

import std;
import omui.core;
import omui.view;
import mlibs.log;

namespace omui {

namespace {

constexpr float tree_row = 30, tree_indent = 18, tree_pad = 6, tree_corner = 6;
constexpr float tree_mark = 18;                  // the room of the mark that opens a row, before its icon and label
constexpr float tree_icon = 18, tree_gap = 6;    // an icon's side; between an icon, a label and a note
constexpr float tree_dot = 7;
constexpr float tree_slop = 4;          // the travel after which a press on a row that drags is a drag
constexpr float tree_edge = 0.75f;      // rows from the top or the bottom within which a drag scrolls
constexpr float tree_stride = 0.25f;    // rows one step of that scrolls
constexpr double tree_step = 1.0 / 60;  // seconds between those steps
constexpr double tree_rest = 0.6;       // seconds a drag rests on a closed row before it opens
constexpr float grid_head = 36, grid_row = 34, grid_pad = 12;
constexpr float grid_narrowest = 48;  // a column dragged narrower stops here
constexpr float grid_grab = 4;        // how near a header's edge the pointer takes it
constexpr float grid_rubber = 16;     // dragged past the narrowest, drawn at most this much narrower (rubber band)

// A chevron pointing right, or down when open, centred at c. It is one part per row (`chevron`, the row's key)
// drawn pointing right under a quarter turn when open, so a change of state turns it about its centre rather than
// sliding its corners (component quality B6).
void tree_chevron(PaintContext& ctx, std::string_view key, Point c, bool down, Color color) {
    const float s = ctx.theme.scaled(8);
    ctx.part({.role = "chevron", .id = key, .allocation = {c.x - s / 2, c.y - s / 2, s, s}}, [&] {
        ctx.list.push_transform(Affine::translate(c.x, c.y) * mrender::rotate(down ? std::numbers::pi_v<float> / 2 : 0.0f));
        mrender::Path p;
        p.move_to({-s / 4, -s / 2}).line_to({s / 4, 0}).line_to({-s / 4, s / 2});
        mrender::StrokeStyle st;
        st.width = 1.6f;
        st.cap = mrender::LineCap::round;
        st.join = mrender::LineJoin::round;
        ctx.list.stroke_path(p, st, mrender::Paint::solid(color));
        ctx.list.pop_transform();
    });
}

// A small triangle, up or down, centred at c (a column's sort): a part (`sort`, the column's field) always drawn
// pointing up, under a half turn when down, so a change of direction turns it about its centre (component quality B6).
void triangle(PaintContext& ctx, std::string_view field, Point c, bool up, Color color) {
    const float w = 7, h = 4.5f;
    ctx.part({.role = "sort", .id = field, .allocation = {c.x - w / 2, c.y - w / 2, w, w}}, [&] {
        ctx.list.push_transform(Affine::translate(c.x, c.y) * (up ? Affine{} : Affine::scale(-1, -1)));
        mrender::Path p;
        p.move_to({-w / 2, h / 2}).line_to({w / 2, h / 2}).line_to({0, -h / 2}).close();
        ctx.list.fill_path(p, mrender::FillRule::nonzero, mrender::Paint::solid(color));
        ctx.list.pop_transform();
    });
}

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    return out;
}

// How two cells order: numbers by value, text without regard to case, nothing last.
int compare(const Value& a, const Value& b) {
    if (a.is_null() || b.is_null()) return a.is_null() == b.is_null() ? 0 : a.is_null() ? 1 : -1;
    if (a.is_number() && b.is_number()) return a.as_double() < b.as_double() ? -1 : a.as_double() > b.as_double() ? 1 : 0;
    const std::string x = lower(DataGrid::text_of(a)), y = lower(DataGrid::text_of(b));
    return x < y ? -1 : x > y ? 1 : 0;
}

// A row's field as text ("" none).
std::string_view field_of(const Row& row, std::string_view name) {
    const Value* value = row.fields.get(name);
    return value ? value->as_string() : std::string_view();
}

Value list_of(std::span<const std::string> texts) {
    Value::List out;
    for (const std::string& text : texts) out.emplace_back(text);
    return Value(std::move(out));
}

std::vector<std::string> strings_of(const Value& v) {
    std::vector<std::string> out;
    if (const Value::List* l = v.list())
        for (const Value& x : *l) out.emplace_back(x.as_string());
    return out;
}

}  // namespace

// ── tree view ──

TreeView::~TreeView() {
    if (attached()) stop_timers();
}

void TreeView::bind_model() {
    model_ = props.model.empty() ? nullptr : &services().model(props.model);
    if (const Value::List* given = props.rows.list()) {
        model_ = &own_;
        std::vector<Row> rows;
        rows.reserve(given->size());
        for (const Value& row : *given)
            if (const Value* key = row.get("key")) rows.push_back({std::string(key->as_string()), row});
        own_.clear();
        if (const auto taken = own_.push(std::move(rows)); !taken) mlibs::log::warn("tree_view: its rows are not taken: {}", taken.error().text());
    }
    // The model's revision is a signal: a change of its rows shows and states them again.
    watch_ = Watch([this] {
        if (model_) (void)model_->revision();
        untracked([this] {
            dirty();
        });
    });
}

void TreeView::mounted() {
    bind_model();
}

void TreeView::dirty() {
    dirty_ = true;
    if (!attached()) return;
    services().invalidate_layout(node());
    services().invalidate_semantics(node());
}

void TreeView::prop_changed(TreeViewProp p) {
    if (!attached()) return;
    if (p == TreeViewProp::model || p == TreeViewProp::rows) bind_model();
    dirty();
    if (p == TreeViewProp::value || (owed_ && line_of(props.value))) reveal(props.value);  // chosen elsewhere: shown here
}

void TreeView::reveal(std::string_view key) {
    for (std::string up = parent_of(key); !up.empty() && !is_open(up); up = parent_of(up)) {
        auto open = props.expanded;
        open.push_back(up);
        write_expanded(open);
        emit_toggled(up, true);
        dirty();
    }
    const auto line = line_of(key);
    owed_ = !line && !key.empty();
    if (line) show(*line);
}

std::string TreeView::label_of(std::size_t row) const {
    const Row& r = model_->at(row);
    for (const char* k : {"label", "title", "name"})
        if (const Value* v = r.fields.get(k); v && !v->as_string().empty()) return std::string(v->as_string());
    return r.key;
}

std::string TreeView::parent_of(std::string_view key) const {
    if (!model_) return {};
    const auto i = model_->find(key);
    if (!i) return {};
    const Value* p = model_->at(*i).fields.get("parent");
    return p ? std::string(p->as_string()) : std::string();
}

bool TreeView::is_open(std::string_view key) const { return std::ranges::find(props.expanded, key) != props.expanded.end(); }

bool TreeView::chosen(std::string_view key) const { return props.multiple ? std::ranges::contains(props.selected, key) : key == props.value; }

TreeView::Metrics TreeView::metrics(const Theme& theme) const noexcept {
    return {.row = theme.scaled(tree_row), .indent = theme.scaled(tree_indent), .pad = theme.scaled(tree_pad), .icon = theme.scaled(tree_icon),
            .dot = theme.scaled(tree_dot), .corner = theme.scaled(tree_corner)};
}

const std::vector<TreeView::Line>& TreeView::lines() const {
    if (!dirty_) return lines_;
    dirty_ = false;
    lines_.clear();
    kids_.clear();
    if (!model_) return lines_;
    for (std::size_t i = 0; i < model_->size(); ++i) {
        const Value* p = model_->at(i).fields.get("parent");
        std::string parent = p ? std::string(p->as_string()) : std::string();
        if (!parent.empty() && !model_->find(parent)) parent.clear();  // a parent not there: a root
        kids_[parent].push_back(i);
    }
    const std::unordered_set<std::string_view> opened(props.expanded.begin(), props.expanded.end());
    // Depth first, the open ones' children under them (a cycle goes no deeper than it came).
    auto walk = [&](auto& self, const std::string& parent, int depth) -> void {
        const auto it = kids_.find(parent);
        if (it == kids_.end() || depth > 64) return;
        for (const std::size_t r : it->second) {
            const std::string& key = model_->at(r).key;
            const bool parenting = has_children(r), open = parenting && opened.contains(key);
            lines_.push_back({key, r, depth, parenting, open});
            if (open) self(self, key, depth + 1);
        }
    };
    walk(walk, std::string(), 0);
    return lines_;
}

bool TreeView::has_children(std::string_view key) const {
    (void)lines();
    const auto row = model_ ? model_->find(key) : std::nullopt;
    return row && has_children(*row);
}

// Its rows are here, or it says that it has some.
bool TreeView::has_children(std::size_t row) const {
    const Value* said = model_->at(row).fields.get("children");
    return kids_.contains(model_->at(row).key) || (said && said->is_number() && said->as_double() > 0);
}

std::optional<std::size_t> TreeView::line_of(std::string_view key) const {
    const auto& ls = lines();
    for (std::size_t i = 0; i < ls.size(); ++i)
        if (ls[i].key == key) return i;
    return std::nullopt;
}

Size TreeView::measure(MeasureContext& m, std::optional<float> width, std::optional<float> height, mlibs::layout::Available aw, mlibs::layout::Available) {
    const float rows = static_cast<float>(lines().size());
    const Metrics at = metrics(m.services.theme());
    return {width.value_or(aw.is_definite() ? aw.value : 280.0f), height.value_or(std::min(rows, 12.0f) * at.row + 2 * at.pad)};
}

void TreeView::show(std::size_t line) {
    const Metrics at = metrics();
    const float top = at.pad + static_cast<float>(line) * at.row, view = size_.height;
    if (view <= 0) return;
    if (top < offset_) offset_ = top - at.pad;
    else if (top + at.row > offset_ + view) offset_ = top + at.row + at.pad - view;
    offset_ = std::max(0.0f, offset_);
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

void TreeView::paint(PaintContext& ctx) const {
    const Theme& th = ctx.theme;
    size_ = ctx.size;
    const auto& ls = lines();
    const Rect box{0, 0, ctx.size.width, ctx.size.height};
    const Metrics at = metrics(th);
    const float half = th.scaled(tree_mark) / 3, gap = th.scaled(tree_gap);  // to the middle of the mark that opens a row
    ctx.list.push_clip(box);
    const std::size_t from = static_cast<std::size_t>(std::max(0.0f, (offset_ - at.pad) / at.row));
    const std::size_t to = std::min(ls.size(), static_cast<std::size_t>((offset_ + ctx.size.height) / at.row) + 1);
    if (drawn_.size() < to - std::min(from, to)) drawn_.resize(to - std::min(from, to));
    // The indent guides: a hairline under each level's chevron down its children. The one holding the row under
    // the pointer (else the chosen one) is drawn darker, from its first child to its last (B6).
    const auto focus = hover_ >= 0 ? std::optional<std::size_t>(static_cast<std::size_t>(hover_)) : line_of(props.value);
    std::size_t lit_from = 1, lit_to = 0;
    int lit_level = 0;
    if (focus && *focus < ls.size() && ls[*focus].depth > 0) {
        lit_level = ls[*focus].depth - 1;
        lit_from = lit_to = *focus;
        while (lit_from > 0 && ls[lit_from - 1].depth > lit_level) --lit_from;
        while (lit_to + 1 < ls.size() && ls[lit_to + 1].depth > lit_level) ++lit_to;
    }
    for (std::size_t i = from; i < to; ++i) {
        const Line& l = ls[i];
        const Rect r{at.pad, at.pad + static_cast<float>(i) * at.row - offset_, ctx.size.width - 2 * at.pad, at.row};
        const bool held = chosen(l.key), gone = carried_ && std::ranges::contains(carried_->keys, l.key);  // on its way elsewhere
        const float x = r.x + half + static_cast<float>(l.depth) * at.indent;
        // The row (its fill, guides and label) is a part by its key: rows opened under it arrive one by one and those
        // below move down (`default.rows`; component quality B6). Its chevron is a part of its own, drawn after.
        ctx.part({.role = "row", .id = l.key, .allocation = r}, [&] {
            if (held) ctx.list.fill_round_rect(r, CornerRadii::all(at.corner), mrender::Paint::solid(th.color("accent_subtle")));
            else if (hover_ == static_cast<int>(i)) ctx.list.fill_round_rect(r, CornerRadii::all(at.corner), mrender::Paint::solid(th.color("surface_variant")));
            for (int level = 0; level < l.depth; ++level) {
                const bool lit = level == lit_level && i >= lit_from && i <= lit_to;
                const float gx = std::round(r.x + 2 * half + static_cast<float>(level) * at.indent);
                ctx.list.fill_rect({gx, r.y, 1, at.row}, th.color(lit ? "border_strong" : "border"));
            }
            const Row& row = model_->at(l.row);
            Drawn& drawn = drawn_[i - from];
            const Color c = gone ? th.color("text_muted") : held ? th.color("accent") : th.color("text"), quiet = held && !gone ? c : th.color("text_muted");
            float left = x + th.scaled(tree_mark), right = r.right() - th.scaled(4);
            // An icon the style has not: a dot, so the labels stay in line.
            if (const std::string_view icon = field_of(row, "icon"); !icon.empty() && (drawn.icon.set(th, icon) || drawn.icon.set(th, "dot"))) {
                drawn.icon.paint(ctx, {left, std::round(r.center().y - at.icon / 2), at.icon, at.icon}, quiet);
                left += at.icon + gap;
            }
            if (const Value* dots = row.fields.get("dots"); dots && dots->list())
                for (const Value& dot : *dots->list()) {
                    if (right - at.dot < left) break;
                    const Color ink = dot.is_number() ? agent_ink(th, static_cast<std::size_t>(std::max(0.0, dot.as_double()))) : th.color(dot.as_string(), th.color("text_muted"));
                    ctx.list.fill_round_rect({right - at.dot, r.center().y - at.dot / 2, at.dot, at.dot}, CornerRadii::all(at.dot / 2), mrender::Paint::solid(ink));
                    right -= at.dot + gap / 2;
                }
            drawn.label.set_style("body");
            drawn.label.set_max_lines(1);
            drawn.label.set_text(label_of(l.row));
            // The note where the label leaves it room whole: a label is never cut for it.
            if (const std::string_view said = field_of(row, "note"); !said.empty()) {
                drawn.note.set_style("caption");
                drawn.note.set_max_lines(1);
                drawn.note.set_text(std::string(said));
                const Size note = drawn.note.measure(ctx.services, quiet), whole = drawn.label.measure(ctx.services, c);
                if (left + whole.width + 2 * gap + note.width <= right) {
                    drawn.note.paint(ctx, {right - note.width, r.center().y - note.height / 2}, quiet);
                    right -= note.width + gap;
                }
            }
            const Size t = drawn.label.measure(ctx.services, c, std::max(0.0f, right - left));
            drawn.label.paint(ctx, {left, r.center().y - t.height / 2}, c);
        });
        if (l.parent) tree_chevron(ctx, l.key, {x + half, r.center().y}, l.open, th.color("text_muted"));
    }
    ctx.list.pop_clip();
}

void TreeView::paint_over(PaintContext& ctx) const {
    // Where what is carried would go: an outline around the row it would go into, else a line at the row's depth.
    if (carried_ && !carried_->where.empty()) {
        const Metrics at = metrics(ctx.theme);
        const auto line = carried_->onto.empty() ? std::nullopt : line_of(carried_->onto);
        const mrender::Paint ink = mrender::Paint::solid(ctx.theme.color("accent"));
        if (line && carried_->where == "into") {
            const Rect r{at.pad, at.pad + static_cast<float>(*line) * at.row - offset_, ctx.size.width - 2 * at.pad, at.row};
            ctx.part({.role = "drop", .id = "drop", .allocation = r}, [&] { ctx.list.stroke_round_rect(r, CornerRadii::all(at.corner), 1.5f, ink); });
        } else {
            const std::size_t under = line ? *line + (carried_->where == "after" ? 1 : 0) : lines().size();
            const int depth = line ? lines()[*line].depth : 0;
            const float x = at.pad + ctx.theme.scaled(tree_mark) / 3 + static_cast<float>(depth) * at.indent;
            const float y = std::clamp(at.pad + static_cast<float>(under) * at.row - offset_, 3.0f, std::max(3.0f, ctx.size.height - 3));
            const Rect r{x - 3, y - 3, ctx.size.width - at.pad - x + 3, 6};
            ctx.part({.role = "drop", .id = "drop", .allocation = r}, [&] {
                ctx.list.stroke_round_rect({x - 2, y - 2, 4, 4}, CornerRadii::all(2), 1.5f, ink);
                ctx.list.fill_round_rect({x + 2, y - 1, std::max(0.0f, r.right() - x - 2), 2}, CornerRadii::all(1), ink);
            });
        }
    }
    if (!(ctx.state.focused && ctx.state.focus_visible)) return;
    if (const auto i = line_of(props.value)) {
        const Metrics at = metrics(ctx.theme);
        const Rect r{at.pad, at.pad + static_cast<float>(*i) * at.row - offset_, ctx.size.width - 2 * at.pad, at.row};
        parts::focus_ring(ctx, r, CornerRadii::all(at.corner));
    } else parts::focus_ring(ctx, {0, 0, ctx.size.width, ctx.size.height}, CornerRadii::all(6));
}

void TreeView::hover(int line) {
    if (line == hover_) return;
    hover_ = line;
    const auto& ls = lines();
    emit_hovered(line >= 0 && line < static_cast<int>(ls.size()) ? ls[static_cast<std::size_t>(line)].key : std::string());
    services().invalidate_paint(node());
}

bool TreeView::on_event(EventContext& ctx, const InputEvent& e) {
    const Metrics at = metrics();
    if (const auto* w = std::get_if<WheelEvent>(&e)) {
        const float total = at.pad * 2 + static_cast<float>(lines().size()) * at.row;
        offset_ = std::clamp(offset_ + w->delta.y, 0.0f, std::max(0.0f, total - size_.height));
        ctx.repaint();
        services().invalidate_semantics(node());
        if (carried_ && !carried_->keys.empty()) aim();
        return true;
    }
    if (const auto* k = std::get_if<KeyEvent>(&e)) {
        if (!carried_ || carried_->keys.empty() || k->key != Key::escape || k->kind != KeyKind::down) return false;
        // Given up: nothing is said, and the release that follows is no press.
        stop_timers();
        carried_->keys.clear(), carried_->onto.clear(), carried_->where.clear();
        carried_->left = true;
        ctx.repaint();
        return true;
    }
    const auto* p = std::get_if<PointerEvent>(&e);
    if (!p) return false;
    if (carried_) {
        if (p->kind == PointerKind::cancel || p->kind == PointerKind::down) {
            settle();
        } else if (p->kind == PointerKind::move) {
            if (carried_->left) return true;
            carried_->at = ctx.local;
            if (carried_->keys.empty() && std::hypot(ctx.local.x - carried_->from.x, ctx.local.y - carried_->from.y) > tree_slop) {
                carried_->keys = carried_with(carried_->key);
                services().focus(node());  // Escape comes here
                hover(-1);
            }
            if (!carried_->keys.empty()) {
                aim();
                return true;
            }
        } else if (p->kind == PointerKind::up) {
            const Carried was = *carried_;
            settle();
            if (was.left) return true;
            if (!was.keys.empty()) {  // let go: said; else a press, and what a press does
                if (!was.where.empty()) (void)services().perform(node(), "drop", Value{}.set("key", was.key).set("onto", was.onto).set("where", was.where));
                return true;
            }
        }
    }
    const auto& ls = lines();
    const float y = ctx.local.y + offset_ - at.pad;
    int over = y >= 0 && ctx.local.x >= 0 && ctx.local.x < size_.width ? static_cast<int>(y / at.row) : -1;
    if (over >= static_cast<int>(ls.size()) || p->kind == PointerKind::leave) over = -1;
    hover(over);
    // What a menu is asked on is what it is about: a row outside the choice becomes it.
    if (p->kind == PointerKind::down && over >= 0 && p->type == PointerType::mouse && p->button == MouseButton::right)
        if (const std::string key = ls[static_cast<std::size_t>(over)].key; !chosen(key)) (void)services().perform(node(), "set_value", Value{}.set("value", key));
    const float mark = services().theme().scaled(tree_mark);
    const auto on_chevron = [&](const Line& l) {
        const float toggle = at.pad + mark / 3 + static_cast<float>(l.depth) * at.indent;
        return l.parent && ctx.local.x >= toggle - 4 && ctx.local.x <= toggle + mark - 2;
    };
    // A press on a row that drags may become a drag (the mouse and a pen; a finger's travel scrolls).
    if (p->kind == PointerKind::down && over >= 0 && p->type != PointerType::touch && (p->type != PointerType::mouse || p->button == MouseButton::left)) {
        const Line& l = ls[static_cast<std::size_t>(over)];
        if (!on_chevron(l) && flag(l.key, "drag", false)) {
            carried_ = Carried{.key = l.key, .from = ctx.local, .at = ctx.local, .keys = {}, .onto = {}, .where = {}};
            services().capture_pointer(node());
        }
    }
    if (p->kind != PointerKind::up || over < 0 || (p->type == PointerType::mouse && p->button != MouseButton::left)) return p->kind == PointerKind::down && over >= 0;
    const Line l = ls[static_cast<std::size_t>(over)];  // a copy: what follows may make the lines again
    // On its chevron: open or close it. Else: choose it (twice: activate it), with others where several may be.
    if (on_chevron(l))
        (void)services().perform(node(), "set_expanded", Value{}.set("key", l.key).set("open", !l.open));
    else if (props.multiple && (p->mods.has(Modifier::shift) || p->mods.has(Modifier::ctrl) || p->mods.has(Modifier::meta))) {
        // Shift: the rows up to it; Ctrl: it added, or taken out.
        std::vector<std::string> keys = p->mods.has(Modifier::shift) ? through(l.key) : props.selected;
        if (!p->mods.has(Modifier::shift) && std::erase(keys, l.key) == 0) keys.push_back(l.key);
        (void)services().perform(node(), "set_selected", Value{}.set("keys", list_of(keys)));
    } else {
        (void)services().perform(node(), "set_value", Value{}.set("value", l.key));
        if (p->clicks >= 2) emit_activated(l.key);
    }
    services().focus(node());
    return true;
}

bool TreeView::flag(std::string_view key, std::string_view field, bool unsaid) const {
    const auto row = model_ ? model_->find(key) : std::nullopt;
    if (!row) return unsaid;
    const Value* said = model_->at(*row).fields.get(field);
    return said && said->type() == Value::Type::boolean ? said->as_bool() : unsaid;
}

bool TreeView::within(std::string_view key, std::span<const std::string> of) const {
    std::string up(key);
    for (int depth = 0; !up.empty() && depth <= 64; up = parent_of(up), ++depth)
        if (std::ranges::contains(of, up)) return true;
    return false;
}

// A chosen row takes the other chosen rows that drag with it.
std::vector<std::string> TreeView::carried_with(const std::string& key) const {
    if (!props.multiple || !chosen(key)) return {key};
    std::vector<std::string> out;
    for (const std::string& each : props.selected)
        if (each == key || flag(each, "drag", false)) out.push_back(each);
    return out;
}

// Into a row that takes others: its middle — and all below its top quarter where it is open, what is under it being
// inside it; else before or after it, by the half the pointer is in. Below the last row: the end of the top. Never into
// what is carried.
void TreeView::aim() {
    Carried& c = *carried_;
    const Metrics at = metrics();
    const auto& ls = lines();
    std::string onto, where;
    const float y = c.at.y + offset_ - at.pad;
    if (!ls.empty() && c.at.x >= 0 && c.at.x < size_.width && c.at.y >= 0 && c.at.y < size_.height) {
        if (y >= static_cast<float>(ls.size()) * at.row) {
            where = "into";
        } else {
            const float row = std::max(0.0f, y) / at.row;
            const Line& l = ls[static_cast<std::size_t>(row)];
            const float part = row - std::floor(row);
            const bool into = flag(l.key, "into", l.parent), beside = flag(l.key, "beside", true);
            if (into && (!beside || (part >= 0.25f && (part <= 0.75f || l.open)))) where = "into";
            else if (beside) where = part < (into ? 0.25f : 0.5f) ? "before" : "after";
            if (!where.empty() && !within(l.key, c.keys)) onto = l.key;
            else where.clear();
        }
    }
    if (onto != c.onto || where != c.where) {
        c.onto = onto, c.where = where;
        if (c.opening) services().cancel(c.opening), c.opening = 0;
        if (where == "into" && !onto.empty() && has_children(onto) && !is_open(onto))
            c.opening = services().after(seconds(tree_rest), [this] {
                if (!carried_) return;
                carried_->opening = 0;
                (void)set_open(carried_->onto, true);
                aim();
            });
    }
    near_edge();
    services().invalidate_paint(node());
}

void TreeView::near_edge() {
    const Metrics at = metrics();
    const float most = std::max(0.0f, at.pad * 2 + static_cast<float>(lines().size()) * at.row - size_.height), near = tree_edge * at.row;
    const Point where = carried_->at;
    const float way = where.x < 0 || where.x >= size_.width ? 0.0f : where.y < near && offset_ > 0 ? -1.0f : where.y > size_.height - near && offset_ < most ? 1.0f : 0.0f;
    if (way == 0 || carried_->scrolling) return;
    carried_->scrolling = services().after(seconds(tree_step), [this, way, most] {
        if (!carried_) return;
        carried_->scrolling = 0;
        offset_ = std::clamp(offset_ + way * tree_stride * metrics().row, 0.0f, most);
        services().invalidate_semantics(node());
        aim();
    });
}

void TreeView::stop_timers() {
    if (!carried_) return;
    if (carried_->opening) services().cancel(std::exchange(carried_->opening, 0));
    if (carried_->scrolling) services().cancel(std::exchange(carried_->scrolling, 0));
}

void TreeView::settle() {
    if (!carried_) return;
    stop_timers();
    carried_.reset();
    services().release_pointer();
    services().invalidate_paint(node());
}

std::vector<std::string> TreeView::held_items() const {
    if (!carried_) return {};
    return carried_->keys.empty() ? std::vector<std::string>{carried_->key} : carried_->keys;
}

ActResult TreeView::drop(ActContext&, const DropArgs& args) {
    const std::string key(args.key.as_string()), onto(args.onto.as_string()), where(args.where.as_string());
    if (!model_ || !model_->find(key)) return ActResult::fail(std::format("no row `{}`", key));
    if (!flag(key, "drag", false)) return ActResult::fail(std::format("`{}` is not dragged (its row says no `drag`)", key));
    if (where != "before" && where != "into" && where != "after") return ActResult::fail("`where` is before, into or after");
    if (!onto.empty() && !model_->find(onto)) return ActResult::fail(std::format("no row `{}`", onto));
    if (onto.empty() && where != "into") return ActResult::fail("beside which row: `onto` names none (`into` with it empty is the end of the top)");
    if (!onto.empty() && within(onto, carried_with(key))) return ActResult::fail(std::format("`{}` is what is dragged, or is inside it", onto));
    // What the pointer cannot drop there, a request cannot either.
    if (!onto.empty() && where == "into" && !flag(onto, "into", has_children(onto)))
        return ActResult::fail(std::format("`{}` takes nothing into it: drop `before` or `after` it, or into a row that does", onto));
    if (!onto.empty() && where != "into" && !flag(onto, "beside", true))
        return ActResult::fail(std::format("nothing goes beside `{}`: drop `into` it, or beside another row", onto));
    emit_dropped(key, onto, where);
    return ActResult::done();
}

ActResult TreeView::choose(std::string key) {
    if (!key.empty() && (!model_ || !model_->find(key))) return ActResult::fail(std::format("no row `{}`", key));
    const std::string old = props.value;
    reveal(key);  // a row inside closed ones: they open, so it is shown
    std::vector<std::string> only;
    if (props.multiple && !key.empty()) only.push_back(key);
    const std::vector<std::string> were = props.selected;
    if (key != props.value || only != were) {
        if (only != were) write_selected(only);
        write_value(key);
        emit_changed(key);
    }
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
    if (were.size() > 1) return ActResult::done(Value(props.value)).undo_by("set_selected", Value{}.set("keys", list_of(were)));
    return ActResult::done(Value(props.value)).undo_by("set_value", Value{}.set("value", old));
}

ActResult TreeView::choose_all(std::vector<std::string> keys) {
    if (!props.multiple) return ActResult::fail("one row at a time (it is not `multiple`): set_value chooses it");
    for (const std::string& key : keys)
        if (!model_ || !model_->find(key)) return ActResult::fail(std::format("no row `{}`", key));
    const std::vector<std::string> were = props.selected;
    const std::string last = keys.empty() ? std::string() : keys.back();
    if (!last.empty()) reveal(last);
    if (keys != were || last != props.value) {
        write_selected(keys);
        write_value(last);
        emit_changed(last);
    }
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
    return ActResult::done(list_of(keys)).undo_by("set_selected", Value{}.set("keys", list_of(were)));
}

std::vector<std::string> TreeView::through(std::string_view key) const {
    const auto to = line_of(key), first = line_of(props.selected.empty() ? props.value : props.selected.front());
    std::vector<std::string> out;
    if (!to) return out;
    for (std::size_t line = first.value_or(*to);; line < *to ? ++line : --line) {
        out.push_back(lines()[line].key);
        if (line == *to) return out;
    }
}

ActResult TreeView::set_open(std::string key, bool open) {
    if (!model_ || !model_->find(key)) return ActResult::fail(std::format("no row `{}`", key));
    if (!has_children(key)) return ActResult::fail(std::format("`{}` has no rows under it", key));
    const bool was = is_open(key);
    if (open != was) {
        auto keys = props.expanded;
        if (open) keys.push_back(key);
        else std::erase(keys, key);
        write_expanded(keys);
        emit_toggled(key, open);
        dirty();
        // Closed over the chosen row: the closed one is chosen instead.
        if (!open && !props.value.empty() && !line_of(props.value)) (void)choose(key);
    }
    return ActResult::done(Value(open)).undo_by("set_expanded", Value{}.set("key", key).set("open", was));
}

ActResult TreeView::set_value(ActContext&, const Value& value) { return choose(std::string(value.as_string())); }

ActResult TreeView::set_selected(ActContext&, const Value& keys) {
    if (!keys.list()) return ActResult::fail("set_selected takes a list of the rows' keys");
    return choose_all(strings_of(keys));
}

ActResult TreeView::set_expanded(ActContext&, const SetExpandedArgs& args) {
    if (args.open.type() != Value::Type::boolean) return ActResult::fail("set_expanded takes a key and open, true or false");
    return set_open(std::string(args.key.as_string()), args.open.as_bool());
}

ActResult TreeView::next(ActContext&) {
    const auto& ls = lines();
    if (ls.empty()) return ActResult::done();
    const auto i = line_of(props.value);
    return choose(ls[i ? std::min(*i + 1, ls.size() - 1) : 0].key);
}

ActResult TreeView::previous(ActContext&) {
    const auto& ls = lines();
    if (ls.empty()) return ActResult::done();
    const auto i = line_of(props.value);
    return choose(ls[i && *i > 0 ? *i - 1 : 0].key);
}

ActResult TreeView::extend_next(ActContext& ctx) {
    const auto at = line_of(props.value);
    return !props.multiple || !at ? next(ctx) : choose_all(through(lines()[std::min(*at + 1, lines().size() - 1)].key));
}

ActResult TreeView::extend_previous(ActContext& ctx) {
    const auto at = line_of(props.value);
    return !props.multiple || !at ? previous(ctx) : choose_all(through(lines()[*at > 0 ? *at - 1 : 0].key));
}

ActResult TreeView::open(ActContext&) {
    if (props.value.empty() || !has_children(props.value)) return ActResult::done();
    if (!is_open(props.value)) return set_open(props.value, true);
    const auto inside = kids_.find(props.value);
    return inside == kids_.end() ? ActResult::done() : choose(model_->at(inside->second.front()).key);  // open already: to its first child
}

ActResult TreeView::close(ActContext&) {
    if (props.value.empty()) return ActResult::done();
    if (has_children(props.value) && is_open(props.value)) return set_open(props.value, false);
    const std::string up = parent_of(props.value);
    return up.empty() ? ActResult::done() : choose(up);  // closed already: to its parent
}

ActResult TreeView::activate(ActContext&) {
    if (!props.value.empty()) emit_activated(props.value);
    return ActResult::done();
}

spec::SemanticNode TreeView::item(std::string_view path, std::string_view key) const {
    spec::SemanticNode n;
    n.id = std::format("{}/{}", path, key);
    n.role = Role::tree_item;
    const auto row = model_->find(key);
    n.name = row ? label_of(*row) : std::string(key);
    const bool parenting = has_children(key), open = parenting && is_open(key);
    int depth = 0;
    for (std::string up = parent_of(key); !up.empty() && depth < 64; up = parent_of(up)) ++depth;
    const auto inside = kids_.find(std::string(key));
    const Value* said = row ? model_->at(*row).fields.get("children") : nullptr;
    n.value = Value{}.set("level", static_cast<std::int64_t>(depth + 1))
                  .set("children", inside != kids_.end() ? static_cast<std::int64_t>(inside->second.size()) : said && said->is_number() ? static_cast<std::int64_t>(said->as_double()) : 0);
    if (row) {
        if (const std::string_view note = field_of(model_->at(*row), "note"); !note.empty()) n.value.set("note", note);
        if (flag(key, "drag", false)) n.value.set("draggable", true);
        n.description = std::string(field_of(model_->at(*row), "doc"));
    }
    n.states.set(State::selected, chosen(key));
    if (parenting) n.states.set(State::collapsible).set(State::expanded, open);
    const auto line = line_of(key);
    if (line && attached()) {
        const Metrics at = metrics();
        const Rect me = services().bounds(node());
        const float top = at.pad + static_cast<float>(*line) * at.row - offset_;
        n.bounds = spec::Rect{me.x + at.pad, me.y + top, me.width - 2 * at.pad, at.row};
        n.states.set(State::offscreen, top + at.row <= 0 || top >= me.height);
    }
    n.actions.push_back({"activate", Effect::reversible, {}, {}, {}});
    if (parenting) n.actions.push_back({open ? "collapse" : "expand", Effect::reversible, {}, {}, {}});
    return n;
}

void TreeView::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
    node.value = Value{}.set("value", props.value).set("rows", static_cast<std::int64_t>(model_ ? model_->size() : 0));
    if (props.multiple) node.value.set("selected", list_of(props.selected)), node.states.set(State::multiselectable);
}

std::vector<spec::SemanticNode> TreeView::virtual_items(std::string_view path) const {
    std::vector<spec::SemanticNode> out;
    // The rows shown: the open ones' children are; the closed ones' are not.
    for (const Line& l : lines()) out.push_back(item(path, l.key));
    return out;
}

std::optional<spec::SemanticNode> TreeView::virtual_item(std::string_view path, std::string_view key) const {
    if (!model_ || !model_->find(key)) return std::nullopt;
    return item(path, key);  // any row: an agent chooses one inside closed ones, and they open
}

ActResult TreeView::act_item(ActContext& ctx, std::string_view key, std::string_view action) {
    if (action == "activate") {
        ActResult r = choose(std::string(key));
        emit_activated(std::string(key));
        return r;
    }
    if (action == "expand" || action == "collapse") return set_open(std::string(key), action == "expand");
    return act(ctx, action);  // an inverse taken back on the item (S-12): the tree's own action
}

// ── data grid ──

std::string DataGrid::text_of(const Value& v) {
    if (v.is_null()) return {};
    if (v.type() == Value::Type::boolean) return v.as_bool() ? "Yes" : "No";
    if (v.is_number()) {
        const double d = v.as_double();
        if (d == std::floor(d) && std::abs(d) < 1e15) return std::format("{}", static_cast<std::int64_t>(d));
        return std::format("{:.2f}", d);
    }
    if (v.list() || v.map()) return v.json();
    return std::string(v.as_string());
}

void DataGrid::bind_model() {
    model_ = props.model.empty() ? nullptr : &services().model(props.model);
    watch_ = Watch([this] {
        if (model_) (void)model_->revision();
        untracked([this] { dirty(); });
    });
}

void DataGrid::mounted() { bind_model(); }

void DataGrid::dirty() {
    dirty_ = true;
    if (!attached()) return;
    services().invalidate_layout(node());
    services().invalidate_semantics(node());
}

void DataGrid::prop_changed(DataGridProp p) {
    if (!attached()) return;
    if (p == DataGridProp::model) bind_model();
    if (p == DataGridProp::model || p == DataGridProp::sort) dirty();
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

const std::vector<std::size_t>& DataGrid::order() const {
    if (!dirty_) return order_;
    dirty_ = false;
    order_.clear();
    if (!model_) return order_;
    for (std::size_t i = 0; i < model_->size(); ++i) order_.push_back(i);
    if (props.sort.empty()) return order_;
    const bool down = props.sort.starts_with('-');
    const std::string field = down ? props.sort.substr(1) : props.sort;
    std::ranges::stable_sort(order_, [&](std::size_t a, std::size_t b) {
        static const Value none;
        const Value* x = model_->at(a).fields.get(field);
        const Value* y = model_->at(b).fields.get(field);
        const int c = compare(x ? *x : none, y ? *y : none);
        return down ? c > 0 : c < 0;
    });
    return order_;
}

std::string DataGrid::header_of(std::size_t c) const { return c < props.headers.size() ? props.headers[c] : props.fields[c]; }

std::vector<float> DataGrid::column_widths(float width) const {
    std::vector<float> w(props.fields.size(), -1);
    float fixed = 0;
    std::size_t flexible = 0;
    for (std::size_t c = 0; c < w.size(); ++c) {
        float px = 0;
        const std::string_view s = c < props.widths.size() ? std::string_view(props.widths[c]) : std::string_view();
        if (!s.empty() && s != "*" && std::from_chars(s.data(), s.data() + s.size(), px).ec == std::errc{} && px > 0) w[c] = px, fixed += px;
        else ++flexible;
    }
    const float share = flexible ? std::max(60.0f, (width - fixed) / static_cast<float>(flexible)) : 0;
    for (float& x : w)
        if (x < 0) x = share;
    return w;
}

Size DataGrid::measure(MeasureContext&, std::optional<float> width, std::optional<float> height, mlibs::layout::Available aw, mlibs::layout::Available) {
    const float rows = static_cast<float>(order().size());
    return {width.value_or(aw.is_definite() ? aw.value : 480.0f), height.value_or(grid_head + std::min(rows, 10.0f) * grid_row)};
}

bool DataGrid::chosen(std::string_view key) const { return std::ranges::find(props.selected, key) != props.selected.end(); }

void DataGrid::paint(PaintContext& ctx) const {
    const Theme& th = ctx.theme;
    size_ = ctx.size;
    const Rect box{0, 0, ctx.size.width, ctx.size.height};
    const CornerRadii r = CornerRadii::all(th.corner("medium", 8)).fitted(ctx.size);
    ctx.list.push_clip(box, r);
    ctx.list.fill_rect(box, th.color("surface"));
    auto widths = column_widths(ctx.size.width);
    if (resizing_ && edge_ && *edge_ < widths.size()) widths[*edge_] -= past_;
    const auto& ord = order();
    // The rows in view, under the header.
    const std::size_t from = static_cast<std::size_t>(std::max(0.0f, offset_ / grid_row));
    const std::size_t to = std::min(ord.size(), static_cast<std::size_t>((offset_ + ctx.size.height - grid_head) / grid_row) + 1);
    const std::size_t cells = (to - std::min(from, to)) * props.fields.size();
    if (cells_.size() < cells) cells_.resize(cells);
    std::size_t k = 0;
    for (std::size_t i = from; i < to; ++i) {
        const Row& row = model_->at(ord[i]);
        const Rect rr{0, grid_head + static_cast<float>(i) * grid_row - offset_, ctx.size.width, grid_row};
        // The row (its fill and cells) is a part by its key, so a new order moves each row from where it was to where it
        // is (component quality B6), not its text swapped in place; the separator over it stays with the place.
        ctx.part({.role = "row", .id = row.key, .allocation = rr}, [&] {
        if (chosen(row.key)) ctx.list.fill_rect(rr, th.color("accent_subtle"));
        else if (hover_ == static_cast<int>(i)) ctx.list.fill_rect(rr, th.color("surface_variant"));
        float x = 0;
        for (std::size_t c = 0; c < props.fields.size(); ++c) {
            const Value* v = row.fields.get(props.fields[c]);
            parts::Label& l = cells_[k++];
            l.set_style("body");
            l.set_max_lines(1);
            l.set_text(v ? text_of(*v) : std::string());
            const Color tc = chosen(row.key) ? th.color("text") : th.color("text");
            const Size t = l.measure(ctx.services, tc, std::max(0.0f, widths[c] - 2 * grid_pad));
            // Numbers line up on the right.
            const float tx = v && v->is_number() ? x + widths[c] - grid_pad - t.width : x + grid_pad;
            l.paint(ctx, {tx, rr.center().y - t.height / 2}, tc);
            x += widths[c];
        }
        });
        ctx.list.fill_rect({0, rr.bottom() - 1, ctx.size.width, 1}, th.color("border"), mrender::PixelAlign::device);
    }
    // The header over them, each column's name and its sort; once rows have gone under it, it casts the theme's
    // small shadow on them (B6) — at the top, none.
    if (offset_ > 0) parts::shadow(ctx, "sm", {0, 0, ctx.size.width, grid_head}, {});
    ctx.list.fill_rect({0, 0, ctx.size.width, grid_head}, th.color("surface_variant"));
    ctx.list.fill_rect({0, grid_head - 1, ctx.size.width, 1}, th.color("border_strong"), mrender::PixelAlign::device);
    headers_.resize(props.fields.size());
    float x = 0;
    for (std::size_t c = 0; c < props.fields.size(); ++c) {
        parts::Label& h = headers_[c];
        h.set_style("label");
        h.set_max_lines(1);
        h.set_text(header_of(c));
        const bool by = props.sort == props.fields[c] || props.sort == "-" + props.fields[c];
        const Color hc = by ? th.color("text") : th.color("text_muted");
        const Size t = h.measure(ctx.services, hc, std::max(0.0f, widths[c] - 2 * grid_pad - 14));
        if (hover_ == -2 - static_cast<int>(c)) ctx.list.fill_rect({x, 0, widths[c], grid_head - 1}, th.color("surface_pressed").with_alpha(0.5f));
        h.paint(ctx, {x + grid_pad, (grid_head - t.height) / 2}, hc);
        if (by) triangle(ctx, props.fields[c], {x + grid_pad + t.width + 9, grid_head / 2}, !props.sort.starts_with('-'), th.color("accent"));
        x += widths[c];
        // The edge under the pointer or dragged: its divider, lit and thicker, through the rows while dragged.
        if (edge_ == c) ctx.list.fill_rect({x - 1, 0, 2, resizing_ ? ctx.size.height : grid_head}, th.color("accent"));
    }
    ctx.list.pop_clip();
    ctx.list.stroke_round_rect({0.5f, 0.5f, box.width - 1, box.height - 1}, r, 1, mrender::Paint::solid(th.color("border")), mrender::PixelAlign::device);
}

void DataGrid::paint_over(PaintContext& ctx) const {
    if (!(ctx.state.focused && ctx.state.focus_visible) || order().empty()) return;
    const float top = grid_head + static_cast<float>(focus_) * grid_row - offset_;
    if (top < grid_head - 1 || top > ctx.size.height) return;
    parts::focus_ring(ctx, {2, top + 1, ctx.size.width - 4, grid_row - 2}, CornerRadii::all(4));
}

void DataGrid::show(std::size_t i) {
    const float top = static_cast<float>(i) * grid_row, view = size_.height - grid_head;
    if (view <= 0) return;
    if (top < offset_) offset_ = top;
    else if (top + grid_row > offset_ + view) offset_ = top + grid_row - view;
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

std::string DataGrid::sort_after(std::string_view field) const {
    const std::string f(field);
    if (props.sort == f) return "-" + f;
    if (props.sort == "-" + f) return {};
    return f;
}

bool DataGrid::on_event(EventContext& ctx, const InputEvent& e) {
    if (const auto* w = std::get_if<WheelEvent>(&e)) {
        const float total = static_cast<float>(order().size()) * grid_row;
        offset_ = std::clamp(offset_ + w->delta.y, 0.0f, std::max(0.0f, total - (size_.height - grid_head)));
        ctx.repaint();
        services().invalidate_semantics(node());
        return true;
    }
    const auto* p = std::get_if<PointerEvent>(&e);
    if (!p) return false;
    // A header's edge: dragged, its column's width (with the split view's cursor, lit divider and rubber band).
    if (resizing_) {
        const std::size_t c = edge_.value_or(props.fields.size());
        const auto end_drag = [&] {
            resizing_ = false;
            past_ = 0;
            services().release_pointer();
            edge_ = c < props.fields.size() ? edge_at(ctx.local) : std::nullopt;
            services().set(node(), "cursor", edge_ ? Value("col-resize") : Value{});
            ctx.repaint();
        };
        // Its column gone from under the drag (the fields changed): the drag ends, what it set kept as it is.
        if (c >= props.fields.size()) {
            end_drag();
            return true;
        }
        if (p->kind == PointerKind::move) {
            const float asked = from_width_ + ctx.local.x - from_x_;
            std::vector<std::string> next = props.widths;
            next.resize(std::max(next.size(), props.fields.size()));
            next[c] = std::format("{}", std::round(std::max(grid_narrowest, asked)));
            if (next != props.widths) write_widths(next);
            past_ = asked < grid_narrowest ? parts::rubber_band(grid_narrowest - asked, grid_rubber) : 0;
            ctx.repaint();
            return true;
        }
        if (p->kind == PointerKind::cancel) {
            // Taken away (a system gesture, the capture lost): the widths go back to what they were.
            if (props.widths != from_widths_) write_widths(from_widths_);
            end_drag();
            return true;
        }
        if (p->kind == PointerKind::up) {
            const std::string was = c < from_widths_.size() ? from_widths_[c] : std::string();
            // The drag as one action of the person's (S-12).
            if (props.widths != from_widths_ && c < props.widths.size())
                services().performed(node(), "set_width", Value{}.set("field", props.fields[c]).set("width", props.widths[c]),
                                     {{"set_width", Value{}.set("field", props.fields[c]).set("width", was)}});
            end_drag();
            return true;
        }
        return true;
    }
    const auto edge = p->kind == PointerKind::leave ? std::nullopt : edge_at(ctx.local);
    if (edge != edge_) {
        edge_ = edge;
        services().set(node(), "cursor", edge ? Value("col-resize") : Value{});
        ctx.repaint();
    }
    if (edge) {
        if (hover_ != -1) hover_ = -1, ctx.repaint();
        if (p->kind != PointerKind::down || (p->type == PointerType::mouse && p->button != MouseButton::left)) return p->kind == PointerKind::up;
        resizing_ = true;
        from_width_ = column_widths(size_.width)[*edge];
        from_x_ = ctx.local.x;
        from_widths_ = props.widths;
        services().capture_pointer(node());
        services().focus(node());
        return true;
    }
    int over = -1;
    const auto widths = column_widths(size_.width);
    if (ctx.local.y >= 0 && ctx.local.y < grid_head) {
        float x = 0;
        for (std::size_t c = 0; c < widths.size(); ++c) {
            if (ctx.local.x >= x && ctx.local.x < x + widths[c]) over = -2 - static_cast<int>(c);
            x += widths[c];
        }
    } else if (ctx.local.y >= grid_head) {
        const std::size_t i = static_cast<std::size_t>((ctx.local.y - grid_head + offset_) / grid_row);
        if (i < order().size()) over = static_cast<int>(i);
    }
    over = parts::hovered(ctx, *p, over, hover_);
    if (p->kind != PointerKind::up || over == -1 || (p->type == PointerType::mouse && p->button != MouseButton::left)) return p->kind == PointerKind::down && over != -1;
    services().focus(node());
    if (over <= -2) {
        const std::size_t c = static_cast<std::size_t>(-2 - over);
        (void)services().perform(node(), "set_sort", Value{}.set("sort", sort_after(props.fields[c])));
        return true;
    }
    const std::size_t i = static_cast<std::size_t>(over);
    const std::string key = model_->at(order()[i]).key;
    focus_ = i;
    // Several at once: Ctrl adds or takes out, Shift reaches from the row gone to before.
    std::vector<std::string> keys{key};
    if (props.multiple && (p->mods.has(Modifier::ctrl) || p->mods.has(Modifier::meta))) {
        keys = props.selected;
        if (chosen(key)) std::erase(keys, key);
        else keys.push_back(key);
    }
    (void)services().perform(node(), "set_selected", Value{}.set("keys", [&] {
        Value::List l;
        for (const std::string& s : keys) l.emplace_back(s);
        return Value(std::move(l));
    }()));
    if (p->clicks >= 2) emit_activated(key);
    return true;
}

ActResult DataGrid::select(std::vector<std::string> keys) {
    for (const std::string& k : keys)
        if (!model_ || !model_->find(k)) return ActResult::fail(std::format("no row `{}`", k));
    if (!props.multiple && keys.size() > 1) return ActResult::fail("one row at a time (it is not `multiple`)");
    const std::vector<std::string> old = props.selected;
    if (keys != props.selected) {
        write_selected(keys);
        services().invalidate_paint(node());
        services().invalidate_semantics(node());
    }
    Value::List was;
    for (const std::string& s : old) was.emplace_back(s);
    return ActResult::done().undo_by("set_selected", Value{}.set("keys", Value(std::move(was))));
}

ActResult DataGrid::sort_to(std::string sort) {
    const std::string field = sort.starts_with('-') ? sort.substr(1) : sort;
    if (!sort.empty() && std::ranges::find(props.fields, field) == props.fields.end())
        return ActResult::fail(std::format("`{}` is not one of its columns", field));
    const std::string old = props.sort;
    if (sort != props.sort) {
        // The row gone to stays the one gone to wherever the sort puts it.
        const std::string at = focus_ < order().size() ? model_->at(order()[focus_]).key : std::string();
        write_sort(sort);
        dirty();
        emit_sorted(sort);
        if (const auto i = position_of(at)) focus_ = *i;
        services().invalidate_paint(node());
    }
    return ActResult::done(Value(props.sort)).undo_by("set_sort", Value{}.set("sort", old));
}

std::optional<std::size_t> DataGrid::edge_at(Point at) const {
    if (at.y < 0 || at.y >= grid_head) return std::nullopt;
    const auto widths = column_widths(size_.width);
    float x = 0;
    for (std::size_t c = 0; c < widths.size(); ++c) {
        x += widths[c];
        if (std::abs(at.x - x) <= grid_grab) return c;
    }
    return std::nullopt;
}

ActResult DataGrid::resize(std::size_t column, std::string width) {
    float px = 0;
    if (!width.empty() && width != "*") {
        if (std::from_chars(width.data(), width.data() + width.size(), px).ec != std::errc{} || px <= 0)
            return ActResult::fail(std::format("`{}` is not a width: pixels, or * (or empty) for a share of what is left", width));
        width = std::format("{}", std::round(std::max(grid_narrowest, px)));
    }
    std::vector<std::string> next = props.widths;
    next.resize(std::max(next.size(), props.fields.size()));
    const std::string was = props.widths.size() > column ? props.widths[column] : std::string();
    next[column] = width;
    if (next != props.widths) {
        write_widths(next);
        services().invalidate_paint(node());
    }
    return ActResult::done(Value(width)).undo_by("set_width", Value{}.set("field", props.fields[column]).set("width", was));
}

ActResult DataGrid::set_width(ActContext&, const SetWidthArgs& args) {
    const std::string field(args.field.as_string());
    const auto at = std::ranges::find(props.fields, field);
    if (at == props.fields.end()) return ActResult::fail(std::format("`{}` is not one of its columns", field));
    std::string width;
    if (args.width.is_number()) width = std::format("{}", args.width.as_double());
    else if (args.width.type() == Value::Type::text) width = std::string(args.width.as_string());
    else if (!args.width.is_null()) return ActResult::fail("set_width takes a field and a width: pixels, or * for a share of what is left");
    return resize(static_cast<std::size_t>(at - props.fields.begin()), std::move(width));
}

ActResult DataGrid::set_sort(ActContext&, const Value& sort) { return sort_to(std::string(sort.as_string())); }
ActResult DataGrid::set_selected(ActContext&, const Value& keys) {
    if (!keys.list()) return ActResult::fail("set_selected takes a list of the rows' keys");
    return select(strings_of(keys));
}

std::optional<std::size_t> DataGrid::position_of(std::string_view key) const {
    if (!model_ || key.empty()) return std::nullopt;
    const auto& ord = order();
    for (std::size_t i = 0; i < ord.size(); ++i)
        if (model_->at(ord[i]).key == key) return i;
    return std::nullopt;
}

ActResult DataGrid::go(std::size_t i) {
    const auto& ord = order();
    if (ord.empty()) return ActResult::done();
    focus_ = std::min(i, ord.size() - 1);
    show(focus_);
    if (props.multiple) return ActResult::done();  // several: going is not choosing (Space chooses)
    return select({model_->at(ord[focus_]).key});
}

ActResult DataGrid::next(ActContext&) { return go(focus_ + 1); }
ActResult DataGrid::previous(ActContext&) { return go(focus_ > 0 ? focus_ - 1 : 0); }
ActResult DataGrid::first(ActContext&) { return go(0); }
ActResult DataGrid::last(ActContext&) { return go(order().empty() ? 0 : order().size() - 1); }

ActResult DataGrid::activate(ActContext&) {
    if (focus_ < order().size()) emit_activated(model_->at(order()[focus_]).key);
    return ActResult::done();
}

ActResult DataGrid::toggle(ActContext&) {
    if (focus_ >= order().size()) return ActResult::done();
    return toggle_row(model_->at(order()[focus_]).key);
}

ActResult DataGrid::toggle_row(std::string key) {
    if (!props.multiple) return select({key});
    auto keys = props.selected;
    if (chosen(key)) std::erase(keys, key);
    else keys.push_back(key);
    return select(std::move(keys));
}

spec::SemanticNode DataGrid::header_item(std::string_view path, std::size_t c) const {
    spec::SemanticNode n;
    n.id = std::format("{}/col_{}", path, props.fields[c]);
    n.role = Role::column_header;
    n.name = header_of(c);
    const std::string sort = props.sort == props.fields[c] ? "ascending" : props.sort == "-" + props.fields[c] ? "descending" : "none";
    n.value = Value{}.set("field", props.fields[c]).set("sort", sort);
    if (attached() && size_.width > 0) {
        const auto widths = column_widths(size_.width);
        float x = 0;
        for (std::size_t i = 0; i < c; ++i) x += widths[i];
        const Rect me = services().bounds(node());
        n.bounds = spec::Rect{me.x + x, me.y, widths[c], grid_head};
    }
    n.actions.push_back({"activate", Effect::reversible, {}, {}, {}});
    return n;
}

spec::SemanticNode DataGrid::row_item(std::string_view path, std::size_t at) const {
    const Row& row = model_->at(order()[at]);
    spec::SemanticNode n;
    n.id = std::format("{}/{}", path, row.key);
    n.role = Role::row;
    const Value* first = props.fields.empty() ? nullptr : row.fields.get(props.fields.front());
    n.name = first ? text_of(*first) : row.key;
    Value cells = Value(Value::Map{});
    for (const std::string& c : props.fields)
        if (const Value* v = row.fields.get(c)) cells.set(c, *v);
    n.value = std::move(cells);
    n.states.set(State::selected, chosen(row.key));
    if (attached()) {
        const Rect me = services().bounds(node());
        const float top = grid_head + static_cast<float>(at) * grid_row - offset_;
        n.bounds = spec::Rect{me.x, me.y + top, me.width, grid_row};
        n.states.set(State::offscreen, top + grid_row <= grid_head || top >= me.height);
    }
    n.actions.push_back({"activate", Effect::reversible, {}, {}, {}});
    if (props.multiple) n.actions.push_back({"toggle", Effect::reversible, {}, {}, {}});
    n.actions.push_back({"scroll_into_view", Effect::read, {}, {}, {}});
    return n;
}

void DataGrid::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
    node.value = Value{}.set("rows", static_cast<std::int64_t>(order().size())).set("sort", props.sort).set("selected", static_cast<std::int64_t>(props.selected.size()));
    if (props.multiple) node.states.set(State::multiselectable);
}

std::vector<spec::SemanticNode> DataGrid::virtual_items(std::string_view path) const {
    std::vector<spec::SemanticNode> out;
    for (std::size_t c = 0; c < props.fields.size(); ++c) out.push_back(header_item(path, c));
    for (std::size_t i = 0; i < order().size(); ++i) out.push_back(row_item(path, i));
    return out;
}

std::optional<spec::SemanticNode> DataGrid::virtual_item(std::string_view path, std::string_view key) const {
    if (key.starts_with("col_")) {
        for (std::size_t c = 0; c < props.fields.size(); ++c)
            if (props.fields[c] == key.substr(4)) return header_item(path, c);
    }
    if (const auto i = position_of(key)) return row_item(path, *i);
    return std::nullopt;
}

ActResult DataGrid::act_item(ActContext& ctx, std::string_view key, std::string_view action) {
    if (key.starts_with("col_") && action == "activate") return sort_to(sort_after(key.substr(4)));
    if (const auto i = position_of(key)) {
        // A row acted on is that row: the cursor the person's keys use moves with their own acts alone.
        const bool persons = !ctx.actor || ctx.actor->kind == "person";
        if (action == "activate") {
            if (persons) focus_ = *i;
            ActResult r = select({std::string(key)});
            emit_activated(std::string(key));
            return r;
        }
        if (action == "toggle") {
            if (persons) focus_ = *i;
            return toggle_row(std::string(key));
        }
        if (action == "scroll_into_view") {
            show(*i);
            return ActResult::done();
        }
    }
    return act(ctx, action);  // an inverse taken back on the item (S-12): the grid's own action
}

}  // namespace omui
