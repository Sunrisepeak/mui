module omui.ui.base;

import std;
import mlibs.quote;
import omui.core;
import omui.view;
import :reviewing;

namespace omui {

namespace {

constexpr float moved_enough = 4;    // a press that moves less is one
constexpr float step_of_line = 1.5f;  // points nearer than this to the last add nothing to a line
constexpr float sign_side = 18, bubble_width = 280;
constexpr std::size_t most_beside = 8;

constexpr std::array<std::string_view, 3> asks_words{"change", "question", "keep"};

// What a mark asks is its colour and the sign in its badge, so that neither says it alone.
Color tone_of(const Theme& theme, std::string_view asks) { return theme.color(asks == "keep" ? "success" : asks == "question" ? "warning" : "accent"); }

Rect united(const Rect& one, const Rect& other) {
    const float x = std::min(one.x, other.x), y = std::min(one.y, other.y);
    return {x, y, std::max(one.right(), other.right()) - x, std::max(one.bottom(), other.bottom()) - y};
}
Rect between(Point one, Point other) { return {std::min(one.x, other.x), std::min(one.y, other.y), std::abs(one.x - other.x), std::abs(one.y - other.y)}; }
bool holds(const Rect& outer, const Rect& inner) {
    constexpr float slack = 1;
    return inner.x >= outer.x - slack && inner.y >= outer.y - slack && inner.right() <= outer.right() + slack && inner.bottom() <= outer.bottom() + slack;
}

Rect bounds_of(std::span<const std::vector<Point>> lines) {
    std::optional<Rect> out;
    for (const auto& points : lines)
        for (const Point& at : points) out = out ? united(*out, {at.x, at.y, 0, 0}) : Rect{at.x, at.y, 0, 0};
    return out.value_or(Rect{});
}

// The words the layer says, in the languages the framework speaks.
constexpr std::string_view review_en = R"words({"$format": "messages@1", "messages": {"review": {
  "reviewing": "Reviewing the design", "how": "Press an element, frame a part of it, or draw", "count": ".input {$count :number}\n.match $count\none {{{$count} mark}}\n* {{{$count} marks}}",
  "whole": "What is said of the whole", "pen": "Draw (P)", "submit": "Hand over", "leave": "Leave", "nothing": "Nothing is marked yet",
  "mark": "Mark {$number}", "what": "What should be here", "asks": "What it asks", "change": "Change", "question": "Question", "keep": "Keep", "drop": "Take the mark out", "property": "What to change of it", "puts": "What it should be"}}})words";
constexpr std::string_view review_zh_hans = R"words({"$format": "messages@1", "messages": {"review": {
  "reviewing": "正在评审", "how": "按下一个元素，框出一块，或直接画", "count": "{$count} 处标记",
  "whole": "对整体的意见", "pen": "画（P）", "submit": "提交", "leave": "离开", "nothing": "还没有标记",
  "mark": "标记 {$number}", "what": "这里应当怎样", "asks": "要什么", "change": "要改", "question": "有疑问", "keep": "保持不变", "drop": "去掉这处标记", "property": "改它的哪一项", "puts": "改成什么"}}})words";
constexpr std::string_view review_zh_hant = R"words({"$format": "messages@1", "messages": {"review": {
  "reviewing": "正在評審", "how": "按下一個元素，框出一塊，或直接畫", "count": "{$count} 處標記",
  "whole": "對整體的意見", "pen": "畫（P）", "submit": "提交", "leave": "離開", "nothing": "還沒有標記",
  "mark": "標記 {$number}", "what": "這裡應當怎樣", "asks": "要什麼", "change": "要改", "question": "有疑問", "keep": "保持不變", "drop": "去掉這處標記", "property": "改它的哪一項", "puts": "改成什麼"}}})words";

std::string word(std::string_view key, const Value& args = {}) {
    static const bool given = parts::give_words("review", {{"en", review_en}, {"zh-Hans", review_zh_hans}, {"zh-Hant", review_zh_hant}});
    (void)given;
    return translate(std::format("review.{}", key), args);
}

}  // namespace

std::string review_request(const ReviewMark& mark, std::string_view subject, Size window, float scale, std::string_view source) {
    using mlibs::quote::json;
    const auto across = [&](float x) { return mark.node.width > 0 ? (x - mark.node.x) / mark.node.width : 0.0f; };
    const auto down = [&](float y) { return mark.node.height > 0 ? (y - mark.node.y) / mark.node.height : 0.0f; };
    std::string out = mark.id ? std::format(R"({{"op":"annotate","id":{})", mark.id) : std::format(R"({{"op":"annotate","subject":{},"at":{})", json(subject), json(mark.at));
    out += std::format(R"(,"text":{},"asks":{})", json(mark.words), json(mark.asks));
    // Where its element is not here now, its drawing is not measured anew: left out, it stays as it was put down.
    const bool measured = !mark.id || !mark.node.empty();
    if (mark.part && measured)
        out += std::format(R"(,"box":[{:.4f},{:.4f},{:.4f},{:.4f}])", across(mark.part->x), down(mark.part->y), mark.node.width > 0 ? mark.part->width / mark.node.width : 0.0f,
                           mark.node.height > 0 ? mark.part->height / mark.node.height : 0.0f);
    if (!mark.ink.empty() && measured) {
        out += R"(,"ink":[)";
        for (std::size_t line = 0; line < mark.ink.size(); ++line) {
            out += line ? ",[" : "[";
            for (std::size_t point = 0; point < mark.ink[line].size(); ++point)
                out += std::format("{}{:.4f},{:.4f}", point ? "," : "", across(mark.ink[line][point].x), down(mark.ink[line][point].y));
            out += "]";
        }
        out += "]";
    }
    if (!mark.with.empty()) {
        out += R"(,"with":[)";
        for (std::size_t index = 0; index < mark.with.size(); ++index) out += (index ? "," : "") + json(mark.with[index]);
        out += "]";
    }
    std::string puts;
    for (const auto& [property, value] : mark.puts) puts += std::format("{}{}:{}", puts.empty() ? "" : ",", json(property), value);
    if (!puts.empty() || mark.id) out += std::format(R"(,"puts":{{{}}})", puts);
    out += std::format(R"(,"seen":{{"size":[{:.0f},{:.0f}],"scale":{:.3g})", window.width, window.height, scale);
    if (!source.empty()) out += std::format(R"(,"source":{})", json(source));
    return out + "}}";
}

