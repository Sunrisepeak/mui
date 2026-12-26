// The interaction recorder (D-148): each input event numbered as it is
// dispatched (its cause), what came of it recorded with that number at the
// level set, and a press explained — from its press to its release, what it
// hit, what stopped it, what it activated. And what the person did, kept for
// their agents (D-472) whatever the level, unless it is off.
module omui.view;

import std;
import meng.agent;
import omui.core;
import :impl;

namespace omui {

namespace {

constexpr std::size_t deeds_kept = 256;
constexpr std::size_t deeds_told = 5;
constexpr double      rested_after = 1;  // seconds the pointer stays put before it rested
constexpr float       still_within = 4;  // logical pixels: within this it stayed put

std::size_t characters(std::string_view text) {
    return static_cast<std::size_t>(std::ranges::count_if(text, [](char byte) { return (static_cast<unsigned char>(byte) & 0xC0) != 0x80; }));
}

bool given(const Value& args) { return !args.is_null() && !(args.map() && args.map()->empty()); }

}  // namespace

void PersonBook::add(PersonDeed deed, bool unanswered) {
    deeds.push_back({++last, unanswered, std::move(deed)});
    while (deeds.size() > deeds_kept) deeds.pop_front();
}

NodeId Runtime::Impl::with_id(NodeId node) const {
    for (NodeId cur = node; alive(cur) && cur != root; cur = at(cur).parent)
        if (at(cur).explicit_id) return cur;
    return node;
}

void Runtime::Impl::person_input(const InputEvent& event) {
    if (record_level == RecordLevel::off || previews > 0) return;
    if (input_actor && !(input_actor->kind == "person" && input_actor->name == "user")) return;  // another's
    person_observe();  // what the events before this one came to
    if (const auto* pointer = std::get_if<PointerEvent>(&event)) {
        switch (pointer->kind) {
            case PointerKind::move: {
                if (person_book.press && person_book.press->up == 0) break;  // a drag is no rest
                const Point now = pointer->position;
                if (person_book.still && std::abs(now.x - person_book.still->at.x) <= still_within && std::abs(now.y - person_book.still->at.y) <= still_within) break;
                person_rested();
                person_book.still = PersonBook::Still{.at = now, .since = clock.now().count()};
                break;
            }
            case PointerKind::down:
                person_book.still.reset();
                person_book.press = PersonBook::Press{.down = cause};
                break;
            case PointerKind::up:
                person_book.still.reset();
                if (person_book.press && person_book.press->up == 0) person_book.press->up = cause;
                break;
            case PointerKind::cancel:
                person_book.still.reset();
                person_book.press.reset();
                break;
            case PointerKind::leave:
                person_rested();
                person_book.still.reset();
                break;
            case PointerKind::enter: break;
        }
    } else if (std::holds_alternative<WheelEvent>(event)) {
        person_rested();
        person_book.still.reset();
    } else if (const auto* typed = std::get_if<TextEvent>(&event)) {
        person_book.still.reset();
        if (const NodeId into = system_input.focus; alive(into))
            person_book.add({.what = "type", .node = self.path(with_id(into)), .action = {}, .value = {}, .built = {}, .chars = characters(typed->text)});
    } else if (std::holds_alternative<KeyEvent>(event)) {
        person_book.still.reset();
    }
}

void Runtime::Impl::person_record(std::string_view kind, NodeId node, std::string_view text) {
    if (previews > 0 || !person_book.press) return;
    if (cause == person_book.press->down) {
        if (kind == "hit") person_pressed(node);
        else if (kind == "missed" && (text.starts_with("nothing here") || text.starts_with("disabled") || text.starts_with("pressed outside")))
            person_book.press->refused = true;
    } else if (cause == person_book.press->up && kind == "missed" && text.starts_with("released outside")) {
        person_book.press->left = true;
    }
}

// Where a press landed, and whether what is there looks like a control: the node hit, or what it is part of up to
// the nearest with an id, has a role that acts or takes the focus.
void Runtime::Impl::person_pressed(NodeId node) {
    if (!alive(node) || node == root) return;
    const NodeId named = with_id(node);
    person_book.press->node = self.path(named);
    for (NodeId cur = node; alive(cur) && cur != root; cur = at(cur).parent) {
        if (!at(cur).type->overlay && (is_focusable(cur) || spec::interactive(self.semantic_node(cur).role))) {
            person_book.press->control = true;
            person_book.press->built = std::string(self.built_at(cur).empty() ? self.built_at(named) : self.built_at(cur));
            break;
        }
        if (cur == named) break;
    }
}

PersonDeed Runtime::Impl::person_act(const ActionEntry& entry) {
    PersonDeed deed{.what = "act", .node = entry.path, .action = entry.action, .value = {}, .built = {}, .failed = entry.exit_code != 0};
    if (!given(entry.args)) return deed;
    const Value* named = entry.args.get("value");
    const Value& value = named ? *named : entry.args;
    // What a person wrote in a text field is theirs: how much of it, never what (D-148).
    const Role role = self.semantic_node(self.find(entry.path)).role;
    if (role == Role::text_box || role == Role::search_box) deed.chars = characters(value.as_string());
    else deed.value = value;
    return deed;
}

// A press at its release: what it set, else what it activated, else whether anything took it.
void Runtime::Impl::person_released(const std::vector<const ActionEntry*>& did) {
    PersonBook::Press press = std::move(*person_book.press);
    person_book.press.reset();
    if (std::ranges::any_of(did, [](const ActionEntry* entry) { return given(entry->args); })) {
        for (const ActionEntry* entry : did) person_book.add(person_act(*entry));
    } else if (!did.empty()) {
        person_book.add({.what = "press", .node = did.front()->path, .action = did.front()->action, .value = {}, .built = {}, .failed = did.front()->exit_code != 0});
    } else if (press.left) {
        // Let go elsewhere: nothing was pressed.
    } else if (press.refused && press.control) {
        person_book.add({.what = "press", .node = std::move(press.node), .action = {}, .value = {}, .built = std::move(press.built), .taken = false}, true);
    } else {
        person_book.add({.what = "press", .node = std::move(press.node), .action = {}, .value = {}, .built = {}, .taken = !press.refused});
    }
}

void Runtime::Impl::person_observe() {
    if (record_level == RecordLevel::off || previews > 0) return;
    if (person_book.size && (person_book.size->width != size.width || person_book.size->height != size.height))
        person_book.add({.what = "resize", .node = {}, .action = {},
                    .value = Value(Value::List{Value(static_cast<double>(size.width)), Value(static_cast<double>(size.height))}), .built = {}});
    person_book.size = size;
    if (taken_over != person_book.taken_over) {
        person_book.add({.what = taken_over ? "take_over" : "hand_back", .node = {}, .action = {}, .value = {}, .built = {}});
        person_book.taken_over = taken_over;
    }
    // Text selected on the page, once the drag that selects it is let go.
    const TextSelection& selection = system_input.selection;
    if (!selection.dragging && system_input.actor.kind == "person") {
        const std::tuple now{selection.anchor_node, selection.anchor, selection.focus_node, selection.focus};
        if (now != person_book.selected) {
            person_book.selected = now;
            std::size_t chars = 0;
            for (const auto& [node, range] : system_input.selected) {
                if (!alive(node) || !at(node).type->text_of) continue;
                const std::string_view text = at(node).type->text_of(at(node).instance);
                if (range.first < range.second && range.second <= text.size()) chars += characters(text.substr(range.first, range.second - range.first));
            }
            if (chars > 0 && alive(selection.anchor_node))
                person_book.add({.what = "select", .node = self.path(with_id(selection.anchor_node)), .action = {}, .value = {}, .built = {}, .chars = chars});
        }
    }
    // What the person did by the journal: the press under way takes its own at its release.
    const bool held = person_book.press && person_book.press->up == 0;
    std::vector<const ActionEntry*> pressed;
    for (auto entry = std::ranges::upper_bound(journal, person_book.journal_read, {}, &ActionEntry::id); entry != journal.end(); ++entry) {
        if (held && entry->cause >= person_book.press->down) break;
        person_book.journal_read = entry->id;
        const std::string who = meng::agent::participant_of(entry->actor);
        if (entry->action == "input" || (who != "person:user" && who != kernel_books.person)) continue;
        if (person_book.press && entry->cause >= person_book.press->down && entry->cause <= person_book.press->up) pressed.push_back(&*entry);
        else person_book.add(person_act(*entry));
    }
    if (person_book.press && !held) person_released(pressed);
}

void Runtime::Impl::person_rested() {
    if (!person_book.still || person_book.still->told || clock.now().count() - person_book.still->since <= rested_after) return;
    const NodeId under = self.hit_test(person_book.still->at);
    if (!alive(under) || under == root) return;
    person_book.still->told = true;
    person_book.add({.what = "rest", .node = self.path(with_id(under)), .action = {}, .value = {}, .built = {}, .seconds = clock.now().count() - person_book.still->since});
}

PersonDid Runtime::person_did(std::string_view participant) {
    Impl& d = *impl_;
    d.person_observe();
    d.person_rested();
    auto told = d.person_book.told.find(participant);
    if (told == d.person_book.told.end()) told = d.person_book.told.emplace(std::string(participant), 0).first;
    const std::uint64_t since = std::max(told->second, d.person_book.forgotten);
    told->second = d.person_book.last;
    // The newest first: the same things merged into the newest of them, at most five kept of each list; a path of
    // rests is a path of movement, so the newest rest alone.
    PersonDid out;
    const auto same = [](const PersonDeed& one, const PersonDeed& other) {
        return one.what == other.what && (one.what == "rest" || one.what == "resize" || (one.node == other.node && one.action == other.action && one.taken == other.taken));
    };
    for (const PersonBook::Deed& each : d.person_book.deeds | std::views::reverse) {
        if (each.number <= since) break;
        std::vector<PersonDeed>& into = each.unanswered ? out.unanswered : out.done;
        const auto found = std::ranges::find_if(into, [&](const PersonDeed& kept) { return same(kept, each.deed); });
        if (found != into.end()) {
            if (each.deed.what == "rest") continue;
            found->times += each.deed.times;
            if (each.deed.what == "type") found->chars += each.deed.chars;
        } else if (into.size() < deeds_told) {
            into.push_back(each.deed);
        }
    }
    std::ranges::reverse(out.done);
    std::ranges::reverse(out.unanswered);
    return out;
}

bool Runtime::person_has_done(std::string_view participant) {
    Impl& d = *impl_;
    d.person_observe();
    const auto told = d.person_book.told.find(participant);
    const std::uint64_t since = std::max(told == d.person_book.told.end() ? 0 : told->second, d.person_book.forgotten);
    return std::ranges::any_of(d.person_book.deeds, [&](const PersonBook::Deed& each) { return each.number > since && each.deed.what != "rest"; });
}

void Runtime::forget_person() {
    Impl& d = *impl_;
    d.person_observe();
    d.person_book.forgotten = d.person_book.last;
    d.person_book.press.reset();
    d.person_book.still.reset();
}

void Runtime::Impl::record(RecordLevel least, std::string_view kind, NodeId node, std::string text, std::optional<Point> position) {
    person_record(kind, node, text);
    if (record_level < least || record_level == RecordLevel::off || previews > 0) return;
    recorded.push_back({cause, clock.now().count(), std::string(kind), alive(node) ? self.path(node) : std::string(), std::move(text),
                        input_actor ? input_actor->text() : std::string("person:user"), position});
    while (recorded.size() > record_capacity) recorded.pop_front();
}

void Runtime::Impl::record_input(const InputEvent& event) {
    person_input(event);
    std::visit(
        [&](const auto& x) {
            using T = std::remove_cvref_t<decltype(x)>;
            if constexpr (std::same_as<T, PointerEvent>) {
                constexpr std::array kinds{"down", "up", "move", "enter", "leave", "cancel"};
                const auto kind = kinds[static_cast<std::size_t>(x.kind)];
                record(x.kind == PointerKind::down || x.kind == PointerKind::up ? RecordLevel::interactions : RecordLevel::full, "input", {},
                       std::format("pointer {} at {},{}", kind, x.position.x, x.position.y), x.position);
            } else if constexpr (std::same_as<T, WheelEvent>) {
                record(RecordLevel::interactions, "input", {}, std::format("wheel {},{} at {},{}", x.delta.x, x.delta.y, x.position.x, x.position.y),
                       x.position);
            } else if constexpr (std::same_as<T, KeyEvent>) {
                if (x.kind == KeyKind::down) record(RecordLevel::interactions, "input", {}, std::format("key {}", name(x.key)));
            } else if constexpr (std::same_as<T, TextEvent>) {
                // What a person types is theirs: how much, never what (D-148).
                record(RecordLevel::interactions, "input", {}, std::format("text: {} bytes", x.text.size()));
            }
        },
        event);
}

void Runtime::set_record_level(RecordLevel level) { impl_->record_level = level; }

RecordLevel Runtime::record_level() const noexcept { return impl_->record_level; }

Value Runtime::input_scenario() const {
    Value::List frames;
    for (const Impl::RecordedFrame& frame : impl_->input_log) {
        Value one;
        one.set("t", frame.at);
        if (!frame.events.empty()) {
            Value::List events;
            for (const InputEvent& event : frame.events) events.push_back(to_value(event));
            one.set("events", Value(std::move(events)));
        }
        frames.push_back(std::move(one));
    }
    return Value{}
        .set("omui", "0.1")
        .set("kind", "input")
        .set("size", Value(Value::List{Value(size().width), Value(size().height)}))
        .set("frames", Value(std::move(frames)));
}

void Runtime::note_interaction(NodeId node, RecordLevel least, std::string_view kind, std::string text) { impl_->record(least, kind, node, std::move(text)); }

bool Runtime::records(RecordLevel least) const { return impl_->record_level >= least && impl_->record_level != RecordLevel::off && impl_->previews == 0; }

std::vector<InteractionRecord> Runtime::interactions(std::uint64_t since) const {
    std::vector<InteractionRecord> out;
    for (const auto& r : impl_->recorded)
        if (r.cause > since) out.push_back(r);
    return out;
}

std::optional<Runtime::Explanation> Runtime::explain(std::optional<Point> at, std::uint64_t cause) const {
    const Impl& d = *impl_;
    const auto is_press = [](const InteractionRecord& r) { return r.kind == "input" && r.text.starts_with("pointer down"); };
    std::uint64_t press = 0;
    for (auto it = d.recorded.rbegin(); it != d.recorded.rend() && !press; ++it) {
        if (!is_press(*it)) continue;
        if (cause ? it->cause == cause : at && it->position && std::abs(it->position->x - at->x) <= 8 && std::abs(it->position->y - at->y) <= 8)
            press = it->cause;
    }
    if (!press) return std::nullopt;
    // To its release: the first pointer up after it, or what is recorded.
    std::uint64_t last = press;
    for (const auto& r : d.recorded)
        if (r.cause > press && r.kind == "input" && r.text.starts_with("pointer up")) {
            last = r.cause;
            break;
        }
    Explanation out;
    out.cause = press;
    for (const auto& r : d.recorded)
        if (r.cause >= press && r.cause <= last) out.records.push_back(r);
    for (const auto& a : d.journal)
        if (a.cause >= press && a.cause <= last) out.actions.push_back(a);
    const auto done = std::ranges::find_if(out.actions, [](const ActionEntry& a) { return a.exit_code == 0 && a.action != "input"; });
    const auto stopped = std::ranges::find_if(out.records, [](const InteractionRecord& r) { return r.kind == "missed" || r.kind == "refused"; });
    const auto hit = std::ranges::find_if(out.records, [](const InteractionRecord& r) { return r.kind == "hit"; });
    if (done != out.actions.end())
        out.summary = std::format("activated {}: {} ran", done->path, done->action);
    else if (stopped != out.records.end())
        out.summary = std::format("{}{}", stopped->node.empty() ? std::string() : stopped->node + ": ", stopped->text);
    else if (const auto failed = std::ranges::find_if(out.actions, [](const ActionEntry& a) { return a.exit_code != 0; }); failed != out.actions.end())
        out.summary = std::format("{} on {} failed (exit {})", failed->action, failed->path, failed->exit_code);
    else
        out.summary = hit != out.records.end() ? std::format("the press reached {}, which did nothing with it", hit->node)
                                               : std::string("the press reached nothing that took it");
    return out;
}

}  // namespace omui
