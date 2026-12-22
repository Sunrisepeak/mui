module omui.ui.base;

import std;
import omui.core;
import omui.view;
import mlibs.trace;

namespace omui {

namespace {

constexpr std::size_t overscan = 3;  // rows materialised beyond each edge

}  // namespace

// ── list ──

void List::bind_model() {
    model_ = props.model.empty() ? nullptr : &services().model(props.model);
    tops_stale_ = true;
    // The model's revision is a signal: a change of the rows recomposes the window.
    watch_ = Watch([this] {
        if (model_) (void)model_->revision();
        untracked([this] {
            tops_stale_ = true;
            update_window();
            services().recompose(node());
            services().invalidate_semantics(node());
        });
    });
}

void List::mounted() { bind_model(); }

namespace {

// Unique across lists: one mounted where another was never answers the other's.
std::uint64_t fresh_revision() {
    static std::atomic<std::uint64_t> next{1};
    return next.fetch_add(1, std::memory_order_relaxed);
}

}  // namespace

std::uint64_t List::items_revision() const {
    const std::uint64_t rows_now = model_ ? untracked([this] { return model_->revision(); }) : 0;
    if (items_revision_ == 0 || rows_now != rows_seen_) {
        rows_seen_ = rows_now;
        items_revision_ = fresh_revision();
    }
    return items_revision_;
}

void List::prop_changed(ListProp p) {
    if (!attached()) return;
    if (p == ListProp::model) bind_model();
    if (p == ListProp::model || p == ListProp::selected) items_revision_ = 0;
    if (p == ListProp::estimate) tops_stale_ = true;
    if (p == ListProp::selected || p == ListProp::estimate || p == ListProp::selectable) services().recompose(node());
    services().invalidate_semantics(node());
}

void List::style(const Theme&, mlibs::layout::Style& s) const {
    s.direction = mlibs::layout::Direction::column;
    s.overflow_y = mlibs::layout::Overflow::scroll;
}

float List::height_of(std::size_t i) const {
    auto it = heights_.find(model_->at(i).key);
    return it == heights_.end() ? static_cast<float>(props.estimate) : it->second;
}

// The tree of what rows measured over or under the estimate, made again where the rows or the estimate changed; every
// other change is one row's, added as it is measured (`laid_out`).
void List::sum_heights() const {
    if (!tops_stale_ && over_.size() == rows() + 1) return;
    mlibs::trace::Span span("list.tops", "view");
    over_.assign(rows() + 1, 0.0);
    tops_stale_ = false;
    for (const auto& [key, height] : heights_)
        if (const auto i = model_->find(key)) add_over(*i, static_cast<double>(height) - props.estimate);
}

void List::add_over(std::size_t i, double by) const {
    for (std::size_t k = i + 1; k < over_.size(); k += k & (~k + 1)) over_[k] += by;
}

float List::top_of(std::size_t i) const {
    if (!model_) return 0;
    sum_heights();
    i = std::min(i, rows());
    double over = 0;
    for (std::size_t k = i; k > 0; k &= k - 1) over += over_[k];
    return static_cast<float>(static_cast<double>(i) * props.estimate + over);
}

float List::viewport() const {
    const float h = attached() ? services().bounds(node()).height : 0;
    // Before the first layout, a screenful of estimated rows.
    return h > 0 ? h : static_cast<float>(props.estimate) * 20;
}

std::size_t List::index_at(float y) const {
    if (rows() == 0) return 0;
    sum_heights();
    // The last row whose top is at or above `y`: the tree walked down from its widest node.
    std::size_t at = 0;
    double over = 0;
    for (std::size_t step = std::bit_floor(rows()); step > 0; step /= 2) {
        if (at + step > rows() || static_cast<float>(static_cast<double>(at + step) * props.estimate + over + over_[at + step]) > y) continue;
        at += step;
        over += over_[at];
    }
    return std::min(at, rows() - 1);
}

bool List::update_window() {
    const std::size_t n = rows();
    std::size_t first = 0, last = 0;
    if (n > 0) {
        first = index_at(offset_);
        last = index_at(offset_ + viewport()) + 1;
        first = first > overscan ? first - overscan : 0;
        last = std::min(n, last + overscan);
    }
    const bool changed = first != first_ || last != last_;
    first_ = first;
    last_ = last;
    return changed;
}

Element List::row_element(std::size_t i) {
    const Row& row = model_->at(i);
    Element e;
    e.type = &component_type<ListItem>();
    e.id = row.key;
    e.key = row.key;
    e.prop("key", Source{Value(row.key), {}, {}});
    e.prop("label", Source{Value(Model::label_of(row)), {}, {}});
    const bool sel = std::ranges::find(props.selected, row.key) != props.selected.end();
    e.prop("selected", Source{Value(sel), {}, {}});
    // A roving focus: Tab enters at one item; arrows walk the rest.
    e.prop("focusable", Source{Value(row.key == current_), {}, {}});
    e.prop("current", Source{Value(row.key == current_), {}, {}});
    e.prop("built", Source{Value(static_cast<double>(epoch_)), {}, {}});
    e.on("activate", [this, key = row.key](const Value&) { activate_row(key); });
    e.on("focus", [this, key = row.key](const Value&) { current_ = key; });
    e.children.push_back(item ? item(row, i) : text({.text = Model::label_of(row)}));
    return e;
}

std::vector<Element> List::compose() {
    const bool moved_only = std::exchange(moved_only_, false);
    if (!moved_only)
        ++epoch_;
    std::vector<Element> out;
    auto spacer = [](std::string id, float h) {
        Element e = box({.height = h});
        e.id = std::move(id);
        e.prop("role", Source{Value("none"), {}, {}});
        return e;
    };
    if (!model_) return out;
    if (current_.empty() || !model_->find(current_)) current_ = rows() > 0 ? model_->at(std::min(first_, rows() - 1)).key : std::string{};
    // The rows that are nodes already, for a window that only moved.
    std::unordered_map<std::string, NodeId> have;
    if (moved_only)
        for (NodeId c : services().children(node()))
            if (std::string key(services().get(c, "key").as_string()); !key.empty())
                have.emplace(std::move(key), c);
    out.push_back(spacer("before", top_of(first_)));
    for (std::size_t i = first_; i < last_ && i < rows(); ++i) {
        const std::string& key = model_->at(i).key;
        if (const auto at = have.find(key); at != have.end()) {
            const bool sel = std::ranges::find(props.selected, key) != props.selected.end();
            if (services().get(at->second, "built").as_double() == static_cast<double>(epoch_) &&
                services().get(at->second, "selected").as_bool() == sel &&
                services().get(at->second, "current").as_bool() == (key == current_)) {
                Element e;
                e.key = key;
                e.kept = [this, key] {
                    const auto found = model_->find(key);
                    return found ? row_element(*found) : Element{};
                };
                out.push_back(std::move(e));
                continue;
            }
        }
        out.push_back(row_element(i));
    }
    out.push_back(spacer("after", std::max(0.0f, total() - top_of(last_))));
    return out;
}

void List::recompose_moved() {
    moved_only_ = true;
    services().recompose(node());
    moved_only_ = false;
}

void List::scroll(float to) {
    const float limit = std::max(0.0f, total() - viewport());
    to = std::clamp(to, 0.0f, limit);
    if (to == offset_) return;
    offset_ = to;
    if (update_window())
        recompose_moved();
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

bool List::on_event(EventContext&, const InputEvent& e) {
    const auto* w = std::get_if<WheelEvent>(&e);
    if (!w || w->delta.y == 0) return false;
    const float before = offset_;
    revealing_.clear();
    scroll(offset_ + w->delta.y);
    return offset_ != before;  // at an end, the outer view scrolls
}

void List::laid_out() {
    // Measured heights replace estimates: the spacers follow at the next frame.
    bool moved = false;
    for (NodeId c : services().children(node())) {
        const std::string key(services().get(c, "key").as_string());
        if (key.empty()) continue;
        const float h = services().bounds(c).height;
        if (h <= 0) continue;
        const auto it = heights_.find(key);
        const float before = it == heights_.end() ? static_cast<float>(props.estimate) : it->second;
        if (std::abs(before - h) > 0.5f) moved = true;
        heights_[key] = h;
        if (before != h && !tops_stale_)
            if (const auto i = model_ ? model_->find(key) : std::nullopt; i && *i + 1 < over_.size()) add_over(*i, static_cast<double>(h) - before);
    }
    if (!revealing_.empty() && model_) {
        if (auto i = model_->find(revealing_); i && show(*i)) moved = true;
        else if (!moved) revealing_.clear();  // in place, with its real height
    }
    // A viewport that changed (the first layout) changes the window too.
    if (update_window() || moved) {
        recompose_moved();
        services().request_frame();
    }
}

void List::paint_over(PaintContext& ctx) const {
    const float view = viewport(), all = total();
    if (all <= view || view <= 0) return;
    constexpr float bar = 6, inset = 2;
    const float h = std::max(24.0f, view * view / all);
    const float y = (view - h) * (offset_ / std::max(1.0f, all - view));
    ctx.list.fill_round_rect({ctx.size.width - bar - inset, y, bar, h}, CornerRadii::all(bar / 2),
                             mrender::Paint::solid(ctx.theme.color("border_strong").with_alpha(0.7f)));
}

// Its rows. Which are drawn is each item's (offscreen or not): the list's own node does not change while it scrolls —
// a scroll is not the list's ten thousand children stated again.
void List::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    node.value = Value{}.set("rows", static_cast<std::int64_t>(rows()));
    if (props.selectable == ListSelectable::multiple) node.states.set(State::multiselectable);
}

std::vector<spec::SemanticNode> List::virtual_items(std::string_view path) const {
    std::vector<spec::SemanticNode> out;
    if (!model_) return out;
    out.reserve(rows());
    for (std::size_t i = 0; i < rows(); ++i) {
        const Row& row = model_->at(i);
        spec::SemanticNode n;
        n.id = std::format("{}/{}", path, row.key);
        n.role = Role::list_item;
        n.name = Model::label_of(row);
        // An item no row stands for is drawn nowhere; a row that stands for one is where the runtime places it (its
        // own node says whether that is on screen), so this does not change as the list scrolls.
        n.states.set(State::offscreen);
        n.states.set(State::selected, std::ranges::find(props.selected, row.key) != props.selected.end());
        n.actions.push_back({"activate", Effect::reversible, {}, {}, {}});
        n.actions.push_back({"scroll_into_view", Effect::read, {}, {}, {}});
        out.push_back(std::move(n));
    }
    return out;
}

bool List::show(std::size_t i) {
    const float before = offset_;
    const float top = top_of(i), bottom = top + height_of(i);
    if (top < offset_) scroll(top);
    else if (bottom > offset_ + viewport()) scroll(bottom - viewport());
    return offset_ != before;
}

bool List::reveal(std::string_view key) {
    if (!model_) return false;
    const auto i = model_->find(key);
    if (!i) return false;
    // Estimated heights place it now; measured ones may move it, so it stays
    // the target until it is seen in place (paint checks).
    revealing_ = std::string(key);
    show(*i);
    if (update_window() || *i < first_ || *i >= last_) {
        // Still outside (a viewport not laid out yet): centre the window on it.
        first_ = *i > overscan ? *i - overscan : 0;
        last_ = std::min(rows(), *i + overscan + 1);
    }
    recompose_moved();
    return true;
}

ActResult List::scroll_to(ActContext&, const ScrollToArgs& args) {
    const Value& y = args.y;  // a list scrolls down only
    float to = offset_;
    if (y.is_number()) to = static_cast<float>(y.as_double());
    else if (y.as_string() == "end") to = total();
    else if (y.as_string() == "page") to = offset_ + viewport() * 0.9f;
    else if (y.as_string() == "-page") to = offset_ - viewport() * 0.9f;
    scroll(to);
    return ActResult::done(Value{}.set("y", static_cast<double>(offset_)));
}

ActResult List::step(int by) {
    if (rows() == 0) return ActResult::fail("the list is empty");
    std::size_t i = 0;
    if (auto at = model_->find(current_)) {
        const auto n = static_cast<std::ptrdiff_t>(rows());
        i = static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(static_cast<std::ptrdiff_t>(*at) + by, 0, n - 1));
    }
    current_ = model_->at(i).key;
    reveal(current_);
    if (NodeId item = services().reveal(std::format("{}/{}", services().path(node()), current_))) services().focus(item);
    return ActResult::done(Value(current_));
}