Element review_layer(std::string id, Signal<bool> reviewing, ReviewTools tools) {
    return when([reviewing] { return reviewing.get(); }, [id = std::move(id), reviewing, tools = std::move(tools)] {
        Element out;
        out.type = &component_type<ReviewLayer>();
        out.id = id;
        out.configure = [reviewing, tools](void* instance) {
            auto& layer = *static_cast<ReviewLayer*>(instance);
            layer.tools = tools;
            layer.reviewing = reviewing;
        };
        return out;
    });
}

const StillPlace* ReviewLayer::stood(NodeId node) const {
    const std::span<const StillPlace> still = services_->still();
    const auto found = std::ranges::find(still, node, &StillPlace::node);
    return found == still.end() ? nullptr : &*found;
}
// (The layer's own nodes are of no picture: they are as they are.)
bool ReviewLayer::there(NodeId node) const { return node != NodeId{} && (stood(node) || !services_->path(node).empty()); }
Rect ReviewLayer::box_of(NodeId node) const {
    const StillPlace* const place = stood(node);
    return place ? place->box : services_->drawn_bounds(node);
}
std::string ReviewLayer::path_of(NodeId node) const {
    const StillPlace* const place = stood(node);
    return place ? place->path : services_->path(node);
}
NodeId ReviewLayer::around_of(NodeId node) const {
    const StillPlace* const place = stood(node);
    return place ? place->parent : services_->parent(node);
}
std::vector<NodeId> ReviewLayer::inside_of(NodeId node) const {
    std::vector<NodeId> out;
    if (!stood(node)) return std::ranges::to<std::vector<NodeId>>(services_->children(node));
    for (const StillPlace& place : services_->still())
        if (place.parent == node) out.push_back(place.node);
    return out;
}
NodeId ReviewLayer::found(std::string_view path) const {
    const std::span<const StillPlace> still = services_->still();
    const auto place = std::ranges::find(still, path, &StillPlace::path);
    return place != still.end() ? place->node : services_->find(path);
}

void ReviewLayer::mount(Services& services, NodeId node) {
    services_ = &services;
    node_ = node;
}

// Once it stands in the window: the review begun and the keys its own; and the words of a mark, once their box is there.
void ReviewLayer::laid_out() {
    if (!std::exchange(begun_, true)) {
        services_->hold_still(node_, tools.live, tools.hidden);
        if (tools.ask)
            if (const auto done = tools.ask(R"({"op":"review.begin"})"); !done) refused_.set(done.error());
        services_->focus(node_);
    }
    if (!taken_up_ && !services_->still().empty()) taken_up_ = true, take_up();
    if (writes_)
        if (const NodeId words = found(path_of(node_) + "/says/words"); there(words)) writes_ = false, services_->focus(words);
}

void ReviewLayer::style(const Theme&, mlibs::layout::Style& s) const {
    s.position = mlibs::layout::Position::absolute;
    s.left = s.top = s.right = s.bottom = mlibs::layout::pt(0);
}

Point ReviewLayer::origin() const {
    const Rect own = box_of(node_);
    return {own.x, own.y};
}

Rect ReviewLayer::shown(const Rect& box) const {
    const auto near = static_cast<float>(near_);
    return {at_.x + box.x * near, at_.y + box.y * near, box.width * near, box.height * near};
}
Point ReviewLayer::pointed(Point window) const {
    const auto near = static_cast<float>(near_);
    return {(window.x - at_.x) / near, (window.y - at_.y) / near};
}

// Nearer or farther, as far as the whole of it; never past its edges.
void ReviewLayer::look(double nearer, Point at, Point by) {
    if (services_->still().empty()) return;
    const Point under = pointed(at);
    near_ = std::clamp(near_ * nearer, 1.0, 8.0);
    const auto near = static_cast<float>(near_);
    const Rect whole = services_->still().front().box;  // (the window)
    at_.x = std::clamp(at.x - under.x * near + by.x, whole.width * (1 - near), 0.0f);
    at_.y = std::clamp(at.y - under.y * near + by.y, whole.height * (1 - near), 0.0f);
    services_->view_still(Affine::translate(at_.x, at_.y) * Affine::scale(near, near));
    if (chosen_) services_->recompose(node_);  // (its words go with it)
    services_->invalidate_paint(node_);
}

