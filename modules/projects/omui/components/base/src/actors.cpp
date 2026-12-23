module omui.ui.base;

import std;
import omui.core;
import omui.view;
import meng.agent;
import mrender.vector;

namespace omui {

namespace {

constexpr float row_h = 28, pad_x = 8, time_w = 44, dot = 8;

// "{code}" and "{agent}" in a phrase, filled in.
std::string filled(std::string text, const AgentLink& l) {
    const std::string agent = l.agent.empty() ? std::string("Your agent") : l.agent;  // held: the views below read it
    for (const auto& [key, with] : {std::pair<std::string_view, std::string_view>{"{code}", l.code}, {"{agent}", agent}})
        for (auto at = text.find(key); at != std::string::npos; at = text.find(key, at + with.size())) text.replace(at, key.size(), with);
    return text;
}

// A path as a record says it: its last two segments (the node and what holds it); the window's, app.
std::string short_path(std::string_view path) {
    if (path.empty()) return "app";
    int seen = 0;
    for (std::size_t i = path.size(); i-- > 0;)
        if (path[i] == '/' && ++seen == 2) return std::format("…{}", path.substr(i));
    return std::string(path);
}

// What an action was given, briefly: its value, else its arguments.
std::string given(const Value& args) {
    if (args.is_null()) return {};
    if (const auto* m = args.map(); m && m->size() == 1 && args.get("value")) return args.get("value")->json();
    std::string j = args.json();
    if (j == "{}") return {};
    return j.size() > 40 ? j.substr(0, 39) + "…" : j;
}

// Who, as a record says it: the actor's own name (agent:guide → guide).
// What a card over the page should not cover: the boxes of the page's leaves
// (window coordinates), but the presence's own and those inside the node acted on.
std::vector<Rect> page_leaves(const Services& services, NodeId presence, const Rect& acted_on) {
    NodeId top = presence;
    while (services.parent(top)) top = services.parent(top);
    std::vector<Rect> out;
    std::vector<NodeId> pending{top};
    for (std::size_t visited = 0; !pending.empty() && visited < 4096; ++visited) {
        const NodeId node = pending.back();
        pending.pop_back();
        if (node == presence) continue;
        const auto children = services.children(node);
        if (!children.empty()) {
            pending.insert(pending.end(), children.begin(), children.end());
            continue;
        }
        const Rect box = services.bounds(node);
        const bool inside = box.x >= acted_on.x && box.y >= acted_on.y && box.right() <= acted_on.right() && box.bottom() <= acted_on.bottom();
        if (!box.empty() && !inside) out.push_back(box);
    }
    return out;
}

// Whether the hit test finds `node` at some point of `box` (window coordinates; a point where it has no size): the node
// itself, something inside it, or what holds it where it takes no hits. What another surface covers is not found.
bool reached(const Services& services, NodeId node, const Rect& box) {
    if (!node) return false;
    const auto within = [&](NodeId outer, NodeId inner) {
        for (; inner; inner = services.parent(inner))
            if (inner == outer) return true;
        return false;
    };
    const float across = std::min(2.0f, box.width / 2), down = std::min(2.0f, box.height / 2);
    for (const Point at : {Point{box.x + box.width / 2, box.y + box.height / 2}, Point{box.x + across, box.y + down}, Point{box.right() - across, box.y + down},
                           Point{box.x + across, box.bottom() - down}, Point{box.right() - across, box.bottom() - down}}) {
        const NodeId hit = services.hit_test(at);
        if (hit && (within(node, hit) || within(hit, node))) return true;
    }
    return false;
}

float overlap(const Rect& a, const Rect& b) {
    const float width = std::min(a.right(), b.right()) - std::max(a.x, b.x), height = std::min(a.bottom(), b.bottom()) - std::max(a.y, b.y);
    return width > 0 && height > 0 ? width * height : 0;
}

std::string_view who(std::string_view actor) {
    const auto colon = actor.find(':');
    return colon == std::string_view::npos ? actor : actor.substr(colon + 1);
}

std::optional<std::uint64_t> entry_of(std::string_view key) {
    std::uint64_t i = 0;
    if (key.empty() || std::from_chars(key.data(), key.data() + key.size(), i).ec != std::errc{}) return std::nullopt;
    return i;
}

}  // namespace

void ActorLog::mounted() {
    status_.set_style("label");
    status_.set_max_lines(1);
    empty_.set_style("label");
    services().follow_actions(node(), true);  // a new record, a link's new state: laid out and stated again
}

void ActorLog::prop_changed(ActorLogProp) {
    if (!attached()) return;
    services().invalidate_layout(node());
    services().invalidate_semantics(node());
}

std::string ActorLog::phrase(std::string_view key) const {
    if (const Value* own = props.phrases.get(key); own && !own->as_string().empty()) return std::string(own->as_string());
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 10> english{{
        {"idle", "Your agent is not linked."},
        {"waiting", "Waiting for your agent — code {code}"},
        {"paired", "{agent} is linked"},
        {"lost", "{agent}'s bridge went; looking for it again"},
        {"expired", "The code expired: link again for a new one"},
        {"stopped", "The link ended"},
        {"empty", "No agent has acted here."},
        {"undo", "Undo"},
        {"asked", "asked you"},
        {"refused", "refused"},
    }};
    for (const auto& [k, v] : english)
        if (k == key) return std::string(v);
    return std::string(key);
}

std::string ActorLog::status() const {
    if (!props.link || !attached()) return {};
    const AgentLink& l = services().agent_link();
    if (l.state == "unavailable") return {};
    return filled(phrase(l.state), l);
}

std::vector<const ActionEntry*> ActorLog::records() const {
    std::vector<const ActionEntry*> out;
    if (!attached()) return out;
    const auto journal = services().action_journal();
    const std::size_t limit = static_cast<std::size_t>(std::max<std::int64_t>(0, props.limit));
    // Not the undos asked of its own records: the scope's undo they performed is the record of it.
    const std::string own = services().path(node()) + "/";
    for (auto it = journal.rbegin(); it != journal.rend() && out.size() < limit; ++it)
        if (it->actor.starts_with(props.actors) && !it->path.starts_with(own)) out.push_back(&*it);
    std::ranges::reverse(out);
    return out;
}

std::string ActorLog::said(const ActionEntry& e) const {
    const std::string args = given(e.args);
    const std::string tag = e.exit_code == spec::exit_code::success      ? std::string()
                            : e.exit_code == spec::exit_code::needs_answer ? std::format(" — {}", phrase("asked"))
                                                                           : std::format(" — {}", phrase("refused"));
    return std::format("{} {} {}{}{}{}", who(e.actor), e.action, short_path(e.path), args.empty() ? "" : " ", args, tag);
}

Size ActorLog::measure(MeasureContext&, std::optional<float> width, std::optional<float> height, mlibs::layout::Available, mlibs::layout::Available) {
    const std::size_t n = records().size();
    const float h = (status().empty() ? 0.0f : row_h) + static_cast<float>(std::max<std::size_t>(n, 1)) * row_h;
    return {width.value_or(320), height.value_or(h)};
}

void ActorLog::paint(PaintContext& ctx) const {
    const Theme& th = ctx.theme;
    const float w = ctx.size.width;
    float y = 0;
    if (const std::string st = status(); !st.empty()) {
        // The link: a dot in its state's colour, then what it is.
        const std::string& state = services().agent_link().state;
        const Color c = state == "paired"                         ? th.color("success")
                        : state == "waiting"                      ? th.color("accent")
                        : state == "lost" || state == "expired"   ? th.color("warning")
                                                                  : th.color("text_disabled");
        ctx.list.fill_round_rect({pad_x, y + (row_h - dot) / 2, dot, dot}, CornerRadii::all(dot / 2), mrender::Paint::solid(c));
        status_.set_text(st);
        const Size t = status_.measure(ctx.services, th.color("text"), w - (2 * pad_x + dot + 8));
        status_.paint(ctx, {pad_x + dot + 8, y + (row_h - t.height) / 2}, th.color("text"));
        y += row_h;
    }
    const auto recs = records();
    rows_.clear();
    undo_at_.clear();
    shown_.clear();
    if (recs.empty()) {
        empty_.set_text(phrase("empty"));
        const Size t = empty_.measure(ctx.services, th.color("text_muted"), w - 2 * pad_x);
        empty_.paint(ctx, {pad_x, y + (row_h - t.height) / 2}, th.color("text_muted"));
        return;
    }
    times_.resize(recs.size());
    texts_.resize(recs.size());
    undos_.resize(recs.size());
    // When, from its actors' first record on: how far into their session each came.
    double since = recs.front()->at;
    for (const ActionEntry& e : services().action_journal())
        if (e.actor.starts_with(props.actors)) {
            since = e.at;
            break;
        }
    for (std::size_t i = 0; i < recs.size(); ++i) {
        const ActionEntry& e = *recs[i];
        const Rect r{0, y, w, row_h};
        rows_.push_back(r);
        shown_.push_back(e.id);
        if (hover_ == static_cast<int>(i)) ctx.list.fill_round_rect(r, CornerRadii::all(4), mrender::Paint::solid(th.color("surface_variant")));
        // When (m:ss since the first), what, and its Undo while it is the last its history holds.
        parts::Label& when = times_[i];
        when.set_style("caption");
        const auto s = static_cast<std::int64_t>(e.at - since);
        when.set_text(std::format("{}:{:02}", s / 60, s % 60));
        const Size tw = when.measure(ctx.services, th.color("text_muted"));
        when.paint(ctx, {pad_x, y + (row_h - tw.height) / 2}, th.color("text_muted"));
        float right = w - pad_x;
        Rect undo_box{};
        if (services().undoes(e.id)) {
            parts::Label& u = undos_[i];
            u.set_style("label");
            u.set_text(phrase("undo"));
            const Size uw = u.measure(ctx.services, th.color("accent"));
            undo_box = {right - uw.width - 8, y + 4, uw.width + 8, row_h - 8};
            u.paint(ctx, {undo_box.x + 4, y + (row_h - uw.height) / 2}, th.color("accent"));
            right = undo_box.x - 8;
        }
        undo_at_.push_back(undo_box);
        parts::Label& text = texts_[i];
        text.set_style("label");
        text.set_max_lines(1);
        text.set_text(said(e));
        const Color tc = e.exit_code == spec::exit_code::success ? th.color("text") : th.color("text_muted");
        const Size t = text.measure(ctx.services, tc, std::max(0.0f, right - (pad_x + time_w)));
        text.paint(ctx, {pad_x + time_w, y + (row_h - t.height) / 2}, tc);
        y += row_h;
    }
}

void ActorLog::paint_over(PaintContext& ctx) const {
    if (!(ctx.state.focused && ctx.state.focus_visible) || focus_ >= rows_.size()) return;
    parts::focus_ring(ctx, rows_[focus_], CornerRadii::all(4));
}

void ActorLog::point(int row) {
    const auto journal = services().action_journal();
    if (row >= 0 && static_cast<std::size_t>(row) < shown_.size() && shown_[row] >= 1 && shown_[row] <= journal.size()) {
        services().point_out(node(), journal[shown_[row] - 1].path);
        pointing_ = true;
    } else if (pointing_) {
        services().point_out(node(), "");
        pointing_ = false;
    }
}

bool ActorLog::on_event(EventContext& ctx, const InputEvent& e) {
    if (const auto* p = std::get_if<PointerEvent>(&e)) {
        int over = -1;
        for (std::size_t i = 0; i < rows_.size(); ++i)
            if (rows_[i].contains(ctx.local)) over = static_cast<int>(i);
        if (p->kind == PointerKind::leave) over = -1;
        if (over != hover_) {
            hover_ = over;
            point(over);  // the node it acted on, outlined: not a cursor
            ctx.repaint();
        }
        if (p->kind == PointerKind::up && over >= 0 && undo_at_[over].contains(ctx.local)) {
            (void)undo(shown_[over], nullptr);
            return true;
        }
        return over >= 0 && (p->kind == PointerKind::down || p->kind == PointerKind::up);
    }
    if (const auto* k = std::get_if<KeyEvent>(&e); k && k->kind == KeyKind::down && (k->key == Key::enter || k->key == Key::space)) {
        if (focus_ < shown_.size() && services().undoes(shown_[focus_])) (void)undo(shown_[focus_], nullptr);
        return true;
    }
    return false;
}

ActResult ActorLog::undo(std::uint64_t entry, const Actor* actor) {
    if (!services().undo_entry(entry, actor))
        return ActResult::fail(std::format("action {} is not the last its history holds now: undo what came after it first", entry));
    emit_undone(static_cast<std::int64_t>(entry));
    services().invalidate_paint(node());
    return ActResult::done(Value(static_cast<std::int64_t>(entry)));
}

spec::SemanticNode ActorLog::item(std::string_view path, const ActionEntry& e) const {
    spec::SemanticNode n;
    n.id = std::format("{}/{}", path, e.id);
    n.role = Role::list_item;
    n.name = said(e);
    n.value = Value{}.set("actor", e.actor).set("action", e.action).set("node", e.path).set("args", e.args).set("at", e.at).set(
        "exit_code", static_cast<std::int64_t>(e.exit_code));
    for (std::size_t i = 0; i < shown_.size() && attached(); ++i)
        if (shown_[i] == e.id) {
            const Rect b = services().bounds(node());
            n.bounds = {b.x + rows_[i].x, b.y + rows_[i].y, rows_[i].width, rows_[i].height};
        }
    if (attached() && services().undoes(e.id)) n.actions.push_back({"undo", Effect::reversible, {}, {}, {}});
    return n;
}

void ActorLog::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = "What agents did here";
    const std::string state = attached() ? services().agent_link().state : std::string("unavailable");
    node.value = Value{}.set("link", state).set("records", static_cast<std::int64_t>(records().size()));
}

