// mstudio.editors: the source (editors.cppm; the design 2026-12-20 §7, the plan's E5) — a domain's sources as text, one
// at a time: the one the area names, else the one the chosen node is written in, else the first. Lines changed by
// anyone are marked in that one's colour and scrolled to, for a moment; so is the line a node is written on when the
// person chooses it. Where a design holds a source as a node with a `text` that can be written (a project's code), the
// person writes it here: what is typed stays theirs until it is kept, is taken over what others change meanwhile, and is
// one request when it is kept.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import mlibs.quote;
import omui.ui.base;

namespace mstudio::editors {

namespace {

// The line of a source an area's state asks for (0 none).
std::int64_t line_in(std::string_view state) {
    const auto read = mlibs::json::Document::parse(state.empty() ? std::string_view("{}") : state, "state");
    return read ? read->root()["line"].integer().value_or(0) : 0;
}

// The request that writes a source's whole text (`$value` in it the text), of the design it is a node of; none: only its
// domain's operations change it.
std::optional<std::string> writer_of(const Studio& studio, std::string_view name) {
    for (meng::agent::Subject* const each : studio.subjects()) {
        meng::agent::Design* const design = each->design();
        if (!design || !design->facets().properties) continue;
        const auto properties = design->properties(name);
        if (!properties) continue;
        const auto text = std::ranges::find(*properties, "text", &meng::agent::DesignProperty::name);
        if (text != properties->end() && !text->write.empty()) return text->write;
    }
    return std::nullopt;
}

// What a person typed over a source as it is now: what others changed since taken in; `apart`, where both changed the
// same lines, and it is as it was typed.
meng::agent::TextMerge over(const Studio::Typed& typed, const std::string& now) { return meng::agent::merge_text(typed.from, typed.text, now); }

// What is typed and not kept, with one of them another (none: kept, or dropped).
void put_typed(Studio& studio, const std::string& name, std::optional<Studio::Typed> typed) {
    auto all = studio.typed.peek();
    if (typed) all.insert_or_assign(name, std::move(*typed));
    else all.erase(name);
    studio.typed.set(std::move(all));
}

// One of them kept: its text over the source as it is now, one request.
Studio::Reply keep(Studio& studio, const std::string& name) {
    const auto all = studio.typed.peek();
    const auto typed = all.find(name);
    if (typed == all.end()) return {.done = true};
    const auto texts = studio.sources(typed->second.subject);
    const auto now = texts.find(name);
    const std::optional<std::string> writes = writer_of(studio, name);
    Studio::Reply reply{.done = false, .text = words("source.gone", omui::Value{}.set("name", name))};
    if (now != texts.end() && writes) {
        const meng::agent::TextMerge both = over(typed->second, now->second);
        const auto request = meng::agent::fill(*writes, {.value = mlibs::quote::json(both.text), .parent = {}, .address = {}, .index = {}});
        if (both.conflict) reply.text = words("source.apart");
        else if (request)
            // Where the answer comes later — a service, another machine — it is put away by then, and there again if refused:
            // unless something else was typed there meanwhile, which is theirs.
            reply = studio.ask(*request, false, [&studio, name, sent = typed->second](const Studio::Reply& answer) {
                if (answer.done || studio.typed.peek().contains(name)) return;
                Studio::Typed refused = sent;
                refused.refused = answer.text.empty() ? answer.code : answer.text;
                put_typed(studio, name, std::move(refused));
            });
    }
    if (reply.done || reply.later) return put_typed(studio, name, std::nullopt), reply;
    Studio::Typed refused = typed->second;
    refused.refused = reply.text;
    put_typed(studio, name, std::move(refused));
    return reply;
}

}  // namespace

Studio::Reply save(Studio& studio) {
    // (A copy: each kept leaves the list.)
    for (const auto typed = studio.typed.peek(); const auto& [name, _] : typed)
        if (Studio::Reply reply = keep(studio, name); !reply.done && !reply.later) return reply;
    return studio.ask(R"({"op":"workbench.save"})");
}

void show_place(Studio& studio, std::string_view subject, std::string_view place) {
    const std::size_t colon = place.rfind(':');
    const std::string file(place.substr(0, colon)), line(colon == std::string_view::npos ? std::string_view("0") : place.substr(colon + 1));
    const std::string what = std::format(R"("editor":"source","of":{},"subject":{})", mlibs::quote::json(file), mlibs::quote::json(subject));
    std::string id;
    for (const Area* each : areas_of(studio.workbench().layout()))
        if (id.empty() && each->editor == "source") id = each->id;
    const Studio::Reply reply = id.empty() ? studio.ask(std::format(R"({{"op":"workbench.area.open",{},"side":"bottom"}})", what))
                                           : studio.ask(std::format(R"({{"op":"workbench.area.switch","area":{},{}}})", mlibs::quote::json(id), what));
    if (!reply.done) return;
    if (id.empty())
        if (const auto opened = mlibs::json::Document::parse(reply.data, "opened")) id = opened->root()["area"].text().value_or("");
    (void)studio.ask(std::format(R"({{"op":"workbench.area.state","area":{},"state":{{"line":{}}}}})", mlibs::quote::json(id), line));
    (void)studio.ask(std::format(R"({{"op":"workbench.area.show","area":{}}})", mlibs::quote::json(id)));
}

omui::Element source(Studio& studio, const Area& area) {
    const std::string area_id = area.id, of = area.of;
    const std::string base = "source." + id_of(area_id);
    // What was last shown, to tell where it is another now; the lines marked. `line`: the one the area was asked for.
    struct Shown {
        std::string name, text, selected;
        std::uint64_t seen = 0, marking = 0;
        std::int64_t line = 0;
        struct Mark {
            Studio::Lines lines;
            std::uint64_t which = 0;  // the marking it came with: they go together
            bool place = false;       // where something is written, not a change
        };
        std::vector<Mark> marks;
    };
    auto shown = std::make_shared<Shown>();
    auto unmarked = omui::signal<std::uint64_t>(0);
    // Which sources have something typed, and why one of it was refused: the area is made again as these change, not at
    // each key.
    const omui::Computed<std::map<std::string, std::string>> typing([&studio] {
        std::map<std::string, std::string> out;
        for (const auto& [name, typed] : studio.typed.get()) out.emplace(name, typed.refused);
        return out;
    });
    return omui::scroll({.id = base, .grow = 1, .padding = omui::Edges(8), .label = words("source.label")}, {omui::column({.gap = 6}, {omui::dynamic([&studio, area, of, base, shown, unmarked, typing] {
        // Asked for by a file's name alone: the domain that keeps it.
        Area read = area;
        if (read.subject.empty()) read.subject = studio.keeper_of(of);
        const std::string domain = studio.reads(read);
        (void)unmarked.get();
        const std::map<std::string, std::string> refusals = typing.get();
        const std::vector<std::string> selection = studio.chosen(domain);
        std::vector<omui::Element> out;
        // (A film is written in the project's modules, which another subject keeps: theirs is then followed too.)
        const std::string keeper = studio.written_in(domain);
        if (keeper != domain) (void)studio.reads({.subject = keeper});
        const auto texts = studio.sources(keeper);
        if (texts.empty()) {
            out.push_back(omui::text({.id = base + ".none", .text = words("source.none"), .style = "caption", .color = "text_muted"}));
            return out;
        }
        const std::string selected = selection.empty() ? std::string() : selection.front();
        const std::optional<meng::agent::SourcePlace> place = selected.empty() ? std::nullopt : studio.place_of(selected, domain);
        // Which: `of` is a source's name, or a document whose source it is.
        auto chosen = texts.end();
        for (auto each = texts.begin(); each != texts.end(); ++each)
            if (!of.empty() && (each->first == of || each->first.starts_with(of + "."))) chosen = each;
        if (chosen == texts.end() && place) chosen = texts.find(place->path);
        if (chosen == texts.end()) chosen = texts.begin();
        const std::string& name = chosen->first;
        const auto typed = studio.typed.peek().find(name);
        const bool unkept = typed != studio.typed.peek().end();
        const meng::agent::TextMerge text = unkept ? over(typed->second, chosen->second) : meng::agent::TextMerge{.text = chosen->second};
        if (shown->name != name) shown->marks.clear();
        // Each for a moment of its own: what another changes elsewhere meanwhile takes no one's away.
        const auto mark = [&](const std::vector<Studio::Lines>& lines, bool place) {
            const std::uint64_t mine = ++shown->marking;
            if (place) std::erase_if(shown->marks, [](const Shown::Mark& each) { return each.place; });
            for (const Studio::Lines& each : lines) shown->marks.push_back({each, mine, place});
            studio.after(4.0, [shown, unmarked, mine] {
                if (std::erase_if(shown->marks, [&](const Shown::Mark& each) { return each.which == mine; }) > 0) unmarked.set(unmarked.peek() + 1);
            });
        };
        const auto at_line = [](std::int64_t line) { return std::vector{Studio::Lines{.from = line, .to = line}}; };
        if (shown->name == name && shown->text != text.text) {
            const meng::agent::LineChange change = meng::agent::changed_lines(shown->text, text.text);
            const auto first = static_cast<std::int64_t>(change.line), was = first + std::ranges::count(change.before, '\n'), now = first + std::ranges::count(change.after, '\n');
            for (Shown::Mark& each : shown->marks)
                if (each.lines.from > was) each.lines.from += now - was, each.lines.to += now - was;
            mark(studio.lines_since(shown->seen, std::format("{}/{}", keeper, name), {.from = first, .to = now}), false);
        } else if (const std::int64_t asked = line_in(area.state); asked > 0 && (shown->line != asked || shown->name != name)) {
            mark(at_line(asked), true);
            shown->line = asked;
        } else if (place && place->path == name && (shown->selected != selected || shown->name != name)) {
            mark(at_line(static_cast<std::int64_t>(place->line)), true);
        }
        shown->name = name, shown->text = text.text, shown->selected = selected, shown->seen = studio.changes_seen();
        const auto language = name.ends_with(".ts") ? omui::CodeEditorLanguage::typescript : name.ends_with(".json") ? omui::CodeEditorLanguage::json : omui::CodeEditorLanguage::plain;
        const bool writes = writer_of(studio, name).has_value();
        std::vector<omui::Element> head{omui::text({.id = base + ".name", .text = name, .style = "label"}), omui::spacer()};
        if (unkept) {
            head.push_back(omui::button({.id = base + ".drop", .text = words("source.drop"), .variant = omui::ButtonVariant::ghost, .on_activated = [&studio, name] { put_typed(studio, name, std::nullopt); }}));
            head.push_back(omui::button({.id = base + ".keep", .text = words("source.keep"), .variant = omui::ButtonVariant::primary, .on_activated = [&studio, name] { (void)keep(studio, name); }}));
        }
        out.push_back(omui::row({.gap = 6, .align = "center"}, std::move(head)));
        const auto why = refusals.find(name);
        const std::string said = text.conflict ? words("source.apart") : why == refusals.end() ? std::string() : why->second;
        if (!said.empty()) out.push_back(omui::text({.id = base + ".refused", .text = said, .style = "caption", .color = "danger"}));
        omui::Value::List marks;
        for (const Shown::Mark& each : shown->marks) marks.push_back(omui::Value{}.set("from", each.lines.from).set("to", each.lines.to).set("hue", each.lines.hue));
        out.push_back(omui::code_editor({.id = base + ".text",
                                         .label = words("source.named", omui::Value{}.set("name", name)),
                                         .language = language,
                                         .marks = omui::Value(std::move(marks)),
                                         .readonly = !writes,
                                         .text = text.text,
                                         .on_changed = [&studio, shown, name, keeper, from = text.conflict ? typed->second.from : chosen->second](std::string now) {
                                             shown->text = now;
                                             put_typed(studio, name, now == from ? std::nullopt : std::optional(Studio::Typed{.subject = keeper, .from = from, .text = std::move(now), .refused = {}}));
                                         }}));
        return out;
    })})});
}

}  // namespace mstudio::editors