ActResult List::next(ActContext&) { return step(1); }
ActResult List::previous(ActContext&) { return step(-1); }

void List::activate_row(const std::string& key) {
    current_ = key;
    emit_activated(key);
    if (props.selectable == ListSelectable::none) return;
    std::vector<std::string> sel = props.selected;
    if (props.selectable == ListSelectable::single) {
        sel = {key};
    } else if (auto it = std::ranges::find(sel, key); it != sel.end()) {
        sel.erase(it);
    } else {
        sel.push_back(key);
    }
    if (sel != props.selected) {
        write_selected(sel);
        emit_changed(props.selected);
        services().recompose(node());
        services().invalidate_semantics(node());
    }
}

// ── item ──

bool ListItem::set_prop(std::string_view k, const Value& v) {
    if (k == "key") key_ = std::string(v.as_string());
    else if (k == "selected") selected_ = v.as_bool();
    else if (k == "current")
        current_ = v.as_bool();
    else if (k == "built")
        built_ = static_cast<std::uint64_t>(v.as_double());
    else return false;
    return true;
}

Value ListItem::get_prop(std::string_view k) const {
    if (k == "key") return Value(key_);
    if (k == "selected") return Value(selected_);
    if (k == "current")
        return Value(current_);
    if (k == "built")
        return Value(static_cast<double>(built_));
    return {};
}

