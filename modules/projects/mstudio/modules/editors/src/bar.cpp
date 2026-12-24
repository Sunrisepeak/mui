// mstudio.editors: the bar over the window (editors.cppm; the window's design §8, D-489) — its title bar and its state in
// one: what this is, what goes on, who is here and what they may, what is in use and how it runs, each an icon and at
// most a few words, the rest on the card it opens as it is pointed at. All of it is read from `workbench.status`, one
// reading for people and agents. This is the program's own, there with the window's first frame; the person may put a
// plugin's in its place (`contributes.bar`, a view document; the setting `window.bar`), which is given what this one
// shows. Mui at its start is the program's in both, over whatever is there; on her card is what no bar takes away.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.layout;
import mlibs.quote;
import omui.ui.base;
import omui.ui.palette;
import omui.viewdoc;
import openas;

namespace mstudio::editors {

namespace {

using omui::Element;
using omui::Value;

constexpr float       tall = 40;       // the bar, a system's title bar's height
constexpr float       beside = 26;     // the one place in its middle
constexpr float       face_side = 22;
constexpr float       box_side = 28;   // what an icon stands in, Mui too
constexpr float       mark_side = 24;  // Mui in it: she is drawn at about 20 of them, in whole pixels
constexpr float       mark_at = 8;     // from what the window's own takes at the start
constexpr std::size_t most_faces = 3;  // the rest a number: a bar is no list of people
constexpr std::size_t most_rows = 8;   // of a card
constexpr float       card_width = 294;    // with a hover card's edges its widest, 320

// ── What the status says ──

// A member of it, by its names in turn; nothing where it has none.
const Value& at(const Value& value, std::initializer_list<std::string_view> names) {
    static const Value nothing;
    const Value* found = &value;
    for (const std::string_view name : names)
        if (found = found->get(name); !found) return nothing;
    return *found;
}
std::string text_at(const Value& value, std::initializer_list<std::string_view> names) { return std::string(at(value, names).as_string()); }
std::size_t count_at(const Value& value, std::initializer_list<std::string_view> names) { return static_cast<std::size_t>(std::max<std::int64_t>(0, at(value, names).as_int())); }
std::vector<Value> list_at(const Value& value, std::initializer_list<std::string_view> names) {
    const Value::List* const items = at(value, names).list();
    return items ? std::vector<Value>(items->begin(), items->end()) : std::vector<Value>{};
}
// A part of it by itself: what reads it is told only when that part is another.
omui::Computed<Value> part(Studio& studio, std::string_view name) {
    return omui::computed([&studio, name = std::string(name)] { return at(studio.status.get(), {name}); });
}

// ── What the bar is made of ──

// It leaves where there is no room for all: of a row, the lowest first.
Element leaving(Element what, int priority) {
    what.prop("priority", omui::Source(Value(static_cast<std::int64_t>(priority))));
    return what;
}
// Words beside an icon: they leave before it, the lower `leaves` the sooner.
Element beside_icon(std::string id, omui::Prop<std::string> words, int leaves, omui::Prop<omui::Fill> color = "text_muted") {
    return leaving(omui::text({.id = std::move(id), .text = std::move(words), .style = "caption", .color = std::move(color), .wrap = false, .max_lines = 1, .selectable = false}), leaves);
}
// A number that changes where it stands: its digits all as wide as one another, in the room its longest takes from the
// start, so that nothing beside it moves.
Element number_beside(std::string id, omui::Prop<std::string> words, std::size_t digits, int leaves, omui::Prop<omui::Fill> color = "text_muted") {
    Element out = omui::text({.id = std::move(id), .text = std::move(words), .style = "figures", .color = std::move(color), .align = "end", .wrap = false, .max_lines = 1, .selectable = false});
    out.prop("min_width", omui::Source(Value(8.0 * static_cast<double>(digits))));
    out.prop("motion", omui::Source(Value(std::string("none"))));  // it changes twice a second: nothing to follow
    return leaving(std::move(out), leaves);
}
Element icon_of(std::string_view name, omui::Prop<std::string> color = "text_muted", double side = 16) {
    return omui::icon({.color = std::move(color), .name = std::string(name), .size = side});
}

// One question answered: what shows, what it is called, what a press does — opens its card, where nothing else.
struct Item {
    std::string             id;
    omui::Prop<std::string> label;
    std::function<Element()> card = {};     // none: its name as a tip
    std::function<void()>    pressed = {};  // none: a press opens the card
    omui::Prop<bool>         disabled = {};
};
Element item(Item what, std::vector<Element> shows) {
    omui::Signal<bool> open = omui::signal(false);
    // Pressed, its card is open or shut; one that opens something else puts its card away for it.
    std::function<void()> press = [open] { open.set(!open.peek()); };
    if (what.pressed) press = [open, pressed = std::move(what.pressed)] { open.set(false), pressed(); };
    std::vector<Element> out;
    Element button = omui::tool_button({.id = what.id, .disabled = std::move(what.disabled), .label = what.label, .selected = omui::Prop<bool>(omui::derive([open] { return open.get(); })), .on_activated = std::move(press)},
                                       std::move(shows));
    out.push_back(std::move(button));
    if (what.card) out.push_back(omui::hover_card({.id = what.id + ".card", .delay = 0.25, .label = what.label, .open = open}, {omui::when([open] { return open.get(); }, std::move(what.card))}));
    else out.push_back(omui::tooltip({.text = what.label}));
    return omui::row({.align = "center", .shrink = 0.0f, .overflow = "fold"}, std::move(out));
}

// ── Cards ──

Element said(std::string words, std::string_view color = "text_muted") {
    return omui::text({.text = std::move(words), .style = "caption", .color = std::string(color), .wrap = false, .max_lines = 1});
}
Element card(std::string title, std::string sum, std::vector<Element> rows, float width = card_width) {
    std::vector<Element> all;
    all.push_back(omui::row({.gap = measures::gap, .align = "center"}, {omui::text({.text = std::move(title), .style = "label", .wrap = false}), omui::spacer(), said(std::move(sum))}));
    all.push_back(omui::separator());
    std::ranges::move(rows, std::back_inserter(all));
    return omui::column({.width = width, .gap = measures::gap}, std::move(all));
}
Element fact(std::string_view name, std::string value, std::string_view color = "text") {
    return omui::row({.gap = 2 * measures::gap, .align = "center"}, {said(words(name)), omui::spacer(), said(std::move(value), color)});
}

// ── What this is ──

// Whether someone is at work here, or here at all.
bool busy_now(Studio& studio) {
    const Value now = studio.status.get();
    return !studio.alone.get() && (at(now, {"activity", "under_way"}).as_bool() || !list_at(now, {"people"}).empty());
}

// Whether what is the person's is on disk, said once it has stood a moment.
std::string saved_said(Studio& studio) {
    const std::optional<Unsaved> left = studio.unsaved.get();
    if (!left) return {};
    const Value files = Value{}.set("files", static_cast<double>(left->files));
    if (const std::size_t typed = studio.typed.get().size()) return words("window.typed", Value{}.set("count", static_cast<double>(typed)));
    if (!left->why.empty()) return words("window.unsaved_why", Value(files).set("why", left->why));
    return studio.unsaved_stands.get() ? words("window.unsaved", files) : words("window.saved");
}

// The project: its name, whether it is on disk (in words, and as a tone: nothing, `warning`, `danger`), with whom it is shared.
Value project_now(Studio& studio) {
    (void)studio.layout.get();
    const Layout& layout = studio.workbench().layout();
    const std::optional<Unsaved> left = studio.unsaved.get();
    const std::string_view tone = left && !left->why.empty() ? "danger" : !studio.typed.get().empty() || (left && studio.unsaved_stands.get()) ? "warning" : "";
    std::string title = layout.windows.empty() ? std::string() : layout.windows.front().title;
    // In a designer's interface: what it was entered at, after the project it is of.
    if (studio.in_designer.get())
        for (const Area* each : areas_of(layout))
            if (!each->of.empty()) {
                // (A file's by what it is called there; any other by the whole of its address.)
                const std::size_t in_file = each->of.rfind('#'), directory = each->of.contains(".ts") ? each->of.rfind('/') : std::string::npos;
                title += std::format(" / {}", std::string_view(each->of).substr(in_file != std::string::npos ? in_file + 1 : directory != std::string::npos ? directory + 1 : 0));
                break;
            }
    return Value{}.set("title", std::move(title)).set("kept", saved_said(studio)).set("tone", tone).set("shared", studio.followed.get());
}

// The project by its name, a dot beside it while something of it is not on disk; pressed, that is saved.
Element project_of(Studio& studio) {
    const omui::Computed<Value> project = omui::computed([&studio] { return project_now(studio); });
    const auto says = [project](std::string_view name) { return text_at(project.get(), {name}); };
    omui::Signal<bool> open = omui::signal(false);
    Element name = omui::text({.id = "workbench.title", .text = omui::derive([says] { return says("title"); }), .style = "label", .wrap = false, .max_lines = 1, .selectable = false});
    name.prop("min_width", omui::Source(Value(0.0))).prop("max_width", omui::Source(Value(180.0)));
    Element button = omui::tool_button({.id = "workbench.save",
                                        .label = omui::derive([says] { return says("kept").empty() ? says("title") : std::format("{} · {}", says("title"), says("kept")); }),
                                        .on_activated = [&studio] { (void)save(studio); }},
                                       {omui::stack({.min_width = 0, .shrink = 1.0f}, {std::move(name), omui::when([says] { return !says("tone").empty(); }, [says] {
                                                                                           // At the name's corner, in no one's way: what stands beside it stays.
                                                                                           Element dot = omui::box({.width = 6, .height = 6, .background = omui::derive([says] { return says("tone"); }), .radius = 3});
                                                                                           dot.prop("position", omui::Source(Value("absolute"))).prop("right", omui::Source(Value(-6.0))).prop("top", omui::Source(Value(-1.0)));
                                                                                           return dot;
                                                                                       })})});
    button.prop("shrink", omui::Source(Value(1.0))).prop("min_width", omui::Source(Value(0.0)));
    return omui::row({.id = "workbench.project", .min_width = 48, .align = "center", .shrink = 1.0f},
                     {std::move(button),
                      omui::hover_card({.id = "workbench.project.card", .delay = 0.25, .label = omui::derive([says] { return says("title"); }), .open = open},
                                       {omui::when([open] { return open.get(); }, [says] {
                                           std::vector<Element> rows{fact("bar.kept", says("kept"))};
                                           if (const std::string shared = says("shared"); !shared.empty()) rows.push_back(said(shared));
                                           rows.push_back(fact("bar.keys", omui::Kbd::written("Mod+S")));
                                           return card(says("title"), {}, std::move(rows));
                                       })})});
}

// An arrow: the person's own last change taken back, or what they took back done again; at rest where there is none.
Element step_of(Studio& studio, std::string_view name, std::string_view keys, std::string Studio::Steps::* what) {
    const std::string id = std::format("workbench.{}", name);
    return item({.id = id,
                 .label = omui::derive([&studio, what, name = std::string(name), keys = omui::Kbd::written(keys)] {
                     const std::string changed = studio.steps.get().*what;
                     return changed.empty() ? words(std::format("window.{}_none", name)) : words(std::format("window.{}", name), Value{}.set("what", changed).set("keys", keys));
                 }),
                 .pressed = [&studio, request = std::format(R"({{"op":"{}"}})", name)] { (void)studio.ask(request); },
                 .disabled = omui::derive([&studio, what] { return (studio.steps.get().*what).empty(); })},
                {icon_of(name, omui::Prop<std::string>(omui::derive([&studio, what] { return (studio.steps.get().*what).empty() ? std::string("text_disabled") : std::string("text_muted"); })))});
}

// ── What goes on ──

// What was done, in words, where who did it gave none: what of it changed, or what became of it.
std::string done_said(const Value& now) {
    const std::string kind = text_at(now, {"kind"}), operation = text_at(now, {"words"}), property = text_at(now, {"property"});
    if (operation == "workbench.stop") return words("bar.act_stop");
    if (operation.starts_with("workbench.")) return words("bar.act_window");
    if (operation.starts_with("ui.")) return words("bar.act_interface");
    if (kind == "undo") return words("bar.act_undo");
    const std::string whole = text_at(now, {"at"});
    const std::string at = whole.substr(whole.find_last_of("/#") + 1);  // (npos + 1: all of it)
    const Value names = Value{}.set("at", at).set("what", property);
    if (at.empty()) return operation;
    if (kind == "set" || kind == "type") return words(property.empty() ? "bar.act_changed" : "bar.act_set", names);
    if (kind == "insert" || kind == "remove" || kind == "move") return words("bar.act_" + kind, names);
    return operation;
}

// Who is at what now, and for how long (0: it is done): the one whose act it is and the words for it; nobody's, where
// nothing is news. `mine`: the person's own.
Value doing_now(Studio& studio) {
    const Value now = at(studio.status.get(), {"activity"});
    if (studio.quiet.get() || studio.alone.get() || text_at(now, {"who"}).empty()) return Value{}.set("who", "").set("name", "").set("number", std::int64_t{0}).set("words", "").set("mine", false).set("seconds", std::int64_t{0});
    const std::string kind = text_at(now, {"kind"}), said = text_at(now, {"words"});
    const std::string line = kind == "ask" ? words("bar.asks") : kind == "refuse" ? (at(now, {"own"}).as_bool() ? words("bar.refused", Value{}.set("what", said)) : words("bar.refused_one")) : at(now, {"own"}).as_bool() ? said : done_said(now);
    return Value{}.set("who", text_at(now, {"who"})).set("name", text_at(now, {"name"})).set("number", static_cast<std::int64_t>(count_at(now, {"number"}))).set("words", line)
        .set("mine", text_at(now, {"who"}) == studio.person()).set("seconds", studio.at_it_for.get());
}

// What goes on; nothing does: what the window is about, and the way to everything that can be done here (a press opens
// the palette whatever it says).
Element now_of(Studio& studio) {
    const omui::Computed<Value> doing = omui::computed([&studio] { return doing_now(studio); });
    const auto news = [doing] { return !text_at(doing.get(), {"who"}).empty(); };
    const auto others = [doing, news] { return news() && !at(doing.get(), {"mine"}).as_bool(); };
    const auto line = [doing, news, others] {
        if (!news()) return words("window.find");
        return others() ? std::format("{}: {}", text_at(doing.get(), {"name"}), text_at(doing.get(), {"words"})) : text_at(doing.get(), {"words"});
    };
    Element said = omui::text({.id = "workbench.now", .text = omui::derive(line), .style = "caption", .color = omui::derive([news] { return news() ? std::string("text") : std::string("text_muted"); }), .wrap = false, .max_lines = 1, .selectable = false});
    said.prop("min_width", omui::Source(Value(0.0))).prop("grow", omui::Source(Value(1.0)));  // what it says is cut, the field stays as wide
    return omui::row(
        {.id = "workbench.find", .height = beside, .min_width = 0, .padding = omui::Edges(0, 10), .gap = 8, .align = "center", .grow = 1, .shrink = 1.0f, .background = "surface", .border_color = "border", .border_width = 1, .radius = 8, .clip = true,
         .label = words("window.find"), .on = {{"press", [&studio](const Value&) { studio.finding.set(true); }}}},
        {omui::when(others,
                    [doing] { return omui::avatar({.name = omui::derive([doing] { return text_at(doing.get(), {"name"}); }), .participant = omui::derive([doing] { return at(doing.get(), {"number"}).as_int(); }), .size = 16.0}); },
                    [] { return icon_of("search", "text_muted", 14); }),
         std::move(said),
         omui::when([doing] { return at(doing.get(), {"seconds"}).as_int() > 0; },
                    [doing] { return quiet_text("workbench.now.for", omui::derive([doing] { return words("bar.seconds", Value{}.set("seconds", at(doing.get(), {"seconds"}).as_double())); })); },
                    [] { return quiet_text("workbench.find.keys", omui::Kbd::written("Mod+K")); })});
}

// ── Who is here, and what they may ──

std::string name_in(std::string_view participant) { return std::string(participant.substr(participant.find(':') + 1)); }

// Those who wait for the person first, then in the order they came: nobody's place moves as another works.
std::vector<Value> in_order(std::vector<Value> people) {
    std::ranges::stable_sort(people, {}, [](const Value& one) { return std::pair{count_at(one, {"waiting"}) == 0, count_at(one, {"number"})}; });
    return people;
}

// One's face: their colour and initials; a dot in the corner where they wait for the person, a smaller one where they
// said what the person has not read.
Element face_of(const Value& one, float side) {
    std::vector<Element> shows{omui::avatar({.name = text_at(one, {"name"}), .participant = static_cast<std::int64_t>(count_at(one, {"number"})), .size = static_cast<double>(side)})};
    const bool waits = count_at(one, {"waiting"}) > 0;
    if (waits || count_at(one, {"unread"}) > 0) {
        const float wide = waits ? 9 : 7;
        Element dot = omui::box({.width = wide, .height = wide, .background = waits ? "warning" : "accent", .border_color = "surface_variant", .border_width = 1.5f, .radius = wide / 2});
        dot.prop("position", omui::Source(Value("absolute"))).prop("left", omui::Source(Value(-2.0))).prop("top", omui::Source(Value(-2.0)));  // (the next face covers the other corner)
        shows.push_back(std::move(dot));
    }
    return omui::stack({.width = side, .height = side, .shrink = 0.0f}, std::move(shows));
}

std::string ago(double at, double now) {
    const auto minutes = static_cast<std::int64_t>(std::max(0.0, now - at) / 60);
    return minutes == 0 ? words("people.now") : minutes < 60 ? words("people.minutes", Value{}.set("count", minutes)) : words("people.hours", Value{}.set("count", minutes / 60));
}

// Where each is and what they are at; a press follows them.
std::vector<Element> where_all_are(Studio& studio) {
    std::vector<Element> rows;
    const Value now = studio.status.get();
    const std::string followed = studio.following.get();
    for (const Value& one : in_order(list_at(now, {"people"}))) {
        const std::string who = text_at(one, {"participant"}), place = text_at(one, {"at"});
        const bool theirs = text_at(now, {"activity", "who"}) == who && !studio.quiet.get();
        const std::string doing = theirs ? text_at(now, {"activity", "words"}) : place.empty() ? words("bar.at_rest") : words("bar.at", Value{}.set("at", place));
        const bool led = followed == who;
        const std::string level = text_at(one, {"level"});
        rows.push_back(omui::row({.id = "people." + id_of(who), .height = 36, .padding = omui::Edges(0, measures::gap), .gap = 10, .align = "center", .background = led ? "accent_subtle" : "#00000000", .radius = 6,
                                  .label = std::format("{} · {}", text_at(one, {"name"}), words(led ? "people.leave" : "people.follow")),
                                  .on = {{"press", [&studio, who, led](const Value&) { studio.follow(led ? std::string_view() : std::string_view(who)); }}}},
                                 {face_of(one, 20), omui::column({.min_width = 0, .grow = 1, .shrink = 1.0f}, {said(text_at(one, {"name"}), "text"), said(doing)}),
                                  said(level.empty() ? std::string() : words("level." + level), "text_disabled")}));
    }
    return rows;
}

// What was said, or done, last, the newest first; a press goes to where it was. Read here, it is read: who said it
// finds out by their own status and need not say it again.
std::vector<Element> what_was(Studio& studio, bool in_words) {
    std::vector<Element> rows;
    (void)studio.status.get();
    (void)studio.minute.get();
    const Governance& rule = studio.workbench().governance();
    if (!rule.acts) return rows;
    using enum meng::agent::ActKind;
    const double now = rule.clock ? rule.clock() : 0;
    const std::string self = meng::agent::participant_of(studio.person());
    const std::vector<meng::agent::Act> all = rule.acts->read(0);
    for (const meng::agent::Act& act : all | std::views::reverse) {
        if (rows.size() == most_rows) break;
        const bool looked = act.kind == look || act.kind == point || act.kind == select || act.kind == hold;
        if (act.actor == self || looked || (act.kind == say) != in_words) continue;
        const meng::agent::Target where = act.targets.empty() ? meng::agent::Target{} : act.targets.front();
        const std::string what = !act.text.empty() ? act.text : !act.intent.empty() ? act.intent : act.operation;
        rows.push_back(omui::row({.id = std::format("workbench.people.act.{}", act.number), .padding = omui::Edges(4, measures::gap), .gap = 10, .align = "center", .radius = 6,
                                  .label = std::format("{}: {}", name_in(act.actor), what), .on = {{"press", [&studio, where](const Value&) { if (!where.at.empty()) (void)studio.show(where.subject, where.at); }}}},
                                 {omui::avatar({.name = name_in(act.actor), .participant = static_cast<std::int64_t>(rule.presence ? rule.presence->number(act.actor) : 0), .size = 18.0}),
                                  omui::column({.min_width = 0, .grow = 1, .shrink = 1.0f},
                                               {omui::text({.text = what, .style = "caption", .color = "text", .max_lines = 2}), said(where.at.empty() ? ago(act.at, now) : std::format("{} · {}", where.at, ago(act.at, now)))})}));
    }
    if (in_words) rule.acts->read_to(rule.acts->last());
    if (rows.empty()) rows.push_back(said(words(in_words ? "bar.nothing_said" : "bar.nothing_done")));
    return rows;
}

Element people_card(Studio& studio) {
    omui::Signal<std::string> shows = omui::signal("now");
    return omui::column({.id = "workbench.people.here", .width = card_width, .gap = measures::gap},
                        {omui::segmented({.id = "workbench.people.shows", .label = words("participants.label"), .labels = std::vector<std::string>{words("bar.now"), words("bar.said"), words("bar.done")},
                                          .options = std::vector<std::string>{"now", "said", "done"}, .value = shows}),
                         omui::dynamic([&studio, shows] {
                             omui::languages().track();
                             return shows.get() == "now" ? where_all_are(studio) : what_was(studio, shows.get() == "said");
                         })});
}

Element people_item(Studio& studio) {
    const auto people = part(studio, "people");
    const auto count = [&studio, people] { return studio.alone.get() ? std::size_t{0} : list_at(people.get(), {}).size(); };
    Element here = omui::when([count] { return count() > 0; }, [&studio, people, count] {
        return item({.id = "workbench.people", .label = omui::derive([count] { return words("bar.here", Value{}.set("count", static_cast<double>(count()))); }), .card = [&studio] { return people_card(studio); }},
                    {omui::row({.gap = -5, .align = "center", .shrink = 0.0f}, {omui::dynamic([people] {
                         std::vector<Element> out;
                         const std::vector<Value> all = in_order(list_at(people.get(), {}));
                         for (const Value& one : all | std::views::take(most_faces)) {
                             Element face = face_of(one, face_side);
                             face.key = text_at(one, {"participant"});
                             out.push_back(std::move(face));
                         }
                         if (all.size() > most_faces) out.push_back(omui::row({.padding = omui::Edges(omui::Insets{0, 0, 0, 9})}, {quiet_text("workbench.people.more", std::format("+{}", all.size() - most_faces))}));
                         return out;
                     })})});
    });
    // In a place of its own, there whether anyone is or not: the addresses of what follows do not move as people come.
    return leaving(omui::row({.align = "center", .shrink = 0.0f, .overflow = "fold"}, {std::move(here)}), 40);
}

// What waits for the person's answer, answered where it is told: there only while something waits.
Element waiting_item(Studio& studio) {
    const omui::Computed<std::size_t> count = omui::computed([&studio] { return count_at(studio.status.get(), {"waiting"}); });
    omui::Signal<bool> open = omui::signal(false);
    return omui::when([count] { return count.get() > 0; }, [&studio, count, open] {
        const omui::Source label = omui::derive([count] { return words("window.waiting", Value{}.set("count", static_cast<double>(count.get()))); });
        return omui::row({.align = "center", .shrink = 0.0f},
                         {omui::tool_button({.id = "workbench.waiting", .label = label, .selected = omui::Prop<bool>(omui::derive([open] { return open.get(); })), .on_activated = [open] { open.set(!open.peek()); }},
                                            {icon_of("chat", "warning"), beside_icon("workbench.waiting.count", omui::derive([count] { return std::format("{}", count.get()); }), 0, "warning")}),
                          omui::popover({.id = "workbench.waiting.asked", .arrow = false, .label = label, .open = open},
                                        {omui::column({.max_width = 420, .gap = measures::gap}, {omui::dynamic([&studio] {
                                             (void)studio.governed.get();
                                             return waiting_rows(studio, "workbench.waiting");
                                         })})})});
    });
}

// How far agents may go here: a shield by the level, and on its card the four, a press each.
constexpr std::array<std::pair<std::string_view, std::string_view>, 4> levels{{{"observe", "shield_eye"}, {"propose", "shield_ask"}, {"edit", "shield_pen"}, {"open", "shield_check"}}};

Element level_card(Studio& studio) {
    std::vector<Element> rows;
    for (const auto& [level, icon] : levels) {
        const auto chosen = [&studio, level] { return at(studio.status.get(), {"level"}).as_string() == level; };
        rows.push_back(omui::row({.id = std::format("workbench.level.{}", level), .padding = omui::Edges(6, measures::gap), .gap = 10, .align = "center",
                                  .background = omui::derive([chosen] { return chosen() ? std::string("accent_subtle") : std::string("#00000000"); }), .radius = 6, .label = words(std::format("level.{}", level)),
                                  .on = {{"press", [&studio, level](const Value&) { (void)studio.ask(std::format(R"({{"op":"workbench.policy.set","level":"{}"}})", level)); }}}},
                                 {icon_of(icon, omui::Prop<std::string>(omui::derive([chosen] { return chosen() ? std::string("accent") : std::string("text_muted"); }))),
                                  omui::column({.min_width = 0, .grow = 1, .shrink = 1.0f}, {said(words(std::format("level.{}", level)), "text"), omui::text({.text = words(std::format("bar.may_{}", level)), .style = "caption", .color = "text_muted"})})}));
    }
    return card(words("bar.may"), {}, std::move(rows));
}

Element level_item(Studio& studio) {
    const omui::Computed<std::string> level = omui::computed([&studio] { return text_at(studio.status.get(), {"level"}); });
    return omui::when([level] { return !level.get().empty(); }, [&studio, level] {
        return leaving(item({.id = "workbench.level", .label = omui::derive([level] { return words("window.agents", Value{}.set("level", words("level." + level.get()))); }), .card = [&studio] { return level_card(studio); }},
                            {omui::dynamic([level] {
                                const auto found = std::ranges::find(levels, level.get(), &std::pair<std::string_view, std::string_view>::first);
                                // Agents that may only look are said to: after a stop it is what the person wants to see.
                                const bool looks = level.get() == "observe";
                                std::vector<Element> out{icon_of(found == levels.end() ? std::string_view("shield_eye") : found->second, looks ? "warning" : "text_muted", 17)};
                                if (looks) out.push_back(beside_icon("workbench.level.said", words("bar.agents_look"), 4, "warning"));
                                return out;
                            })}),
                       21);
    });
}

Element stop_item(Studio& studio) {
    return item({.id = "workbench.stop", .label = spoken("window.stop"), .pressed = [&studio] { (void)studio.ask(R"({"op":"workbench.stop"})"); }}, {icon_of("stop")});
}

// A design looked at as it stands, marked and handed over at once: pressed, the layer is over the window; what was
// handed over shows how far it is, and where someone asks back.
Element review_item(Studio& studio) {
    const auto review = part(studio, "review");
    const auto said = [&studio, review] {
        const Value now = review.get();
        if (studio.reviewing.get()) return words("bar.review_making");
        if (at(now, {"left"}).as_bool()) return words("bar.review_left", Value{}.set("marks", static_cast<double>(count_at(now, {"marks"}))));
        if (count_at(now, {"asked"})) return words("bar.review_asked", Value{}.set("count", static_cast<double>(count_at(now, {"asked"}))));
        if (count_at(now, {"marks"})) return words("bar.review_done", Value{}.set("done", static_cast<double>(count_at(now, {"done"}))).set("marks", static_cast<double>(count_at(now, {"marks"}))));
        return words("bar.review");
    };
    Element icon = icon_of("review", omui::Prop<std::string>(omui::derive([&studio, review] {
        return studio.reviewing.get() ? std::string("accent") : count_at(review.get(), {"asked"}) ? std::string("warning") : std::string("text_muted");
    })), 17);
    return omui::row({.align = "center", .shrink = 0.0f, .overflow = "fold"},
                     {omui::tool_button({.id = "workbench.review.open", .label = omui::derive(said), .selected = studio.reviewing, .on_activated = [&studio] { studio.reviewing.set(!studio.reviewing.peek()); }},
                                        {std::move(icon), omui::when([review] { return count_at(review.get(), {"marks"}) > 0; }, [review] {
                                             return beside_icon("workbench.review.count", omui::derive([review] {
                                                                    const Value now = review.get();
                                                                    return at(now, {"making"}).as_bool() || at(now, {"left"}).as_bool() ? std::format("{}", count_at(now, {"marks"})) : std::format("{}/{}", count_at(now, {"done"}), count_at(now, {"marks"}));
                                                                }), 4);
                                         })}),
                      omui::tooltip({.text = omui::derive(said)})});
}

// ── What is in use, and how it runs ──

Element plugins_card(Studio& studio) {
    std::vector<Element> rows;
    for (const Value& one : list_at(studio.status.get(), {"plugins", "all"})) {
        const std::string state = text_at(one, {"state"}), why = text_at(one, {"why"});
        const bool failed = state == "failed";
        std::vector<Element> lines{omui::row({.gap = 8, .align = "center"},
                                             {omui::box({.width = 6, .height = 6, .shrink = 0.0f, .background = failed ? "danger" : state == "active" ? "success" : "text_disabled", .radius = 3}), said(text_at(one, {"name"}), "text"), omui::spacer(),
                                              said(state == "active" && at(one, {"longest_ms"}).is_number() ? words("bar.ms", Value{}.set("ms", at(one, {"longest_ms"}).as_double())) : words("plugins." + state), failed ? "danger" : "text_muted")})};
        if (failed && !why.empty()) lines.push_back(omui::text({.text = why, .style = "caption", .color = "danger", .max_lines = 3}));
        rows.push_back(omui::column({.gap = 2}, std::move(lines)));
    }
    return card(words("editor.plugins"), words("bar.active", Value{}.set("count", static_cast<double>(count_at(studio.status.get(), {"plugins", "active"})))), std::move(rows));
}

Element plugins_item(Studio& studio) {
    const auto plugins = part(studio, "plugins");
    const auto failed = [plugins] { return count_at(plugins.get(), {"failed"}); };
    return item({.id = "workbench.plugins",
                        .label = omui::derive([plugins, failed] {
                            return failed() ? words("bar.plugins_failed", Value{}.set("count", static_cast<double>(failed()))) : words("bar.plugins", Value{}.set("count", static_cast<double>(count_at(plugins.get(), {"active"}))));
                        }),
                        .card = [&studio] { return plugins_card(studio); },
                        .pressed = [&studio] { (void)studio.open_editor("plugins"); }},
                       {icon_of("plug", omui::Prop<std::string>(omui::derive([failed] { return failed() ? std::string("danger") : std::string("text_muted"); }))),
                        number_beside("workbench.plugins.count", omui::derive([plugins] { return std::format("{}", count_at(plugins.get(), {"active"})); }), 2, 2)});
}

// The branch the project's history is on; a press opens its commits. None: the program that opened it tells of none.
Element branch_item(Studio& studio) {
    const omui::Computed<std::string> branch = omui::computed([&studio] { return text_at(studio.status.get(), {"branch"}); });
    return omui::when([branch] { return !branch.get().empty(); }, [&studio, branch] {
        return leaving(item({.id = "workbench.branch", .label = omui::derive([branch] { return words("bar.branch", Value{}.set("name", branch.get())); }),
                             .pressed = [&studio] { (void)studio.open_editor("commits"); }},
                            {icon_of("branch", "text_muted", 15), beside_icon("workbench.branch.name", omui::derive([branch] { return branch.get(); }), 1)}),
                       3);
    });
}

// What is under way in other processes: there while something is, how many, and on its card each with how long it has run.
Element jobs_item(Studio& studio) {
    const auto jobs = part(studio, "jobs");
    const auto running = [jobs] { return static_cast<std::size_t>(std::ranges::count_if(list_at(jobs.get(), {}), [](const Value& one) { return text_at(one, {"state"}) == "running"; })); };
    return omui::when([running] { return running() > 0; }, [jobs, running] {
        return leaving(item({.id = "workbench.jobs", .label = omui::derive([running] { return words("bar.jobs", Value{}.set("count", static_cast<double>(running()))); }),
                             .card = [jobs] {
                                 return omui::column({}, {omui::dynamic([jobs] {
                                     std::vector<Element> rows;
                                     for (const Value& one : list_at(jobs.get(), {}) | std::views::reverse | std::views::take(most_rows)) {
                                         const std::string state = text_at(one, {"state"});
                                         rows.push_back(omui::row({.gap = 2 * measures::gap, .align = "center"},
                                                                  {said(text_at(one, {"name"}), "text"), omui::spacer(),
                                                                   said(state == "running" ? words("bar.seconds", Value{}.set("seconds", at(one, {"seconds"}).as_double())) : words("bar.job_" + state), state == "failed" ? "danger" : "text_muted")}));
                                     }
                                     return std::vector<Element>{card(words("bar.jobs_title"), {}, std::move(rows))};
                                 })});
                             }},
                            {icon_of("clock", "accent"), beside_icon("workbench.jobs.count", omui::derive([running] { return std::format("{}", running()); }), 3, "text")}),
                       7);
    });
}

// The last frames as a line, the display's own interval at its middle.
Element line_of(const std::function<std::string()>& points, float width, float height, omui::Prop<std::string> color = "accent") {
    return omui::path({.d = omui::derive(points), .stroke = std::move(color), .stroke_width = 4.0, .view_box = "0 0 100 40", .width = width, .height = height});
}

// How many frames are asked for, and what for: a sign that breathes takes sixty a second where the display gives twice
// that, and none is slow for it.
std::string asked_for(double rate, std::string_view why) {
    if (rate <= 0) return words("bar.still");
    constexpr std::array<std::string_view, 4> known{"animation", "input", "showing", "timer"};
    const bool named = std::ranges::contains(known, why);
    return std::format("{} · {}", words("bar.rate", Value{}.set("rate", rate)), words(std::format("bar.for_{}", named ? why : std::string_view("other"))));
}

Element frames_card(Studio& studio) {
    const Value window = studio.status.get().get("window") ? *studio.status.get().get("window") : Value{};
    const auto number = [&](std::initializer_list<std::string_view> names) { return at(window, names).as_double(); };
    const bool moving = at(window, {"frames", "moving"}).as_bool();
    std::vector<Element> rows;
    if (moving) {
        rows.push_back(line_of([line = text_at(window, {"frames", "line"})] { return line; }, card_width, 48));
        rows.push_back(fact("bar.asked", asked_for(number({"frames", "asked"}), text_at(window, {"frames", "why"}))));
        rows.push_back(fact("bar.slowest", words("bar.rate", Value{}.set("rate", number({"frames", "low"})))));
        rows.push_back(fact("bar.work", words("bar.ms", Value{}.set("ms", number({"frames", "work_ms"})))));
        rows.push_back(fact("bar.missed", std::format("{}", count_at(window, {"frames", "missed"})), count_at(window, {"frames", "missed"}) ? "warning" : "text"));
    }
    rows.push_back(fact("bar.nodes", words("bar.nodes_drawn", Value{}.set("all", number({"nodes", "all"})).set("drawn", number({"nodes", "painted"})))));
    rows.push_back(fact("bar.picture", words(at(window, {"picture", "whole"}).as_bool() ? "bar.whole" : "bar.on_its_way", Value{}.set("ms", number({"picture", "ms"})))));
    rows.push_back(fact("bar.drawn_by", text_at(window, {"drawn_by"})));
    if (studio.on_cpu.get()) rows.push_back(omui::text({.id = "workbench.on_cpu", .text = words("window.on_cpu_why"), .style = "caption", .color = "text_muted"}));
    return card(words("bar.runs"), moving ? words("bar.rate", Value{}.set("rate", number({"frames", "rate"}))) : words("bar.still"), std::move(rows));
}

Element frames_item(Studio& studio) {
    const omui::Computed<Value> frames = omui::computed([&studio] { return at(studio.status.get(), {"window", "frames"}); });
    const auto moving = [frames] { return at(frames.get(), {"moving"}).as_bool(); };
    return item({.id = "workbench.frames",
                        .label = omui::derive([frames, moving] { return moving() ? words("bar.rate", Value{}.set("rate", at(frames.get(), {"rate"}).as_double())) : words("bar.still"); }),
                        .card = [&studio] { return omui::column({}, {omui::dynamic([&studio] { return std::vector<Element>{frames_card(studio)}; })}); }},
                       // As wide at rest as while something moves: a level line, and none drawn.
                       {line_of([frames, moving] { return moving() ? text_at(frames.get(), {"line"}) : std::string("M0 20L100 20"); }, 34, 14,
                                omui::derive([&studio, moving] { return moving() ? std::string("accent") : studio.on_cpu.get() ? std::string("warning") : std::string("text_disabled"); })),
                        number_beside("workbench.frames.rate", omui::derive([frames, moving] { return moving() ? std::format("{}", at(frames.get(), {"rate"}).as_int()) : std::string("–"); }), 3, 1,
                                      omui::derive([moving] { return moving() ? std::string("text_muted") : std::string("text_disabled"); }))});
}

// ── Mui, and what is on her card ──

// A line of the card that does something.
Element does(std::string id, std::string_view icon, std::string label, std::string beside_it, std::function<void()> run, std::string_view color = "text") {
    return omui::row({.id = std::move(id), .height = 30, .padding = omui::Edges(0, measures::gap), .gap = 10, .align = "center", .radius = 6, .label = label,
                      .on = {{"press", [run = std::move(run)](const Value&) { run(); }}}},
                     {icon_of(icon, std::string(color == "text" ? "text_muted" : color)), said(std::move(label), color), omui::spacer(), said(std::move(beside_it), "text_disabled")});
}

// The bars there are: the program's own, then each plugin's.
std::vector<std::string> bars_of(Studio& studio) {
    std::vector<std::string> out{""};
    for (const PluginEntry* each : studio.workbench().plugins().plugins())
        if (!each->manifest.bar.empty() && (each->state == PluginState::enabled || each->state == PluginState::active)) out.push_back(each->manifest.name);
    return out;
}

// What no bar takes away: the way to everything that can be done here, what waits for the person, how far agents may go
// and how they are stopped, and which bar is there.
Element studio_card(Studio& studio, omui::Signal<bool> open) {
    const Value now = studio.status.get();
    const auto heading = [](std::string text) { return omui::row({.padding = omui::Edges(omui::Insets{4, measures::gap, 0, measures::gap})}, {said(std::move(text))}); };
    const auto put = [&studio](std::string_view name, std::string value) {
        (void)studio.ask(std::format(R"({{"op":"workbench.settings.set","name":{},"value":{}}})", mlibs::quote::json(name), mlibs::quote::json(value)));
    };
    std::vector<Element> rows;
    rows.push_back(does("workbench.studio.find", "search", words("window.find"), omui::Kbd::written("Mod+K"), [&studio, open] { open.set(false), studio.finding.set(true); }));
    if (count_at(now, {"waiting"}) > 0) {
        rows.push_back(heading(words("window.waiting", Value{}.set("count", static_cast<double>(count_at(now, {"waiting"}))))));
        std::ranges::move(waiting_rows(studio, "workbench.studio.waiting"), std::back_inserter(rows));
    }
    if (const std::string level = text_at(now, {"level"}); !level.empty()) {
        std::vector<std::string> names, labels;
        for (const auto& [each, icon] : levels) names.emplace_back(each), labels.push_back(words(std::format("level.{}", each)));
        rows.push_back(heading(words("bar.may")));
        rows.push_back(omui::segmented({.id = "workbench.studio.level", .label = words("bar.may"), .labels = std::move(labels), .options = std::move(names), .value = level,
                                        .on_changed = [&studio](std::string to) { (void)studio.ask(std::format(R"({{"op":"workbench.policy.set","level":{}}})", mlibs::quote::json(to))); }}));
        rows.push_back(does("workbench.studio.stop", "stop", words("window.stop"), {}, [&studio] { (void)studio.ask(R"({"op":"workbench.stop"})"); }, "danger"));
    }
    if (const std::vector<std::string> bars = bars_of(studio); bars.size() > 1) {
        rows.push_back(heading(words("bar.which")));
        for (const std::string& name : bars) {
            const bool there = studio.bar_from.get().plugin == name;
            rows.push_back(does(std::format("workbench.studio.bar.{}", name.empty() ? std::string("own") : id_of(name)), there ? "check" : "dot", name.empty() ? words("bar.usual") : name, {}, [put, name] { put("window.bar", name); }));
        }
    }
    {
        const auto kept = omui::parse_json(studio.workbench().setting("window.appearance"));
        const std::vector<std::string> looks{"system", "light", "dark"};
        rows.push_back(heading(words("bar.look")));
        rows.push_back(omui::segmented({.id = "workbench.studio.look", .label = words("bar.look"), .labels = std::vector<std::string>{words("bar.look_system"), words("bar.look_light"), words("bar.look_dark")}, .options = looks,
                                        .value = std::string(kept ? kept->as_string("system") : "system"), .on_changed = [put](std::string to) { put("window.appearance", std::move(to)); }}));
    }
    return card("Meng Studio", {}, std::move(rows), 280);
}

// She stands where the window's own buttons end, over the bar and every bar; a dot at her where something waits for the
// person and the bar that is there may not say so.
Element mark_of(Studio& studio) {
    const omui::Computed<bool> busy = omui::computed([&studio] { return busy_now(studio); });
    const omui::Computed<bool> tells = omui::computed([&studio] { return !studio.bar_from.get().plugin.empty() && count_at(studio.status.get(), {"waiting"}) > 0; });
    omui::Signal<bool> open = omui::signal(false);
    Element button = omui::tool_button({.id = "workbench.studio", .label = omui::derive([&studio, tells] {
                                            return tells.get() ? std::format("Meng Studio · {}", words("window.waiting", Value{}.set("count", static_cast<double>(count_at(studio.status.get(), {"waiting"}))))) : std::string("Meng Studio");
                                        }),
                                        .on_activated = [open] { open.set(!open.peek()); }},
                                       {omui::stack({.width = mark_side, .height = mark_side, .shrink = 0.0f},
                                                    {mui("workbench.mui", omui::Prop<bool>(omui::derive([busy] { return busy.get(); })), mark_side), omui::when([tells] { return tells.get(); }, [] {
                                                         Element dot = omui::box({.width = 9, .height = 9, .background = "warning", .border_color = "surface_variant", .border_width = 1.5f, .radius = 4.5f});
                                                         dot.prop("position", omui::Source(Value("absolute"))).prop("right", omui::Source(Value(-3.0))).prop("bottom", omui::Source(Value(-2.0)));
                                                         return dot;
                                                     })})});
    button.prop("padding", omui::Prop<omui::Edges>(omui::Edges(0, (box_side - mark_side) / 2)).source());
    Element out = omui::row({.height = tall, .align = "center"}, {std::move(button), omui::popover({.id = "workbench.studio.card", .arrow = false, .label = "Meng Studio", .open = open},
                                                                                                     {omui::when([open] { return open.get(); }, [&studio, open] {
                                                                                                         return omui::column({}, {omui::dynamic([&studio, open] {
                                                                                                             omui::languages().track();
                                                                                                             (void)studio.governed.get();
                                                                                                             (void)studio.plugins.get();
                                                                                                             return std::vector<Element>{studio_card(studio, open)};
                                                                                                         })});
                                                                                                     })})});
    out.prop("position", omui::Source(Value("absolute"))).prop("top", omui::Source(Value(0.0)));
    out.prop("left", omui::derive([] { return at(omui::window().bar_room.get(), {"start"}).as_double() + mark_at; }));
    return out;
}

// ── Where each stands ──

// One side: half of what the middle leaves, so that the middle stands still whoever comes and goes. What it has room for
// it shows whole: words leave before icons (`beside_icon`), and `more` lists what left.
Element side(std::string_view at, std::string justify, std::vector<Element> holds) {
    Element out = omui::row({.id = std::format("workbench.bar.{}", at), .height = tall, .min_width = 0, .gap = 2, .justify = std::move(justify), .align = "center", .grow = 1, .overflow = "fold"}, std::move(holds));
    out.prop("basis", omui::Source(Value(0.0)));
    return out;
}
// What is taken at an end: the window's own buttons and corners, and at its start Mui.
double taken(std::string_view at_end) {
    return at(omui::window().bar_room.get(), {at_end}).as_double() + (at_end == "start" ? mark_at + box_side + 2 : 6);
}
Element room(std::string_view at_end) {
    Element out = omui::box({.shrink = 0.0f});
    out.prop("width", omui::derive([at_end] { return taken(at_end); }));
    return out;
}

// In a designer's interface: the way back to the canvas (Escape).
Element back_of(Studio& studio) {
    return omui::when([&studio] { return studio.in_designer.get(); }, [&studio] {
        return omui::tool_button({.id = "workbench.to_canvas", .label = spoken("bar.to_canvas"), .on_activated = [&studio] { (void)studio.ask(R"({"op":"workbench.designer.leave"})"); }}, {icon_of("chevron_left", "text", 14)});
    });
}

Element own_bar(Studio& studio) {
    // What an end takes — the window's own buttons, Mui — stands outside of what folds: nothing is ever under it.
    const auto half = [](Element first, Element second) {
        Element out = omui::row({.height = tall, .min_width = 0, .align = "center", .grow = 1}, {std::move(first), std::move(second)});
        out.prop("basis", omui::Source(Value(0.0)));
        return out;
    };
    return omui::row(
        {.height = tall, .align = "center", .grow = 1},
        {half(room("start"), side("start", "start",
              {back_of(studio), project_of(studio), branch_item(studio), leaving(step_of(studio, "undo", "Mod+Z", &Studio::Steps::back), 6),
               leaving(step_of(studio, "redo", "Mod+Shift+Z", &Studio::Steps::again), 5), omui::more({.id = "workbench.bar.start.more", .label = spoken("window.more")})})),
         omui::row({.id = "workbench.bar.now", .width = mlibs::layout::pct(28), .min_width = 120, .max_width = 420, .shrink = 1.0f}, {now_of(studio)}),
         half(side("end", "end",
              {people_item(studio), waiting_item(studio), level_item(studio), leaving(review_item(studio), 20), stop_item(studio), omui::box({.width = 1, .height = 16, .shrink = 0.0f, .background = "border_strong"}),
               jobs_item(studio), leaving(plugins_item(studio), 6), leaving(frames_item(studio), 5), omui::more({.id = "workbench.bar.end.more", .label = spoken("window.more")})}), room("end"))});
}

// ── A plugin's in its place ──

// What its document is given (its `provided` signals), each told where it is another.
struct Given {
    std::map<std::string, omui::Signal<Value>, std::less<>> signals;
    std::vector<omui::Watch> watches;