bool ReviewLayer::hits(Point, Size) const { return !asking_; }

bool ReviewLayer::ours(NodeId node) const {
    for (NodeId up = node; there(up); up = around_of(up))
        if (up == node_) return true;
    return false;
}

// The nearest element with a name of its own: one the design's source names, so one an agent finds.
NodeId ReviewLayer::named(NodeId node) const {
    for (NodeId up = node; there(up); up = around_of(up)) {
        const std::string path = path_of(up);
        const std::string_view last = std::string_view(path).substr(path.rfind('/') == std::string::npos ? 0 : path.rfind('/') + 1);
        if (!last.empty() && !last.contains('#') && !last.contains(':')) return up;
    }
    return node;
}

std::vector<DomainPlace> ReviewLayer::places_of(NodeId node) const {
    const StillPlace* const place = stood(node);
    return place ? place->places : services_->places(node);
}

ReviewLayer::Spot ReviewLayer::spot_of(NodeId element) const {
    if (!there(element)) return {};
    return {.node = element, .subject = tools.subject, .at = path_of(element), .box = box_of(element)};
}

ReviewLayer::Spot ReviewLayer::within(NodeId node, const Rect& box) const {
    for (NodeId up = node; there(up); up = around_of(up)) {
        const std::vector<DomainPlace> places = places_of(up);
        const DomainPlace* smallest = nullptr;
        for (const DomainPlace& one : places)
            if (holds(one.box, box) && (!smallest || one.box.width * one.box.height < smallest->box.width * smallest->box.height)) smallest = &one;
        if (smallest) return {.node = up, .subject = smallest->subject, .at = smallest->address, .box = smallest->box};
    }
    return {};
}

ReviewLayer::Spot ReviewLayer::under(Point at) const {
    NodeId node{};
    if (const std::span<const StillPlace> still = services_->still(); !still.empty()) {
        // Of a picture, the last drawn there.
        for (const StillPlace& place : std::views::reverse(still))
            if (place.seen.contains(at)) {
                node = place.node;
                break;
            }
    } else {
        asking_ = true;
        node = services_->hit_test(at);
        asking_ = false;
    }
    if (!there(node) || ours(node)) return {};
    if (Spot place = within(node, {at.x, at.y, 0, 0})) return place;
    return spot_of(named(node));
}

ReviewLayer::Spot ReviewLayer::around(const Rect& box) const {
    const Spot middle = under(box.center());
    if (!middle) return {};
    if (Spot place = within(middle.node, box)) return place;
    NodeId element = named(middle.node);
    while (there(element) && !holds(box_of(element), box)) {
        const NodeId above = around_of(element);
        if (!there(above)) break;
        element = named(above);
    }
    return spot_of(element);
}

std::optional<Rect> ReviewLayer::stands(std::string_view subject, std::string_view at) const {
    if (subject.empty() || subject == tools.subject) {
        const NodeId element = found(at);
        return there(element) ? std::optional(box_of(element)) : std::nullopt;
    }
    for (const StillPlace& node : services_->still())
        for (const DomainPlace& place : node.places)
            if (place.subject == subject && place.address == at) return place.box;
    return std::nullopt;
}

// ── Marks ──

// One left before, or with a window that closed, is gone on with: its marks as they were, each where its element is now.
void ReviewLayer::take_up() {
    const auto said = tools.ask(R"({"op":"reviews"})");
    const Value* const reviews = said ? said->get("reviews") : nullptr;
    if (!reviews || !reviews->list()) return;
    const auto text = [](const Value& of, std::string_view key) { return std::string(of.get(key) ? of.get(key)->as_string() : std::string_view{}); };
    for (const Value& review : *reviews->list()) {
        const Value* const marks = review.get("marks");
        if (text(review, "state") != "making" || !marks || !marks->list()) continue;
        for (const Value& one : *marks->list()) {
            ReviewMark mark{.id = static_cast<std::uint64_t>(one.get("id") ? one.get("id")->as_int() : 0), .subject = text(one, "subject"), .at = text(one, "address"), .with = {}, .node = {}, .part = {}, .ink = {}, .words = {}, .puts = {}, .asks = text(one, "asks")};
            if (const Value* const puts = one.get("puts"); puts && puts->map())
                for (const auto& [property, value] : *puts->map()) mark.puts.emplace(property, value.json());
            if (const auto box = stands(mark.subject, mark.at)) mark.node = *box;
            const auto across = [&](double x) { return mark.node.x + static_cast<float>(x) * mark.node.width; };
            const auto down = [&](double y) { return mark.node.y + static_cast<float>(y) * mark.node.height; };
            const Value* const thread = one.get("thread");
            if (thread && thread->list() && !thread->list()->empty()) mark.words = text(thread->list()->front(), "text");
            if (const Value* const box = one.get("box"); box && box->list() && box->list()->size() == 4) {
                const Value::List& at = *box->list();
                mark.part = Rect{across(at[0].as_double()), down(at[1].as_double()), static_cast<float>(at[2].as_double()) * mark.node.width, static_cast<float>(at[3].as_double()) * mark.node.height};
            }
            if (const Value* const ink = one.get("ink"); ink && ink->list())
                for (const Value& line : *ink->list()) {
                    std::vector<Point> points;
                    if (line.list())
                        for (std::size_t at = 0; at + 1 < line.list()->size(); at += 2) points.push_back({across((*line.list())[at].as_double()), down((*line.list())[at + 1].as_double())});
                    if (points.size() > 1) mark.ink.push_back(std::move(points));
                }
            if (const Value* const with = one.get("with"); with && with->list())
                for (const Value& other : *with->list()) mark.with.emplace_back(other.as_string());
            if (mark.id) marks_.push_back(std::move(mark));
        }
    }
    count_.set(static_cast<std::int64_t>(marks_.size()));
    services_->invalidate_paint(node_);
}