void ListItem::style(const Theme&, mlibs::layout::Style& s) const {
    s.padding = {6, 12, 6, 12};
    s.min_height = mlibs::layout::pt(32);
    s.align_items = mlibs::layout::Align::center;  // centred across the row; the content starts at the left
}

void ListItem::paint(PaintContext& ctx) const {
    const Theme& th = ctx.theme;
    Color fill = Color::transparent();
    if (selected_) fill = th.color("accent_subtle");
    else if (ctx.state.pressed) fill = th.color("surface_pressed");
    else if (ctx.state.hovered) fill = th.color("surface_variant");
    if (fill.a > 0) ctx.list.fill_round_rect({0, 0, ctx.size.width, ctx.size.height}, CornerRadii::all(th.corner("small", 4)), mrender::Paint::solid(fill));
    if (ctx.state.focused && ctx.state.focus_visible)
        ctx.list.stroke_round_rect({1, 1, ctx.size.width - 2, ctx.size.height - 2}, CornerRadii::all(th.corner("small", 4)), 2,
                                   mrender::Paint::solid(th.color("focus")));
}

void ListItem::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    node.states.set(State::selected, selected_);
}

Element list_view(ListOptions options, List::ItemFn item, std::source_location where) {
    Element e = list(std::move(options), where);
    e.configure = [item = std::move(item)](void* p) { static_cast<List*>(p)->item = item; };
    return e;
}

}  // namespace omui