std::vector<spec::SemanticNode> ActorLog::virtual_items(std::string_view path) const {
    std::vector<spec::SemanticNode> out;
    for (const ActionEntry* e : records()) out.push_back(item(path, *e));
    return out;
}

std::optional<spec::SemanticNode> ActorLog::virtual_item(std::string_view path, std::string_view key) const {
    const auto id = entry_of(key);
    if (!id) return std::nullopt;
    for (const ActionEntry* e : records())
        if (e->id == *id) return item(path, *e);
    return std::nullopt;
}

ActResult ActorLog::act_item(ActContext& ctx, std::string_view key, std::string_view action) {
    const auto id = entry_of(key);
    if (!id || action != "undo") return ActResult::fail(std::format("a record is undone, not '{}'", action));
    return undo(*id, ctx.actor);
}

ActResult ActorLog::next(ActContext&) {
    if (focus_ + 1 < shown_.size()) ++focus_, services().invalidate_paint(node());
    point(static_cast<int>(focus_));
    return ActResult::done();
}

ActResult ActorLog::previous(ActContext&) {
    if (focus_ > 0) --focus_, services().invalidate_paint(node());
    point(static_cast<int>(focus_));
    return ActResult::done();
}

// ── Who is at work here ──

namespace {

// The person at this window (the runtime's own name for what the system's devices do): never shown to themselves.
constexpr std::string_view own_participant = "person:user";

// A participant to show: a person or an agent but this window's own, whose name begins with `actors`.
bool at_work(std::string_view participant, std::string_view actors) {
    return participant != own_participant && (participant.starts_with("agent:") || participant.starts_with("person:")) && participant.starts_with(actors);
}

// The node an address of the presence book or of a claim names: subject `ui`'s is a node's path; a runtime claim's part
// is a path, read back from its first segment and the rest.
NodeId node_of(const Services& services, const meng::agent::Target& target) {
    if (target.subject == "ui") return services.find(target.at);
    return services.find(target.at.empty() ? target.subject : std::format("{}/{}", target.subject, target.at));
}

// The node that shows a target, and where in window coordinates: the node the address names, at the point when the
// place says one; else, of the nodes that show a place of a domain's (Element::shows), the largest.
struct Where {
    NodeId node{};
    Rect   at;
};
std::optional<Where> where_shown(const Services& services, const meng::agent::Target& target, const meng::agent::Place* place) {
    if (const NodeId node = node_of(services, target)) {
        const Rect box = services.bounds(node);
        if (box.empty()) return std::nullopt;
        if (place && place->count == 2) return Where{node, {box.x + static_cast<float>(place->at[0]), box.y + static_cast<float>(place->at[1]), 0, 0}};
        return Where{node, box};
    }
    std::optional<Where> out;
    float largest = 0;
    for (const auto& [node, at] : services.shown(target, place)) {
        const Rect box = services.bounds(node);
        if (const float area = box.width * box.height; area > largest) largest = area, out = Where{node, at};
    }
    return out;
}

std::optional<Rect> shown_at(const Services& services, const meng::agent::Target& target, const meng::agent::Place* place) {
    const std::optional<Where> found = where_shown(services, target, place);
    return found ? std::optional<Rect>(found->at) : std::nullopt;
}

// The participants here, in the order they came in — acting, saying, holding, pointing — and when each was last at work.
struct Came {
    std::vector<std::string>      order;
    std::map<std::string, double> latest;
};
Came who_came(const Services& services, std::string_view actors, std::string_view except) {
    Came out;
    const auto seen = [&](std::string_view actor, double at) {
        const std::string one = meng::agent::participant_of(actor);
        if (!at_work(one, actors) || one == services.window_person()) return;
        if (std::ranges::find(out.order, one) == out.order.end()) out.order.push_back(one);
        out.latest[one] = std::max(out.latest[one], at);
    };
    for (const ActionEntry& e : services.action_journal())
        if (except.empty() || !e.path.starts_with(except)) seen(e.actor, e.at);
    for (const AgentNote& note : services.agent_notes()) seen(note.actor, note.at);
    for (const meng::agent::Claim& held : services.claims()) seen(held.actor, held.since);
    if (const meng::agent::Presence* book = services.presence())
        for (const meng::agent::Participant& one : book->all()) seen(one.actor, std::max({one.pointed, one.focused, one.selected}));
    return out;
}

// One participant as a model, but for its marks and its colour.
AgentPresenceState presence_of(const Services& services, const std::string& actor, std::size_t trail, std::string_view except) {
    AgentPresenceState out;
    out.actor = actor;
    const auto theirs = [&](std::string_view other) { return meng::agent::participant_of(other) == actor; };
    const auto step_of = [&](const ActionEntry& e) {
        PresenceStep step{e.path, e.action, {}, e.at};
        if (const NodeId n = services.find(e.path); n) step.bounds = services.bounds(n);
        return step;
    };
    const auto journal = services.action_journal();
    std::vector<const ActionEntry*> acted;  // theirs, newest first
    for (auto it = journal.rbegin(); it != journal.rend(); ++it)
        if (theirs(it->actor) && (except.empty() || !it->path.starts_with(except))) acted.push_back(&*it);
    out.asking = !acted.empty() && acted.front()->exit_code == spec::exit_code::needs_answer;
    out.taken_over = services.taken_over();
    for (const AgentNote& note : services.agent_notes())
        if (theirs(note.actor)) out.note = note;
    for (const meng::agent::Claim& held : services.claims())
        if (theirs(held.actor)) out.claims.push_back(held);

    // Where they are: the book's pointer; the journal's newest node where they have never had one (an agent acting by
    // calls, whose focus or selection alone the book holds).
    const meng::agent::Presence* book = services.presence();
    const meng::agent::Participant* known = book ? book->of(actor) : nullptr;
    if (known && known->pointer) {
        const meng::agent::Target& target = known->pointer->target;
        const NodeId n = node_of(services, target);
        const std::optional<Rect> at = n ? std::optional<Rect>(services.bounds(n)) : shown_at(services, target, nullptr);
        if (at) {
            // A domain's place is said by its subject and address.
            PresenceStep step{n ? services.path(n) : std::format("{}/{}", target.subject, target.at), {}, *at, known->pointed};
            // What they did there, in its own word; else what they do with the pointer (press, drag).
            const auto there = std::ranges::find(acted, step.path, [](const ActionEntry* e) { return e->path; });
            if (there != acted.end()) step.action = (*there)->action;
            else if (known->pointer->doing.find('.') == std::string::npos) step.action = known->pointer->doing;
            out.now = std::move(step);
        }
    } else if ((!known || known->pointed == 0) && !acted.empty()) {
        out.now = step_of(*acted.front());
    }
    // A note that names a node points there while they are nowhere else (a replay's step: its maker at what it built).
    if (!out.now && out.note && !out.note->node.empty())
        if (const NodeId n = services.find(out.note->node); n) out.now = PresenceStep{out.note->node, "", services.bounds(n), out.note->at};

    // The steps before, one a node: a slider dragged in ten writes is one step.
    std::string_view last = out.now ? std::string_view(out.now->path) : std::string_view();
    for (const ActionEntry* e : acted) {
        if (out.trail.size() >= trail) break;
        if (e->path == last) continue;
        if (PresenceStep step = step_of(*e); !step.bounds.empty()) out.trail.push_back(std::move(step)), last = e->path;
    }
    std::ranges::reverse(out.trail);
    return out;
}

// The one mark that says a participant's name, of those `says` lets say it: the pointer, else where it types, else
// what it has selected, else what it holds; the others are the colour alone.
template <class Says>
void name_one(std::span<ParticipantMark> marks, const Says& says) {
    ParticipantMark* named = nullptr;
    for (const MarkKind kind : {MarkKind::pointer, MarkKind::focus, MarkKind::selection, MarkKind::claim}) {
        const auto found = std::ranges::find_if(marks, [&](const ParticipantMark& one) { return one.kind == kind && says(one); });
        if (found != marks.end()) {
            named = &*found;
            break;
        }
    }
    for (ParticipantMark& one : marks) one.named = &one == named;
}

// Each state its colour (the order in `came`) and its marks: the books' where they are on the page, and a pointer at
// where it is when the book has none to place.
void mark(const Services& services, std::vector<AgentPresenceState>& states, std::vector<std::string> came) {
    std::vector<ParticipantMark> marks;
    const std::vector<meng::agent::Claim> claims = services.claims();
    static const meng::agent::Presence nobody;
    const meng::agent::Presence* book = services.presence();
    marks = participant_marks(book ? *book : nobody, claims, own_participant, services.now().count(),
                              [&](const meng::agent::Target& target, const meng::agent::Place* place) { return shown_at(services, target, place); }, &came);
    std::erase_if(marks, [&](const ParticipantMark& one) { return one.participant == services.window_person(); });
    for (AgentPresenceState& state : states) {
        state.hue = static_cast<std::size_t>(std::ranges::find(came, state.actor) - came.begin());
        for (const ParticipantMark& one : marks)
            if (one.participant == state.actor) state.marks.push_back(one);
        auto pointer = std::ranges::find(state.marks, MarkKind::pointer, &ParticipantMark::kind);
        if (pointer == state.marks.end() && state.now && !state.now->bounds.empty()) {
            state.marks.push_back({.kind = MarkKind::pointer, .participant = state.actor, .role = {}, .hue = state.hue, .box = state.now->bounds, .address = state.now->path, .subject = "ui",
                                   .property = {}, .subtree = false, .doing = {}, .rested = 0});
            pointer = std::prev(state.marks.end());
        }
        if (pointer != state.marks.end() && state.now) pointer->doing = state.now->action;
        name_one(state.marks, [](const ParticipantMark&) { return true; });
    }
}

}  // namespace