// What is being written is put down as it rests, not only once the next mark is begun.
void ReviewLayer::keep_soon() {
    (void)services_->ambient_after(seconds(0.6), [this, still = std::weak_ptr<int>(alive_), mine = ++written_] {
        if (!still.expired() && mine == written_ && chosen_ && *chosen_ < marks_.size()) keep(*chosen_);
    });
}

ReviewMark& ReviewLayer::begin(const Spot& on) {
    marks_.push_back({.id = 0, .subject = on.subject, .at = on.at, .with = {}, .node = on.box, .part = {}, .ink = {}, .words = {}, .puts = {}});
    count_.set(static_cast<std::int64_t>(marks_.size()));
    choose(marks_.size() - 1);
    return marks_.back();
}

void ReviewLayer::press(const Spot& on, bool also) {
    if (!on) return;
    if (also && chosen_ && marks_[*chosen_].subject == on.subject && marks_[*chosen_].at != on.at) {
        std::vector<std::string>& with = marks_[*chosen_].with;
        if (const auto had = std::ranges::find(with, on.at); had != with.end()) with.erase(had);
        else if (with.size() < most_beside) with.push_back(on.at);
        services_->invalidate_paint(node_);
        return;
    }
    // One already marked whole is that mark again.
    if (const auto had = std::ranges::find_if(marks_, [&](const ReviewMark& mark) { return mark.at == on.at && mark.subject == on.subject && !mark.part && mark.ink.empty(); }); had != marks_.end())
        return choose(static_cast<std::size_t>(had - marks_.begin()));
    (void)begin(on);
}

void ReviewLayer::frame(const Rect& box) {
    const Spot on = around(box);
    if (!on) return;
    ReviewMark& mark = begin(on);
    mark.part = box;
    // What is framed, the outermost of it.
    if (on.subject != tools.subject) {
        std::vector<DomainPlace> framed = places_of(on.node);
        std::erase_if(framed, [&](const DomainPlace& one) { return one.address == on.at || !holds(box, one.box); });
        for (const DomainPlace& one : framed)
            if (mark.with.size() < most_beside && std::ranges::none_of(framed, [&](const DomainPlace& other) { return one.address.size() > other.address.size() && one.address.starts_with(other.address) && one.address[other.address.size()] == '/'; }))
                mark.with.push_back(one.address);
        return;
    }
    const std::function<void(NodeId)> gather = [&](NodeId from) {
        for (const NodeId child : inside_of(from)) {
            const Rect inside = box_of(child);
            if (inside.width <= 0 || inside.height <= 0 || ours(child) || mark.with.size() >= most_beside) continue;
            if (holds(box, inside) && named(child) == child) mark.with.push_back(path_of(child));
            else gather(child);
        }
    };
    gather(on.node);
}

void ReviewLayer::line(std::vector<Point> points) {
    if (points.size() < 2) return;
    const std::vector<std::vector<Point>> one{std::move(points)};
    const Rect box = bounds_of(one);
    // Beside or over the mark at hand it is that mark's; else a mark of its own at what it is drawn on.
    if (chosen_) {
        const ReviewMark& at_hand = marks_[*chosen_];
        const Rect near = united(at_hand.node, at_hand.ink.empty() ? at_hand.node : bounds_of(at_hand.ink));
        if (Rect{near.x - 24, near.y - 24, near.width + 48, near.height + 48}.contains(box.center())) {
            marks_[*chosen_].ink.push_back(one.front());
            services_->invalidate_paint(node_);
            return;
        }
    }
    if (const Spot on = around(box)) begin(on).ink.push_back(one.front());
}

void ReviewLayer::choose(std::optional<std::size_t> mark) {
    if (chosen_ && chosen_ != mark && *chosen_ < marks_.size()) {
        // What says nothing was a press and no mark.
        const std::size_t left = *chosen_;
        if (marks_[left].says()) keep(left);
        else {
            marks_.erase(marks_.begin() + static_cast<std::ptrdiff_t>(left));
            if (mark && *mark > left) --*mark;
        }
    }
    chosen_ = mark;
    writes_ = mark.has_value();
    offer();
    count_.set(static_cast<std::int64_t>(marks_.size()));
    services_->recompose(node_);
    services_->invalidate_paint(node_);
}

