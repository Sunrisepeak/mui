// Live Design's history verbs (mstudio.designer:history_verbs): the agent kernel's
// operations over a design's sources, under the designer's names.
module mstudio.designer;

import std;
import omui.core;
import omui.view;
import omui.lang.ts;
import meng.agent;
import mlibs.json;

namespace mstudio::designer {

using namespace omui;  // the framework it designs with, by its names

namespace {

// A commit the kernel answered, as the design's verbs say one: its state is the semantic tree's hash.
Value design_commit(const Value& answered) {
    Value out;
    for (const std::string_view key : {"id", "message", "actor", "branch", "time", "parents", "files"})
        if (const Value* field = answered.get(key)) out.set(key, *field);
    if (const Value* state = answered.get("state")) out.set("tree", *state);
    return out;
}

}  // namespace

Value commit_value(const meng::agent::Commit& commit) {
    Value::List parents;
    for (const auto& parent : commit.parents) parents.push_back(Value(parent));
    Value::List paths;
    for (const auto& [path, object] : commit.files) paths.push_back(Value(path));
    return Value{}
        .set("id", commit.id)
        .set("message", commit.message)
        .set("actor", commit.actor)
        .set("branch", commit.branch)
        .set("time", commit.time)
        .set("tree", commit.state)
        .set("parents", Value(std::move(parents)))
        .set("files", Value(std::move(paths)));
}

Value changed_lines(std::string_view before, std::string_view after) {
    const meng::agent::LineChange change = meng::agent::changed_lines(before, after);
    return Value{}.set("line", static_cast<double>(change.line)).set("before", change.before).set("after", change.after);
}

std::expected<std::string, std::string> HistoryVerbs::Bridge::apply(const std::map<std::string, std::string>& texts, Reason reason) {
    using Kind = Runtime::DesignPresentation::Kind;
    auto applied = sources.apply(texts, reason == Reason::switch_to ? Kind::switch_to : reason == Reason::undo ? Kind::undo : Kind::edit);
    if (!applied) return std::unexpected(applied.error());
    return applied->json();
}

std::optional<std::expected<meng::agent::Merged, std::string>> HistoryVerbs::Bridge::merge(
    const std::map<std::string, std::string>& base, const std::map<std::string, std::string>& ours,
    const std::map<std::string, std::string>& theirs) {
    meng::agent::Merged out = meng::agent::merge_lines(base, ours, theirs);
    bool by_lines = false;
    const auto value = [](const std::string& text) {
        return text.empty() ? std::string("null") : meng::agent::source_json(text);
    };
    for (const auto& [path, mine] : ours) {
        const auto was = base.find(path), their = theirs.find(path);
        if (was == base.end() || their == theirs.end() || mine == was->second ||
            their->second == was->second || mine == their->second)
            continue;
        // What theirs changed, put into ours: ours is kept where both changed one place.
        const auto places = omui::lang::ts::merge_places(was->second, their->second, mine);
        if (!places) {
            by_lines = true;
            continue;
        }
        out.texts[path] = places->text;
        std::erase_if(out.conflicts,
                      [&](const meng::agent::MergeConflict& one) { return one.address == path; });
        for (const omui::lang::ts::PlaceConflict& one : places->conflicts)
            out.conflicts.push_back({.address = path,
                                     .property = one.place.said(),
                                     .base = value(one.base),
                                     .ours = value(one.theirs),
                                     .theirs = value(one.mine),
                                     .take_theirs = {}});
    }
    out.by_lines = by_lines;
    return out;
}

std::string HistoryVerbs::actor() const {
    const auto by = rt.current_invocation();
    return by ? by->actor.text() : std::string("person");
}

void HistoryVerbs::add_to(const std::function<void(std::string_view, VerbFn)>& add) {
    // One of the kernel's operations with a verb's arguments, answered as a verb answers.
    const auto run = [this](std::string_view operation, const Value& args) -> VerbResult {
        const std::string text = args.map() ? args.json() : std::string("{}");
        const auto parameters = mlibs::json::Document::parse(text, "arguments");
        if (!parameters) return std::unexpected(parameters.error().text());
        auto answer = operations.run(operation, parameters->root(), actor());
        if (!answer) return std::unexpected(answer.error());
        auto value = parse_json(*answer);
        if (!value) return std::unexpected(value.error().text());
        return std::move(*value);
    };
    add("design.history", [run](const Value& args) -> VerbResult {
        auto listed = run("history", args);
        if (!listed) return listed;
        Value::List log;
        if (const Value* commits = listed->get("log"); commits && commits->list())
            for (const Value& commit : *commits->list()) log.push_back(design_commit(commit));
        listed->set("log", Value(std::move(log)));
        return listed;
    });
    add("design.history.commit", [run](const Value& args) -> VerbResult {
        auto made = run("commit", args);
        if (!made) return made;
        return design_commit(*made);
    });
    add("design.history.branch", [run](const Value& args) { return run("branch", args); });
    add("design.history.switch", [run](const Value& args) { return run("switch", args); });
    add("design.history.diff", [run](const Value& args) { return run("diff", args); });
    add("design.history.tag", [run](const Value& args) { return run("tag", args); });
    add("design.history.offer", [run](const Value& args) { return run("offer", args); });
    // What changed, with the commit that keeps it.
    for (const std::string_view operation : {"revert", "merge"})
        add(std::format("design.history.{}", operation), [run, operation](const Value& args) -> VerbResult {
            auto done = run(operation, args);
            if (!done) return done;
            if (const Value* commit = done->get("commit")) done->set("commit", design_commit(*commit));
            return done;
        });
}

}  // namespace mstudio::designer