AgentPresenceState agent_presence_state(const Services& services, std::string_view actors, std::size_t trail, std::string_view except) {
    const Came came = who_came(services, actors, except);
    if (came.order.empty()) return {};
    // Who acted last; with no action among them, who was last at work.
    std::string last = *std::ranges::max_element(came.order, {}, [&](const std::string& actor) { return came.latest.at(actor); });
    for (const ActionEntry& e : std::views::reverse(services.action_journal()))
        if (const std::string one = meng::agent::participant_of(e.actor); at_work(one, actors) && (except.empty() || !e.path.starts_with(except))) {
            last = one;
            break;
        }
    std::vector<AgentPresenceState> out{presence_of(services, last, trail, except)};
    mark(services, out, came.order);
    return std::move(out.front());
}

std::vector<AgentPresenceState> agent_presence_states(const Services& services, std::string_view actors, std::size_t trail, std::string_view except,
                                                      std::size_t limit) {
    Came came = who_came(services, actors, except);
    std::vector<std::string> shown = came.order;
    // At most `limit`: the latest at work, kept in the order they came in.
    while (shown.size() > limit)
        shown.erase(std::ranges::min_element(shown, {}, [&](const std::string& actor) { return came.latest.at(actor); }));
    std::vector<AgentPresenceState> out;
    for (const std::string& actor : shown) out.push_back(presence_of(services, actor, trail, except));
    mark(services, out, std::move(came.order));
    return out;
}