    explicit Given(Studio& studio) {
        const auto give = [this](std::string name, std::function<Value()> reads) {
            omui::Signal<Value> held = omui::signal<Value>(omui::untracked(reads));
            signals.emplace(std::move(name), held);
            watches.emplace_back([held, reads = std::move(reads)]() mutable { held.set(reads()); });
        };
        signals.emplace("status", studio.status);
        give("room", [] { return Value{}.set("start", taken("start")).set("end", taken("end")); });
        give("project", [&studio] { return project_now(studio); });
        give("now", [&studio] { return doing_now(studio); });
        give("busy", [&studio] { return Value(busy_now(studio)); });
        give("steps", [&studio] {
            const Studio::Steps now = studio.steps.get();
            return Value{}.set("back", now.back).set("again", now.again);
        });
        give("reviewing", [&studio] { return Value(studio.reviewing.get()); });
        // Its lists, a row each by its place.
        watches.emplace_back([&studio] {
            const Value now = studio.status.get();
            for (const std::string_view name : bar_models) {
                std::vector<omui::Row> rows;
                for (const Value& one : name == "plugins" ? list_at(now, {name, "all"}) : list_at(now, {name})) rows.push_back({std::format("{}", rows.size()), one});
                omui::untracked([&] { studio.put_rows(std::format("bar/{}", name), std::move(rows)); });
            }
        });
        give("keys", [] {
            return Value{}.set("find", omui::Kbd::written("Mod+K")).set("save", omui::Kbd::written("Mod+S")).set("undo", omui::Kbd::written("Mod+Z")).set("redo", omui::Kbd::written("Mod+Shift+Z"));
        });
    }
};

// What a document may ask for, and where it finds it.
omui::viewdoc::PlacedOptions asked_by(std::string_view file) {
    omui::viewdoc::PlacedOptions out;
    out.load.file = std::string(file);
    out.load.model = [](std::string_view name) { return std::format("bar/{}", name); };
    // A document of the project's is designed while it is here (the subject `view`): who works on it is marked at it.
    const std::string_view name = file.substr(file.rfind('/') + 1);
    out.load.designed = {.subject = "view", .document = std::string(name.substr(0, name.find(".view.xdef.")))};
    out.models.emplace(bar_models.begin(), bar_models.end());
    return out;
}

Element plugins_bar(Studio& studio) {
    const auto given = std::make_shared<Given>(studio);
    omui::viewdoc::PlacedOptions options = asked_by(studio.bar_from.peek().file);
    options.load.provide = [given](std::string_view name) -> std::optional<omui::Signal<Value>> {
        const auto found = given->signals.find(name);
        return found == given->signals.end() ? std::nullopt : std::optional(found->second);
    };
    options.slots = {{"people", people_item(studio)}, {"waiting", waiting_item(studio)}, {"level", level_item(studio)}, {"review", review_item(studio)}, {"stop", stop_item(studio)}};
    return omui::viewdoc::placed(omui::derive([&studio] { return studio.bar_from.get().document; }), std::move(options));
}

}  // namespace

std::string bar_fault(std::string_view document, std::string_view file) {
    omui::viewdoc::PlacedOptions options = asked_by(file);
    options.load.provide = [](std::string_view name) -> std::optional<omui::Signal<Value>> { return std::ranges::contains(bar_given, name) ? std::optional(omui::signal<Value>({})) : std::nullopt; };
    const std::vector<omui::viewdoc::Diagnostic> wrong = omui::viewdoc::not_placeable(document, options);
    return wrong.empty() ? std::string() : wrong.front().text(file);
}

Element bar(Studio& studio) {
    load_words();
    // Another plugin's: another element; the same one's document written anew is put in place in it.
    const omui::Computed<std::string> whose = omui::computed([&studio] { return studio.bar_from.get().plugin; });
    Element shown = omui::dynamic([&studio, whose] {
        const bool own = whose.get().empty();
        return omui::untracked([&] { return std::vector<Element>{own ? own_bar(studio) : plugins_bar(studio)}; });
    });
    // The line between what the window says and what is worked on.
    Element seam = omui::box({.width = mlibs::layout::pct(100), .height = 1, .background = "seam"});
    seam.prop("position", omui::Source(Value("absolute"))).prop("left", omui::Source(Value(0.0))).prop("bottom", omui::Source(Value(0.0)));
    // What a bar draws stays in it, in the bar's own colours, and Mui is over that.
    Element out = omui::stack({.id = "workbench.bar", .height = tall, .shrink = 0.0f, .background = "surface_variant", .clip = true},
                              {omui::column({.width = mlibs::layout::pct(100), .height = tall, .align = "stretch"}, {std::move(shown)}), std::move(seam), mark_of(studio)});
    out.prop("window_area", omui::Source(Value("drag"))).prop("theme_scope", omui::Source(Value("bar")));
    return out;
}

// ── What is told for a moment ──

// Over the window's foot, taking no room in it: why what was asked for was not done or what else it changed, and what
// was missed while the person was away.
Element notices(Studio& studio) {
    const auto shell = [](std::string id, std::vector<Element> holds) {
        Element out = omui::row({.id = std::move(id), .max_width = 720, .padding = omui::Edges(6, 12), .gap = 8, .align = "center", .background = "surface", .border_color = "border", .border_width = 1, .radius = 8, .shadow = "md"}, std::move(holds));
        return out;
    };
    Element foot = omui::column({.gap = 6, .align = "center"},
                                {omui::when([&studio] { return studio.missed.get().state != Studio::Missed::State::none; }, [&studio, shell] { return shell("workbench.missed", {missed_of(studio)}); }),
                                 omui::when([&studio] { return !studio.told.get().text.empty(); }, [&studio, shell] {
                                     return shell("workbench.telling",
                                                  {omui::text({.id = "workbench.told", .text = omui::derive([&studio] { return studio.told.get().text; }), .style = "caption",
                                                               .color = omui::derive([&studio] { return studio.told.get().refused ? std::string("danger") : std::string("text"); }), .max_lines = 2}),
                                                   omui::tooltip({.text = omui::derive([&studio] { return studio.told.get().more; })})});
                                 })});
    foot.prop("position", omui::Source(Value("absolute"))).prop("left", omui::Source(Value(0.0))).prop("right", omui::Source(Value(0.0))).prop("bottom", omui::Source(Value(12.0)));
    foot.prop("pointer_events", omui::Source(Value("children")));
    return foot;
}

}  // namespace mstudio::editors