// What of an element can be given another value in the mark itself: what a request writes, and what code works out — the
// code is changed by whoever takes the mark up. Where an expression is written, what it comes to now stands for it.
void ReviewLayer::offer() {
    offered_.clear(), puts_at_.clear();
    if (!chosen_ || !tools.ask) return;
    ReviewMark& mark = marks_[*chosen_];
    const auto said = tools.ask(std::format(R"({{"op":"props","subject":{},"at":{}}})", mlibs::quote::json(mark.subject.empty() ? tools.subject : mark.subject), mlibs::quote::json(mark.at)));
    const Value* const properties = said ? said->get("properties") : nullptr;
    if (!properties || !properties->list()) return;
    const auto is = [](const Value* value) { return value && !value->is_null(); };
    const auto now_of = [&](std::string_view name) -> const Value* {
        for (const Value& one : *properties->list())
            if (const Value* of = one.get("name"); of && of->as_string() == std::format("{}.now", name)) return one.get("value");
        return nullptr;
    };
    for (const Value& one : *properties->list()) {
        const Value *name = one.get("name"), *value = one.get("value"), *type = one.get("type"), *unit = one.get("unit");
        if (!name || !value || (!is(one.get("write")) && !is(one.get("computed")))) continue;
        if (is(one.get("computed")) && mark.source.empty()) mark.source = one.get("computed")->as_string();
        if (is(unit) && unit->as_string() == "expr") value = now_of(name->as_string());
        else if (value->is_null() && is(one.get("fallback"))) value = one.get("fallback");
        if (value && (value->list() || value->map())) continue;
        const bool words = is(value) ? value->type() == Value::Type::text : is(type) && (type->as_string() == "text" || type->as_string() == "choice");
        offered_.push_back({.property = std::string(name->as_string()), .value = is(value) ? value->json() : words ? "\"\"" : "", .words = words});
    }
    if (offered_.empty()) return;
    const auto wanted = std::ranges::find(offered_, mark.puts.empty() ? std::string("text") : mark.puts.begin()->first, &Offered::property);
    puts_at_ = wanted == offered_.end() ? offered_.front().property : wanted->property;
}

void ReviewLayer::keep(std::size_t index) {
    ReviewMark& mark = marks_[index];
    if (!tools.ask || !mark.says()) return;
    const NodeId element = mark.subject.empty() || mark.subject == tools.subject ? found(mark.at) : NodeId{};
    const Rect whole = box_of(around_of(node_));
    const auto request = [&] { return review_request(mark, mark.subject.empty() ? std::string_view(tools.subject) : std::string_view(mark.subject), {whole.width, whole.height}, services_->pixel_scale(), there(element) && tools.built_at ? tools.built_at(element) : mark.source); };
    const std::string says = request();
    if (says == mark.kept) return;  // as it was put down
    const auto done = tools.ask(says);
    if (!done) return refused_.set(done.error());
    refused_.set("");
    if (const Value* id = done->get("id"); id && !mark.id) mark.id = static_cast<std::uint64_t>(id->as_int());
    mark.kept = request();
}

void ReviewLayer::drop(std::size_t index) {
    if (const std::uint64_t id = marks_[index].id; id && tools.ask) (void)tools.ask(std::format(R"({{"op":"annotate","id":{},"remove":true}})", id));
    marks_.erase(marks_.begin() + static_cast<std::ptrdiff_t>(index));
    chosen_.reset();
    choose(std::nullopt);
    services_->focus(node_);
}

void ReviewLayer::hand_over() {
    choose(std::nullopt);
    if (marks_.empty() && whole_.empty()) return refused_.set(word("nothing"));
    if (tools.ask)
        if (const auto done = tools.ask(std::format(R"({{"op":"review.submit","words":{}}})", mlibs::quote::json(whole_))); !done) return refused_.set(done.error());
    services_->let_go();
    reviewing.set(false);
}

void ReviewLayer::leave() {
    choose(std::nullopt);
    if (tools.ask) (void)tools.ask(R"({"op":"review.leave"})");
    services_->let_go();
    reviewing.set(false);
}

// ── What the person does ──

// By keys alone: out of an element and into it, and along those beside it.
void ReviewLayer::walk(Key key) {
    const Spot at = hovered_ ? hovered_ : under(pointed(box_of(node_).center()));
    if (!at) return;
    const auto to = [&](Spot spot) { hovered_ = std::move(spot), services_->invalidate_paint(node_); };
    // The next of some to the right, or to the left, of the one it is at.
    const auto next = [&](std::size_t own, std::size_t count) { return (own + (key == Key::right ? 1 : count - 1)) % count; };
    // Among the places of a domain's: in and out of one another by their addresses.
    const std::vector<DomainPlace> places = places_of(at.node);
    const auto inside = [](std::string_view inner, std::string_view outer) { return inner.size() > outer.size() && inner.starts_with(outer) && (outer.empty() || inner[outer.size()] == '/'); };
    const auto outer_of = [&](std::string_view address) {
        const DomainPlace* nearest = nullptr;
        for (const DomainPlace& one : places)
            if (inside(address, one.address) && (!nearest || one.address.size() > nearest->address.size())) nearest = &one;
        return nearest;
    };
    const auto of = [&](const DomainPlace& place) { return Spot{.node = at.node, .subject = place.subject, .at = place.address, .box = place.box}; };
    const auto among = [&](std::string_view outer) {
        std::vector<const DomainPlace*> out;
        for (const DomainPlace& one : places)
            if (const DomainPlace* const around = outer_of(one.address); (around ? std::string_view(around->address) : std::string_view()) == outer) out.push_back(&one);
        return out;
    };
    if (at.subject != tools.subject) {
        const DomainPlace* const outer = outer_of(at.at);
        if (key == Key::up) return to(outer ? of(*outer) : spot_of(named(at.node)));
        const auto line = among(key == Key::down ? std::string_view(at.at) : outer ? std::string_view(outer->address) : std::string_view());
        if (line.empty()) return;
        const auto own = std::ranges::find(line, at.at, [](const DomainPlace* one) -> std::string_view { return one->address; });
        return to(of(*line[key == Key::down || own == line.end() ? 0 : next(static_cast<std::size_t>(own - line.begin()), line.size())]));
    }
    const auto beside = [&](NodeId parent) {
        std::vector<NodeId> out;
        for (const NodeId child : inside_of(parent))
            if (const Rect box = box_of(child); box.width > 0 && box.height > 0 && !ours(child)) out.push_back(child);
        return out;
    };
    if (key == Key::up) {
        if (const NodeId above = around_of(at.node); there(above)) to(spot_of(named(above)));
    } else if (key == Key::down) {
        if (const auto first = among(""); !first.empty()) to(of(*first.front()));
        else if (const auto inner = beside(at.node); !inner.empty()) to(spot_of(inner.front()));
    } else if (const auto along = beside(around_of(at.node)); !along.empty()) {
        const auto own = std::ranges::find(along, at.node);
        to(spot_of(along[own == along.end() ? 0 : next(static_cast<std::size_t>(own - along.begin()), along.size())]));
    }
}