Color agent_ink(const Theme& theme, std::size_t hue) {
    // Apart from cyan (the theme's agent) and from one another; mid-tones, read on light and dark alike.
    static constexpr std::array<std::uint32_t, 7> others{0x7c3aed, 0xd97706, 0xe11d48, 0x059669, 0x2563eb, 0xc026d3, 0xea580c};
    if (hue == 0) return theme.color("agent", Color::hex(0x0891b2));
    return Color::hex(others[(hue - 1) % others.size()]);
}

bool operator==(const ParticipantMark&, const ParticipantMark&) noexcept = default;

std::string_view mark_part(MarkKind kind) noexcept {
    switch (kind) {
        case MarkKind::pointer: return "pointer";
        case MarkKind::selection: return "selection";
        case MarkKind::claim: return "claim";
        case MarkKind::focus: return "focus";
    }
    return "pointer";
}

std::string mark_said(const ParticipantMark& mark) {
    const std::string_view name = who(mark.participant);
    const std::string doing = mark.doing.empty() ? std::string() : " · " + mark.doing;
    switch (mark.kind) {
        case MarkKind::pointer: return std::format("{} points here{}", name, doing);
        case MarkKind::selection: return std::format("{} has this selected{}", name, doing);
        case MarkKind::claim: return std::format("{} holds{}{}", name, mark.property.empty() ? std::string(" this") : " " + mark.property, doing);
        case MarkKind::focus: return std::format("{} types here{}", name, doing);
    }
    return std::string(name);
}

