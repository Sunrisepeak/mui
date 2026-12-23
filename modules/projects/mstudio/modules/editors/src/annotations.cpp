// mstudio.editors: the annotations (`annotations`, the plan 2026-12-21's ED6) — remarks on places and their threads
// (meng.agent:annotations), as `annotations` answers them: each thread at its address, its remarks with who wrote them,
// a reply box, and a person's Resolve (or Open again); a remark on the person's selected node begun from the top. What
// a remark says is shown as text, never acted on. Every gesture is the kernel's request, sent as the person.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import omui.ui.base;
import mlibs.quote;

namespace mstudio::editors {

namespace {

omui::Element said(std::string what, std::string id, std::string_view colour = "text_muted") {
    return omui::text({.id = std::move(id), .text = std::move(what), .style = "caption", .color = std::string(colour)});
}

// What an annotations area keeps while it is open: the remark begun, and each thread's reply being typed.
struct Written {
    omui::Signal<std::string> begun = omui::signal<std::string>(std::string());
    std::map<std::uint64_t, omui::Signal<std::string>> replies;
    [[nodiscard]] omui::Signal<std::string> reply(std::uint64_t thread) {
        auto found = replies.find(thread);
        if (found == replies.end()) found = replies.emplace(thread, omui::signal<std::string>(std::string())).first;
        return found->second;
    }
};

}  // namespace

omui::Element annotations(Studio& studio, const Area& area) {
    const std::string base = "annotations." + id_of(area.id), of = area.of;
    auto acted = omui::signal<std::int64_t>(0);
    const std::shared_ptr<Written> written = studio.kept<Written>(area);
    const omui::Signal<std::string> begun = written->begun;
    const auto act = [&studio, acted](const std::string& request) {
        const auto reply = studio.ask(request);
        acted.set(acted.peek() + 1);
        studio.refresh();
        return reply.done;
    };
    return omui::scroll(
        {.id = base, .grow = 1, .padding = omui::Edges(8), .label = words("annotations.label")},
        {omui::column({.gap = 8}, {omui::dynamic([&studio, base, of, acted, written, begun, act] {
             (void)acted.get();
             (void)studio.remarks.get();
             (void)studio.domains.get();
             std::vector<omui::Element> out;
             // A remark on the node the person has selected, in the designed domain.
             const std::vector<std::string> selected = studio.chosen();
             const std::string domain = studio.domain();
             if (!domain.empty() && !selected.empty())
                 out.push_back(omui::row({.id = base + ".new", .gap = 6, .align = "center"},
                                         {omui::text_box({.id = base + ".text",
                                                          .label = spoken("annotations.on", {{"at", selected.front()}}),
                                                          .placeholder = spoken("annotations.placeholder"),
                                                          .text = begun,
                                                          .on_changed = [begun](std::string text) { begun.set(std::move(text)); },
                                                          .grow = 1}),
                                          omui::button({.id = base + ".add",
                                                        .text = words("annotations.add"),
                                                        .variant = omui::ButtonVariant::primary,
                                                        .on_activated = [act, begun, domain, at = selected.front()] {
                                                            if (act(std::format(R"({{"op":"annotate","subject":{},"at":{},"text":{}}})", mlibs::quote::json(domain),
                                                                                mlibs::quote::json(at), mlibs::quote::json(begun.peek()))))
                                                                begun.set(std::string());
                                                        }})}));
             const auto reply = studio.ask(of.empty() ? std::string(R"({"op":"annotations"})") : std::format(R"({{"op":"annotations","at":{}}})", mlibs::quote::json(of)));
             auto parsed = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), "annotations");
             if (!reply.done || !parsed || parsed->root()["annotations"].size() == 0) {
                 out.push_back(said(words("annotations.empty"), base + ".empty"));
                 return out;
             }
             for (const auto& thread : parsed->root()["annotations"].items()) {
                 const auto id = static_cast<std::uint64_t>(thread["id"].integer().value_or(0));
                 const std::string at = thread["address"].text().value_or(""), key = std::format("{}.{}", base, id);
                 const bool resolved = thread["resolved"].boolean().value_or(false), detached = thread["detached"].boolean().value_or(false);
                 std::vector<omui::Element> rows{omui::row(
                     {.gap = 6, .align = "center"},
                     {omui::text({.id = key + ".at",
                                  .text = words(detached ? "annotations.detached" : "annotations.where", omui::Value{}.set("subject", thread["subject"].text().value_or("")).set("at", at)),
                                  .style = "label",
                                  .grow = 1}),
                      omui::button({.id = key + ".resolve",
                                    .text = words(resolved ? "annotations.open" : "annotations.resolve"),
                                    .variant = omui::ButtonVariant::ghost,
                                    .on_activated = [act, id, resolved] {
                                        (void)act(std::format(R"({{"op":"resolve","id":{}{}}})", id, resolved ? R"(,"open":true)" : ""));
                                    }})})};
                 std::size_t index = 0;
                 for (const auto& remark : thread["thread"].items())
                     rows.push_back(omui::text({.id = std::format("{}.remark.{}", key, index++),
                                                .text = std::format("{}: {}", remark["by"].text().value_or(""), remark["text"].text().value_or("")),
                                                .style = "body",
                                                .color = resolved ? "text_muted" : "text"}));
                 const omui::Signal<std::string> draft = written->reply(id);
                 if (!resolved)
                     rows.push_back(omui::row({.gap = 6, .align = "center"},
                                              {omui::text_box({.id = key + ".reply",
                                                               .label = spoken("annotations.reply"),
                                                               .placeholder = spoken("annotations.reply"),
                                                               .text = draft,
                                                               .on_changed = [draft](std::string text) { draft.set(std::move(text)); },
                                                               .grow = 1}),
                                               omui::button({.id = key + ".send",
                                                             .text = words("annotations.send"),
                                                             .variant = omui::ButtonVariant::secondary,
                                                             .on_activated = [act, draft, id] {
                                                                 if (act(std::format(R"({{"op":"annotate","id":{},"text":{}}})", id, mlibs::quote::json(draft.peek())))) draft.set(std::string());
                                                             }})}));
                 out.push_back(omui::column({.id = key, .padding = omui::Edges(6), .gap = 2, .background = resolved ? "surface_variant" : "accent_subtle", .radius = 6},
                                            std::move(rows)));
             }
             return out;
         })})});
}

}  // namespace mstudio::editors