bool ReviewLayer::on_event(EventContext& ctx, const InputEvent& e) {
    if (const auto* key = std::get_if<KeyEvent>(&e); key && key->kind == KeyKind::down) {
        const bool chord = key->mods.has(Modifier::ctrl) || key->mods.has(Modifier::meta);
        if (key->key == Key::enter && chord) return hand_over(), true;
        // (A mark put down gives the keys back to the layer: the box that had them is gone.)
        if (key->key == Key::escape) return chosen_ ? (choose(std::nullopt), services_->focus(node_)) : leave(), true;
        if (ctx.services.state(node_).focused) {
            if (key->key == Key::up || key->key == Key::down || key->key == Key::left || key->key == Key::right) return walk(key->key), true;
            if (key->key == Key::enter) return press(hovered_, key->mods.has(Modifier::shift)), true;
            if (key->key == Key::digit1 && !chord) return look(0, {}, {}), true;  // the whole of it again
            if (key->key == Key::p && !chord) return pen_.set(!pen_.peek()), true;
            if ((key->key == Key::delete_ || key->key == Key::backspace) && chosen_) return drop(*chosen_), true;
        }
        return false;
    }
    // The picture held still is looked at as a canvas is: a wheel nearer or farther, two fingers along it.
    if (const auto* wheel = std::get_if<WheelEvent>(&e)) {
        if (wheel->precise && !wheel->mods.has(Modifier::ctrl) && !wheel->mods.has(Modifier::meta)) look(1, wheel->position, {-wheel->delta.x, -wheel->delta.y});
        else look(std::exp(-static_cast<double>(wheel->delta.y) * (wheel->precise ? 0.01 : 0.0025)), wheel->position, {});
        return true;
    }
    const auto* pointer = std::get_if<PointerEvent>(&e);
    if (!pointer) return false;
    const Point at_pointer = pointed(pointer->position);
    switch (pointer->kind) {
        case PointerKind::move:
            if (!from_) {
                if (Spot over = under(at_pointer); !(over == hovered_)) hovered_ = std::move(over), ctx.repaint();
                return true;
            }
            if (pen_.peek()) {
                if (drawn_.empty() || std::hypot(at_pointer.x - drawn_.back().x, at_pointer.y - drawn_.back().y) >= step_of_line) drawn_.push_back(at_pointer);
            } else if (framed_ || std::hypot(at_pointer.x - from_->x, at_pointer.y - from_->y) >= moved_enough) framed_ = between(*from_, at_pointer);
            ctx.repaint();
            return true;
        case PointerKind::down:
            if (pointer->type == PointerType::mouse && pointer->button != MouseButton::left) return true;
            from_ = at_pointer;
            drawn_.clear();
            if (pen_.peek()) drawn_.push_back(at_pointer);
            ctx.services.capture_pointer(node_);
            ctx.services.focus(node_);
            return true;
        case PointerKind::up: {
            if (!from_) return true;
            ctx.services.release_pointer();
            const std::optional<Rect> box = std::exchange(framed_, std::nullopt);
            const Point at = *std::exchange(from_, std::nullopt);
            if (pen_.peek()) line(std::exchange(drawn_, {}));
            else if (box) frame(*box);
            else press(under(at), pointer->mods.has(Modifier::shift));
            ctx.repaint();
            return true;
        }
        case PointerKind::cancel: from_.reset(), framed_.reset(), drawn_.clear(), ctx.repaint(); return true;
        case PointerKind::leave: hovered_ = {}, ctx.repaint(); return true;
        default: return true;
    }
}

// ── What it draws ──