void paint_mark(PaintContext& ctx, const ParticipantMark& mark, parts::Label& label, std::vector<Rect>* taken, std::span<const Rect> avoid) {
    const Theme& theme = ctx.theme;
    const MarkStyle& style = theme.mark(mark_part(mark.kind), mark.participant, mark.role);
    if (style.hidden) return;
    auto& out = ctx.list;
    const Color ink = style.color.empty() ? agent_ink(theme, mark.hue) : theme.color(style.color, agent_ink(theme, mark.hue));
    const MarkStyle& words = theme.mark("label", mark.participant, mark.role);
    // One part a participant for what moves as one thing (its pointer, its focus); one a place for what they hold or have selected.
    const bool single = mark.kind == MarkKind::pointer || mark.kind == MarkKind::focus;
    const std::string id = single ? mark.participant : std::format("{}|{}|{}", mark.participant, mark.address, mark.property);
    const std::string_view kind = mark_part(mark.kind);
    // The name on a pill of the participant's colour, beside `subject` (what it names).
    const auto name = [&](std::string text, const Rect& subject) {
        if (words.hidden || !mark.named) return;
        const Color on = theme.color("on_accent", Color::white());
        label.set_style("caption");
        label.set_max_lines(1);
        label.set_text(std::move(text));
        const Size size = label.measure(ctx.services, on);
        const float width = size.width + 10, height = size.height + 4, gap = 2;
        const auto within = [&](float x, float y) {
            return Rect{std::clamp(x, 0.0f, std::max(0.0f, ctx.size.width - width)), std::clamp(y, 0.0f, std::max(0.0f, ctx.size.height - height)), width, height};
        };
        const float middle = subject.y + (subject.height - height) / 2;
        const std::array<Rect, 4> sides{within(subject.x, subject.y - height - gap), within(subject.x, subject.bottom() + gap), within(subject.right() + gap, middle),
                                        within(subject.x - gap - width, middle)};
        const Rect origin = ctx.services.bounds(ctx.node);
        Rect pill = sides.front();
        float least = std::numeric_limits<float>::infinity();
        for (const Rect& side : sides) {
            float covered = overlap(side, subject) * 4;  // pushed back onto what it names
            for (const Rect& other : avoid) covered += overlap(side, other);
            if (taken)
                for (const Rect& other : *taken) covered += overlap(side, other) * 4;
            for (const float x : {0.1f, 0.5f, 0.9f})
                for (const float y : {0.2f, 0.8f})
                    if (ctx.services.control_at({origin.x + side.x + side.width * x, origin.y + side.y + side.height * y})) covered += side.width * side.height / 6;
            if (covered < least) least = covered, pill = side;
            if (covered == 0) break;
        }
        if (taken) taken->push_back(pill);
        ctx.part({.role = "label", .id = std::format("{}|{}", id, kind), .allocation = pill}, [&] {
            out.fill_round_rect(pill, CornerRadii::all(words.radius), mrender::Paint::solid(words.color.empty() ? ink : theme.color(words.color, ink)));
            label.paint(ctx, {pill.x + 5, pill.y + 2}, on);
        });
    };
    const std::string pointing = mark.doing.empty() ? std::string(who(mark.participant)) : std::format("{} · {}", who(mark.participant), mark.doing);
    if (mark.kind == MarkKind::pointer && (mark.box.width > 0 || mark.box.height > 0)) {
        // At a whole thing, no point of it known: corners round it, a little outside.
        constexpr float outside = 5;
        const Rect frame{mark.box.x - outside, mark.box.y - outside, mark.box.width + 2 * outside, mark.box.height + 2 * outside};
        const float arm = std::clamp(std::min(mark.box.width, mark.box.height) * 0.3f, 6.0f, 14.0f);
        ctx.part({.role = "pointer", .id = id, .allocation = frame, .kind = mrender::PartKind::box},
                 [&] { parts::agent_corners(out, frame, ink, arm, style.width); });
        name(pointing, frame);
        return;
    }
    if (mark.kind == MarkKind::pointer) {
        const Point at{mark.box.x, mark.box.y};
        const MarkFigure& figure = style.figure;
        const Color edge = theme.color(figure.edge_color, Color::white());
        const bool resting = style.stay > 0 && mark.rested >= style.stay;
        const Rect drawn{at.x - figure.hot.x, at.y - figure.hot.y, figure.box.width, figure.box.height};
        ctx.part({.role = "pointer", .id = id, .allocation = drawn}, [&] {
            const std::optional<mrender::Path> shape = figure.path.empty() ? std::nullopt : parts::shape_of(figure.path);
            if (resting || !shape) {
                // At rest (or a figure that does not read): a dot at the place pointed at.
                mrender::Path dot;
                dot.add_circle(at, 4);
                if (figure.edge > 0) out.stroke_path(dot, {.width = 2 * figure.edge}, mrender::Paint::solid(edge));
                out.fill_path(dot, mrender::FillRule::nonzero, mrender::Paint::solid(ink));
                return;
            }
            out.push_transform(mlibs::geom::Affine::translate(at.x - figure.hot.x, at.y - figure.hot.y));
            if (figure.edge > 0) out.stroke_path(*shape, {.width = 2 * figure.edge, .join = mrender::LineJoin::round}, mrender::Paint::solid(edge));
            out.fill_path(*shape, mrender::FillRule::nonzero, mrender::Paint::solid(ink));
            out.pop_transform();
        });
        // The name stands off the figure's box, never over the place pointed at; a dot at rest goes unnamed.
        if (!resting) name(pointing, drawn);
        return;
    }
    const float grow = mark.kind == MarkKind::focus ? 3.0f : 2.0f;
    const Rect frame{mark.box.x - grow, mark.box.y - grow, mark.box.width + 2 * grow, mark.box.height + 2 * grow};
    ctx.part({.role = kind, .id = id, .allocation = frame, .kind = mrender::PartKind::box}, [&] {
        if (style.dash.empty()) return out.stroke_round_rect(frame, theme.radii(style.radius), style.width, mrender::Paint::solid(ink));
        mrender::Path path;
        path.add_rounded_rect(frame, theme.radii(style.radius));
        out.stroke_path(path, {.width = style.width, .dashes = style.dash}, mrender::Paint::solid(ink));
    });
    // Held, it is said whole: who, the property, what for.
    name(mark.kind == MarkKind::claim ? mark_said(mark) : std::string(who(mark.participant)), frame);
}

