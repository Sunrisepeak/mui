// Input: hit testing, bubbling, pointer capture, hover, press-to-activate,
// focus and Tab order, and the key bindings of contracts.
module omui.view;

import std;
import omui.core;
import :impl;

namespace omui {

namespace {

// The word around a byte offset (a double click's): a run of letters, digits
// and underscores, or one character of another script (a CJK character is a
// word of its own); a space or a sign, just itself.
std::pair<std::size_t, std::size_t> word_at(std::string_view text, std::size_t offset) {
    if (text.empty()) return {0, 0};
    offset = std::min(offset, text.size() - 1);
    while (offset > 0 && (static_cast<unsigned char>(text[offset]) & 0xC0) == 0x80) --offset;  // to a character's start
    const auto letter = [](unsigned char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; };
    const unsigned char at = static_cast<unsigned char>(text[offset]);
    if (letter(at)) {
        std::size_t begin = offset, end = offset;
        while (begin > 0 && letter(static_cast<unsigned char>(text[begin - 1]))) --begin;
        while (end < text.size() && letter(static_cast<unsigned char>(text[end]))) ++end;
        return {begin, end};
    }
    std::size_t end = offset + 1;
    while (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) ++end;
    return {offset, end};
}

}  // namespace

namespace {

std::string_view handler_name(const InputEvent& e) {
    return std::visit(
        [](const auto& x) -> std::string_view {
            using T = std::remove_cvref_t<decltype(x)>;
            if constexpr (std::same_as<T, PointerEvent>) {
                switch (x.kind) {
                    case PointerKind::down:   return "pointer_down";
                    case PointerKind::up:     return "pointer_up";
                    case PointerKind::move:   return "pointer_move";
                    case PointerKind::enter:  return "pointer_enter";
                    case PointerKind::leave:  return "pointer_leave";
                    case PointerKind::cancel: return "pointer_cancel";
                }
                return "pointer_move";
            } else if constexpr (std::same_as<T, WheelEvent>) return "wheel";
            else if constexpr (std::same_as<T, KeyEvent>) return x.kind == KeyKind::down ? "key_down" : "key_up";
            else if constexpr (std::same_as<T, TextEvent>) return "text_input";
            else if constexpr (std::same_as<T, PreeditEvent>) return "preedit";
            else if constexpr (std::same_as<T, FocusEvent>) return x.gained ? "focus" : "blur";
            else if constexpr (std::same_as<T, GamepadEvent>) {
                switch (x.kind) {
                    case GamepadKind::connected:    return "gamepad_connect";
                    case GamepadKind::disconnected: return "gamepad_disconnect";
                    case GamepadKind::down:         return "gamepad_down";
                    case GamepadKind::up:           return "gamepad_up";
                    case GamepadKind::axis:         return "gamepad_axis";
                }
                return "gamepad_axis";
            } else if constexpr (std::same_as<T, FileDropEvent>) {
                return x.kind == FileDropEvent::Kind::over ? "file_over" : x.kind == FileDropEvent::Kind::drop ? "file_drop" : "file_leave";
            } else return {};
        },
        e);
}

bool is_pointer_kind(const InputEvent& e, PointerKind k) {
    const auto* p = std::get_if<PointerEvent>(&e);
    return p && p->kind == k;
}

}  // namespace

std::span<const std::string_view> runtime_events() noexcept {
    // handler_name's events, the root's close request, and the activation handlers.
    static constexpr std::array<std::string_view, 25> events{
        "activate", "blur", "close_request", "context", "file_drop", "file_leave", "file_over", "focus", "gamepad_axis", "gamepad_connect",
        "gamepad_disconnect", "gamepad_down", "gamepad_up", "key_down", "key_up", "pointer_cancel", "pointer_down", "pointer_enter",
        "pointer_leave", "pointer_move", "pointer_up", "preedit", "press", "text_input", "wheel"};
    return events;
}

KeyTarget parse_key_target(std::string_view text) {
    KeyTarget t;
    auto open = text.find('(');
    t.name = std::string(text.substr(0, open));
    if (open == std::string_view::npos) return t;
    std::string_view args = text.substr(open + 1);
    if (auto close = args.rfind(')'); close != std::string_view::npos) args = args.substr(0, close);
    while (!args.empty()) {
        auto comma = args.find(',');
        std::string_view a = args.substr(0, comma);
        while (!a.empty() && a.front() == ' ') a.remove_prefix(1);
        while (!a.empty() && a.back() == ' ') a.remove_suffix(1);
        if (!a.empty()) t.args.emplace_back(a);
        if (comma == std::string_view::npos) break;
        args.remove_prefix(comma + 1);
    }
    return t;
}

void Runtime::Impl::input_frame(const FrameInput& input) {
    const auto previous_actor = input_actor;
    const auto previous_call = input_call;
    const auto previous_from = input_from;
    const auto previous_session = input_session;
    if (!others.empty()) expire_participants();
    const InputAttribution* active_range = nullptr;
    std::size_t next_range = 0;
    // Explicit ranges supersede the legacy whole-frame attribution. No
    // range preserves set_input_actor for low-level compatibility.
    if (!input.attribution.empty()) self.set_input_actor(std::nullopt);
    for (std::size_t index = 0; index < input.events.size(); ++index) {
        while (next_range < input.attribution.size() && input.attribution[next_range].end <= index) ++next_range;
        const auto* range = next_range < input.attribution.size() && input.attribution[next_range].begin <= index ?
            &input.attribution[next_range] : nullptr;
        if (!input.attribution.empty() && range != active_range) {
            if (range) self.set_input_actor(range->actor, range->session, range->from);
            else self.set_input_actor(std::nullopt);
            active_range = range;
        }
        Invocation given, copy;
        const Invocation& call = attributed(given, copy, "input");
        const auto& event = input.events[index];
        cause = ++causes;  // the event's chain: what it hits, misses and activates is recorded with it
        record_input(event);
        const auto* pointer = std::get_if<PointerEvent>(&event);
        const bool cancel = pointer && pointer->kind == PointerKind::cancel;
        // The person's own devices: an event no one else is named for (InputAttribution: uncovered events are theirs).
        if ((!input_actor || (input_actor->kind == "person" && input_actor->name == "user")) &&
            ((pointer && !cancel) || std::holds_alternative<WheelEvent>(event) || std::holds_alternative<KeyEvent>(event) || std::holds_alternative<TextEvent>(event) ||
             std::holds_alternative<PreeditEvent>(event)))
            person_input_at = clock.now().count();
        if (!cancel && clearance("input", Effect::reversible, false, call) == openas::Decision::refuse) {
            record(RecordLevel::errors, "refused", {}, "refused: input from this actor is above what agents may do here (the cap)");
            (void)above_cap("input event", call);
            journal_add("app", "input", call, spec::exit_code::failure);
            continue;
        }
        // Taken over (S-14), an agent's input does nothing either: a component that keeps its own state would change
        // behind the person's back. What was taken back from it still reaches it.
        if (taken_over && !cancel && !(pointer && pointer->kind == PointerKind::leave) && (call.remote || call.actor.kind == "agent")) {
            record(RecordLevel::errors, "refused", {}, "refused: the person has taken over: input waits until they hand back (S-14)");
            journal_add("app", "input", call, spec::exit_code::failure);
            continue;
        }
        // Whose it is (D-419): the system's devices', or a participant's own — which it brings with its first input.
        ParticipantInput* who = participant(input_actor ? &*input_actor : nullptr);
        if (!who) {
            // Nothing is taken back from who has nothing here.
            if (cancel || (pointer && pointer->kind == PointerKind::leave)) continue;
            who = &arrive(*input_actor, input_session);
        }
        dispatching = who;
        if (who != &system_input) who->last_input = clock.now().count();
        else {
            // Who drives the system's devices now: an agent, or the person.
            static const Actor person{"person", "user", {}};
            const Actor& driver = input_actor ? *input_actor : person;
            if (who->actor.kind != driver.kind || who->actor.name != driver.name) who->actor = driver;
        }
        // The scope includes batch's reactive flush. Restoring it per event
        // prevents a later person's event from borrowing agent authority.
        InvocationScope active(invocation_context, call);
        delivering = true;
        // The person's press on what is still drawn where it was is that element's: taken to where it is now for as long
        // as the press lasts, and delivered there; where that element is gone nothing takes it (showing.cpp). Another
        // participant reads the newest and presses on it. Any press or typing where a change is not yet shown brings
        // it: the act does not wait.
        std::optional<InputEvent> moved;
        bool gone = false;
        if (pointer && pointer->kind == PointerKind::down) {
            dispatching->shift.reset();
            if (!held_places.empty() && dispatching == &system_input && dispatching->actor.kind == "person") {
                if (const auto drawn = held_at(pointer->position); drawn && !alive(*drawn)) gone = true;
                else dispatching->shift = press_shift(pointer->position);
            }
            if (!unshown.empty()) need_at(pointer->position, Need::pressed);
        } else if (!unshown.empty() && (std::holds_alternative<KeyEvent>(event) || std::holds_alternative<TextEvent>(event)) &&
                   alive(dispatching->focus)) {
            unshown.needed(self.path(dispatching->focus), Need::pressed, clock.now().count());
        }
        if (pointer && dispatching->shift) {
            moved = event;
            Point& there = std::get<PointerEvent>(*moved).position;
            there = {there.x + dispatching->shift->x, there.y + dispatching->shift->y};
        }
        batch([&] {
            // A press or a key may open a modal overlay: whose focus it then takes.
            if (std::holds_alternative<KeyEvent>(event) || (pointer && (pointer->kind == PointerKind::down || pointer->kind == PointerKind::up))) note_opener();
            if (!gone) dispatch(moved ? *moved : event);
        });
        if (pointer && (pointer->kind == PointerKind::up || pointer->kind == PointerKind::cancel)) dispatching->shift.reset();
        delivering = false;
        dispatching = &system_input;
    }
    input_actor = previous_actor;
    input_call = previous_call;
    input_from = previous_from;
    input_session = previous_session;
    cause = 0;
    publish_presence();
}

Runtime::Impl::ParticipantInput* Runtime::Impl::participant(const Actor* actor) {
    if (!actor || input_from == InputFrom::system_devices || (actor->kind == "person" && actor->name == "user")) return &system_input;
    for (const auto& one : others)
        if (one->actor.kind == actor->kind && one->actor.name == actor->name) return one.get();
    return nullptr;
}

Runtime::Impl::ParticipantInput& Runtime::Impl::arrive(const Actor& actor, std::shared_ptr<const AgentSession> session) {
    ParticipantInput& one = *others.emplace_back(std::make_unique<ParticipantInput>());
    one.actor = actor;
    one.session = std::move(session);
    one.last_input = clock.now().count();
    watch_idle();
    return one;
}

void Runtime::Impl::watch_idle() {
    if (idle_timer || others.empty()) return;
    double due = participant_idle;
    for (const auto& one : others) due = std::min(due, one->last_input + participant_idle - clock.now().count());
    // Ambient: an idle window is drawn again to let them go; no run waits for it.
    idle_timer = self.ambient_after(seconds(std::max(0.0, due)), [this] {
        idle_timer = 0;
        expire_participants();
        watch_idle();
    });
}

void Runtime::Impl::expire_participants() {
    const double at_time = clock.now().count();
    for (std::size_t i = 0; i < others.size();) {
        ParticipantInput& one = *others[i];
        if (at_time - one.last_input < participant_idle && (!one.session || self.agent_access().effective(one.session.get()).session_valid)) {
            ++i;
            continue;
        }
        depart(one);
        if (kernel_books.presence) kernel_books.presence->leave(one.actor.text());
        others.erase(others.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

const Actor* Runtime::Impl::asker() const {
    if (delivering) return dispatching == &system_input ? nullptr : &dispatching->actor;
    const Actor* who = nullptr;
    if (const Invocation* call = invocation_context.current(); call && (call->remote || call->actor.kind == "agent")) who = &call->actor;
    else if (!call && timer_asker) who = &timer_asker->actor;
    return who && !(who->kind == "person" && who->name == "user") ? who : nullptr;
}

std::shared_ptr<const Runtime::Impl::Asker> Runtime::Impl::asked_by() const {
    const Actor* who = asker();
    if (!who) return {};
    std::shared_ptr<const AgentSession> session;
    if (delivering) session = dispatching->session;
    else if (const Invocation* call = invocation_context.current()) session = call->session;
    else if (timer_asker) session = timer_asker->session;
    return std::make_shared<const Asker>(Asker{*who, std::move(session)});
}

Runtime::Impl::ParticipantInput* Runtime::Impl::focus_owner(bool arrives) {
    if (delivering) return dispatching;
    const Actor* who = asker();
    if (!who) return &system_input;
    for (const auto& one : others)
        if (one->actor.kind == who->kind && one->actor.name == who->name) {
            if (arrives) one->last_input = clock.now().count();  // a focus moved, not one read
            return one.get();
        }
    if (!arrives) return nullptr;
    const std::shared_ptr<const Asker> asked = asked_by();
    return &arrive(asked->actor, asked->session);
}

void Runtime::Impl::as_owner(ParticipantInput& who, mlibs::memory::FunctionRef<void()> run) {
    ParticipantInput* const before = dispatching;
    dispatching = &who;
    run();
    dispatching = before;
}

void Runtime::Impl::note_opener() {
    const Actor* who = asker();
    if (!who) modal_asker.reset();
    else if (!modal_asker || modal_asker->actor.kind != who->kind || modal_asker->actor.name != who->name) modal_asker = asked_by();
}

void Runtime::Impl::as_participant(ParticipantInput& who, mlibs::memory::FunctionRef<void()> run) {
    ParticipantInput* const before = dispatching;
    const bool was_delivering = delivering;
    delivering = true;
    const auto actor = input_actor;
    const auto call = input_call;
    const auto from = input_from;
    const auto session = input_session;
    dispatching = &who;
    static const Actor person{"person", "user", {}};
    if (&who == &system_input && who.actor.kind == person.kind && who.actor.name == person.name) self.set_input_actor(std::nullopt);
    else self.set_input_actor(who.actor, who.session, &who == &system_input ? InputFrom::system_devices : InputFrom::virtual_devices);
    {
        // Its own call, not one it may be run inside (a person's event taking over an agent's gesture).
        Invocation own;
        own.actor = person;
        InvocationScope active(invocation_context, input_call ? *input_call : own);
        batch([&] { run(); });
    }
    input_actor = actor;
    input_call = call;
    input_from = from;
    input_session = session;
    dispatching = before;
    delivering = was_delivering;
}

void Runtime::Impl::depart(ParticipantInput& one) {
    as_participant(one, [&] {
        let_go();
        set_hover({});
        set_focus({}, false);
        unlock();
    });
}

void Runtime::Impl::unpress() {
    const NodeId pressed = std::exchange(dispatching->pressed, {});
    if (!alive(pressed)) return;
    at(pressed).state.pressed = std::ranges::contains(dispatching->fingers, pressed, &ParticipantInput::Finger::pressed) || (!others.empty() && others_press(pressed, *dispatching));
    touch(dirty_paint | dirty_semantics);
}

bool Runtime::Impl::others_hover(NodeId id, const ParticipantInput& but) const {
    const auto here = [&](const ParticipantInput& one) { return &one != &but && std::ranges::find(one.hover_chain, id) != one.hover_chain.end(); };
    return here(system_input) || std::ranges::any_of(others, [&](const auto& one) { return here(*one); });
}

bool Runtime::Impl::others_press(NodeId id, const ParticipantInput& but) const {
    const auto here = [&](const ParticipantInput& one) { return &one != &but && (one.pressed == id || std::ranges::contains(one.fingers, id, &ParticipantInput::Finger::pressed)); };
    return here(system_input) || std::ranges::any_of(others, [&](const auto& one) { return here(*one); });
}

bool Runtime::Impl::others_focus(NodeId id, const ParticipantInput& but) const {
    const auto here = [&](const ParticipantInput& one) { return &one != &but && one.focus == id; };
    return here(system_input) || std::ranges::any_of(others, [&](const auto& one) { return here(*one); });
}

const Runtime::Impl::ParticipantInput* Runtime::Impl::pressing(NodeId id) const {
    const auto here = [&](const ParticipantInput& one) { return one.held && alive(one.pressed) && (one.pressed == id || contains(id, one.pressed)); };
    if (here(system_input)) return &system_input;
    for (const auto& one : others)
        if (here(*one)) return one.get();
    return nullptr;
}

bool Runtime::Impl::captured(NodeId id) const {
    const auto here = [&](const ParticipantInput& one) { return alive(one.capture) && (one.capture == id || contains(id, one.capture)); };
    return here(system_input) || std::ranges::any_of(others, [&](const auto& one) { return here(*one); });
}

// The kernel's book: the pointer as the node under it and the place in that node's own box (subject `ui`), the focus,
// and whether it presses or drags; the system's devices' as the person's. Written only while it is read — another
// participant is here, or an agent's session holds the book —, so that a person alone pays nothing.
void Runtime::Impl::publish_presence() {
    meng::agent::Presence* const book = kernel_books.presence.get();
    if (!book) return;
    if (!others.empty() || kernel_books.presence.use_count() > 1) {
        publish(system_input);
        for (const auto& one : others) publish(*one);
    }
    // Who draws the marks is drawn again: for what was written here, or by a session (an agent's `point`).
    if (book->revision() == presence_drawn) return;
    presence_drawn = book->revision();
    for (const NodeId follower : presence_followers)
        if (alive(follower)) self.invalidate_paint(follower), self.invalidate_semantics(follower);
}

void Runtime::Impl::publish(ParticipantInput& in) {
    ParticipantInput::Written now_at;
    now_at.under = in.pointer_inside && !in.hover_chain.empty() && alive(in.hover_chain.front()) ? in.hover_chain.front() : NodeId{};
    if (now_at.under) now_at.place = local_point(at(now_at.under), in.pointer);
    now_at.focus = alive(in.focus) ? in.focus : NodeId{};
    if (in.held) {
        constexpr float slop = 4;  // logical pixels: further than a click's, a drag
        const float dx = in.pointer.x - in.pressed_at.x, dy = in.pointer.y - in.pressed_at.y;
        now_at.doing = dx * dx + dy * dy > slop * slop ? 2 : 1;
    }
    if (now_at.under == in.written.under && now_at.focus == in.written.focus && now_at.place == in.written.place && now_at.doing == in.written.doing) return;
    in.written = now_at;
    // The person at the window by the name the books have for them: one person, not the devices' beside them.
    const std::string who = &in != &system_input ? in.actor.text() : kernel_books.person.empty() ? std::string("person:user") : kernel_books.person;
    const double at_time = clock.now().count();
    std::optional<meng::agent::Pointed> where;
    if (now_at.under) {
        meng::agent::Pointed pointed{.target = {"ui", self.path(now_at.under)}, .place = {{now_at.place.x, now_at.place.y}, 2}, .time = {}, .doing = {}};
        if (now_at.doing) pointed.doing = now_at.doing == 2 ? "drag" : "press";
        where = std::move(pointed);
    }
    // What the application says they point at in what is worked on — a node of a drawing, under the same pointer — is
    // more than the element that shows it, and stands until the application takes it back.
    const meng::agent::Participant* const known = kernel_books.presence->of(who);
    const bool said = &in == &system_input && !kernel_books.person.empty() && known && known->pointer && known->pointer->target.subject != "ui";
    if (!said) kernel_books.presence->point(who, std::move(where), at_time);
    std::optional<meng::agent::Target> focus;
    if (now_at.focus) focus = meng::agent::Target{"ui", self.path(now_at.focus)};
    kernel_books.presence->focus(who, std::move(focus), at_time);
}

NodeId Runtime::Impl::keyed_to() const {
    NodeId target = alive(dispatching->focus) ? dispatching->focus : NodeId{};
    // A modal overlay is everyone's: another participant's keys go into it (the system's focus is moved in already).
    if (dispatching != &system_input)
        if (const NodeId modal = topmost_modal(); modal && !(alive(target) && contains(modal, target))) target = modal;
    return alive(target) ? target : root;
}

bool Runtime::Impl::same_participant(const Actor& a, const Actor& b) { return a.kind == b.kind && a.name == b.name; }

bool Runtime::Impl::takes_input(NodeId id) const {
    if (!alive(id)) return false;
    const Node& n = at(id);
    if (n.type->event || n.type->focusable || (n.focusable && *n.focusable) || n.props.contains("verb")) return true;
    if (n.type->contract && n.type->contract->action("activate")) return true;
    constexpr std::array<std::string_view, 8> input{"press", "activate", "pointer_down", "pointer_move", "pointer_up", "wheel", "key_down", "text_input"};
    return std::ranges::any_of(input, [&](std::string_view event) { return has_handler(id, event); });
}

bool Runtime::Impl::shown_whole(NodeId id) const {
    for (NodeId c = id; alive(c) && c != root; c = at(c).parent)
        if (!displayed(c)) return false;
    return alive(id);
}

NodeId Runtime::Impl::control_of(NodeId id) const {
    for (NodeId c = id; alive(c) && c != root; c = at(c).parent)
        if (takes_input(c)) return c;
    return {};
}

std::optional<Runtime::Impl::Hold> Runtime::Impl::held_against(NodeId target, const Actor& asker, bool around, std::string_view item) const {
    if (!alive(target)) return std::nullopt;
    const double at_time = clock.now().count();
    const auto meets = [&](ParticipantInput& one) -> std::optional<Hold> {
        if (same_participant(one.actor, asker)) return std::nullopt;
        const auto against = [&](NodeId node, std::string_view doing, double retry, bool wraps) -> std::optional<Hold> {
            const NodeId control = control_of(node);
            if (!control || !(control == target || contains(control, target) || (wraps && contains(target, control)))) return std::nullopt;
            // Of one item: a hold of the component's other items is not of this one.
            if (!item.empty() && control == target && doing != std::string_view("typing"))
                if (const Node& n = at(control); n.type->held_items)
                    if (const std::vector<std::string> held = n.type->held_items(n.instance); !held.empty() && !std::ranges::contains(held, item)) return std::nullopt;
            return Hold{&one, control, doing, retry};
        };
        if (one.held) {
            const NodeId node = alive(one.capture) ? one.capture : one.pressed;
            constexpr float slop = 4;  // logical pixels: further than a click's, a drag
            const float dx = one.pointer.x - one.pressed_at.x, dy = one.pointer.y - one.pressed_at.y;
            if (auto hold = against(node, dx * dx + dy * dy > slop * slop ? "dragging" : "pressing", 0.5, around)) return hold;
        }
        if (alive(one.locked))
            if (auto hold = against(one.locked, "looking around", 0.5, around)) return hold;
        // Typing holds what it was typed into for a second; what is around it only while they are still there (a
        // palette closed after Enter is nobody's).
        if (const double since = at_time - one.typed_at; alive(one.typed) && since < 1.0)
            if (auto hold = against(one.typed, "typing", 1.0 - since, around && one.focus == one.typed && shown_whole(one.typed))) return hold;
        return std::nullopt;
    };
    if (auto hold = meets(const_cast<ParticipantInput&>(system_input))) return hold;
    for (const auto& one : others)
        if (auto hold = meets(*one)) return hold;
    return std::nullopt;
}

bool Runtime::Impl::blocked(NodeId node, bool pointer) const {
    if (others.empty() || node == root) return false;
    return held_against(node, dispatching->actor, pointer).has_value();
}

bool Runtime::Impl::contest(NodeId target, bool around) {
    if (others.empty()) return true;  // the system's participant alone: nothing is another's
    const NodeId control = control_of(target);
    if (!control) return true;
    while (auto hold = held_against(control, dispatching->actor, around)) {
        if (dispatching->actor.kind == "person" && hold->by->actor.kind != "person") {
            take_over_from(*hold->by, dispatching->actor);
            continue;
        }
        const std::string where = self.path(hold->control);
        const std::string why = std::format("{} is {} '{}' now: try again in {:.1f} s (S-14)", hold->by->actor.text(), hold->doing, where, hold->retry_after);
        record(RecordLevel::errors, "refused", hold->control, why);
        if (const Invocation* call = invocation_context.current()) journal_add(where, "input", *call, spec::exit_code::failure);
        notice({.participant = dispatching->actor, .node = where, .holder = hold->by->actor.kind + ":" + hold->by->actor.name,
                .doing = std::string(hold->doing), .retry_after = hold->retry_after});
        return false;
    }
    return true;
}

void Runtime::Impl::take_over_from(ParticipantInput& holder, const Actor& person) {
    const NodeId held = alive(holder.capture) ? holder.capture : alive(holder.pressed) ? holder.pressed : holder.typed;
    const NodeId control = control_of(held);
    const std::string where = control ? self.path(control) : std::string();
    const std::string_view doing = holder.held ? "dragging" : "typing";
    // Its gesture cancelled first, as its own input would, so that what it changed is put back; then the person's goes on.
    as_participant(holder, [&] {
        if (holder.long_press) self.cancel(std::exchange(holder.long_press, 0));
        if (alive(holder.capture)) {
            PointerEvent cancelled;
            cancelled.kind = PointerKind::cancel;
            cancelled.position = holder.pointer;
            (void)deliver(holder.capture, cancelled, holder.pointer, true);
        }
        unpress();
        holder.capture = {};
        holder.held = false;
        holder.selection.dragging = false;
        unlock();
    });
    holder.typed = {};
    record(RecordLevel::interactions, "taken_over", control, std::format("{} took over what {} was {}", person.text(), holder.actor.text(), doing));
    notice({.participant = holder.actor, .node = where, .holder = person.kind + ":" + person.name, .doing = std::string(doing), .taken_over = true});
}

void Runtime::Impl::notice(InputNotice said) {
    notices.push_back(std::move(said));
    while (notices.size() > 64) notices.pop_front();
}

void Runtime::Impl::dispatch(const InputEvent& e) {
    std::visit(
        [&](const auto& x) {
            using T = std::remove_cvref_t<decltype(x)>;
            if constexpr (std::same_as<T, PointerEvent>) {
                pointer_event(x);
            } else if constexpr (std::same_as<T, WheelEvent>) wheel_event(x);
            else if constexpr (std::same_as<T, KeyEvent>) {
                if (before_anothers_dialog(e)) return;
                // At a control another holds: refused (a Tab still moves this one's focus on).
                if (x.kind == KeyKind::down && !contest(keyed_to(), false)) {
                    if (x.key == Key::tab && !x.mods.has(Modifier::ctrl) && !x.mods.has(Modifier::alt) && !x.mods.has(Modifier::meta))
                        self.focus_next(x.mods.has(Modifier::shift));
                    return;
                }
                // Typing is text going in: an editing key in a text field — not a key that activates or moves.
                if (alive(dispatching->focus)) {
                    const Role role = semantics(dispatching->focus).role;
                    if (role == Role::text_box || role == Role::search_box) dispatching->typed = dispatching->focus, dispatching->typed_at = clock.now().count();
                }
                key_event(x);
            } else if constexpr (std::same_as<T, TextEvent> || std::same_as<T, PreeditEvent> || std::same_as<T, GamepadEvent>) {
                if (before_anothers_dialog(e)) return;
                if (!contest(keyed_to(), false)) return;
                if (alive(dispatching->focus) && !std::same_as<T, GamepadEvent>) dispatching->typed = dispatching->focus, dispatching->typed_at = clock.now().count();
                deliver(keyed_to(), e, dispatching->pointer, true);  // a gamepad, as the keyboard: to the focus
            }
            else if constexpr (std::same_as<T, FocusEvent>) {
                if (!x.gained) {
                    // The window lost focus: nothing stays pressed or captured, and who held a drag is told it is over.
                    let_go();
                    unlock();
                    touch(dirty_paint);
                }
            } else if constexpr (std::same_as<T, FileDropEvent>) {
                // To what they are over, bubbling; what they left told so.
                const NodeId over = x.kind == FileDropEvent::Kind::leave ? NodeId{} : self.hit_test(x.position);
                if (alive(dispatching->file_over) && dispatching->file_over != over) {
                    FileDropEvent left = x;
                    left.kind = FileDropEvent::Kind::leave;
                    left.files.clear();
                    deliver(dispatching->file_over, left, x.position, true);
                }
                dispatching->file_over = x.kind == FileDropEvent::Kind::over ? over : NodeId{};
                if (alive(over)) deliver(over, e, x.position, true);
            } else if constexpr (std::same_as<T, ResizeEvent>) self.resize(x.size, x.scale);
            else if constexpr (std::same_as<T, CloseRequestEvent>) call_handlers(root, "close_request", {});
        },
        e);
}

bool Runtime::Impl::deliver(NodeId target, const InputEvent& e, Point window, bool bubble, NodeId* by) {
    const std::string_view name = handler_name(e);
    bool handled = false;
    // What takes a gesture back reaches its control whoever holds what around it.
    const bool cancelling = is_pointer_kind(e, PointerKind::cancel);
    const bool pointed = std::holds_alternative<PointerEvent>(e) || std::holds_alternative<WheelEvent>(e);
    for (NodeId cur = target; alive(cur);) {
        if (!cancelling && blocked(cur, pointed)) break;
        Node& n = at(cur);
        if (n.state.disabled && !is_pointer_kind(e, PointerKind::move)) {  // a disabled node swallows input
            if (is_pointer_kind(e, PointerKind::down) || std::holds_alternative<KeyEvent>(e))
                record(RecordLevel::errors, "missed", cur, "disabled: a disabled control takes no input");
            break;
        }
        EventContext ctx{self, cur, local_point(n, window)};
        ctx.actor = &dispatching->actor;
        if (n.type->event) {
            auto use = use_theme(cur);
            if (n.type->event(n.instance, ctx, e)) ctx.handled = true;
        }
        if (alive(cur) && !name.empty() && has_handler(cur, name)) {
            Value args = to_value(e);
            args.set("x", ctx.local.x).set("y", ctx.local.y);
            call_handlers(cur, name, heard(std::move(args)));
        }
        if (ctx.handled && !handled && by) *by = cur;
        handled = handled || ctx.handled;
        if (!bubble || ctx.handled || ctx.stopped || !alive(cur)) break;
        cur = at(cur).parent;
    }
    return handled;
}

// The press of the pointer an event is of taken up: another finger's, still held, is put by as it is.
void Runtime::Impl::take_up(std::uint32_t pointer) {
    ParticipantInput& in = *dispatching;
    if (in.finger == pointer) return;
    // Two fingers down are no press held for a menu.
    if (in.long_press) self.cancel(std::exchange(in.long_press, 0));
    if (in.held) in.fingers.push_back({in.finger, in.capture, in.pressed, in.press, in.pressed_at});
    in.capture = in.pressed = {};
    in.held = false;
    in.finger = pointer;
    const auto own = std::ranges::find(in.fingers, pointer, &ParticipantInput::Finger::pointer);
    if (own == in.fingers.end()) return;
    in.capture = own->capture, in.pressed = own->pressed, in.press = own->press, in.pressed_at = own->pressed_at;
    in.held = true;
    in.fingers.erase(own);
}

// Whatever it holds let go, as a gesture taken back is: each finger's node is told.
void Runtime::Impl::let_go() {
    ParticipantInput& in = *dispatching;
    const auto cancel = [&] {
        if (!in.held && !alive(in.capture) && !alive(in.pressed)) return;
        PointerEvent over;
        over.kind = PointerKind::cancel;
        over.pointer = in.finger;
        over.position = in.pointer;
        if (in.long_press) self.cancel(std::exchange(in.long_press, 0));
        if (alive(in.capture)) (void)deliver(in.capture, over, in.pointer, true);
        unpress();
        in.capture = {};
        in.held = false;
        in.selection.dragging = false;
    };
    cancel();
    while (!in.fingers.empty()) take_up(in.fingers.back().pointer), cancel();
}

void Runtime::Impl::pointer_event(const PointerEvent& e) {
    if (dispatching->locked != NodeId{}) {
        // Kept to a node: it is told how far the hand moved and what was pressed, and nothing else sees the
        // pointer — no hover, no capture, no place across the interface. A node that went lets it go.
        if (alive(dispatching->locked)) {
            deliver(dispatching->locked, e, dispatching->pointer, true);
            return;
        }
        unlock();
    }
    if (e.kind != PointerKind::enter && e.kind != PointerKind::leave) take_up(e.pointer);
    dispatching->pointer = e.position;
    dispatching->pointer_inside = e.kind != PointerKind::leave;
    dispatching->mods = e.mods;
    // Who follows the pointer is told, or drawn again (gone ones forgotten).
    if (dispatching == &system_input) {
        std::erase_if(pointer_watchers, [&](NodeId watcher) { return !alive(watcher); });
        for (std::size_t index = 0; index < pointer_watchers.size(); ++index) {
            const NodeId watcher = pointer_watchers[index];
            if (const auto moved = at(watcher).type->pointer_moved) moved(at(watcher).instance);
            else self.invalidate_paint(watcher);
        }
    }
    switch (e.kind) {
        case PointerKind::move: {
            if (dispatching->long_press && e.type == PointerType::touch) {
                const float slop = platform_conventions().touch_slop;
                const float dx = e.position.x - dispatching->pressed_at.x, dy = e.position.y - dispatching->pressed_at.y;
                if (dx * dx + dy * dy > slop * slop) self.cancel(std::exchange(dispatching->long_press, 0));  // a drag, not a press held
            }
            // A selection being dragged reaches the words under the pointer (between them, where it reached).
            if (dispatching->selection.dragging && dispatching->held)
                if (const NodeId over = self.hit_test(e.position); alive(over))
                    if (const auto offset = text_offset_at(over, e.position)) select(dispatching->selection.anchor_node, dispatching->selection.anchor, over, *offset);
            NodeId target = alive(dispatching->capture) ? dispatching->capture : self.hit_test(e.position);
            if (!alive(dispatching->capture)) set_hover(target);
            deliver(target, e, e.position, true);
            break;
        }
        case PointerKind::down: {
            // Another's control first (a hit test of its own, made only where there is another).
            if (!others.empty())
                if (const NodeId at_point = self.hit_test(e.position); !contest(at_point, true)) {
                    set_hover(at_point);
                    break;
                }
            dispatching->press = ++presses;
            dispatching->held = true;
            const PlatformConventions conventions = platform_conventions();
            // Control and a click is a right click where the platform says so (macOS): it asks, it does not press.
            const bool control_click = e.type == PointerType::mouse && e.button == MouseButton::left && conventions.control_click_context &&
                                       e.mods == Modifiers(Modifier::ctrl);
            const bool primary_press = (e.button == MouseButton::left && !control_click) || e.type != PointerType::mouse;
            NodeId target = self.hit_test(e.position);
            record(RecordLevel::interactions, "hit", target, "the press landed on it", e.position);
            // A press outside an overlay dismisses it (light dismiss), top first;
            // outside a modal one it goes no further.
            bool swallowed = false;
            for (auto it = overlays.rbegin(); it != overlays.rend(); ++it) {
                const NodeId o = *it;
                if (!alive(o) || !displayed(o) || windows_own(o)) continue;
                const Node& on = at(o);
                const Placement p = on.type->placement ? on.type->placement(on.instance) : Placement{};
                const bool outside = presentation_epoch != 0 ? !presentation_contains(on, e.position) || !Rect{0, 0, on.frame.width, on.frame.height}.contains(local_point(on, e.position)) : !on.bounds.contains(e.position);
                // A modal overlay answers hit tests on its scrim itself: outside is what counts.
                if (contains(o, target) && !(p.modal && outside)) break;
                // One another participant works in is not dismissed under it; a person takes over an agent's.
                const auto in_use = [&] {
                    if (others.empty() || !p.light_dismiss) return false;
                    while (auto hold = held_against(o, dispatching->actor, true)) {
                        if (dispatching->actor.kind == "person" && hold->by->actor.kind != "person") take_over_from(*hold->by, dispatching->actor);
                        else return true;
                    }
                    return false;
                };
                if (p.modal) {
                    if (outside && p.light_dismiss && !in_use()) {
                        Invocation call;
                        call.actor = dispatching->actor;
                        (void)self.act(o, "dismiss", call);
                    }
                    swallowed = outside;
                    if (outside)
                        record(RecordLevel::errors, "missed", o,
                               p.light_dismiss ? "pressed outside a modal overlay: the press dismissed it and went no further"
                                               : "pressed outside a modal overlay: the press goes no further while it is open");
                    break;
                }
                // A press inside what it opened from keeps it: its parent (a select's field and popup), or the
                // element before it when it is anchored there (a popover's button: the rest of the page dismisses it).
                NodeId keeps = on.parent;
                if (p.anchor == Placement::Anchor::previous && alive(on.parent))
                    for (const NodeId c : at(on.parent).children) {
                        if (c == o) break;
                        if (!at(c).type->overlay) keeps = c;
                    }
                if (p.light_dismiss && !contains(keeps, target) && !in_use()) {
                    Invocation call;
                    call.actor = dispatching->actor;
                    (void)self.act(o, "dismiss", call);
                }
            }
            if (swallowed) break;
            target = self.hit_test(e.position);
            set_hover(target);
            NodeId f = focusable_ancestor(target);
            if (f) set_focus(f, false);
            else if (alive(dispatching->focus)) set_focus({}, false);
            if (primary_press) {
                dispatching->pressed = activatable_ancestor(target);
                dispatching->pressed_at = e.position;
                if (alive(dispatching->pressed)) {
                    at(dispatching->pressed).state.pressed = true;
                    touch(dirty_paint | dirty_semantics);
                }
            }
            dispatching->capture = target;  // implicit capture: the drag stays with the node it began on
            const bool took = deliver(target, e, e.position, true);
            if (e.type == PointerType::mouse && ((e.button == MouseButton::right && !conventions.context_on_release) || control_click))
                context_event(target, e.position, "mouse");
            // A touch held still asks for the context menu (the press then activates nothing).
            if (e.type == PointerType::touch) {
                if (dispatching->long_press) self.cancel(dispatching->long_press);
                dispatching->long_press = self.after(seconds(conventions.long_press), [this, target, where = e.position, who = dispatching] {
                    who->long_press = 0;  // one that left cancelled it
                    if (!who->held || !alive(target)) return;
                    as_participant(*who, [&] {  // whose touch it was
                        unpress();
                        context_event(target, where, "touch");
                    });
                });
            }
            if (primary_press && !alive(dispatching->pressed) && !took && !(alive(target) && at(target).state.disabled))
                record(RecordLevel::interactions, "missed", target, "nothing here takes a press: no button or other control under the pointer", e.position);
            // Text a person selects, as on any page: a press on words no control
            // or handler took begins a selection (a double press a word, a triple
            // its whole text); a press elsewhere lets it go.
            if (e.type == PointerType::mouse && e.button == MouseButton::left && !took && !alive(f) && !alive(dispatching->pressed)) {
                if (const auto offset = text_offset_at(target, e.position)) {
                    const Node& n = at(target);
                    const std::string_view text = n.type->text_of ? n.type->text_of(n.instance) : std::string_view();
                    if (e.clicks >= 3) select(target, 0, target, text.size());
                    else if (e.clicks == 2) {
                        const auto [begin, end] = word_at(text, *offset);
                        select(target, begin, target, end);
                    } else select(target, *offset, target, *offset);
                    dispatching->selection.dragging = e.clicks == 1;
                } else {
                    clear_selection();
                }
            }
            break;
        }
        case PointerKind::up: {
            dispatching->selection.dragging = false;
            if (dispatching->long_press) self.cancel(std::exchange(dispatching->long_press, 0));
            NodeId target = alive(dispatching->capture) ? dispatching->capture : self.hit_test(e.position);
            NodeId by{};
            const bool handled = deliver(target, e, e.position, true, &by);
            if (e.type == PointerType::mouse && e.button == MouseButton::right && platform_conventions().context_on_release)
                context_event(target, e.position, "mouse");
            dispatching->capture = {};
            dispatching->held = false;
            NodeId p = dispatching->pressed;
            unpress();
            if (alive(p)) {
                NodeId over = self.hit_test(e.position);
                bool inside = false;
                for (NodeId c = over; alive(c); c = at(c).parent)
                    if (c == p) {
                        inside = true;
                        break;
                    }
                // A release nobody took activates what was pressed. One an
                // ancestor of it took (a canvas that captured the press for a
                // pan, then offered the release to its behaviours as a tap)
                // still does, unless the pointer travelled: then it was that
                // ancestor's drag. The pressed node's own handling (or a
                // node's inside it, or elsewhere) keeps the activation, as before.
                constexpr float slop = 4;  // logical pixels
                const float dx = e.position.x - dispatching->pressed_at.x, dy = e.position.y - dispatching->pressed_at.y;
                const bool travelled = dx * dx + dy * dy > slop * slop;  // squared: no libm, the same on every platform
                const bool ancestor_took = handled && alive(by) && by != p && contains(by, p);
                if (inside && (!handled || (ancestor_took && !travelled))) {
                    record(RecordLevel::actions, "activated", p, "the release over what was pressed activates it", e.position);
                    Invocation call;
                    call.actor = dispatching->actor;
                    call.answer = own_answer(p, "activate");
                    (void)self.act(p, "activate", call);
                } else if (!inside) {
                    record(RecordLevel::errors, "missed", p,
                           std::format("released outside it (over {}): a press activates what it began on only when released over it",
                                       alive(over) ? self.path(over) : std::string("nothing")),
                           e.position);
                } else if (ancestor_took) {
                    record(RecordLevel::interactions, "missed", p, std::format("{} took it as a drag: the pointer travelled", self.path(by)), e.position);
                } else {
                    record(RecordLevel::interactions, "handled", alive(by) ? by : p, "the release was handled by the control itself", e.position);
                }
            }
            set_hover(self.hit_test(e.position));
            if (!dispatching->fingers.empty()) take_up(dispatching->fingers.back().pointer);  // another finger holds on
            break;
        }
        case PointerKind::cancel:
            if (dispatching->long_press) self.cancel(std::exchange(dispatching->long_press, 0));
            // The node holding the drag is told, so it can put back what the drag changed (a dragged width, a
            // handle, a drawer half-pulled), before the capture goes.
            if (alive(dispatching->capture)) (void)deliver(dispatching->capture, e, e.position, true);
            unpress();
            dispatching->capture = {};
            dispatching->held = false;
            dispatching->selection.dragging = false;
            if (!dispatching->fingers.empty()) take_up(dispatching->fingers.back().pointer);
            touch(dirty_paint);
            break;
        case PointerKind::leave:
            set_hover({});
            break;
        case PointerKind::enter:
            break;
    }
}

// What a handler is told of an event beside itself: that it came from virtual devices (D-419). What follows the
// person alone — a tooltip — passes those by.
Value Runtime::Impl::heard(Value args) const {
    if (dispatching != &system_input) args.set("virtual", true);
    return args;
}

void Runtime::Impl::context_event(NodeId target, Point window, std::string_view source) {
    for (NodeId cur = target; alive(cur); cur = at(cur).parent) {
        if (at(cur).state.disabled) return;
        if (!has_handler(cur, "context")) continue;
        const Point local = local_point(at(cur), window);
        record(RecordLevel::interactions, "context", cur, std::format("asked for its context menu ({})", source), window);
        call_handlers(cur, "context", heard(Value{}.set("x", local.x).set("y", local.y).set("source", std::string(source))));
        return;
    }
}

void Runtime::Impl::wheel_event(const WheelEvent& e) {
    dispatching->pointer = e.position;
    const NodeId target = self.hit_test(e.position);
    if (!contest(target, true)) return;
    deliver(target, e, e.position, true);
}

void Runtime::Impl::key_event(const KeyEvent& e) {
    if (dispatching->locked != NodeId{} && e.key == Key::escape) {
        // The person's way out of a pointer lock: not the node's to take.
        if (e.kind == KeyKind::down) unlock();
        return;
    }
    NodeId target = keyed_to();
    if (e.kind == KeyKind::down && alive(dispatching->focus) && !dispatching->focus_visible &&
        (e.key == Key::tab || e.key == Key::up || e.key == Key::down || e.key == Key::left || e.key == Key::right)) {
        // Navigating by keyboard shows where focus is (:focus-visible).
        dispatching->focus_visible = true;
        if (dispatching == &system_input) at(dispatching->focus).state.focus_visible = true;
        touch(dirty_paint);
    }
    bool handled = false;
    // Nothing focused: the keys go to what is mounted — each view, the last
    // mounted first, its own handlers (an Esc that closes the page's menu) —
    // then to the root. A chord that nothing around the focus takes goes to the
    // other views as well, and Escape: a window's shortcuts are its own whatever its
    // bar has focused. (Any other key alone is the focus's: it may be typing.)
    std::vector<NodeId> starts;
    const bool unfocused = target == root;
    const bool chord = e.mods.has(Modifier::ctrl) || e.mods.has(Modifier::meta) || e.mods.has(Modifier::alt) || e.key == Key::escape;
    if (!unfocused) starts.push_back(target);
    if (alive(root) && (unfocused || chord))
        for (auto c = at(root).children.rbegin(); c != at(root).children.rend(); ++c)
            if (unfocused || !contains(*c, target)) starts.push_back(*c);
    if (unfocused) starts.push_back(target);
    // Escape is first for what is open over the page and holds no focus of its own (a card pointed at, a popover's): the
    // topmost goes, as a press outside it would have it; what holds the focus takes its own Escape, below.
    if (e.kind == KeyKind::down && e.key == Key::escape && e.mods == Modifiers{})
        if (const NodeId over = dismissable(); alive(over) && !contains(over, target)) {
            Invocation call;
            call.actor = dispatching->actor;
            if (self.act(over, "dismiss", call).exit_code() == spec::exit_code::success) return;
        }
    for (const NodeId start : starts) {
        for (NodeId cur = start; alive(cur) && !handled;) {
            if (blocked(cur, false)) break;
            handled = key_at(cur, e);
            if (!alive(cur) || (start != target && cur == start)) break;  // a view's own chain ends at the view
            cur = at(cur).parent;
        }
        if (handled) break;
    }
    // The menu key, or Shift+F10: the context menu of what has focus, at its lower left.
    if (!handled && e.kind == KeyKind::down && (e.key == Key::menu || (e.key == Key::f10 && e.mods == Modifiers(Modifier::shift)))) {
        const Rect at_focus = alive(dispatching->focus) ? self.bounds(dispatching->focus) : Rect{};
        context_event(target, {at_focus.x + 8, at_focus.bottom()}, "key");
        handled = true;
    }
    if (!handled && e.kind == KeyKind::down && e.key == Key::tab && !e.mods.has(Modifier::ctrl) &&
        !e.mods.has(Modifier::alt) && !e.mods.has(Modifier::meta))
        self.focus_next(e.mods.has(Modifier::shift));
    // Undo and redo of the history around the focus (S-12), when nothing
    // focused took the chord itself (a text field undoes its own typing).
    const bool command = (e.mods.has(Modifier::ctrl) || e.mods.has(Modifier::meta)) && !e.mods.has(Modifier::alt);
    // Copy: the selected text, when nothing focused took the chord (a field copies its own).
    if (!handled && e.kind == KeyKind::down && command && e.key == Key::c && !dispatching->selected.empty()) self.set_clipboard_text(self.selected_text());
    if (!handled && e.kind == KeyKind::down && command && (e.key == Key::z || e.key == Key::y)) {
        Invocation call;
        call.actor = dispatching->actor;
        const bool redo = e.key == Key::y || e.mods.has(Modifier::shift);
        // (With nothing focused, of what is mounted as any key: the last with something to take back, then the root.)
        for (const NodeId start : starts) {
            if (!alive(start) || (!unfocused && start != target)) continue;
            const NodeId scope = scope_of(start);
            const ScopeHistory* h = find_history(scope);
            if (!h || (redo ? h->redo : h->undo).empty()) continue;
            (void)self.act(scope, redo ? "redo" : "undo", call);
            break;
        }
    }
}

bool Runtime::Impl::key_at(NodeId cur, const KeyEvent& e) {
    Node& n = at(cur);
    EventContext ctx{self, cur, {}};
    ctx.actor = &dispatching->actor;
    if (!n.state.disabled && n.type->event) {
        auto use = use_theme(cur);
        if (n.type->event(n.instance, ctx, InputEvent(e))) ctx.handled = true;
    }
    if (alive(cur) && has_handler(cur, handler_name(InputEvent(e)))) call_handlers(cur, handler_name(InputEvent(e)), heard(to_value(InputEvent(e))));
    if (ctx.handled || ctx.stopped) return true;
    return e.kind == KeyKind::down && alive(cur) && key_binding(cur, e);
}

bool Runtime::Impl::key_to(NodeId from, NodeId within, const KeyEvent& e) {
    for (NodeId cur = from; alive(cur);) {
        if (blocked(cur, false)) break;
        if (key_at(cur, e)) return true;
        if (cur == within || !alive(cur)) break;
        cur = at(cur).parent;
    }
    return false;
}

NodeId Runtime::Impl::anothers_dialog() const {
    if (dispatching != &system_input) return {};
    const NodeId modal = topmost_modal();
    if (!modal) return {};
    // Who opened it: as it took their focus, or (opened just now) who did what opened it.
    const std::shared_ptr<const Asker> opener = !modal_focus.empty() && modal_focus.back().modal == modal ? modal_focus.back().whose : modal_asker;
    if (!opener || same_participant(opener->actor, dispatching->actor)) return {};
    if (alive(dispatching->focus) && contains(modal, dispatching->focus)) return {};  // they are in it
    return modal;
}

void Runtime::Impl::enter_dialog(NodeId modal) {
    if (!modal_focus.empty() && modal_focus.back().modal == modal) modal_focus.back().persons_before = dispatching->focus;
    // Its first control that does not take something back or reach outside; with none, the dialog itself.
    NodeId to = modal;
    for (const NodeId each : focus_order()) {
        const spec::SemanticNode said = semantics(each);
        const spec::ActionDesc* press = said.action("activate");
        if ((press && spec::requires_answer(press->effect)) || self.get(each, "variant").as_string() == "danger") continue;
        to = each;
        break;
    }
    set_focus(to, true);
}

bool Runtime::Impl::before_anothers_dialog(const InputEvent& e) {
    const auto* key = std::get_if<KeyEvent>(&e);
    // The rest of a press that only moved: its repeats, its release and its text are nothing's.
    if (dispatching->swallowed != Key::unknown) {
        if (key && key->key == dispatching->swallowed) {
            if (key->kind == KeyKind::up) {
                dispatching->swallowed = Key::unknown;
                return true;
            }
            if (key->repeat) return true;
            dispatching->swallowed = Key::unknown;  // a new press
        } else if (std::holds_alternative<TextEvent>(e)) {
            return true;
        }
    }
    const NodeId modal = anothers_dialog();
    if (!modal) return false;
    const NodeId focus = alive(dispatching->focus) ? dispatching->focus : NodeId{};
    bool typing = focus && dispatching->text_input_node == focus;
    if (focus && !typing) {
        const Role role = semantics(focus).role;
        typing = role == Role::text_box || role == Role::search_box;
    }
    if (std::holds_alternative<TextEvent>(e) || std::holds_alternative<PreeditEvent>(e)) return !typing;
    if (const auto* pad = std::get_if<GamepadEvent>(&e)) {
        if (pad->kind == GamepadKind::down) enter_dialog(modal);
        return true;
    }
    if (!key) return false;
    // A chord is a command of the person's, as it was; a modifier alone presses nothing.
    if (key->mods.has(Modifier::ctrl) || key->mods.has(Modifier::alt) || key->mods.has(Modifier::meta) || key->key == Key::shift || key->key == Key::control ||
        key->key == Key::alt || key->key == Key::meta || key->key == Key::caps_lock)
        return false;
    if (typing) {
        // Typing stays where it is, and nothing around it is pressed; what the editor does not use goes to the dialog.
        if (!contest(focus, false)) return true;
        if (key->kind == KeyKind::down) dispatching->typed = focus, dispatching->typed_at = clock.now().count();
        if (key_to(focus, focus, *key) || key->kind != KeyKind::down) return true;
        if (key->key == Key::escape) (void)key_to(modal, modal, *key);
        else if (key->key == Key::tab) dispatching->swallowed = key->key, enter_dialog(modal);
        return true;
    }
    if (key->kind != KeyKind::down) return true;
    // It only moves them in; the press after it acts there. Escape, being a dismissal and never consent, is given to it.
    dispatching->swallowed = key->key;
    enter_dialog(modal);
    if (key->key == Key::escape) (void)key_to(alive(dispatching->focus) ? dispatching->focus : modal, modal, *key);
    return true;
}

bool Runtime::Impl::key_binding(NodeId id, const KeyEvent& e) {
    Node& n = at(id);
    if (n.state.disabled) return false;
    const spec::ContractInfo* contract = n.type->contract;
    Invocation call;
    call.actor = dispatching->actor;
    if (contract) {
        for (const spec::KeyInfo& k : contract->keys) {
            auto chords = parse_chords(k.chord);
            if (!chords || std::ranges::none_of(*chords, [&](const Chord& c) { return c.matches(e.key, e.mods); })) continue;
            KeyTarget t = parse_key_target(k.target);
            if (n.type->takes_key && !n.type->takes_key(n.instance, t.name)) return false;
            // Positional arguments take the names the action declares; a
            // symbol (end, page, max) is the component's to interpret.
            const spec::ActionSpec* a = contract->action(t.name);
            Value args;
            for (std::size_t i = 0; i < t.args.size(); ++i) {
                std::string key = a && i < a->args.size() ? std::string(a->args[i].name) : std::format("arg{}", i);
                double num = 0;
                const std::string& s = t.args[i];
                auto r = std::from_chars(s.data(), s.data() + s.size(), num);
                if (r.ec == std::errc{} && r.ptr == s.data() + s.size()) args.set(key, num);
                else args.set(key, s);
            }
            call.args = std::move(args);
            // The person's own key is their answer to what reaches outside (a link), as their click is.
            call.answer = own_answer(id, t.name);
            if (a) (void)self.act(id, t.name, call);
            else (void)perform(id, t.name, call, true);  // a command of the component (next, submit)
            return true;
        }
        return false;
    }
    if ((e.key == Key::enter || e.key == Key::space) && e.mods.bits == 0 && activatable_ancestor(id) == id) {
        call.answer = own_answer(id, "activate");
        (void)self.act(id, "activate", call);
        return true;
    }
    return false;
}

void Runtime::Impl::set_hover(NodeId target) {
    ParticipantInput& in = *dispatching;
    in.hover_room.clear();
    for (NodeId c = target; alive(c); c = at(c).parent) in.hover_room.push_back(c);
    if (in.hover_room == in.hover_chain) return;
    const std::vector<NodeId> chain = in.hover_room;  // its own: what is told below may move the pointer or remove a node
    const std::vector<NodeId> old = std::move(in.hover_chain);
    in.hover_chain = chain;
    auto notify = [&](NodeId id, bool enter) {
        if (!alive(id)) return;
        const bool elsewhere = !others.empty() && others_hover(id, in);
        at(id).state.hovered = enter || elsewhere;
        // The system's pointer is told as it comes and goes; another's only where no one else's is (NodeState is all).
        if (&in != &system_input && elsewhere) return;
        PointerEvent pe;
        pe.kind = enter ? PointerKind::enter : PointerKind::leave;
        pe.position = in.pointer;
        deliver(id, pe, in.pointer, false);
    };
    for (NodeId id : old)
        if (std::ranges::find(chain, id) == chain.end()) notify(id, false);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it)
        if (std::ranges::find(old, *it) == old.end()) notify(*it, true);
    touch(dirty_paint);
}

void Runtime::Impl::set_focus(NodeId id, bool keyboard) {
    if (id && !alive(id)) id = {};
    ParticipantInput& in = *dispatching;
    const bool system = &in == &system_input;  // its ring alone is drawn by the controls
    if (id == in.focus) {
        if (alive(id) && keyboard != in.focus_visible) {
            in.focus_visible = keyboard;
            if (system) at(id).state.focus_visible = keyboard, touch(dirty_paint);
        }
        return;
    }
    const NodeId old = in.focus;
    in.focus = id;
    in.focus_visible = keyboard && alive(id);
    if (alive(old)) {
        const bool elsewhere = !others.empty() && others_focus(old, in);
        Node& o = at(old);
        o.state.focused = elsewhere;
        if (system) o.state.focus_visible = false;
        // Told as the system's focus goes; of another's only when the last one goes.
        if (system || !elsewhere) {
            if (o.type->event) {
                EventContext ctx{self, old, {}};
                auto use = use_theme(old);
                o.type->event(o.instance, ctx, FocusEvent{false});
            }
            call_handlers(old, "blur", heard({}));
        }
        if (in.text_input_node == old) {
            in.text_input_node = {};
            in.text_input.reset();
        }
    }
    if (alive(id)) {
        const bool elsewhere = !others.empty() && others_focus(id, in);
        Node& n = at(id);
        n.state.focused = true;
        if (system) n.state.focus_visible = keyboard;
        if (system || !elsewhere) {
            if (n.type->event) {
                EventContext ctx{self, id, {}};
                auto use = use_theme(id);
                n.type->event(n.instance, ctx, FocusEvent{true});
            }
            call_handlers(id, "focus", heard({}));
        }
        if (keyboard && alive(id) && (system || !moves_anothers(id))) (void)perform(id, "scroll_into_view", {}, true);
    }
    touch(dirty_paint | dirty_semantics);
}

// Scrolling a node into view moves what is around it: not where another participant holds something there.
bool Runtime::Impl::moves_anothers(NodeId id) const {
    if (others.empty()) return false;
    for (NodeId c = alive(id) ? at(id).parent : NodeId{}; alive(c) && c != root; c = at(c).parent)
        if (self.scroll_offset(c) && held_against(c, dispatching->actor, true)) return true;
    return false;
}

void Runtime::Impl::blur_everywhere(NodeId id) {
    if (system_input.focus == id) as_participant(system_input, [&] { set_focus({}, false); });
    for (const auto& one : others)
        if (one->focus == id) as_participant(*one, [&] { set_focus({}, false); });
}

bool Runtime::Impl::is_focusable(NodeId id) const {
    if (!alive(id)) return false;
    const Node& n = at(id);
    if (n.state.disabled || n.state.removing || !displayed(id)) return false;
    if (n.focusable) return *n.focusable;
    if (n.type->focusable) return true;
    // Whatever can be activated can be reached by keyboard.
    return !n.type->contract && (has_handler(id, "press") || has_handler(id, "activate") || n.props.contains("verb"));
}

// The topmost overlay that is open and that a press outside dismisses; none under a modal one.
NodeId Runtime::Impl::dismissable() const {
    for (const NodeId over : overlays | std::views::reverse) {
        if (!alive(over) || !displayed(over) || windows_own(over)) continue;
        const Node& node = at(over);
        const Placement placed = node.type->placement ? node.type->placement(node.instance) : Placement{};
        if (placed.modal) return {};
        if (placed.light_dismiss && !(!others.empty() && held_against(over, dispatching->actor, true))) return over;
    }
    return {};
}

std::vector<NodeId> Runtime::Impl::focus_order() const {
    std::vector<NodeId> out;
    auto walk = [&](auto& self, NodeId id) -> void {
        const Node& n = at(id);
        if (!displayed(id) || n.state.removing || n.state.disabled || windows_own(id)) return;
        // Under a picture held for a review nothing is seen, nor gone to: what is live over it alone.
        if (id != root && is_focusable(id) && !(still && still->shown && !named_in(id, still->live))) out.push_back(id);
        for (NodeId c : n.children) self(self, c);
    };
    // A modal overlay keeps Tab inside it (one under a held picture keeps nobody).
    const NodeId modal = topmost_modal();
    walk(walk, modal && !(still && still->shown && !named_in(modal, still->live)) ? modal : root);
    return out;
}

NodeId Runtime::Impl::focusable_ancestor(NodeId id) const {
    for (NodeId c = id; alive(c); c = at(c).parent)
        if (is_focusable(c)) return c;
    return {};
}

std::string Runtime::Impl::own_answer(NodeId id, std::string_view action) const {
    // An agent's input (set_input_actor) is the agent's: its click answers nothing a person must answer.
    if (!alive(id) || input_actor) return {};
    const spec::SemanticNode n = semantics(id);
    const spec::ActionDesc* a = n.action(action);
    // Only reaching outside (a link, a file): an irreversible action asks a
    // person too, and the application turns needs-answer into its confirmation.
    return a && a->effect == Effect::external ? a->answer : std::string();
}

bool Runtime::Impl::pressable(NodeId id) const {
    const Node& n = at(id);
    return (n.type->contract && n.type->contract->action("activate")) || has_handler(id, "press") || has_handler(id, "activate") || n.props.contains("verb");
}

NodeId Runtime::Impl::activatable_ancestor(NodeId id) const {
    for (NodeId c = id; alive(c); c = at(c).parent) {
        if (at(c).state.disabled) return {};
        if (pressable(c)) return c;
    }
    return {};
}

void Runtime::focus_next(bool backward) {
    Impl& d = *impl_;
    std::vector<NodeId> order = d.focus_order();
    if (order.empty()) return;
    Impl::ParticipantInput& whose = *d.focus_owner(true);
    auto it = std::ranges::find(order, whose.focus);
    std::size_t i;
    if (it == order.end()) {
        // What had it is gone (a card that closed): on from the nearest before it that is still there.
        i = backward ? order.size() - 1 : 0;
        for (const NodeId before : whose.before_focus)
            if (const auto was = std::ranges::find(order, before); was != order.end()) {
                const auto place = static_cast<std::size_t>(was - order.begin());
                i = backward ? place : (place + 1) % order.size();
                break;
            }
    } else {
        std::size_t at = static_cast<std::size_t>(it - order.begin());
        i = backward ? (at + order.size() - 1) % order.size() : (at + 1) % order.size();
    }
    constexpr std::size_t kept = 8;
    whose.before_focus.assign(std::make_reverse_iterator(order.begin() + static_cast<std::ptrdiff_t>(i)), std::make_reverse_iterator(order.begin() + static_cast<std::ptrdiff_t>(i > kept ? i - kept : 0)));
    d.as_owner(whose, [&] { d.set_focus(order[i], true); });
}

}  // namespace omui
