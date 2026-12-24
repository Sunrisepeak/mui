// mstudio.editors: the bar over the window (editors.cppm; the window's design §8) — its title bar and its state in one:
// what this is, what goes on, who is here and what they may, what is in use and how it runs, each an icon and at most a
// few words, the rest on the card it opens as it is pointed at. All of it is read from `workbench.status`, one reading
// for people and agents. Where each stands and what leaves first where there is no room is the view document's
// (ui/bar.view.xdef.ts); who is at work, what they may and how they are stopped is the window's own to draw, and a
// document without a place for them is not taken.
module mstudio.editors;

import std;
import meng.agent;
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
constexpr std::size_t most_faces = 3;  // the rest a number: a bar is no list of people
constexpr std::size_t most_rows = 8;   // of a card
constexpr float       card_width = 300;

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

// Words beside an icon: they leave before it, the lower `leaves` the sooner.
Element beside_icon(std::string id, omui::Prop<std::string> words, int leaves, omui::Prop<omui::Fill> color = "text_muted") {
    Element out = omui::text({.id = std::move(id), .text = std::move(words), .style = "caption", .color = std::move(color), .wrap = false, .max_lines = 1, .selectable = false});
    out.prop("priority", omui::Source(Value(static_cast<std::int64_t>(leaves))));
    return out;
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
    std::function<void()> press = what.pressed ? std::move(what.pressed) : [open] { open.set(!open.peek()); };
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

// The brand's figure, the head of Mui (site/brand/mascot.sprite.xdef.json, `head16` in the colours of the night), each
// pixel a square of a path, a path a colour: awake while someone is at work, asleep while nothing goes on.
struct Face {
    std::array<std::string_view, 16> rows;
};
constexpr Face awake{{"................", "...o........o...", "..oko......oko..", "..obko....okbo..", ".obbbooooooobbbo", ".obbbbbbbbbbbbbo", "obblbbbbbbbbblbo", "obbpwbbbbbbpwbbo",
                      "obbppbbbbbbppbbo", "obkbbbobbobbbkbo", "obbbbbboobbbbbbo", ".obbbbbbbbbbbbo.", ".obbbbbbbbbbbbo.", "..oobbbbbbbboo..", "....oooooooo....", "................"}};
constexpr Face asleep{{"................", "................", "................", "................", "................", "...o.........o..", "..oko.......oko.", ".obbbooooooobbbo",
                       "obbbbbbbbbbbbbbo", "obbppbbbbbppbbbo", "obkbbbobbobbbkbo", "obbbbbboobbbbbbo", ".obbbbbbbbbbbbbo", "..oobbbbbbbbbbo.", "....oooooooooo..", "................"}};
constexpr std::array<std::pair<char, std::string_view>, 6> face_colours{{{'o', "#05060a"}, {'b', "#8b85ff"}, {'l', "#b4b0ff"}, {'w', "#ffffff"}, {'p', "#05060a"}, {'k', "#f9a8d4"}}};

Element face_of(const Face& face, float side) {
    std::vector<Element> colours;
    for (const auto& [letter, colour] : face_colours) {
        std::string pixels;
        for (std::size_t row = 0; row < face.rows.size(); ++row)
            for (std::size_t column = 0; column < face.rows[row].size(); ++column)
                if (face.rows[row][column] == letter) pixels += std::format("M{} {}h1v1h-1Z", column, row);
        if (!pixels.empty()) colours.push_back(omui::path({.d = std::move(pixels), .fill = std::string(colour), .view_box = "0 0 16 16", .width = side, .height = side}));
    }
    return omui::stack({.width = side, .height = side, .shrink = 0.0f}, std::move(colours));
}

Element studio_of(Studio& studio) {
    const omui::Computed<bool> busy = omui::computed([&studio] { return at(studio.status.get(), {"activity", "under_way"}).as_bool() || !list_at(studio.status.get(), {"people"}).empty(); });
    return item({.id = "workbench.studio", .label = "Meng Studio", .pressed = [&studio] { studio.finding.set(true); }},
                {omui::when([busy] { return busy.get(); }, [] { return face_of(awake, 20); }, [] { return face_of(asleep, 20); })});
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

// The project by its name, a dot beside it while something of it is not on disk; pressed, that is saved.
Element project_of(Studio& studio) {
    const auto title = [&studio] {
        (void)studio.layout.get();
        const Layout& layout = studio.workbench().layout();
        return layout.windows.empty() ? std::string() : layout.windows.front().title;
    };
    const omui::Source tone = omui::derive([&studio] {
        const std::optional<Unsaved> left = studio.unsaved.get();
        if (left && !left->why.empty()) return std::string("danger");
        return !studio.typed.get().empty() || (left && studio.unsaved_stands.get()) ? std::string("warning") : std::string("#00000000");
    });
    omui::Signal<bool> open = omui::signal(false);
    Element name = omui::text({.id = "workbench.title", .text = omui::derive(title), .style = "label", .wrap = false, .max_lines = 1, .selectable = false});
    name.prop("min_width", omui::Source(Value(0.0)));
    Element button = omui::tool_button({.id = "workbench.save",
                                        .label = omui::derive([&studio, title] {
                                            const std::string saved = saved_said(studio);
                                            return saved.empty() ? title() : std::format("{} · {}", title(), saved);
                                        }),
                                        .on_activated = [&studio] { (void)save(studio); }},
                                       {std::move(name), omui::when([&studio] { return studio.unsaved.get().has_value(); },
                                                                    [tone] { return omui::box({.width = 6, .height = 6, .shrink = 0.0f, .background = tone, .radius = 3}); })});
    button.prop("shrink", omui::Source(Value(1.0))).prop("min_width", omui::Source(Value(0.0)));
    return omui::row({.min_width = 0, .align = "center", .shrink = 1.0f},
                     {std::move(button),
                      omui::hover_card({.id = "workbench.project.card", .delay = 0.25, .label = omui::derive(title), .open = open},
                                       {omui::when([open] { return open.get(); }, [&studio, title] {
                                           std::vector<Element> rows{fact("bar.kept", saved_said(studio))};
                                           if (const std::string shared = studio.followed.get(); !shared.empty()) rows.push_back(said(shared));
                                           rows.push_back(fact("bar.keys", omui::Kbd::written("Mod+S")));
                                           return card(title(), {}, std::move(rows));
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

// Who is at what now: the one whose act it is and the words for it; nobody's: what the window is about, and the way to
// everything that can be done here (a press opens the palette whatever it says).
Element now_of(Studio& studio) {
    const auto doing = part(studio, "activity");
    const auto fresh = [&studio, doing] { return !studio.quiet.get() && !at(doing.get(), {"who"}).as_string().empty(); };
    const auto line = [&studio, doing, fresh] {
        if (!fresh()) return words("window.find");
        const Value now = doing.get();
        const std::string who = text_at(now, {"name"}), what = text_at(now, {"words"});
        return at(now, {"who"}).as_string() == studio.person() ? what : std::format("{}: {}", who, what);
    };
    Element field = omui::row(
        {.id = "workbench.find", .height = beside, .padding = omui::Edges(0, 10), .gap = 8, .align = "center", .grow = 1, .background = "surface", .border_color = "border", .border_width = 1, .radius = 8, .clip = true,
         .label = words("window.find"), .on = {{"press", [&studio](const Value&) { studio.finding.set(true); }}}},
        {omui::dynamic([&studio, doing, fresh] {
             std::vector<Element> out;
             const std::string who = fresh() ? text_at(doing.get(), {"who"}) : std::string();
             if (who.empty() || who == studio.person()) out.push_back(icon_of("search", "text_muted", 14));
             else out.push_back(omui::avatar({.name = text_at(doing.get(), {"name"}), .participant = static_cast<std::int64_t>(count_at(doing.get(), {"number"})), .size = 16.0}));
             return out;
         }),
         omui::text({.id = "workbench.now", .text = omui::derive(line), .style = "caption", .color = omui::derive([fresh] { return fresh() ? std::string("text") : std::string("text_muted"); }), .wrap = false, .max_lines = 1, .selectable = false}),
         omui::spacer(),
         omui::when([&studio] { return studio.at_it_for.get() > 0; },
                    [&studio] { return quiet_text("workbench.now.for", omui::derive([&studio] { return words("bar.seconds", Value{}.set("seconds", static_cast<double>(studio.at_it_for.get()))); })); },
                    [] { return quiet_text("workbench.find.keys", omui::Kbd::written("Mod+K")); })});
    return field;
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
        dot.prop("position", omui::Source(Value("absolute"))).prop("right", omui::Source(Value(-2.0))).prop("top", omui::Source(Value(-2.0)));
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
    return omui::column({.id = "workbench.people.here", .width = 340, .gap = measures::gap},
                        {omui::segmented({.id = "workbench.people.shows", .label = words("participants.label"), .labels = std::vector<std::string>{words("bar.now"), words("bar.said"), words("bar.done")},
                                          .options = std::vector<std::string>{"now", "said", "done"}, .value = shows}),
                         omui::dynamic([&studio, shows] {
                             omui::languages().track();
                             return shows.get() == "now" ? where_all_are(studio) : what_was(studio, shows.get() == "said");
                         })});
}

Element people_item(Studio& studio) {
    const auto people = part(studio, "people");
    const auto count = [people] { return list_at(people.get(), {}).size(); };
    return omui::when([count] { return count() > 0; }, [&studio, people, count] {
        return item({.id = "workbench.people", .label = omui::derive([count] { return words("bar.here", Value{}.set("count", static_cast<double>(count()))); }), .card = [&studio] { return people_card(studio); }},
                    {omui::row({.gap = -5, .align = "center", .shrink = 0.0f}, {omui::dynamic([people] {
                         std::vector<Element> out;
                         const std::vector<Value> all = in_order(list_at(people.get(), {}));
                         for (const Value& one : all | std::views::take(most_faces)) {
                             Element face = face_of(one, face_side);
                             face.key = text_at(one, {"participant"});
                             out.push_back(std::move(face));
                         }
                         if (all.size() > most_faces) out.push_back(omui::row({.padding = omui::Edges(0, 0, 0, 9)}, {quiet_text("workbench.people.more", std::format("+{}", all.size() - most_faces))}));
                         return out;
                     })})});
    });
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
        return item({.id = "workbench.level", .label = omui::derive([level] { return words("window.agents", Value{}.set("level", words("level." + level.get()))); }), .card = [&studio] { return level_card(studio); }},
                    {omui::dynamic([level] {
                        const auto found = std::ranges::find(levels, level.get(), &std::pair<std::string_view, std::string_view>::first);
                        return std::vector<Element>{icon_of(found == levels.end() ? std::string_view("shield_eye") : found->second, "text_muted", 17)};
                    })});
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
                                                                    return at(now, {"making"}).as_bool() ? std::format("{}", count_at(now, {"marks"})) : std::format("{}/{}", count_at(now, {"done"}), count_at(now, {"marks"}));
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
    Element out = item({.id = "workbench.plugins",
                        .label = omui::derive([plugins, failed] {
                            return failed() ? words("bar.plugins_failed", Value{}.set("count", static_cast<double>(failed()))) : words("bar.plugins", Value{}.set("count", static_cast<double>(count_at(plugins.get(), {"active"}))));
                        }),
                        .card = [&studio] { return plugins_card(studio); },
                        .pressed = [&studio] { (void)studio.ask(R"({"op":"workbench.area.open","editor":"plugins","side":"right"})"); }},
                       {icon_of("plug", omui::Prop<std::string>(omui::derive([failed] { return failed() ? std::string("danger") : std::string("text_muted"); }))),
                        beside_icon("workbench.plugins.count", omui::derive([plugins] { return std::format("{}", count_at(plugins.get(), {"active"})); }), 2)});
    out.prop("priority", omui::Source(Value(std::int64_t{6})));
    return out;
}

// The last frames as a line, the display's own interval at its middle.
Element line_of(const std::function<std::string()>& points, float width, float height) {
    return omui::path({.d = omui::derive(points), .stroke = "accent", .stroke_width = 4.0, .view_box = "0 0 100 40", .width = width, .height = height});
}

Element frames_card(Studio& studio) {
    const Value window = studio.status.get().get("window") ? *studio.status.get().get("window") : Value{};
    const auto number = [&](std::initializer_list<std::string_view> names) { return at(window, names).as_double(); };
    const bool moving = at(window, {"frames", "moving"}).as_bool();
    std::vector<Element> rows;
    if (moving) {
        rows.push_back(line_of([line = text_at(window, {"frames", "line"})] { return line; }, card_width, 48));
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
    Element out = item({.id = "workbench.frames",
                        .label = omui::derive([frames, moving] { return moving() ? words("bar.rate", Value{}.set("rate", at(frames.get(), {"rate"}).as_double())) : words("bar.still"); }),
                        .card = [&studio] { return omui::column({}, {omui::dynamic([&studio] { return std::vector<Element>{frames_card(studio)}; })}); }},
                       {omui::when(moving, [frames] { return line_of([frames] { return text_at(frames.get(), {"line"}); }, 34, 14); },
                                   [&studio] { return icon_of("pulse", omui::Prop<std::string>(omui::derive([&studio] { return studio.on_cpu.get() ? std::string("warning") : std::string("text_disabled"); }))); }),
                        beside_icon("workbench.frames.rate", omui::derive([frames, moving] { return moving() ? std::format("{}", at(frames.get(), {"rate"}).as_int()) : std::string(); }), 1,
                                    omui::derive([frames] { return at(frames.get(), {"missed"}).as_int() > 0 ? std::string("warning") : std::string("text_muted"); }))});
    out.prop("priority", omui::Source(Value(std::int64_t{5})));
    return out;
}

Element items_of(Studio& studio) {
    return omui::row({.gap = 2, .align = "center", .shrink = 0.0f, .overflow = "fold"}, {plugins_item(studio), frames_item(studio)});
}

}  // namespace

Element bar(Studio& studio) {
    load_words();
    omui::viewdoc::PlacedOptions options;
    options.load.file = "ui/bar.view.xdef.ts";
    // The room the window's own buttons and corners take at its ends.
    options.load.provide = [](std::string_view name) -> std::optional<omui::Signal<Value>> { return name == "room" ? std::optional(omui::window().bar_room) : std::nullopt; };
    options.slots = {{"studio", studio_of(studio)}, {"project", project_of(studio)}, {"undo", step_of(studio, "undo", "Mod+Z", &Studio::Steps::back)}, {"redo", step_of(studio, "redo", "Mod+Shift+Z", &Studio::Steps::again)},
                     {"now", now_of(studio)}, {"people", people_item(studio)}, {"waiting", waiting_item(studio)}, {"level", level_item(studio)}, {"review", review_item(studio)}, {"stop", stop_item(studio)}, {"items", items_of(studio)}};
    options.needs = {"project", "now", "people", "waiting", "level", "stop"};
    return omui::viewdoc::placed(studio.bar_document, std::move(options));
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