std::vector<ParticipantMark> participant_marks(const meng::agent::Presence& book, std::span<const meng::agent::Claim> claims, std::string_view self, double now,
                                               const MarkPlace& place, std::vector<std::string>* came) {
    const std::string own = meng::agent::participant_of(self);
    std::vector<ParticipantMark> out;
    std::vector<std::string> here;
    std::vector<std::string>& order = came ? *came : here;
    const auto hue = [&order](const std::string& actor) {
        const auto found = std::ranges::find(order, actor);
        if (found != order.end()) return static_cast<std::size_t>(found - order.begin());
        order.push_back(actor);
        return order.size() - 1;
    };
    for (const meng::agent::Participant& one : book.all()) {
        if (one.actor == own) continue;
        const std::size_t colour = hue(one.actor);
        if (one.pointer) {
            const meng::agent::Place* within = one.pointer->place.count ? &one.pointer->place : nullptr;
            if (const std::optional<Rect> at = place(one.pointer->target, within))
                out.push_back({.kind = MarkKind::pointer, .participant = one.actor, .role = {}, .hue = colour, .box = *at, .address = one.pointer->target.at, .subject = one.pointer->target.subject, .property = {},
                               .subtree = false, .doing = one.pointer->doing, .rested = std::max(0.0, now - one.pointed)});
        }
        for (const meng::agent::Target& target : one.selection)
            if (const std::optional<Rect> at = place(target, nullptr))
                out.push_back({.kind = MarkKind::selection, .participant = one.actor, .role = {}, .hue = colour, .box = *at, .address = target.at, .subject = target.subject, .property = {}, .subtree = false,
                               .doing = {}, .rested = 0});
        if (one.focus)
            if (const std::optional<Rect> at = place(*one.focus, nullptr))
                out.push_back({.kind = MarkKind::focus, .participant = one.actor, .role = {}, .hue = colour, .box = *at, .address = one.focus->at, .subject = one.focus->subject, .property = {}, .subtree = false,
                               .doing = {}, .rested = 0});
    }
    for (const meng::agent::Claim& held : claims) {
        const std::string actor = meng::agent::participant_of(held.actor);
        if (actor == own) continue;
        const std::size_t colour = hue(actor);
        // A claim's part is "<subject>/<address>", or a subject's name for the whole of it.
        const auto slash = held.part.find('/');
        const meng::agent::Target target{held.part.substr(0, slash), slash == std::string::npos ? std::string() : held.part.substr(slash + 1)};
        if (const std::optional<Rect> at = place(target, nullptr))
            out.push_back({.kind = MarkKind::claim, .participant = actor, .role = {}, .hue = colour, .box = *at, .address = target.at, .subject = target.subject, .property = held.property,
                           .subtree = held.subtree, .doing = held.intent, .rested = 0});
    }
    // Pointers over frames, in the order they were found.
    std::ranges::stable_partition(out, [](const ParticipantMark& mark) { return mark.kind != MarkKind::pointer; });
    return out;
}