void ReviewLayer::paint(PaintContext& ctx) const {
    const Theme& theme = ctx.theme;
    const Point own = origin();
    const auto here = [&](const Rect& in_picture) {
        const Rect window = shown(in_picture);
        return Rect{window.x - own.x, window.y - own.y, window.width, window.height};
    };
    const auto outline = [&](const Rect& box, Color color, float width) {
        ctx.list.stroke_round_rect({box.x - 1, box.y - 1, box.width + 2, box.height + 2}, CornerRadii::all(3), width, mrender::Paint::solid(color));
    };
    const auto stroke = [&](const std::vector<Point>& points, Color color) {
        if (points.size() < 2) return;
        const auto placed = [&](Point point) {
            const Rect window = shown({point.x, point.y, 0, 0});
            return Point{window.x - own.x, window.y - own.y};
        };
        mrender::Path path;
        path.move_to(placed(points[0]));
        // Through the middles of its steps, each point pulling: a hand's line without corners.
        for (std::size_t index = 1; index + 1 < points.size(); ++index)
            path.quad_to(placed(points[index]), placed({(points[index].x + points[index + 1].x) / 2, (points[index].y + points[index + 1].y) / 2}));
        path.line_to(placed(points.back()));
        mrender::StrokeStyle style;
        style.width = 3, style.cap = mrender::LineCap::round, style.join = mrender::LineJoin::round;
        ctx.list.stroke_path(path, style, mrender::Paint::solid(color));
    };
    if (hovered_ && !from_) outline(here(hovered_.box), theme.color("accent").with_alpha(0.6f), 1.5f);
    for (std::size_t index = 0; index < marks_.size(); ++index) {
        const ReviewMark& mark = marks_[index];
        const Color tone = tone_of(theme, mark.asks);
        const Rect box = here(mark.part.value_or(mark.node));
        ctx.list.fill_round_rect(box, CornerRadii::all(3), mrender::Paint::solid(tone.with_alpha(chosen_ == index ? 0.12f : 0.06f)));
        outline(box, tone, chosen_ == index ? 2.0f : 1.5f);
        for (const std::string& other : mark.with)
            if (const auto place = stands(mark.subject, other)) outline(here(*place), tone.with_alpha(0.7f), 1);
        for (const auto& points : mark.ink) stroke(points, tone);
        const Rect sign{std::clamp(box.x - sign_side / 2, 2.0f, std::max(2.0f, ctx.size.width - sign_side - 2)), std::clamp(box.y - sign_side / 2, 2.0f, std::max(2.0f, ctx.size.height - sign_side - 2)), sign_side, sign_side};
        ctx.list.fill_round_rect(sign, CornerRadii::all(sign_side / 2), mrender::Paint::solid(tone));
        parts::Label number;
        number.set_style("caption");
        number.set_text(std::format("{}{}", index + 1, mark.asks == "question" ? "?" : mark.asks == "keep" ? "=" : ""));
        const Color ink = theme.color("on_accent");
        const Size size = number.measure(ctx.services, ink);
        // What it puts, beside its number: read on the picture without opening the mark.
        if (!mark.puts.empty()) {
            std::string said;
            for (const auto& [property, value] : mark.puts) said += std::format("{}{} → {}", said.empty() ? "" : ", ", property, value);
            parts::Label puts;
            puts.set_style("caption");
            puts.set_text(said);
            const Size wide = puts.measure(ctx.services, ink);
            const Rect chip{sign.right() + 4, sign.y, wide.width + 12, sign_side};
            ctx.list.fill_round_rect(chip, CornerRadii::all(sign_side / 2), mrender::Paint::solid(tone));
            puts.paint(ctx, {chip.x + 6, chip.y + (chip.height - wide.height) / 2}, ink);
        }
        number.paint(ctx, {sign.x + (sign_side - size.width) / 2, sign.y + (sign_side - size.height) / 2}, ink);
    }
    if (framed_) outline(here(*framed_), theme.color("accent"), 1.5f);
    if (!drawn_.empty()) stroke(drawn_, theme.color("accent"));
}

void ReviewLayer::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    node.role = spec::Role::group;
    node.name = word("reviewing");
    std::string said;
    for (std::size_t index = 0; index < marks_.size(); ++index) {
        said += std::format("{}{}. {} {}: {}", said.empty() ? "" : "; ", index + 1, marks_[index].asks, marks_[index].at, marks_[index].words);
        for (const auto& [property, value] : marks_[index].puts) said += std::format(" ({} → {})", property, value);
    }
    node.description = std::move(said);
}

Element ReviewLayer::strip() {
    const auto counted = [count = count_] {
        const std::int64_t marks = count.get();
        return marks == 0 ? word("how") : word("count", Value{}.set("count", marks));
    };
    // As wide as it asks, or as there is: its words give way first, then its field; its buttons are always whole.
    Element how = text({.id = "count", .text = derive(counted), .style = "caption", .max_lines = 1});
    how.prop("min_width", Source(Value(0.0))).prop("shrink", Source(Value(100.0)));
    Element whole = text_box({.id = "whole", .label = word("whole"), .placeholder = word("whole"), .on_changed = [this](std::string words) { whole_ = std::move(words); },
                              .on_submitted = [this](std::string) { hand_over(); }, .width = 260});
    whole.prop("min_width", Source(Value(96.0))).prop("shrink", Source(Value(1.0)));
    const auto firm = [](Element element) {
        element.prop("shrink", Source(Value(0.0)));
        return element;
    };
    Element out = row({.id = "strip", .min_width = 0, .padding = Edges(8, 10), .gap = 10, .align = "center", .background = "surface", .border_color = "border", .border_width = 1, .radius = 12, .shadow = "lg", .label = word("reviewing")},
                      {firm(icon({.color = "accent", .name = "review", .size = 18.0})), std::move(how), std::move(whole),
                       firm(tool_button({.id = "pen", .label = word("pen"), .selected = pen_, .on_activated = [this] { pen_.set(!pen_.peek()); }}, {icon({.name = "pen", .size = 16.0})})),
                       when([refused = refused_] { return !refused.get().empty(); }, [refused = refused_] { return text({.id = "refused", .text = derive([refused] { return refused.get(); }), .style = "caption", .color = "danger", .max_lines = 2, .max_width = 220}); }),
                       firm(button({.id = "leave", .text = word("leave"), .variant = ButtonVariant::ghost, .on_activated = [this] { leave(); }})),
                       firm(button({.id = "submit", .text = word("submit"), .variant = ButtonVariant::primary, .on_activated = [this] { hand_over(); }}))});
    Element foot = row({.id = "foot", .padding = Edges(0, 12), .justify = "center"}, {std::move(out)});
    foot.prop("position", Source(Value("absolute"))).prop("left", Source(Value(0.0))).prop("right", Source(Value(0.0))).prop("bottom", Source(Value(16.0)));
    foot.prop("pointer_events", Source(Value("children")));
    return foot;
}

