// mstudio.editors: the console (`console`, the plan 2026-12-21's ED7) — a request typed as an agent sends it and what
// it answered, the book of facts read through `log` (filtered by subject, failures alone), and a trace of the window
// recorded and summed (mlibs.trace). The console sends as the person: each request is decided and recorded like a
// gesture's, so what it did is in the log it shows.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import mlibs.trace;
import omui.ui.base;
import mlibs.quote;

namespace mstudio::editors {

namespace {

// A request and how it ended, as the console shows it.
struct Sent {
    std::string request, answer;
    bool done = false;
};

// A line as a request: JSON as it is; a bare word an operation of nothing else (`subjects`).
std::string request_of(std::string_view line) {
    while (!line.empty() && std::isspace(static_cast<unsigned char>(line.front()))) line.remove_prefix(1);
    while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.remove_suffix(1);
    if (line.starts_with('{')) return std::string(line);
    return std::format(R"({{"op":{}}})", mlibs::quote::json(line));
}

omui::Element caption(std::string text, std::string id, std::string_view colour = "text_muted") {
    return omui::text({.id = std::move(id), .text = std::move(text), .style = "caption", .color = std::string(colour)});
}

// What a console area keeps while it is open: what was sent and answered, what is being typed, the log's filters, and a
// trace it records — which ends with the area.
struct Console {
    std::vector<Sent> sent;
    std::vector<mlibs::trace::Stat> traced;
    omui::Signal<std::int64_t> said = omui::signal<std::int64_t>(0);
    omui::Signal<std::string> line = omui::signal<std::string>(std::string()), subject = omui::signal<std::string>(std::string());
    omui::Signal<bool> failed = omui::signal<bool>(false), recording = omui::signal<bool>(false);
    Console() = default;
    Console(const Console&) = delete;
    Console& operator=(const Console&) = delete;
    ~Console() {
        if (recording.peek()) (void)mlibs::trace::stop();
    }
};

}  // namespace

std::vector<std::string> log_lines(Studio& studio, std::string_view subject, bool failed, std::size_t limit) {
    std::string request = std::format(R"({{"op":"log","limit":{})", limit);
    if (!subject.empty()) request += std::format(R"(,"subject":{})", mlibs::quote::json(subject));
    if (failed) request += R"(,"failed":true)";
    const auto reply = studio.ask(request + "}");
    std::vector<std::string> out;
    auto parsed = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), "log");
    if (!reply.done || !parsed) return out;
    for (const auto& fact : parsed->root()["facts"].items())
        out.push_back(std::format("{} · {}:{} · {} {} → {}", fact["fact"].integer().value_or(0), fact["by"]["kind"].text().value_or(""), fact["by"]["name"].text().value_or(""),
                                  fact["operation"].text().value_or(""), fact["subject"].text().value_or(""), fact["outcome"].text().value_or("")));
    return out;
}