Element presence_marks(std::vector<ParticipantMark> marks, std::string id) {
    if (marks.empty()) return box({.id = std::move(id)});
    std::string said;
    for (const ParticipantMark& mark : marks) said += std::format("{}{}", said.empty() ? "" : "; ", mark_said(mark));
    std::string words = mark_said(marks.front());
    if (marks.size() > 1) words += std::format(" +{}", marks.size() - 1);
    constexpr float dot = 8, step = 11;
    const float width = step * static_cast<float>(marks.size()) - (step - dot);
    auto dots = painter({.width = width,
                         .height = dot,
                         .role = Role::image,
                         .paint = [marks](PaintContext& ctx) {
                             const Rect box = ctx.content;
                             float x = box.x;
                             const float y = box.y + (box.height - dot) / 2;
                             for (const ParticipantMark& mark : marks) {
                                 const Color ink = agent_ink(ctx.theme, mark.hue);
                                 ctx.list.fill_round_rect({x, y, dot, dot}, CornerRadii::all(dot / 2), mrender::Paint::solid(ink));
                                 // Only looking: a ring (the inside the surface's colour again).
                                 if (mark.kind != MarkKind::claim)
                                     ctx.list.fill_round_rect({x + 2, y + 2, dot - 4, dot - 4}, CornerRadii::all(dot / 2 - 2), mrender::Paint::solid(ctx.theme.color("surface")));
                                 x += step;
                             }
                         }});
    return row({.id = std::move(id), .gap = 4, .align = "center", .label = std::move(said)},
               {std::move(dots), text({.text = std::move(words), .style = "caption", .color = "text_muted"})});
}

void AgentPresence::mounted() {
    tag_.set_style("caption");
    tag_.set_max_lines(1);
    card_.set_style("label");
    card_.set_max_lines(2);
    services().follow_actions(node(), true);
    services().follow_presence(node(), true);
}

AgentPresence::~AgentPresence() {
    if (resting_ && attached()) services().cancel(resting_);
}

void AgentPresence::rest_at(double when) const {
    if (resting_) services().cancel(resting_);
    resting_ = 0;
    if (when == std::numeric_limits<double>::infinity()) return;
    resting_ = services().ambient_after(seconds(std::max(0.0, when - services().now().count())), [this] {
        resting_ = 0;
        services().invalidate_paint(node());
    });
}