// The value itself, said as it should be: which property, and what it is to be. As it was, nothing is put.
Element ReviewLayer::puts_row(std::size_t index) {
    const ReviewMark& mark = marks_[index];
    std::vector<std::string> names;
    for (const Offered& one : offered_) names.push_back(one.property);
    const Offered& at = *std::ranges::find(offered_, puts_at_, &Offered::property);
    const auto put = mark.puts.find(at.property);
    const std::string& value = put == mark.puts.end() ? at.value : put->second;
    const auto shown = parse_json(value);
    Element property = combobox({.id = "property", .label = word("property"), .options = std::move(names), .value = puts_at_,
                                 .on_changed = [this](std::string name) { puts_at_ = std::move(name), services_->recompose(node_); }, .width = 110});
    Element to = text_box({.id = "puts", .label = word("puts"), .text = at.words && shown ? std::string(shown->as_string()) : value,
                           .on_changed =
                               [this, index, property = at.property, was = at.value, words = at.words](std::string text) {
                                   if (index >= marks_.size()) return;
                                   const std::string now = words ? mlibs::quote::json(text) : text;
                                   if (now == was || !parse_json(now)) marks_[index].puts.erase(property);
                                   else marks_[index].puts[property] = now;
                                   keep_soon();
                                   services_->invalidate_paint(node_);
                               },
                           .on_submitted = [this](std::string) { choose(std::nullopt), services_->focus(node_); }, .grow = 1});
    to.key = puts_at_;
    for (Element* each : {&property, &to}) each->prop("min_width", Source(Value(0.0)));  // both within the bubble
    return row({.gap = 8, .align = "center"}, {std::move(property), std::move(to)});
}

Element ReviewLayer::bubble(std::size_t index) {
    const ReviewMark& mark = marks_[index];
    const Rect whole = box_of(node_);
    const Rect box = shown(mark.part.value_or(mark.ink.empty() ? mark.node : united(mark.node, bounds_of(mark.ink))));
    // Beside what it marks, never over it: under it, else over it, within the window.
    const float tall = offered_.empty() ? 150 : 190;
    const float left = std::clamp(box.x - whole.x, 8.0f, std::max(8.0f, whole.width - bubble_width - 8));
    const float below = box.bottom() - whole.y + 10;
    const float top = below + tall <= whole.height - 72 ? below : std::max(8.0f, box.y - whole.y - tall - 10);
    std::vector<std::string> labels{word("change"), word("question"), word("keep")};
    Element out = column({.id = "says", .width = bubble_width, .padding = Edges(10), .gap = 8, .background = "surface", .border_color = "border", .border_width = 1, .radius = 10, .shadow = "lg", .label = word("mark", Value{}.set("number", static_cast<std::int64_t>(index + 1)))},
                         {text_box({.id = "words", .label = word("what"), .multiline = true, .placeholder = word("what"), .submit_on_enter = true, .text = mark.words,
                                    .on_changed =
                                        [this, index](std::string words) {
                                            if (index < marks_.size()) marks_[index].words = std::move(words), keep_soon();
                                        },
                                    .on_submitted = [this](std::string) { choose(std::nullopt), services_->focus(node_); }}),
                          row({.gap = 8, .align = "center"},
                              {segmented({.id = "asks", .label = word("asks"), .labels = std::move(labels), .options = std::vector<std::string>(asks_words.begin(), asks_words.end()), .value = mark.asks,
                                          .on_changed =
                                              [this, index](std::string asks) {
                                                  if (index >= marks_.size()) return;
                                                  marks_[index].asks = std::move(asks);
                                                  keep_soon();
                                                  services_->invalidate_paint(node_);
                                              }}),
                               spacer(), tool_button({.id = "drop", .label = word("drop"), .on_activated = [this, index] { if (index < marks_.size()) drop(index); }}, {icon({.name = "close", .size = 16.0})})})});
    if (!offered_.empty()) out.children.insert(out.children.begin() + 1, puts_row(index));
    out.key = std::format("{}", mark.at);
    out.prop("position", Source(Value("absolute"))).prop("left", Source(Value(static_cast<double>(left)))).prop("top", Source(Value(static_cast<double>(top))));
    return out;
}

std::vector<Element> ReviewLayer::compose() {
    std::vector<Element> out;
    out.push_back(strip());
    if (chosen_ && *chosen_ < marks_.size()) out.push_back(bubble(*chosen_));
    return out;
}

}  // namespace omui