omui::Element console(Studio& studio, const Area& area) {
    const std::string base = "console." + id_of(area.id);
    const std::shared_ptr<Console> kept = studio.kept<Console>(area);
    const std::shared_ptr<std::vector<Sent>> sent(kept, &kept->sent);
    const std::shared_ptr<std::vector<mlibs::trace::Stat>> traced(kept, &kept->traced);
    const omui::Signal<std::int64_t> said = kept->said;
    const omui::Signal<std::string> line = kept->line, subject = kept->subject;
    const omui::Signal<bool> failed = kept->failed, recording = kept->recording;
    const auto send = [&studio, sent, said](const std::string& line) {
        if (line.empty()) return;
        const std::string request = request_of(line);
        const auto reply = studio.ask(request, true);
        std::string answer = reply.done ? (reply.data.empty() ? std::string("done") : reply.data) : std::format("{}: {}", reply.code, reply.text);
        if (answer.size() > 600) answer = answer.substr(0, 600) + " …";
        sent->push_back({.request = request, .answer = std::move(answer), .done = reply.done});
        if (sent->size() > 50) sent->erase(sent->begin());
        said.set(said.peek() + 1);
    };
    return omui::scroll(
        {.id = base, .grow = 1, .padding = omui::Edges(8), .label = words("console.label")},
        {omui::column(
            {.gap = 8},
            {// The request line: a request as an agent sends it (`{"op":…}`, or an operation's name alone), sent on Enter.
             omui::text_box({.id = base + ".line",
                             .label = spoken("console.line"),
                             .placeholder = R"({"op":"subjects"})",
                             .text = line,
                             .on_changed = [line](std::string text) { line.set(std::move(text)); },
                             .on_submitted =
                                 [send, line](std::string text) {
                                     send(text);
                                     line.set(std::string());
                                 }}),
             // A trace of the window while it records: each span's name, how many, how long in all and at most. Under the
             // line, above what grows: the answers and the log push it nowhere.
             omui::dynamic([base, recording, traced, kept] {
                 const bool on = recording.get();
                 std::vector<omui::Element> out;
                 out.push_back(omui::button({.id = base + ".trace",
                                             .text = words(on ? "console.stop" : "console.trace"),
                                             .variant = on ? omui::ButtonVariant::primary : omui::ButtonVariant::secondary,
                                             .on_activated =
                                                 [recording, traced] {
                                                     if (!recording.peek()) {
                                                         traced->clear();
                                                         mlibs::trace::start();
                                                         recording.set(true);
                                                         return;
                                                     }
                                                     *traced = mlibs::trace::stop().summary();
                                                     recording.set(false);
                                                 }}));
                 for (std::size_t index = 0; index < traced->size() && index < 40; ++index) {
                     const mlibs::trace::Stat& stat = (*traced)[index];
                     out.push_back(caption(words("console.stat", omui::Value{}.set("name", stat.name).set("count", static_cast<std::int64_t>(stat.count)).set("total", std::format("{:.3f}", stat.total_ms)).set("most", std::format("{:.3f}", stat.max_ms))),
                                           std::format("{}.trace.{}", base, index), "text"));
                 }
                 return out;
             }),
             omui::dynamic([sent, said, base] {
                 (void)said.get();
                 std::vector<omui::Element> out;
                 for (std::size_t index = sent->size(); index-- > 0;) {
                     const Sent& one = (*sent)[index];
                     out.push_back(omui::column({.id = std::format("{}.sent.{}", base, index), .gap = 0},
                                                {omui::text({.text = one.request, .style = "code", .max_lines = 2}),
                                                 omui::text({.id = std::format("{}.answer.{}", base, index), .text = one.answer, .style = "code",
                                                             .color = one.done ? "text_muted" : "danger", .max_lines = 4})}));
                 }
                 return out;
             }),
             // The book of facts, as `log` answers it: the latest last, filtered by subject and to failures.
             omui::row({.gap = 8, .align = "center", .wrap = "wrap"},
                       {omui::text({.text = spoken("console.log"), .style = "label"}),
                        omui::text_box({.id = base + ".subject", .label = spoken("console.subject"), .placeholder = spoken("console.every"),
                                        .text = subject,
                                        .on_changed = [subject](std::string text) { subject.set(std::move(text)); }}),
                        omui::field({.id = base + ".failed", .type = "boolean", .value = failed.peek() ? "true" : "false", .label = words("console.failed"),
                                     .on_changed = [failed](std::string value) { failed.set(value == "true"); }})}),
             omui::dynamic([&studio, base, subject, failed, said] {
                 (void)studio.domains.get();
                 (void)said.get();
                 std::vector<omui::Element> out;
                 const auto lines = log_lines(studio, subject.get(), failed.get(), 50);
                 if (lines.empty()) out.push_back(caption(words("console.empty"), base + ".log.empty"));
                 for (std::size_t index = 0; index < lines.size(); ++index) out.push_back(caption(lines[index], std::format("{}.log.{}", base, index), "text"));
                 return out;
             })})});
}

}  // namespace mstudio::editors