void AgentPresence::prop_changed(AgentPresenceProp) {
    if (!attached()) return;
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

Size AgentPresence::measure(MeasureContext&, std::optional<float> width, std::optional<float> height, mlibs::layout::Available aw,
                            mlibs::layout::Available ah) {
    // As large as it is let be: it lies over what it shows.
    return {width.value_or(aw.is_definite() ? aw.value : 0), height.value_or(ah.is_definite() ? ah.value : 0)};
}

AgentPresenceState AgentPresence::state() const {
    if (!attached()) return {};
    return agent_presence_state(services(), props.actors, static_cast<std::size_t>(std::max<std::int64_t>(0, props.trail)),
                                services().path(node()) + "/");
}

std::string AgentPresence::phrase(std::string_view key) const {
    if (const Value* own = props.phrases.get(key); own && !own->as_string().empty()) return std::string(own->as_string());
    if (key == "asks") return "{agent} asks you";
    if (key == "taken_over") return "You have taken over from {agent}";
    if (key == "intends") return "{agent}: {text}";
    if (key == "hands_back") return "{agent} hands back: {text}";
    return std::string(key);
}

std::string AgentPresence::said() const { return said_of(state()); }

std::vector<AgentPresenceState> AgentPresence::states() const {
    if (!attached()) return {};
    return agent_presence_states(services(), props.actors, static_cast<std::size_t>(std::max<std::int64_t>(0, props.trail)), services().path(node()) + "/");
}

std::string AgentPresence::said_of(const AgentPresenceState& now) const {
    if (!now.now && !now.note) return {};
    const std::string agent(who(now.actor));
    const auto filled = [&](std::string text, std::string_view say = {}) {
        if (const auto at = text.find("{agent}"); at != std::string::npos) text.replace(at, 7, agent);
        if (const auto at = text.find("{text}"); at != std::string::npos) text.replace(at, 6, say);
        return text;
    };
    if (now.taken_over) return filled(phrase("taken_over"));
    if (now.asking) {
        std::string text = phrase("asks");
        if (const auto at = text.find("{agent}"); at != std::string::npos) text.replace(at, 7, agent);
        return props.asking.empty() ? text : std::format("{}: {}", text, props.asking);
    }
    if (now.note) return filled(phrase(now.note->hands_back ? "hands_back" : "intends"), now.note->text);
    return now.now->action.empty() ? std::format("{} {}", agent, short_path(now.now->path)) : std::format("{} {} {}", agent, now.now->action, short_path(now.now->path));
}

void AgentPresence::paint(PaintContext& ctx) const {
    if (props.skin == AgentPresenceSkin::none) return;
    // Each one at work, in the order they came in; their names and cards kept apart.
    std::vector<Rect> taken;
    const std::vector<AgentPresenceState> all = states();
    std::vector<Rect> words;  // the page's text and controls without parts, which a name keeps off
    if (std::ranges::any_of(all, [](const AgentPresenceState& now) { return !now.marks.empty(); })) {
        const Rect self = services().bounds(node());
        words = page_leaves(services(), node(), {});
        for (Rect& leaf : words) leaf.x -= self.x, leaf.y -= self.y;
    }
    for (const AgentPresenceState& now : all) paint_one(ctx, now, taken, words);
    // A pointer resting becomes a dot when its theme says.
    double due = std::numeric_limits<double>::infinity();
    for (const AgentPresenceState& now : all)
        for (const ParticipantMark& mark : now.marks) {
            const float stay = ctx.theme.mark("pointer", mark.participant, mark.role).stay;
            if (mark.kind == MarkKind::pointer && mark.box.width == 0 && mark.box.height == 0 && stay > 0 && mark.rested < stay)
                due = std::min(due, services().now().count() + stay - mark.rested);
        }
    rest_at(due);
}

void AgentPresence::paint_one(PaintContext& ctx, const AgentPresenceState& now, std::vector<Rect>& taken, std::span<const Rect> words) const {
    const Theme& th = ctx.theme;
    const Color ink = agent_ink(th, now.hue);
    const Rect self = services().bounds(node());
    const auto local = [&](const Rect& r) { return Rect{r.x - self.x, r.y - self.y, r.width, r.height}; };
    const std::size_t others = taken.size();  // what the ones before took

    // The steps before: a dot at each, joined by a dotted line to the next, fainter the older; a step covered has none.
    if (now.now && !now.now->bounds.empty() && !now.trail.empty()) {
        std::vector<Point> stops;
        for (const PresenceStep& step : now.trail)
            if (reached(services(), services().find(step.path), step.bounds)) stops.push_back(local(step.bounds).center());
        if (reached(services(), services().find(now.now->path), now.now->bounds)) stops.push_back(local(now.now->bounds).center());
        ctx.part({.role = "trail", .id = now.actor, .kind = mrender::PartKind::content}, [&] {
            for (std::size_t i = 0; i + 1 < stops.size(); ++i) {
                const float age = static_cast<float>(i + 1) / static_cast<float>(stops.size());
                const Point a = stops[i], b = stops[i + 1];
                const float length = std::hypot(b.x - a.x, b.y - a.y);
                for (float d = 6; d < length - 6; d += 9) {
                    const float t = d / length;
                    ctx.list.fill_round_rect({a.x + (b.x - a.x) * t - 1.5f, a.y + (b.y - a.y) * t - 1.5f, 3, 3}, CornerRadii::all(1.5f),
                                             mrender::Paint::solid(ink.with_alpha(0.25f + 0.35f * age)));
                }
                ctx.list.fill_round_rect({a.x - 4, a.y - 4, 8, 8}, CornerRadii::all(4), mrender::Paint::solid(ink.with_alpha(0.3f + 0.4f * age)));
            }
        });
    }

    // Its marks: what it holds, has selected and types into, and where it points — those of what is not covered, and its
    // name at one of them: the pointer (a dot at rest says none), else the focus, else the selection, else what it holds.
    std::vector<ParticipantMark> drawn;
    for (const ParticipantMark& one : now.marks) {
        if (th.mark(mark_part(one.kind), one.participant, one.role).hidden) continue;
        const std::optional<Where> at = where_shown(services(), {one.subject, one.address}, nullptr);
        if (!at || reached(services(), at->node, one.box)) drawn.push_back(one);
    }
    const auto says = [&](const ParticipantMark& one) {
        const float stay = th.mark(mark_part(one.kind), one.participant, one.role).stay;
        return !(one.kind == MarkKind::pointer && one.box.width == 0 && one.box.height == 0 && stay > 0 && one.rested >= stay);
    };
    name_one(drawn, says);
    for (const ParticipantMark& one : drawn) {
        ParticipantMark local_mark = one;
        local_mark.box.x -= self.x, local_mark.box.y -= self.y;
        paint_mark(ctx, local_mark, tag_, &taken, words);
    }
    if (!now.now || now.now->bounds.empty()) return;
    const Rect at = local(now.now->bounds);
    const Rect box{at.x - 5, at.y - 5, at.width + 10, at.height + 10};

    // Waiting for the person, held by them, or saying what it is about to do: a card beside the node. Nothing on it answers (S-10).
    if (now.asking || now.taken_over || now.note) {
        card_.set_text(said_of(now));
        const Size t = card_.measure(ctx.services, th.color("text"), 260);
        // Beside the node, else under or over it — the first place on the page that hides nothing of it
        // (what it acts on least of all); where every place hides something, the one that hides least.
        const float width = t.width + 24, height = t.height + 16;
        const float across = std::clamp(box.x, 0.0f, std::max(0.0f, ctx.size.width - width));
        const std::array<Rect, 4> places{Rect{box.right() + 12, box.y + (box.height - height) / 2, width, height},
                                         Rect{box.x - 12 - width, box.y + (box.height - height) / 2, width, height},
                                         Rect{across, box.bottom() + 30, width, height}, Rect{across, box.y - 12 - height, width, height}};
        std::vector<Rect> leaves = page_leaves(services(), node(), now.now->bounds);
        for (Rect& leaf : leaves) leaf = local(leaf);
        leaves.insert(leaves.end(), taken.begin(), taken.begin() + static_cast<std::ptrdiff_t>(others));  // what another's names took
        Rect card = places[2];
        float least = std::numeric_limits<float>::infinity();
        for (const Rect& place : places) {
            if (place.x < 0 || place.y < 0 || place.right() > ctx.size.width || place.bottom() > ctx.size.height) continue;
            float hidden = overlap(place, box) * 4;
            for (const Rect& leaf : leaves) hidden += overlap(place, leaf);
            if (hidden < least) least = hidden, card = place;
            if (hidden == 0) break;
        }
        taken.push_back(card);
        ctx.part({.role = "card", .id = now.actor, .allocation = card, .kind = mrender::PartKind::box}, [&] {
            if (auto it = th.shadows.find("md"); it != th.shadows.end()) paint_shadow(ctx.list, card, th.radii(10), it->second);
            ctx.list.fill_round_rect(card, th.radii(10), mrender::Paint::solid(th.color("surface")));
            ctx.list.fill_round_rect({card.x, card.y + 8, 3, card.height - 16}, CornerRadii::all(1.5f), mrender::Paint::solid(ink));
            card_.paint(ctx, {card.x + 14, card.y + 8}, th.color("text"));
        });
    }
}

void AgentPresence::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    const AgentPresenceState now = state();
    node.name = said();
    Value value;
    value.set("actor", now.actor).set("asking", now.asking).set("taken_over", now.taken_over);
    if (now.note) value.set("says", now.note->text).set("hands_back", now.note->hands_back);
    if (now.now) value.set("node", now.now->path).set("action", now.now->action);
    Value::List steps;
    for (const PresenceStep& step : now.trail) steps.emplace_back(step.path);
    value.set("trail", Value(std::move(steps)));
    // Every actor at work (D-160): where, what, what it said, what it holds.
    Value::List agents;
    for (const AgentPresenceState& one : states()) {
        Value::List held;
        for (const meng::agent::Claim& claim : one.claims) held.push_back(Value{}.set("node", claim.part).set("property", claim.property).set("intent", claim.intent));
        Value::List marks;
        for (const ParticipantMark& mark : one.marks) marks.emplace_back(mark_said(mark));
        Value agent = Value{}.set("actor", one.actor).set("hue", static_cast<std::int64_t>(one.hue)).set("claims", Value(std::move(held))).set("marks", Value(std::move(marks)));
        if (one.now) agent.set("node", one.now->path).set("action", one.now->action);
        if (one.note) agent.set("says", one.note->text);
        agents.push_back(std::move(agent));
    }
    value.set("agents", Value(std::move(agents)));
    node.value = std::move(value);
}

}  // namespace omui
