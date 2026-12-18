module omui.player.cts;

import std;
import mcpplibs.os;
import mlibs.error;
import omui.core;
import omui.view;

namespace omui::player::cts {

namespace {

using mlibs::cts::Check;

// A verb asked as an agent asks it.
Envelope invoke(Runtime& runtime, std::string_view verb, Value args = Value(Value::Map{})) {
    Invocation call;
    call.args = std::move(args);
    call.actor = {"agent", "designer-cts", {}};
    return runtime.verbs().invoke(verb, call);
}

std::string file_text(const std::filesystem::path& file) { return mcpplibs::os::fs::read(file).value_or(std::string("(none)")); }

// A case's application: a directory of its own, emptied, holding the script's first text.
std::unique_ptr<Application> made(const Probe& probe, std::string_view name) {
    static int made_so_far = 0;
    static const unsigned run = std::random_device{}();  // two runs at once do not share a directory
    const auto dir = std::filesystem::temp_directory_path() / std::format("omui-designer-cts-{}-{}-{}", run, name, ++made_so_far);
    std::error_code error;
    std::filesystem::remove_all(dir, error);
    const auto file = dir / mcpplibs::os::fs::from_utf8(probe.script);
    std::filesystem::create_directories(file.parent_path());
    (void)mcpplibs::os::fs::write_atomic(file, probe.first);
    auto app = probe.make(dir);
    if (app) app->settle();
    return app;
}

Value data_of(const Envelope& answer) { return answer.data_value() ? *answer.data_value() : Value{}; }

// The stand-in: the four verbs the cases use, each the player's own call.
class StandIn final : public Designer {
public:
    explicit StandIn(Player& player) : player_(player) {
        Verbs& verbs = player_.runtime().verbs();
        const auto add = [&](std::string name, std::string summary, Effect effect, std::vector<std::pair<std::string, std::string>> args, VerbFn fn) {
            if (verbs.add({.name = name, .summary = std::move(summary), .effect = effect, .args = std::move(args)}, std::move(fn))) added_.push_back(std::move(name));
        };
        add("design.sources", "The application's sources, each with the text it runs (the stand-in's)", Effect::read, {}, [this](const Value&) -> VerbResult {
            Value::List scripts;
            for (const Player::Source& source : player_.sources())
                scripts.push_back(Value{}.set("path", source.path).set("language", source.language).set("text", player_.text(source.path).value_or("")).set("edited", source.edited));
            return Value{}.set("scripts", Value(std::move(scripts)));
        });
        add("design.edit", "New text for a source, run at once with its state kept (the stand-in's)", Effect::reversible, {{"path", "string"}, {"text", "string"}},
            [this](const Value& args) -> VerbResult {
                const Value* text = args.get("text");
                if (!text || text->type() != Value::Type::text) return std::unexpected(Failure{mlibs::error::Kind::invalid_argument, "the new text is `text`, a string", "send {path, text}"});
                return player_.edit(args.get("path") ? args.get("path")->as_string() : "", text->as_string());
            });
        add("design.commit", "Every edit written to its file (the stand-in's)", Effect::reversible, {}, [this](const Value&) -> VerbResult { return player_.commit_edits(); });
        add("design.discard", "Every edit dropped, the files' texts run again (the stand-in's)", Effect::reversible, {}, [this](const Value&) -> VerbResult { return player_.discard_edits(); });
    }
    ~StandIn() override {
        for (const std::string& name : added_) (void)player_.runtime().verbs().remove(name);
    }

private:
    Player&                  player_;
    std::vector<std::string> added_;
};

std::unique_ptr<Designer> make_stand_in(Player& player) { return std::make_unique<StandIn>(player); }

}  // namespace

void provide_stand_in() noexcept { provide_designer(&make_stand_in); }

void declare(const Probe& given, mlibs::cts::Against who, std::source_location at) {
    // The cases run after the caller's registration has returned: they keep their own probe (the one given is often a
    // temporary of that call).
    const auto kept = std::make_shared<const Probe>(given);
    mlibs::cts::against(
        std::move(who),
        [kept, at] {
            const std::string of(contract);
            mlibs::cts::declare({.id = "designer.sources", .contract = of, .body = [kept](Check& check) {
                                     const Probe& probe = *kept;
                                     auto app = made(probe, "sources");
                                     if (!check.that(app != nullptr, "the application is made")) return;
                                     check.that(designer_linked() && app->player().designing(), "the program links a designer, and development mode has it");
                                     const Envelope answer = invoke(app->runtime(), "design.sources");
                                     check.equal(answer.exit_code().value_or(-1), 0, "design.sources answers");
                                     const Value sources = data_of(answer);
                                     const Value* scripts = sources.get("scripts");
                                     const bool listed = scripts && scripts->list() && std::ranges::any_of(*scripts->list(), [&](const Value& script) {
                                                             return script.get("path") && script.get("path")->as_string() == probe.script && script.get("text") &&
                                                                    script.get("text")->as_string() == probe.first;
                                                         });
                                     check.that(listed, std::format("the script {} with the text it runs: {}", probe.script, answer.ndjson()));
                                 }},
                                at);
            mlibs::cts::declare({.id = "designer.edit.frame", .contract = of, .body = [kept](Check& check) {
                                     const Probe& probe = *kept;
                                     auto app = made(probe, "edit-frame");
                                     if (!check.that(app != nullptr, "the application is made")) return;
                                     const std::vector<std::uint8_t> before = app->picture();
                                     const Envelope answer = invoke(app->runtime(), "design.edit", Value{}.set("path", probe.script).set("text", probe.second));
                                     if (!check.equal(answer.exit_code().value_or(-1), 0, std::format("the edit is taken: {}", answer.ndjson()))) return;
                                     int frames = 0;
                                     for (int frame = 1; frame <= 30 && frames == 0; ++frame) {
                                         app->frame();
                                         if (app->picture() != before) frames = frame;
                                     }
                                     check.evidence("frames", std::to_string(frames));
                                     check.that(frames == 1, std::format("on screen the frame after its answer (edit to pixel within one frame), not after {}", frames));
                                     check.equal(file_text(app->player().source_file(probe.script)), probe.first, "the file untouched until committed");
                                 }},
                                at);
            mlibs::cts::declare({.id = "designer.discard", .contract = of, .body = [kept](Check& check) {
                                     const Probe& probe = *kept;
                                     auto app = made(probe, "discard");
                                     if (!check.that(app != nullptr, "the application is made")) return;
                                     const std::vector<std::uint8_t> before = app->picture();
                                     (void)invoke(app->runtime(), "design.edit", Value{}.set("path", probe.script).set("text", probe.second));
                                     app->settle();
                                     app->frame();
                                     check.that(app->picture() != before, "the edit is on screen");
                                     const Envelope answer = invoke(app->runtime(), "design.discard");
                                     check.equal(answer.exit_code().value_or(-1), 0, "design.discard answers");
                                     app->settle();
                                     app->frame();
                                     check.that(app->picture() == before, "the picture as it was");
                                     check.equal(app->player().text(probe.script).value_or(""), probe.first, "the file's text runs again");
                                     check.equal(file_text(app->player().source_file(probe.script)), probe.first, "the file as it was");
                                 }},
                                at);
            mlibs::cts::declare({.id = "designer.commit", .contract = of, .body = [kept](Check& check) {
                                     const Probe& probe = *kept;
                                     auto app = made(probe, "commit");
                                     if (!check.that(app != nullptr, "the application is made")) return;
                                     (void)invoke(app->runtime(), "design.edit", Value{}.set("path", probe.script).set("text", probe.second));
                                     const Envelope answer = invoke(app->runtime(), "design.commit");
                                     check.equal(answer.exit_code().value_or(-1), 0, std::format("design.commit answers: {}", answer.ndjson()));
                                     check.equal(file_text(app->player().source_file(probe.script)), probe.second, "the edit is the file's text");
                                     check.that(app->player().poll().empty(), "a committed text is not run twice");
                                     check.equal(app->player().text(probe.script).value_or(""), probe.second, "and it is what runs");
                                 }},
                                at);
            mlibs::cts::declare({.id = "designer.refusal", .contract = of, .body = [kept](Check& check) {
                                     const Probe& probe = *kept;
                                     auto app = made(probe, "refusal");
                                     if (!check.that(app != nullptr, "the application is made")) return;
                                     const std::vector<std::uint8_t> before = app->picture();
                                     const Envelope answer = invoke(app->runtime(), "design.edit", Value{}.set("path", probe.script).set("text", probe.broken));
                                     check.that(answer.exit_code().value_or(0) != 0, "a text that does not run is refused");
                                     const auto error = std::ranges::find_if(answer.records(), [](const auto& record) { return record.kind == spec::RecordKind::error; });
                                     const bool way_out = error != answer.records().end() && error->body.get("text") && !error->body.get("text")->as_string().empty() &&
                                                          error->body.get("hint") && !error->body.get("hint")->as_string().empty();
                                     check.that(way_out, std::format("refused saying why and the way out (`hint`): {}", answer.ndjson()));
                                     app->settle();
                                     app->frame();
                                     check.that(app->picture() == before, "what ran before is still on screen");
                                     check.equal(app->player().text(probe.script).value_or(""), probe.first, "and still runs");
                                 }},
                                at);
        },
        at);
}

}  // namespace omui::player::cts
