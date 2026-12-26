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
// What a card over the page should not cover: the boxes of the page's leaves and the words
// a node draws itself (window coordinates), but the presence's own and those inside the node acted on.
std::vector<Rect> page_leaves(const Services& services, NodeId presence, const Rect& acted_on) {
    NodeId top = presence;
    while (services.parent(top)) top = services.parent(top);
    std::vector<Rect> out;
    std::vector<NodeId> pending{top};
    for (std::size_t visited = 0; !pending.empty() && visited < 4096; ++visited) {
        const NodeId node = pending.back();
        pending.pop_back();
        if (node == presence) continue;
        out.append_range(services.written(node));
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
Rect seen(const Services& services, NodeId node) {
    // Where it is drawn; one that has not been drawn yet, where it is laid out.
    const Rect drawn = services.drawn_bounds(node);
    return drawn.empty() ? services.bounds(node) : drawn;
}
struct Where {
    NodeId node{};
    Rect   at;
};
std::optional<Where> where_shown(const Services& services, const meng::agent::Target& target, const meng::agent::Place* place) {
    if (const NodeId node = node_of(services, target)) {
        const Rect box = seen(services, node);
        if (box.empty()) return std::nullopt;
        if (place && place->count == 2) return Where{node, {box.x + static_cast<float>(place->at[0]), box.y + static_cast<float>(place->at[1]), 0, 0}};
        return Where{node, box};
    }
    std::optional<Where> out;
    float largest = 0;
    for (const auto& [node, at] : services.shown(target, place)) {
        const Rect box = seen(services, node);
        // Of nodes as large — what draws a document and the boxes laid over it —, the one that says it more closely.
        const float area = box.width * box.height;
        const bool alike = out && std::abs(area - largest) <= largest * 0.001f;
        if (alike ? at.width * at.height < out->at.width * out->at.height : area > largest) largest = std::max(largest, area), out = Where{node, at};
    }
    return out;
}

// The participants here, in the order they came in — acting, saying, holding, pointing — and when each was last at work.
struct Came {
    std::vector<std::string>      order;
    std::map<std::string, double> latest;
};
Came who_came(const Services& services, const JournalRead& journal, std::string_view actors) {
    Came out;
    const auto seen = [&](std::string_view actor, double at) {
        const std::string one = meng::agent::participant_of(actor);
        if (!at_work(one, actors) || one == services.window_person()) return;
        if (std::ranges::find(out.order, one) == out.order.end()) out.order.push_back(one);
        out.latest[one] = std::max(out.latest[one], at);
    };
    for (const JournalRead::One& one : journal.who) seen(one.actor, one.latest);
    for (const AgentNote& note : services.agent_notes()) seen(note.actor, note.at);
    for (const meng::agent::Claim& held : services.claims()) seen(held.actor, held.since);
    if (const meng::agent::Presence* book = services.presence())
        for (const meng::agent::Participant& one : book->all()) seen(one.actor, std::max({one.came, one.pointed, one.focused, one.selected}));
    return out;
}

// One participant as a model, but for its marks and its colour.
AgentPresenceState presence_of(const Services& services, const JournalRead& journal, const std::string& actor, std::size_t trail) {
    AgentPresenceState out;
    out.actor = actor;
    const auto theirs = [&](std::string_view other) { return meng::agent::participant_of(other) == actor; };
    const auto step_of = [&](const JournalRead::Act& e) {
        PresenceStep step{e.path, e.action, {}, e.at};
        if (const NodeId n = services.find(e.path); n) step.bounds = seen(services, n);
        return step;
    };
    std::span<const JournalRead::Act> acted;  // theirs, oldest first
    if (const auto one = std::ranges::find(journal.who, actor, &JournalRead::One::actor); one != journal.who.end()) acted = one->runs;
    out.asking = !acted.empty() && acted.back().exit_code == spec::exit_code::needs_answer;
    out.taken_over = services.taken_over();
    for (const AgentNote& note : services.agent_notes())
        if (theirs(note.actor)) out.note = note;
    // What they were about to do is over with the next thing they did.
    if (out.note && out.note->under_way && !acted.empty() && acted.back().at > out.note->at) out.note->under_way = false;
    for (const meng::agent::Claim& held : services.claims())
        if (theirs(held.actor)) out.claims.push_back(held);

    // Where they are: the book's pointer; the journal's newest node where they have never had one (an agent acting by
    // calls, whose focus or selection alone the book holds).
    const meng::agent::Presence* book = services.presence();
    const meng::agent::Participant* known = book ? book->of(actor) : nullptr;
    if (known && known->pointer) {
        const meng::agent::Target& target = known->pointer->target;
        const NodeId n = node_of(services, target);
        const std::optional<Rect> at = n ? std::optional<Rect>(seen(services, n)) : place_shown(services, target, nullptr);
        if (at) {
            // A domain's place is said by its subject and address.
            PresenceStep step{n ? services.path(n) : std::format("{}/{}", target.subject, target.at), {}, *at, known->pointed};
            // What they did there, in its own word; else what they do with the pointer (press, drag).
            const auto newest_first = acted | std::views::reverse;
            const auto there = std::ranges::find(newest_first, step.path, &JournalRead::Act::path);
            if (there != newest_first.end()) step.action = there->action;
            else if (known->pointer->doing.find('.') == std::string::npos) step.action = known->pointer->doing;
            out.now = std::move(step);
        }
    } else if ((!known || known->pointed == 0) && !acted.empty()) {
        out.now = step_of(acted.back());
    }
    // A note that names a node points there while they are nowhere else (a replay's step: its maker at what it built).
    if (!out.now && out.note && !out.note->node.empty())
        if (const NodeId n = services.find(out.note->node); n) out.now = PresenceStep{out.note->node, "", seen(services, n), out.note->at};

    // The steps before, one a node: a slider dragged in ten writes is one step.
    std::string_view last = out.now ? std::string_view(out.now->path) : std::string_view();
    for (const JournalRead::Act& e : acted | std::views::reverse) {
        if (out.trail.size() >= trail) break;
        if (e.path == last) continue;
        if (PresenceStep step = step_of(e); !step.bounds.empty()) out.trail.push_back(std::move(step)), last = e.path;
    }
    std::ranges::reverse(out.trail);
    return out;
}

// Whether one of a participant's own frames is round what they point at whole.
bool framed(std::span<const ParticipantMark> marks, const ParticipantMark& pointer) {
    return std::ranges::any_of(marks, [&](const ParticipantMark& one) { return one.kind != MarkKind::pointer && one.participant == pointer.participant && one.subject == pointer.subject && one.address == pointer.address; });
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

// Where the place of a step is now: a node's box, or what shows a domain's place, said as its subject and address.
Rect place_of_step(const Services& services, std::string_view path) {
    if (const NodeId node = services.find(path)) return seen(services, node);
    const auto slash = path.find('/');
    if (slash == std::string_view::npos) return {};
    return place_shown(services, {std::string(path.substr(0, slash)), std::string(path.substr(slash + 1))}, nullptr).value_or(Rect{});
}

// Each state its colour (the book's number) and its marks: the books' where they are on the page, and a pointer at
// where it is when the book has none to place.
void mark(const Services& services, std::vector<AgentPresenceState>& states) {
    const std::vector<meng::agent::Claim> claims = services.claims();
    const meng::agent::Presence nobody;
    const meng::agent::Presence* const known = services.presence();
    const meng::agent::Presence& book = known ? *known : nobody;
    for (AgentPresenceState& state : states) state.hue = book.number(state.actor);
    // The person at the window has no marks here, and takes no colour from those who have.
    const std::string_view person = services.window_person();
    std::vector<ParticipantMark> marks = participant_marks(book, claims, person.empty() ? own_participant : person, services.now().count(),
                                                           [&](const meng::agent::Target& target, const meng::agent::Place* place) { return place_shown(services, target, place); });
    for (AgentPresenceState& state : states) {
        state.role = services.role_of(state.actor);
        for (const ParticipantMark& one : marks)
            if (one.participant == state.actor) state.marks.push_back(one);
        auto pointer = std::ranges::find(state.marks, MarkKind::pointer, &ParticipantMark::kind);
        if (pointer == state.marks.end() && state.now && !state.now->bounds.empty()) {
            state.marks.push_back({.kind = MarkKind::pointer, .participant = state.actor, .role = {}, .hue = state.hue, .box = state.now->bounds, .address = state.now->path, .subject = "ui",
                                   .property = {}, .subtree = false, .doing = {}, .rested = 0});
            pointer = std::prev(state.marks.end());
        }
        if (pointer != state.marks.end() && state.now) pointer->doing = state.now->action;
        if (pointer != state.marks.end()) pointer->framed = framed(state.marks, *pointer);
        name_one(state.marks, [](const ParticipantMark&) { return true; });
        for (ParticipantMark& one : state.marks) one.role = state.role;
    }
}

}  // namespace

std::optional<Rect> place_shown(const Services& services, const meng::agent::Target& target, const meng::agent::Place* place) {
    const std::optional<Where> found = where_shown(services, target, place);
    return found ? std::optional<Rect>(found->at) : std::nullopt;
}

namespace {

// The one that acted last of those asked for, from what was read of the journal.
AgentPresenceState last_state(const Services& services, const JournalRead& journal, std::string_view actors, std::size_t trail) {
    const Came came = who_came(services, journal, actors);
    if (came.order.empty()) return {};
    // Who acted last; with no action among them, who was last at work.
    std::string last = *std::ranges::max_element(came.order, {}, [&](const std::string& actor) { return came.latest.at(actor); });
    std::uint64_t newest = 0;
    for (const JournalRead::One& one : journal.who)
        if (at_work(one.actor, actors) && !one.runs.empty() && one.runs.back().id > newest) newest = one.runs.back().id, last = one.actor;
    std::vector<AgentPresenceState> out{presence_of(services, journal, last, trail)};
    mark(services, out);
    return std::move(out.front());
}

std::vector<AgentPresenceState> all_states(const Services& services, const JournalRead& journal, std::string_view actors, std::size_t trail, std::size_t limit) {
    Came came = who_came(services, journal, actors);
    std::vector<std::string> shown = came.order;
    // At most `limit`: the latest at work, kept in the order they came in.
    while (shown.size() > limit)
        shown.erase(std::ranges::min_element(shown, {}, [&](const std::string& actor) { return came.latest.at(actor); }));
    std::vector<AgentPresenceState> out;
    for (const std::string& actor : shown) out.push_back(presence_of(services, journal, actor, trail));
    mark(services, out);
    return out;
}

}  // namespace

void JournalRead::to(std::span<const ActionEntry> journal, std::string_view without) {
    constexpr std::size_t kept = 64;  // of one participant's steps: more than a trail can show
    if (without != except || read > journal.size() || (read > 0 && journal[read - 1].id != last)) *this = {.except = std::string(without)};
    for (; read < journal.size(); ++read) {
        const ActionEntry& entry = journal[read];
        last = entry.id;
        if (!except.empty() && entry.path.starts_with(except)) continue;
        const std::string actor = meng::agent::participant_of(entry.actor);
        auto one = std::ranges::find(who, actor, &One::actor);
        if (one == who.end()) one = who.insert(who.end(), {.actor = actor, .latest = 0, .runs = {}});
        one->latest = std::max(one->latest, entry.at);
        if (one->runs.empty() || one->runs.back().path != entry.path) {
            if (one->runs.size() >= kept) one->runs.erase(one->runs.begin());
            one->runs.emplace_back();
        }
        one->runs.back() = {entry.id, entry.path, entry.action, entry.exit_code, entry.at};
    }
}

AgentPresenceState agent_presence_state(const Services& services, std::string_view actors, std::size_t trail, std::string_view except) {
    JournalRead journal;
    journal.to(services.action_journal(), except);
    return last_state(services, journal, actors, trail);
}

std::vector<AgentPresenceState> agent_presence_states(const Services& services, std::string_view actors, std::size_t trail, std::string_view except,
                                                      std::size_t limit) {
    JournalRead journal;
    journal.to(services.action_journal(), except);
    return all_states(services, journal, actors, trail, limit);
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

namespace {

Color faded(Color ink, double opacity) { return opacity >= 1 ? ink : ink.with_alpha(ink.a * static_cast<float>(std::max(0.0, opacity))); }
Point point_of(hanim::Vec2 at) { return {static_cast<float>(at.x), static_cast<float>(at.y)}; }

// A recipe's pose about a point.
mlibs::geom::Affine posed(const hanim::PresencePose& pose, Point about) {
    using mlibs::geom::Affine;
    Affine out = Affine::translate(about.x + static_cast<float>(pose.offset.x), about.y + static_cast<float>(pose.offset.y));
    if (pose.rotation != 0) out = out * Affine::rotation(static_cast<float>(hanim::dm::cos(pose.rotation)), static_cast<float>(hanim::dm::sin(pose.rotation)));
    return out * Affine::scale(static_cast<float>(pose.scale.x), static_cast<float>(pose.scale.y)) * Affine::translate(-about.x, -about.y);
}
template <class Draw>
void with_pose(mrender::DisplayList& out, const hanim::PresencePose& pose, Point about, Draw&& draw) {
    if (pose == hanim::PresencePose{}) return std::invoke(draw);
    out.push_transform(posed(pose, about));
    std::invoke(draw);
    out.pop_transform();
}

// A frame's line, as much of it as is drawn.
void paint_frame(mrender::DisplayList& out, const Theme& theme, const MarkStyle& style, Color ink, const Rect& frame, const hanim::RecipePose& look, float width) {
    const Color seen = faded(ink, look.opacity);
    if (seen.a <= 0 || look.to <= look.from || frame.width <= 0 || frame.height <= 0) return;
    with_pose(out, look.pose, frame.center(), [&] {
        if (style.dash.empty() && look.from <= 0 && look.to >= 1) return out.stroke_round_rect(frame, theme.radii(style.radius), width, mrender::Paint::solid(seen));
        mrender::Path path;
        path.add_rounded_rect(frame, theme.radii(style.radius));
        out.stroke_path(path, {.width = width, .dashes = style.dash, .trim_start = static_cast<float>(look.from), .trim_end = static_cast<float>(look.to)},
                        mrender::Paint::solid(seen));
    });
}

// A pointer's figure with its hot spot at `at`, held as `pose` says; `dot`: how far it has become the dot it is at rest.
void paint_figure(mrender::DisplayList& out, const Theme& theme, const MarkStyle& style, Color ink, Point at, const hanim::PresencePose& pose, float opacity, float dot) {
    const MarkFigure& figure = style.figure;
    const Color edge = theme.color(figure.edge_color, Color::white());
    const std::optional<mrender::Path> shape = figure.path.empty() ? std::nullopt : parts::shape_of(figure.path);
    if (!shape) dot = 1;
    if (dot < 1) {
        const float left = opacity * (1 - dot);
        const float size = 1 - 0.5f * dot;
        with_pose(out, pose, at, [&] {
            out.push_transform(mlibs::geom::Affine::translate(at.x, at.y) * mlibs::geom::Affine::scale(size, size) * mlibs::geom::Affine::translate(-figure.hot.x, -figure.hot.y));
            if (figure.edge > 0) out.stroke_path(*shape, {.width = 2 * figure.edge, .join = mrender::LineJoin::round}, mrender::Paint::solid(faded(edge, left)));
            out.fill_path(*shape, mrender::FillRule::nonzero, mrender::Paint::solid(faded(ink, left)));
            out.pop_transform();
        });
    }
    if (dot > 0) {
        mrender::Path round;
        round.add_circle(at, 4);
        if (figure.edge > 0) out.stroke_path(round, {.width = 2 * figure.edge}, mrender::Paint::solid(faded(edge, opacity * dot)));
        out.fill_path(round, mrender::FillRule::nonzero, mrender::Paint::solid(faded(ink, opacity * dot)));
    }
}

// The line behind a pointer: as wide as what is left of it at each place, clearer towards its end.
void paint_trail(mrender::DisplayList& out, std::span<const hanim::TrailPoint> behind, Color ink, float width, float opacity) {
    std::array<Point, 64> along;
    std::array<double, 64> halves;
    const std::size_t count = std::min(behind.size(), along.size());
    for (std::size_t index = 0; index < count; ++index) along[index] = point_of(behind[index].at), halves[index] = width / 2 * behind[index].left;
    mrender::Path line;
    mlibs::geom::ribbon(std::span<const Point>(along).first(count), std::span<const double>(halves).first(count), line);
    if (line.empty()) return;
    const std::array<mrender::GradientStop, 2> stops{{{0, ink.with_alpha(ink.a * 0.75f * opacity)}, {1, ink.with_alpha(0)}}};
    mrender::Paint paint;
    paint.kind = mrender::Paint::Kind::gradient;
    paint.gradient = {.start = along[0], .end = along[count - 1], .stops = stops};
    out.fill_path(line, mrender::FillRule::nonzero, paint);
}

Color mark_ink(const Theme& theme, const MarkStyle& style, std::size_t hue) {
    return style.color.empty() ? agent_ink(theme, hue) : theme.color(style.color, agent_ink(theme, hue));
}

// A pill of a size at a place, kept within what is painted on.
Rect within(const PaintContext& ctx, float x, float y, Size size) {
    return {std::clamp(x, 0.0f, std::max(0.0f, ctx.size.width - size.width)), std::clamp(y, 0.0f, std::max(0.0f, ctx.size.height - size.height)), size.width, size.height};
}
// How much a pill covers of what it should not: what it names, the names taken, the page's words and its controls. What
// the subject lies on — a picture it is a part of — is not covered by a name in it: the name stays there with it, and
// what of it is outside lies over something else.
float covers(const PaintContext& ctx, const Rect& pill, const Rect& subject, const std::vector<Rect>* taken, std::span<const Rect> avoid) {
    const Rect origin = ctx.services.bounds(ctx.node);
    const auto lies_on = [&](const Rect& other) {  // (one a few names tall at least: a button's or a row's own words are covered)
        return other.height > 3 * pill.height && other.width * other.height > 4 * subject.width * subject.height && other.x <= subject.x && other.y <= subject.y && other.right() >= subject.right() && other.bottom() >= subject.bottom();
    };
    float covered = overlap(pill, subject) * 4;
    const Rect* ground = nullptr;
    for (const Rect& other : avoid) {
        if (!lies_on(other)) covered += overlap(pill, other);
        else if (!ground || other.width * other.height < ground->width * ground->height) ground = &other;
    }
    if (ground) covered += pill.width * pill.height - overlap(pill, *ground);
    if (taken)
        for (const Rect& other : *taken) covered += overlap(pill, other) * 4;
    for (const float x : {0.1f, 0.5f, 0.9f})
        for (const float y : {0.2f, 0.8f}) {
            const Point at{pill.x + pill.width * x, pill.y + pill.height * y};
            if (!(ground && ground->contains(at)) && ctx.services.control_at({origin.x + at.x, origin.y + at.y})) covered += pill.width * pill.height / 6;
        }
    return covered;
}
// Where a pill of a size stands beside `subject`: `first`, where it would rather be, then above, below, right or left of
// it, the first that lies within what is painted on and covers nothing it should not; else the one that covers least, as
// much farther off as it is large where every place beside it covers half the pill or more.
Rect beside(const PaintContext& ctx, const Rect& subject, Size size, const std::vector<Rect>* taken, std::span<const Rect> avoid, const Rect* first = nullptr) {
    constexpr float gap = 2;
    const float middle = subject.y + (subject.height - size.height) / 2, down = size.height + gap, across = size.width + gap;
    // What is most of the window has no place beside it that is about it: within, at its corner.
    if (!first && subject.width * subject.height > 0.5f * ctx.size.width * ctx.size.height) return within(ctx, subject.x + 6, subject.y + 6, size);
    constexpr std::size_t near = 5;
    const std::array<Rect, 9> sides{first ? *first : Rect{},
                                    within(ctx, subject.x, subject.y - down, size), within(ctx, subject.x, subject.bottom() + gap, size),
                                    within(ctx, subject.right() + gap, middle, size), within(ctx, subject.x - across, middle, size),
                                    within(ctx, subject.x, subject.y - 2 * down, size), within(ctx, subject.x, subject.bottom() + gap + down, size),
                                    within(ctx, subject.right() + gap + across, middle, size), within(ctx, subject.x - 2 * across, middle, size)};
    Rect pill;
    float least = std::numeric_limits<float>::infinity();
    for (std::size_t index = first ? 0 : 1; index < sides.size(); ++index) {
        const float covered = covers(ctx, sides[index], subject, taken, avoid) + (index < near ? 0 : size.width * size.height / 2);
        if (covered < least) least = covered, pill = sides[index];
        if (covered == 0) break;
    }
    return pill;
}

// A name's label, shaped; its pill's size.
Size name_size(PaintContext& ctx, parts::Label& label, std::string text) {
    label.set_style("caption");
    label.set_max_lines(1);
    label.set_text(std::move(text));
    const Size size = label.measure(ctx.services, ctx.theme.color("on_accent", Color::white()));
    return {size.width + 10, size.height + 4};
}
void paint_name(PaintContext& ctx, parts::Label& label, std::string_view id, const MarkStyle& words, Color ink, const Rect& pill, double opacity) {
    const Theme& theme = ctx.theme;
    ctx.part({.role = "label", .id = id, .allocation = pill}, [&] {
        ctx.list.fill_round_rect(pill, CornerRadii::all(words.radius), mrender::Paint::solid(faded(words.color.empty() ? ink : theme.color(words.color, ink), opacity)));
        label.paint(ctx, {pill.x + 5, pill.y + 2}, faded(theme.color("on_accent", Color::white()), opacity));
    });
}

std::string pointing_words(const ParticipantMark& mark) {
    return mark.doing.empty() ? std::string(who(mark.participant)) : std::format("{} · {}", who(mark.participant), mark.doing);
}

// Words cut to so many columns (a wide letter two), at a word's end where one is near.
std::string brief(std::string_view words, int most) {
    const auto wide = [](char32_t letter) { return letter >= 0x1100 && (letter <= 0x115F || (letter >= 0x2E80 && letter <= 0xA4CF) || (letter >= 0xAC00 && letter <= 0xD7A3) || (letter >= 0xF900 && letter <= 0xFAFF) || (letter >= 0xFE30 && letter <= 0xFE6F) || (letter >= 0xFF00 && letter <= 0xFF60)); };
    words = words.substr(0, words.find('\n'));
    int columns = 0;
    std::size_t at = 0, word = 0;
    while (at < words.size()) {
        const auto lead = static_cast<unsigned char>(words[at]);
        const std::size_t length = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
        char32_t letter = length == 1 ? lead : lead & (0x7Fu >> length);
        for (std::size_t next = 1; next < length && at + next < words.size(); ++next) letter = letter << 6 | (static_cast<unsigned char>(words[at + next]) & 0x3Fu);
        columns += wide(letter) ? 2 : 1;
        if (columns > most) {
            std::string_view kept = words.substr(0, word > at / 2 ? word : at);
            while (kept.ends_with(' ') || kept.ends_with(',') || kept.ends_with(':') || kept.ends_with(';')) kept.remove_suffix(1);
            return std::format("{}…", kept);
        }
        if (words[at] == ' ') word = at;
        at += length;
    }
    return std::string(words);
}

constexpr double said_for = 4, given_up = 600;  // seconds

// The piece of work one is at: what they said they are about to do, until it is done; else what they changed, for as
// long as the place is theirs (D-488: half a minute from the last change) — no one knows more of one who thinks than
// where, what for, and how long since (D-486). None where it waits for a person's answer or gave the work back.
struct Work {
    double           since = 0;   // when they said it, or last did something
    double           until = 0;   // at most
    std::string_view words;
};
std::optional<Work> work_of(const AgentPresenceState& now, double time) {
    if (now.note && now.note->under_way)
        return time < now.note->at + given_up ? std::optional<Work>({now.note->at, now.note->at + given_up, now.note->text}) : std::nullopt;
    const meng::agent::Claim* held = nullptr;
    for (const meng::agent::Claim& one : now.claims)
        if (one.kind == meng::agent::ClaimKind::work && one.until > time && (!held || one.until > held->until)) held = &one;
    if (!held || now.asking) return std::nullopt;
    const double did = std::max(held->since, now.now ? now.now->at : 0);
    if (now.note && now.note->hands_back && now.note->at >= did) return std::nullopt;
    return Work{did, held->until, held->intent};
}

// What one is doing, in a few words beside their name (D-470): the work they are at and how long that is; what they
// did, or the action's own word, for a moment. `again`: when it is another.
// `counted_after`: from when the seconds are said, where the ring does not already show that it goes on.
std::string doing_words(const AgentPresenceState& now, double time, double& again, double counted_after = 5) {
    constexpr int most = 34;  // columns
    const auto until = [&](double due) {
        if (time < due) again = std::min(again, due);
        return time < due;
    };
    // What they did a moment ago: said, else the action's own word.
    std::string did;
    if (now.note && !now.note->hands_back && !now.note->under_way && until(now.note->at + said_for)) did = brief(now.note->text, most);
    else if (now.now && !now.now->action.empty() && until(now.now->at + said_for)) did = now.now->action;
    const std::optional<Work> work = work_of(now, time);
    if (!work) return did;
    const double spent = time - work->since;
    again = std::min({again, work->until, work->since + std::max(counted_after, std::floor(spent) + 1)});
    std::string words = (now.note && now.note->under_way) || did.empty() ? brief(work->words, most) : std::move(did);
    if (spent < counted_after) return words;
    return words.empty() ? std::format("{:.0f} s", std::floor(spent)) : std::format("{} · {:.0f} s", words, std::floor(spent));
}

// The ring round the pointer of one at work: it breathes, on the clock of their work (as drawn once where nothing moves).
void paint_work(mrender::DisplayList& out, Color ink, Point at, double elapsed, float opacity) {
    static const hanim::Recipe breath = hanim::Recipe::named("breathe", 0.22, hanim::seconds(1.8)).value_or(hanim::Recipe{});
    const float grown = static_cast<float>(breath.at(hanim::seconds(elapsed)).pose.scale.x), radius = 11 * grown;
    out.stroke_round_rect({at.x - radius, at.y - radius, 2 * radius, 2 * radius}, CornerRadii::all(radius), 2, mrender::Paint::solid(faded(ink, opacity * (0.75f - 1.6f * (grown - 1)))));
}

// A thing pointed at whole, no point of it known: corners round it, a little outside.
constexpr float outside = 5;
Rect corners_of(const Rect& box) { return {box.x - outside, box.y - outside, box.width + 2 * outside, box.height + 2 * outside}; }
float arm_of(const Rect& box) { return std::clamp(std::min(box.width, box.height) * 0.3f, 6.0f, 14.0f); }

}  // namespace

void paint_mark(PaintContext& ctx, const ParticipantMark& mark, parts::Label& label, std::vector<Rect>* taken, std::span<const Rect> avoid, const hanim::RecipePose& look) {
    const Theme& theme = ctx.theme;
    const MarkStyle& style = theme.mark(mark_part(mark.kind), mark.participant, mark.role);
    if (style.hidden || look.opacity <= 0) return;
    auto& out = ctx.list;
    const Color ink = mark_ink(theme, style, mark.hue);
    const MarkStyle& words = theme.mark("label", mark.participant, mark.role);
    // One part a participant for what moves as one thing (its pointer, its focus); one a place for what they hold or have selected.
    const bool single = mark.kind == MarkKind::pointer || mark.kind == MarkKind::focus;
    const std::string id = single ? mark.participant : std::format("{}|{}|{}", mark.participant, mark.address, mark.property);
    const std::string_view kind = mark_part(mark.kind);
    // The name on a pill of the participant's colour, beside `subject` (what it names).
    const auto name = [&](std::string text, const Rect& subject) {
        if (words.hidden || !mark.named) return;
        const Rect pill = beside(ctx, subject, name_size(ctx, label, std::move(text)), taken, avoid);
        if (taken) taken->push_back(pill);
        paint_name(ctx, label, std::format("{}|{}", id, kind), words, ink, pill, look.opacity);
    };
    if (mark.kind == MarkKind::pointer && (mark.box.width > 0 || mark.box.height > 0)) {
        const Rect frame = corners_of(mark.box);
        ctx.part({.role = "pointer", .id = id, .allocation = frame, .kind = mrender::PartKind::box}, [&] {
            if (!mark.framed) parts::agent_corners(out, frame, faded(ink, look.opacity), arm_of(mark.box), style.width);
        });
        name(pointing_words(mark), frame);
        return;
    }
    if (mark.kind == MarkKind::pointer) {
        const Point at{mark.box.x, mark.box.y};
        const MarkFigure& figure = style.figure;
        // At rest (or a figure that does not read): a dot at the place pointed at.
        const bool resting = style.stay > 0 && mark.rested >= style.stay;
        const Rect drawn{at.x - figure.hot.x, at.y - figure.hot.y, figure.box.width, figure.box.height};
        ctx.part({.role = "pointer", .id = id, .allocation = drawn}, [&] { paint_figure(out, theme, style, ink, at, look.pose, static_cast<float>(look.opacity), resting ? 1.0f : 0.0f); });
        // The name stands off the figure's box, never over the place pointed at; a dot at rest goes unnamed.
        if (!resting) name(pointing_words(mark), drawn);
        return;
    }
    const float grow = mark.kind == MarkKind::focus ? 3.0f : 2.0f;
    const Rect frame{mark.box.x - grow, mark.box.y - grow, mark.box.width + 2 * grow, mark.box.height + 2 * grow};
    ctx.part({.role = kind, .id = id, .allocation = frame, .kind = mrender::PartKind::box}, [&] { paint_frame(out, theme, style, ink, frame, look, style.width); });
    // Held, it is said whole: who, the property, what for.
    name(mark.kind == MarkKind::claim ? mark_said(mark) : std::string(who(mark.participant)), frame);
}

std::vector<ParticipantMark> participant_marks(const meng::agent::Presence& book, std::span<const meng::agent::Claim> claims, std::string_view self, double now,
                                               const MarkPlace& place) {
    const std::string own = meng::agent::participant_of(self);
    std::vector<ParticipantMark> out;
    for (const meng::agent::Participant& one : book.all()) {
        if (one.actor == own) continue;
        const std::size_t colour = book.number(one.actor);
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
        const std::size_t colour = book.number(actor);
        // A claim's part is "<subject>/<address>", or a subject's name for the whole of it.
        const auto slash = held.part.find('/');
        const meng::agent::Target target{held.part.substr(0, slash), slash == std::string::npos ? std::string() : held.part.substr(slash + 1)};
        if (const std::optional<Rect> at = place(target, nullptr))
            out.push_back({.kind = MarkKind::claim, .participant = actor, .role = {}, .hue = colour, .box = *at, .address = target.at, .subject = target.subject, .property = held.property,
                           .subtree = held.subtree, .doing = held.intent, .rested = 0});
    }
    for (ParticipantMark& mark : out)
        if (mark.kind == MarkKind::pointer) mark.framed = framed(out, mark);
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
    // Where there is little room the words are cut short, not what stands beside them.
    Element told = text({.text = std::move(words), .style = "caption", .color = "text_muted", .max_lines = 1});
    told.prop("min_width", Source{Value(0.0), {}, {}});
    return row({.id = std::move(id), .min_width = 0, .gap = 4, .align = "center", .label = std::move(said)}, {std::move(dots), std::move(told)});
}

void AgentPresence::mounted() {
    tag_.set_style("caption");
    tag_.set_max_lines(1);
    card_.set_style("label");
    card_.set_max_lines(2);
    services().follow_actions(node(), true);
    services().follow_presence(node(), true);
    follow();
}

AgentPresence::~AgentPresence() {
    if (again_ && attached()) services().cancel(again_);
}

void AgentPresence::again_at(double when) const {
    if (again_) services().cancel(again_);
    again_ = 0;
    if (when == std::numeric_limits<double>::infinity()) return;
    again_ = services().ambient_after(seconds(std::max(0.0, when - services().now().count())), [this] {
        again_ = 0;
        services().invalidate_paint(node());
    });
}

ActsLevel AgentPresence::level() const {
    if (props.skin == AgentPresenceSkin::none || props.shown == AgentPresenceShown::off) return ActsLevel::off;
    const ActsLevel wanted = props.shown == AgentPresenceShown::full ? ActsLevel::full : props.shown == AgentPresenceShown::pointer ? ActsLevel::pointer : ActsLevel::marks;
    return attached() && services().less_motion() ? std::max(wanted, ActsLevel::marks) : wanted;
}

MarkPlace AgentPresence::place() const {
    return [this, self = services().bounds(node())](const meng::agent::Target& target, const meng::agent::Place* place) {
        std::optional<Rect> at = place_shown(services(), target, place);
        if (at) at->x -= self.x, at->y -= self.y;
        return at;
    };
}

void AgentPresence::follow() const {
    meng::agent::Acts* const book = services().acts();
    if (book == book_) return;
    book_ = book;
    told_.reset();
    if (!book) return;
    // Told as an act begins — where its places are before its request runs — and as it has ended.
    told_ = book->on_act([this, book](const meng::agent::Act& act) {
        if (!attached() || !at_work(act.actor, props.actors) || act.actor == services().window_person() || level() == ActsLevel::off) return;
        if (act.kind == meng::agent::ActKind::say && act.operation.ends_with(".intend")) return;  // their note says it, for as long as they are at it
        const meng::agent::Act* undone = act.kind == meng::agent::ActKind::undo ? book->of_batch(act.undoes) : nullptr;
        const double now = services().now().count();
        std::vector<Rect> foreseen = act.at > now ? services().foreseen(act.number) : std::vector<Rect>{};
        const Rect self = services().bounds(node());
        for (Rect& box : foreseen) box.x -= self.x, box.y -= self.y;
        shown_[act.actor].acts.tell(act, undone, now, place(), foreseen);
        services().invalidate_paint(node());
    });
}

void AgentPresence::prop_changed(AgentPresenceProp) {
    known_ = {};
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
    journal_.to(services().action_journal(), services().path(node()) + "/");
    return last_state(services(), journal_, props.actors, static_cast<std::size_t>(std::max<std::int64_t>(0, props.trail)));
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
    journal_.to(services().action_journal(), services().path(node()) + "/");
    return all_states(services(), journal_, props.actors, static_cast<std::size_t>(std::max<std::int64_t>(0, props.trail)), 6);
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

const std::vector<AgentPresenceState>& AgentPresence::known() const {
    const Services& from = services();
    const auto journal = from.action_journal();
    const auto notes = from.agent_notes();
    const std::vector<meng::agent::Claim> claims = from.claims();
    const meng::agent::Presence* const book = from.presence();
    // What each book has said last: the same, and only where things are is another.
    std::uint64_t held = claims.size();
    for (const meng::agent::Claim& claim : claims) held = held * 31 + std::bit_cast<std::uint64_t>(claim.since) + std::bit_cast<std::uint64_t>(claim.until);
    std::uint64_t said = notes.size();
    for (const AgentNote& note : notes) said = said * 31 + std::bit_cast<std::uint64_t>(note.at);
    const std::array<std::uint64_t, 8> of{1, journal.size(), journal.empty() ? 0 : journal.back().id, said, held, book ? book->revision() : 0, from.taken_over() ? 1u : 0u,
                                          std::hash<std::string_view>{}(from.window_person())};
    if (of != known_.of) {
        known_.of = of;
        known_.states = states();
        return known_.states;
    }
    for (AgentPresenceState& state : known_.states) {
        state.marks.clear();
        if (state.now) state.now->bounds = place_of_step(from, state.now->path);
        for (PresenceStep& step : state.trail) step.bounds = place_of_step(from, step.path);
    }
    mark(from, known_.states);
    return known_.states;
}

std::span<const Rect> AgentPresence::Page::words() {
    if (!found) {
        const Rect self = of.services().bounds(of.node());
        found = page_leaves(of.services(), of.node(), {});
        for (Rect& leaf : *found) leaf.x -= self.x, leaf.y -= self.y;
    }
    return *found;
}

void AgentPresence::paint(PaintContext& ctx) const {
    if (props.skin == AgentPresenceSkin::none) return;
    follow();
    const ActsLevel level = this->level();
    if (level == ActsLevel::off) return;
    const double now = services().now().count();
    // Each one at work, in the order they came in; their names and cards kept apart.
    std::vector<Rect> taken;
    const std::vector<AgentPresenceState>& all = known();
    Page page{*this, std::nullopt};
    double again = std::numeric_limits<double>::infinity();
    if (level == ActsLevel::marks) {
        for (const AgentPresenceState& one : all) paint_still(ctx, one, taken, page, again);
        // A pointer resting becomes a dot when its theme says.
        for (const AgentPresenceState& one : all)
            for (const ParticipantMark& mark : one.marks) {
                const float stay = ctx.theme.mark("pointer", mark.participant, mark.role).stay;
                if (mark.kind == MarkKind::pointer && mark.box.width == 0 && mark.box.height == 0 && stay > 0 && mark.rested < stay) again = std::min(again, now + stay - mark.rested);
            }
        return again_at(again);
    }

    // What each one's acts come to at this moment: how it is seen, never what is. The book has where they point.
    const MarkPlace where = place();
    const meng::agent::Presence* const book = services().presence();
    // The three that acted last in full, the others their pointers alone: more than that no one follows.
    constexpr std::size_t followed = 3;
    std::vector<std::pair<double, const AgentPresenceState*>> latest;
    for (const AgentPresenceState& one : all) latest.emplace_back(-shown_[one.actor].acts.told(), &one);
    std::ranges::stable_sort(latest, {}, [](const auto& one) { return one.first; });
    bool moving = false;
    std::vector<const ActsSeen*> seen(all.size());
    for (std::size_t index = 0; index < all.size(); ++index) {
        const AgentPresenceState& one = all[index];
        const std::size_t rank = static_cast<std::size_t>(std::ranges::find(latest, &one, [](const auto& each) { return each.second; }) - latest.begin());
        Shown& shown = shown_[one.actor];
        const meng::agent::Participant* known = book ? book->of(one.actor) : nullptr;
        std::optional<meng::agent::Pointed> pointed = known ? known->pointer : std::nullopt;
        double since = known ? std::min(known->pointed, now) : now;
        if (pointed && !where(pointed->target, nullptr)) pointed.reset(), since = now;  // not shown here now
        // Acting by calls alone, or said by a note to be at a node: there.
        if (!pointed && (!known || !known->pointer) && one.now && !one.now->bounds.empty()) pointed = meng::agent::Pointed{.target = {"ui", one.now->path}, .place = {}, .time = {}, .doing = {}}, since = one.now->at;
        shown.acts.point(pointed, since);
        seen[index] = &shown.acts.at(now, {.theme = &ctx.theme, .participant = one.actor, .role = one.role, .level = rank < followed ? level : std::max(level, ActsLevel::pointer), .pace = props.pace}, where);
        moving = moving || seen[index]->moving;
        again = std::min({again, seen[index]->next, seen[index]->goes_on ? now + services().ambient_frame().count() : again});
    }
    for (std::size_t index = 0; index < all.size(); ++index) {
        Shown& shown = shown_[all[index].actor];
        paint_moving(ctx, all[index], shown, *seen[index], taken, page, again);
        moving = moving || !shown.leaving.empty() || now < shown.name.arrives().count();
        const float stay = ctx.theme.mark("pointer", all[index].actor).stay;
        if (seen[index]->pointer && stay > 0) {
            const double due = seen[index]->since + stay;
            if (now < due) again = std::min(again, due);
            else moving = moving || now < due + 0.25;
        }
    }
    // Those gone are forgotten.
    std::erase_if(shown_, [&](const auto& one) { return std::ranges::none_of(all, [&](const AgentPresenceState& each) { return each.actor == one.first; }) && one.second.acts.idle(now); });
    if (moving) services().moving(node()), services().invalidate_paint(node());
    again_at(again);
}

// Where everyone is, nothing moving.
void AgentPresence::paint_still(PaintContext& ctx, const AgentPresenceState& now, std::vector<Rect>& taken, Page& page, double& again) const {
    const Theme& th = ctx.theme;
    const double time = services().now().count();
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
    std::vector<ParticipantMark> drawn = uncovered(now, th);
    name_one(drawn, [&](const ParticipantMark& one) {
        const float stay = th.mark(mark_part(one.kind), one.participant, one.role).stay;
        return !(one.kind == MarkKind::pointer && one.box.width == 0 && one.box.height == 0 && stay > 0 && one.rested >= stay);
    });
    for (ParticipantMark& one : drawn) {
        one.box = local(one.box);
        if (one.kind == MarkKind::pointer) {
            one.doing = doing_words(now, time, again, 1);  // nothing moves: the seconds say it goes on
            if (work_of(now, time)) one.rested = 0, paint_work(ctx.list, ink, one.box.center(), 0, 1);
        }
        paint_mark(ctx, one, tag_, &taken, one.named ? page.words() : std::span<const Rect>());
    }
    paint_card(ctx, now, taken, others, time, again);
}

std::vector<ParticipantMark> AgentPresence::uncovered(const AgentPresenceState& now, const Theme& theme) const {
    std::vector<ParticipantMark> out;
    for (const ParticipantMark& one : now.marks) {
        if (theme.mark(mark_part(one.kind), one.participant, one.role).hidden) continue;
        const std::optional<Where> at = where_shown(services(), {one.subject, one.address}, nullptr);
        if (!at || reached(services(), at->node, one.box)) out.push_back(one);
    }
    return out;
}

// One at work, at this moment of their acts: the frames of what they hold and have selected, the pieces of what they are
// doing, the line behind their pointer, the pointer and their name.
void AgentPresence::paint_moving(PaintContext& ctx, const AgentPresenceState& now, Shown& shown, const ActsSeen& seen, std::vector<Rect>& taken, Page& page, double& again) const {
    const Theme& th = ctx.theme;
    const double time = services().now().count();
    const Rect self = services().bounds(node());
    const std::size_t others = taken.size();
    const MarkStyle &style = th.mark("pointer", now.actor), &label = th.mark("label", now.actor);
    const Color ink = mark_ink(th, style, now.hue);

    std::vector<ParticipantMark> drawn = uncovered(now, th);
    for (ParticipantMark& one : drawn) one.box.x -= self.x, one.box.y -= self.y;
    const auto book_pointer = std::ranges::find(drawn, MarkKind::pointer, &ParticipantMark::kind);
    const std::optional<ParticipantMark> pointed = book_pointer == drawn.end() ? std::nullopt : std::optional(*book_pointer);
    std::erase_if(drawn, [](const ParticipantMark& one) { return one.kind == MarkKind::pointer; });

    // Frames: each drawn as its act draws it, then whole; one no longer there fades where it was.
    name_one(drawn, [&](const ParticipantMark&) { return !seen.pointer; });
    const auto same = [](const ParticipantMark& a, const ParticipantMark& b) { return a.kind == b.kind && a.subject == b.subject && a.address == b.address && a.property == b.property; };
    constexpr double fades = 0.16;
    if (!shown.leaving.empty() && time - shown.left >= fades) shown.leaving.clear();
    for (const ParticipantMark& was : shown.frames)
        if (std::ranges::none_of(drawn, [&](const ParticipantMark& one) { return same(one, was); })) {
            if (shown.leaving.empty()) shown.left = time;
            shown.leaving.push_back(was);
        }
    std::erase_if(shown.leaving, [&](const ParticipantMark& was) { return std::ranges::any_of(drawn, [&](const ParticipantMark& one) { return same(one, was); }); });
    for (ParticipantMark& gone : shown.leaving) gone.named = false, paint_mark(ctx, gone, tag_, nullptr, {}, {.pose = {}, .opacity = 1 - (time - shown.left) / fades});
    for (const ParticipantMark& one : drawn) {
        const meng::agent::ActKind made_by = one.kind == MarkKind::selection ? meng::agent::ActKind::select : one.kind == MarkKind::claim ? meng::agent::ActKind::hold : meng::agent::ActKind::type;
        paint_mark(ctx, one, tag_, &taken, one.named ? page.words() : std::span<const Rect>(),
                   one.kind == MarkKind::focus ? hanim::RecipePose{} : shown.acts.frame(made_by, {one.subject, one.address}, time));
    }
    shown.frames = std::move(drawn);

    for (const PieceSeen& piece : seen.pieces)
        if (piece.piece->draw != "words") paint_piece(ctx, now, shown, piece, taken);

    if (seen.pointer && !style.hidden) {
        const Point at = *seen.pointer;
        const TravelStyle& travel = th.travel;
        const float there = seen.there;
        if (!seen.trail.empty())
            ctx.part({.role = "trail", .id = now.actor, .kind = mrender::PartKind::content}, [&] {
                if (travel.trail == "shadow" || travel.trail == "both")
                    for (std::size_t index = seen.trail.size() * 3 / 4; index > 0; index -= std::min<std::size_t>(index, seen.trail.size() / 4))
                        paint_figure(ctx.list, th, style, ink, point_of(seen.trail[index].at), seen.hand, there * 0.4f * static_cast<float>(seen.trail[index].left), 0);
                if (travel.trail == "line" || travel.trail == "both") paint_trail(ctx.list, seen.trail, ink, travel.width, there);
            });
        // At rest it becomes a dot at a place, and leaves a whole thing to the corners round it. One at work is not at rest.
        const std::optional<Work> working = work_of(now, time);
        const float gone = style.stay > 0 && !working ? static_cast<float>(std::clamp((time - seen.since - style.stay) / 0.2, 0.0, 1.0)) : 0.0f;
        const bool whole = pointed && (pointed->box.width > 0 || pointed->box.height > 0) && seen.at && seen.at->at == pointed->address && seen.at->subject == pointed->subject;
        const Rect figure{at.x - style.figure.hot.x, at.y - style.figure.hot.y, style.figure.box.width, style.figure.box.height};
        // Corners round the whole thing it is at; of one it is on its way to, before the pointer is there: a request is
        // seen at its place at once (F2), and the eye knows where to look.
        std::optional<Rect> cornered;
        if (seen.under_way && seen.act && !seen.act->targets.empty()) cornered = place()(seen.act->targets.front(), nullptr);
        else if (whole && seen.pieces.empty() && !pointed->framed) cornered = pointed->box;
        if (cornered && (cornered->width > 0 || cornered->height > 0)) {
            const Rect frame = corners_of(*cornered);
            if (!shown.cornered || shown.cornered->first != frame) shown.cornered = {frame, time};
            const double drawn_in = std::clamp(0.4 + (time - shown.cornered->second) / 0.15, 0.0, 1.0);
            ctx.part({.role = "pointer", .id = std::format("{}|corners", now.actor), .allocation = frame, .kind = mrender::PartKind::box},
                     [&] { parts::agent_corners(ctx.list, frame, faded(ink, drawn_in * there), arm_of(*cornered), style.width); });
        } else {
            shown.cornered.reset();
        }
        if (working && !seen.under_way) {
            ctx.part({.role = "pointer", .id = std::format("{}|work", now.actor), .allocation = {at.x - 14, at.y - 14, 28, 28}}, [&] { paint_work(ctx.list, ink, at, time - working->since, there); });
            again = std::min(again, time + services().ambient_frame(30).count());
        }
        if (!whole || gone < 1)
            ctx.part({.role = "pointer", .id = now.actor, .allocation = figure},
                     [&] { paint_figure(ctx.list, th, style, ink, at, seen.hand, whole ? there * (1 - gone) : there, whole ? 0.0f : gone); });

        // Its name goes beside it; where it stands is looked for once it is still, and it goes there without a jump.
        if (!label.hidden && (whole || gone < 1)) {
            ParticipantMark said{.kind = MarkKind::pointer, .participant = now.actor, .role = {}, .hue = now.hue, .box = {}, .address = {}, .subject = {}, .property = {}, .subtree = false,
                                 .doing = doing_words(now, time, again), .rested = 0};
            const Size size = name_size(ctx, shown.label, pointing_words(said));
            const hanim::Vec2 beside_it{style.figure.box.width - style.figure.hot.x - 2.0, style.figure.box.height - style.figure.hot.y + 1.0};
            const bool rested = whole && gone >= 1;
            if (seen.under_way) {
                shown.still.reset(), shown.stands = beside_it;
            } else if (const std::pair still{seen.since, rested}; shown.still != still) {
                // Where it went along with the pointer, unless that covers more than another side; rested, beside the whole thing.
                const Rect along = within(ctx, at.x + static_cast<float>(beside_it.x), at.y + static_cast<float>(beside_it.y), size);
                // What it is at lower than a few names are tall — a bar, a row — would go under one: the name keeps off it.
                const std::span<const Rect> words = page.words();
                std::vector<Rect> avoid(words.begin(), words.end());
                if (whole && pointed->box.height < 3 * size.height) avoid.push_back(pointed->box);
                const Rect pill = beside(ctx, rested ? corners_of(pointed->box) : figure, size, &taken, avoid, rested ? nullptr : &along);
                shown.still = still, shown.stands = {pill.x - at.x, pill.y - at.y};
            }
            const hanim::Vec2 stands = shown.stands;
            if (!shown.named) shown.name = hanim::Travel::standing(stands), shown.named = true;
            else if (std::abs(stands.x - shown.name.to().x) > 0.5 || std::abs(stands.y - shown.name.to().y) > 0.5)
                shown.name = shown.name.onward(seconds(time), stands, {.bend = 0, .least = seconds(0.14), .most = seconds(0.2)});
            const Point from = point_of(shown.name.at(seconds(time)));
            const Rect pill{std::clamp(at.x + from.x, 0.0f, std::max(0.0f, ctx.size.width - size.width)), std::clamp(at.y + from.y, 0.0f, std::max(0.0f, ctx.size.height - size.height)), size.width, size.height};
            // (The place it goes to is the one others keep off.)
            const Point settles = point_of(shown.name.to());
            taken.push_back(within(ctx, at.x + settles.x, at.y + settles.y, size));
            paint_name(ctx, shown.label, std::format("{}|pointer", now.actor), label, ink, pill, whole ? there : there * (1 - gone));
        }
    } else {
        shown.named = false;
    }
    std::erase_if(shown.words, [&](const Shown::Words& one) { return std::ranges::none_of(seen.pieces, [&](const PieceSeen& piece) { return piece.act == one.act && piece.piece->draw == "words"; }); });
    for (const PieceSeen& piece : seen.pieces)
        if (piece.piece->draw == "words" && !piece.words.empty()) paint_words(ctx, now, shown, piece, taken, page);
    paint_card(ctx, now, taken, others, time, again);
}

// What an act came to in words, by where it was done: a colour named is shown, not spelt.
void AgentPresence::paint_words(PaintContext& ctx, const AgentPresenceState& now, Shown& shown, const PieceSeen& seen, std::vector<Rect>& taken, Page& page) const {
    const Theme& th = ctx.theme;
    const ActPiece& piece = *seen.piece;
    const Color own = mark_ink(th, th.mark("pointer", now.actor), now.hue);
    const Color ink = faded(piece.color.empty() ? own : th.color(piece.color, own), seen.look.opacity), on = faded(th.color("text"), seen.look.opacity);
    constexpr float swatch = 12, edge = 7, apart = 5;
    auto found = std::ranges::find(shown.words, seen.act, &Shown::Words::act);
    if (found == shown.words.end() || found->of != seen.words) {
        if (found == shown.words.end()) found = shown.words.insert(shown.words.end(), Shown::Words{});
        found->act = seen.act, found->of = std::string(seen.words), found->parts.clear(), found->size = {2 * edge, 0};
        const auto text = [&](std::string_view part) {
            while (part.starts_with(' ')) part.remove_prefix(1);
            while (part.ends_with(' ')) part.remove_suffix(1);
            if (part.empty()) return;
            auto& made = found->parts.emplace_back();
            made.label.set_style("caption");
            made.label.set_max_lines(1);
            made.label.set_text(std::string(part));
            const Size size = made.label.measure(ctx.services, th.color("text"), 280);
            made.width = size.width, found->size.height = std::max(found->size.height, size.height + 6);
        };
        std::string_view rest = found->of;
        while (!rest.empty()) {
            // `#rrggbb`, or with its alpha.
            std::size_t at = rest.find('#'), length = 0;
            for (; at != std::string_view::npos; at = rest.find('#', at + 1)) {
                length = 1;
                while (at + length < rest.size() && std::isxdigit(static_cast<unsigned char>(rest[at + length]))) ++length;
                if (length == 7 || length == 9) break;
            }
            if (at == std::string_view::npos) {
                text(rest);
                break;
            }
            text(rest.substr(0, at));
            found->parts.push_back({.colour = th.color(rest.substr(at, 7)), .label = {}, .width = swatch});
            rest.remove_prefix(at + length);
        }
        for (const auto& part : found->parts) found->size.width += part.width;
        if (!found->parts.empty()) found->size.width += apart * static_cast<float>(found->parts.size() - 1);
        found->size.height = std::max(found->size.height, swatch + 8);
        // Under the pointer's name, or where it covers least: found once, so that it stays as the name settles.
        const Point stood{seen.box.x, seen.box.y};
        const MarkFigure& figure = th.mark("pointer", now.actor).figure;
        const Rect under = within(ctx, stood.x + figure.box.width - figure.hot.x - 2, stood.y + figure.box.height - figure.hot.y + 24, found->size);
        const Rect pill = beside(ctx, {stood.x - 2, stood.y - 2, 16, 20}, found->size, &taken, page.words(), &under);
        found->stands = {pill.x - stood.x, pill.y - stood.y};
    }
    const Rect pill{seen.box.x + found->stands.x, seen.box.y + found->stands.y, found->size.width, found->size.height};
    taken.push_back(pill);
    ctx.part({.role = "act", .id = std::format("{}|{}|{}", now.actor, seen.act, seen.index), .allocation = pill, .kind = mrender::PartKind::box}, [&] {
        with_pose(ctx.list, seen.look.pose, pill.center(), [&] {
            if (const auto shadow = th.shadows.find("sm"); shadow != th.shadows.end()) paint_shadow(ctx.list, pill, th.radii(6), shadow->second, static_cast<float>(seen.look.opacity));
            ctx.list.fill_round_rect(pill, th.radii(6), mrender::Paint::solid(faded(th.color("surface"), seen.look.opacity)));
            ctx.list.stroke_round_rect(pill, th.radii(6), 1, mrender::Paint::solid(faded(ink, 0.6)));
            float x = pill.x + edge;
            for (auto& part : found->parts) {
                if (part.colour) {
                    const Rect patch{x, pill.y + (pill.height - swatch) / 2, swatch, swatch};
                    ctx.list.fill_round_rect(patch, CornerRadii::all(3), mrender::Paint::solid(faded(*part.colour, seen.look.opacity)));
                    ctx.list.stroke_round_rect(patch, CornerRadii::all(3), 1, mrender::Paint::solid(faded(on, 0.25)));
                } else {
                    part.label.paint(ctx, {x, pill.y + 3}, on);
                }
                x += part.width + apart;
            }
        });
    });
}

// A piece of an act's motion as its recipe has it now.
void AgentPresence::paint_piece(PaintContext& ctx, const AgentPresenceState& now, Shown& shown, const PieceSeen& seen, std::vector<Rect>& taken) const {
    using enum meng::agent::ActKind;
    const Theme& th = ctx.theme;
    const ActPiece& piece = *seen.piece;
    const MarkStyle& style = th.mark(seen.kind == hold ? "claim" : seen.kind == type ? "focus" : "selection", now.actor);
    // What is chosen or held keeps its frame: that one is drawn by the act, not a second.
    if (piece.draw == "frame" && (seen.kind == select || seen.kind == hold)) return;
    const Color own = mark_ink(th, th.mark("pointer", now.actor), now.hue);
    const Color ink = faded(piece.color.empty() ? own : th.color(piece.color, own), seen.look.opacity);
    if (ink.a <= 0) return;
    auto& out = ctx.list;
    const float width = piece.width > 0 ? piece.width : std::max(style.width, 2.0f);
    const Rect& box = seen.box;
    const Rect frame{box.x - 2, box.y - 2, box.width + 4, box.height + 4};
    const auto drawn = [&](const Rect& allocation, auto&& draw) {
        ctx.part({.role = "act", .id = std::format("{}|{}|{}", now.actor, seen.act, seen.index), .allocation = allocation, .kind = mrender::PartKind::box}, draw);
    };
    const mrender::StrokeStyle line{.width = width, .cap = mrender::LineCap::round, .join = mrender::LineJoin::round, .trim_start = static_cast<float>(seen.look.from), .trim_end = static_cast<float>(seen.look.to)};
    if (const std::string_view name = act_icon(piece.draw); !name.empty()) {
        // Over the pointer, away from its name: a disc of their ink, the icon in it.
        constexpr float radius = 9, side = 12;
        const Point tip{box.x, box.y};
        const float beside = tip.x + 15 + radius <= ctx.size.width ? 15.0f : -15.0f;
        const Point centre{tip.x + beside, std::max(radius, tip.y - 9)};
        const Rect disc{centre.x - radius, centre.y - radius, 2 * radius, 2 * radius};
        taken.push_back(disc);
        auto found = std::ranges::find(shown.icons, name, [](const auto& one) { return std::string_view(one.first); });
        if (found == shown.icons.end()) found = shown.icons.emplace(shown.icons.end(), std::string(name), parts::Icon{});
        if (!found->second.set(th, name)) return;
        drawn(disc, [&] {
            with_pose(out, seen.look.pose, centre, [&] {
                out.fill_round_rect(disc, CornerRadii::all(radius), mrender::Paint::solid(ink));
                found->second.paint(ctx, {centre.x - side / 2, centre.y - side / 2, side, side}, faded(th.color("on_accent", Color::white()), seen.look.opacity));
            });
        });
        return;
    }
    if (piece.draw == "ring") {
        // Round the place pointed at; one that turns shows its turning by a gap.
        const bool turns = seen.kind == run;
        const Rect round{box.x - 11, box.y - 11, 22, 22};
        drawn(round, [&] {
            with_pose(out, seen.look.pose, {box.x, box.y}, [&] {
                mrender::Path ring;
                ring.add_circle({box.x, box.y}, 11);
                mrender::StrokeStyle around = line;
                if (turns) around.trim_end = 0.72f;
                out.stroke_path(ring, around, mrender::Paint::solid(ink));
            });
        });
        return;
    }
    if (box.width <= 0 && box.height <= 0) return;  // a point: nothing of it to frame
    if (piece.draw == "frame") return drawn(frame, [&] { paint_frame(out, th, style, ink, frame, {.pose = seen.look.pose, .opacity = 1, .from = seen.look.from, .to = seen.look.to}, width); });
    if (piece.draw == "handles")
        return drawn(frame, [&] {
            with_pose(out, seen.look.pose, frame.center(), [&] {
                constexpr float side = 6;
                for (const Point at : {Point{frame.x, frame.y}, Point{frame.right(), frame.y}, Point{frame.x, frame.bottom()}, Point{frame.right(), frame.bottom()}}) {
                    const Rect handle{at.x - side / 2, at.y - side / 2, side, side};
                    out.fill_round_rect(handle, CornerRadii::all(1), mrender::Paint::solid(faded(th.color("surface"), seen.look.opacity)));
                    out.stroke_round_rect(handle, CornerRadii::all(1), 1.5f, mrender::Paint::solid(ink));
                }
            });
        });
    if (piece.draw == "corners")
        return drawn(corners_of(box), [&] { with_pose(out, seen.look.pose, box.center(), [&] { parts::agent_corners(out, corners_of(box), ink, arm_of(box), width); }); });
    if (piece.draw == "wash" || piece.draw == "ghost") {
        return drawn(box, [&] {
            with_pose(out, seen.look.pose, box.center(), [&] {
                out.fill_round_rect(box, th.radii(style.radius), mrender::Paint::solid(faded(ink, 0.14)));
                if (piece.draw == "ghost") out.stroke_round_rect(box, th.radii(style.radius), width, mrender::Paint::solid(ink));
            });
        });
    }
    std::optional<mrender::Path> shape;
    if (piece.draw == "underline") {
        shape.emplace();
        shape->move_to({box.x, box.bottom() + 3}).line_to({box.right(), box.bottom() + 3});
    } else if (auto own_shape = parts::shape_of(piece.draw)) {
        shape = own_shape->transformed({box.width, 0, 0, box.height, box.x, box.y});
    }
    if (shape) drawn(box, [&] { with_pose(out, seen.look.pose, box.center(), [&] { out.stroke_path(*shape, line, mrender::Paint::solid(ink)); }); });
}

// Waiting for the person, held by them, or handing back to them: a card beside the node. Nothing on it answers (S-10).
// Only what wants the person takes room over the page (D-469): what one is doing is a few words beside their name, and
// what one leaves behind is there as long as it takes to read; after that it is with what they said.
void AgentPresence::paint_card(PaintContext& ctx, const AgentPresenceState& now, std::vector<Rect>& taken, std::size_t others, double time, double& again) const {
    constexpr double handed_for = 8;  // seconds
    const bool hands = now.note && now.note->hands_back && time < now.note->at + handed_for;
    if (!now.now || now.now->bounds.empty() || !(now.asking || now.taken_over || hands)) return;
    if (hands) again = std::min(again, now.note->at + handed_for);
    const Theme& th = ctx.theme;
    const Color ink = agent_ink(th, now.hue);
    const Rect self = services().bounds(node());
    const auto local = [&](const Rect& r) { return Rect{r.x - self.x, r.y - self.y, r.width, r.height}; };
    const Rect at = local(now.now->bounds);
    const Rect box{at.x - 5, at.y - 5, at.width + 10, at.height + 10};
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

void AgentPresence::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    // Everyone is found once, as for the drawing; the one that acted last is among them, or found alone.
    static const std::vector<AgentPresenceState> nobody;
    const std::vector<AgentPresenceState>& all = attached() ? known() : nobody;
    const JournalRead::One* newest = nullptr;
    for (const JournalRead::One& one : journal_.who)
        if (at_work(one.actor, props.actors) && !one.runs.empty() && (!newest || one.runs.back().id > newest->runs.back().id)) newest = &one;
    const auto found = newest ? std::ranges::find(all, newest->actor, &AgentPresenceState::actor) : all.end();
    const AgentPresenceState now = found != all.end() ? *found : state();
    node.name = said_of(now);
    Value value;
    value.set("actor", now.actor).set("asking", now.asking).set("taken_over", now.taken_over);
    if (now.note) value.set("says", now.note->text).set("hands_back", now.note->hands_back);
    if (now.now) value.set("node", now.now->path).set("action", now.now->action);
    Value::List steps;
    for (const PresenceStep& step : now.trail) steps.emplace_back(step.path);
    value.set("trail", Value(std::move(steps)));
    // Every actor at work (D-160): where, what, what it said, what it holds.
    Value::List agents;
    for (const AgentPresenceState& one : all) {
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
