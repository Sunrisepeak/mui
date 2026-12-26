// A project's history (the plan 2026-12-21's CO1): the subject `project` over two domains, a poster and a replay — their
// sources as one; texts put in over both, all or none, each put back by the session's `undo` to the byte; a commit
// holds both, a branch goes its own way, and a merge takes what each side changed apart as each domain knows its
// structure, naming the place both changed; a participant's offline edits offered as a branch and taken in; a source
// another has changed since is not put back over; a domain that is not served keeps what the commit has of it.
import std;
import mstudio;
import meng.agent;
import meng.agent.cts;
import openas;
import mlibs.json;
import mcpplibs.mtest;
import mcpplibs.os;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;

namespace {

struct Reply {
    std::string data, code, text, next;
    bool done = false;
    [[nodiscard]] std::string member(std::string_view name) const {
        auto parsed = mlibs::json::Document::parse(data, "data");
        return parsed ? parsed->root()[name].text().value_or("") : std::string();
    }
};
Reply ask(agent::Session& session, std::string_view line) {
    Reply out;
    session.request(line, [&](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const auto root = parsed->root();
        const auto kind = root["kind"].text().value_or("");
        if (kind == "data" && out.data.empty()) out.data = root["data"].dump();
        if (kind == "error") {
            out.code = root["code"].text().value_or("");
            out.text = root["text"].text().value_or("");
        }
        if (root["next"]) out.next = root["next"].dump();
        if (kind == "result") out.done = root["exitCode"].integer() == 0;
    });
    return out;
}

// A project of two domains, its history beside them.
struct Held {
    std::filesystem::path root;
    agent::cts::Poster poster;
    std::unique_ptr<mstudio::ReplayDesign> replay;
    bool with_replay = true;
    std::unique_ptr<mstudio::ProjectHistory> project;
    explicit Held(std::string_view test) : root(temp_dir() / std::string(test)) {
        std::error_code error;
        std::filesystem::remove_all(root, error);
        std::filesystem::create_directories(root, error);
        agent::Replay steps{.doc = "How the page was designed.", .subject = "org.openmui.page", .branch = "main", .steps = {}};
        for (int index = 1; index <= 3; ++index)
            steps.steps.push_back({.caption = std::format("step {}", index), .actor = "agent:designer", .seconds = 1.5, .texts = {{"app/main.ts", std::format("export const step = {};\n", index)}},
                                   .node = std::format("node{}", index)});
        expect(fatal(mcpplibs::os::fs::write_atomic(root / "main.replay.xdef.json", agent::write_replay(steps)).has_value()));
        auto opened = mstudio::ReplayDesign::open(root / "main.replay.xdef.json");
        expect(fatal(opened.has_value()));
        replay = std::move(*opened);
        project = std::make_unique<mstudio::ProjectHistory>([this] { return subjects(false); }, root / ".mstudio" / "history");
    }
    std::vector<agent::Subject*> subjects(bool all = true) {
        std::vector<agent::Subject*> out{&poster};
        if (with_replay) out.push_back(replay.get());
        if (all) out.push_back(project.get());
        return out;
    }
    std::map<std::string, std::string> texts() { return project->sources()->texts(); }
};

}  // namespace

static UTest cases{"mstudio.project_history", [] {
    "the domains' sources as one: put in over both, all or none, and put back by undo to the byte; over a source another has changed since, refused"_test = [] {
        Held held("project-edit");
        agent::SubjectSession session(held.subjects(), {.actor = {openas::Kind::agent, "helper", {}}});
        const auto before = held.texts();
        expect(fatal(before.contains("poster/poster.json") && before.contains("replay/main.replay.xdef.json") && before.size() == 2u));
        const Reply sources = ask(session, R"({"op":"sources","subject":"project"})");
        expect(sources.done && sources.data.contains(R"("poster/poster.json":)") && !sources.member("state").empty()) << sources.data;

        // Both changed elsewhere, and put in here at once.
        std::string poster = before.at("poster/poster.json"), replay = before.at("replay/main.replay.xdef.json");
        const auto sun = poster.find("sun");
        const auto fill = poster.find("#", sun);
        expect(fatal(sun != std::string::npos && fill != std::string::npos));
        poster.replace(fill, 7, "#123456");
        replay.replace(replay.find("step 2"), 6, "the second");
        const auto edit = [](std::string_view a, std::string_view b, std::string_view more = {}) {
            return std::format(R"({{"op":"project.edit","texts":{{"poster/poster.json":{},"replay/main.replay.xdef.json":{}}}{}}})", agent::json_text(a), agent::json_text(b), more);
        };
        const Reply refused = ask(session, edit(poster, "{ no replay"));
        expect(!refused.done && refused.text.contains("replay") && held.texts() == before) << refused.code << " " << refused.text;
        const Reply put = ask(session, edit(poster, replay));
        expect(fatal(put.done)) << put.code << " " << put.text;
        expect(held.texts() != before && held.replay->replay().steps[1].caption == "the second" && put.data.contains("\"hashes\"")) << put.data;
        expect(ask(session, R"({"op":"undo"})").done && held.texts() == before);

        // One stretch of one, found where it is: the rest as it was, the lines it changed named, taken back by undo.
        const Reply stretch = ask(session, R"({"op":"project.edit","texts":{"replay/main.replay.xdef.json":{"find":"step 2","put":"the second"}}})");
        expect(fatal(stretch.done)) << stretch.code << " " << stretch.text;
        expect(held.replay->replay().steps[1].caption == "the second" && held.texts().at("poster/poster.json") == before.at("poster/poster.json"));
        expect(stretch.data.contains(R"("lines":{"replay/main.replay.xdef.json":[)")) << stretch.data;
        expect(ask(session, R"({"op":"undo"})").done && held.texts() == before);
        const Reply missing = ask(session, R"({"op":"project.edit","texts":{"replay/main.replay.xdef.json":{"find":"step 9","put":"the ninth"}}})");
        expect(!missing.done && missing.text.contains("replay/main.replay.xdef.json") && missing.text.contains("not in it") && held.texts() == before) << missing.text;

        // Another edits one of them after it was put in: taken back, theirs would be lost, so it is refused.
        expect(ask(session, edit(poster, replay)).done);
        agent::SubjectSession other(held.subjects(), {.actor = {openas::Kind::agent, "other", {}}});
        expect(ask(other, R"({"op":"poster.set","at":"ground/house","property":"fill","value":"#3366ff"})").done);
        const auto theirs = held.texts();
        const Reply late = ask(session, R"({"op":"undo"})");
        expect(!late.done && late.text.contains("changed since") && held.texts() == theirs) << late.code << " " << late.text;
        const Reply nowhere = ask(session, R"({"op":"project.edit","texts":{"garden/rose.json":"{}"}})");
        expect(!nowhere.done && nowhere.text.contains("garden") && held.texts() == theirs) << nowhere.text;
    };

    "a commit holds both, a branch goes its own way, a merge takes what each changed apart and names what both did; a switch taken back with what it dropped"_test = [] {
        Held held("project-merge");
        agent::SubjectSession session(held.subjects(), {.actor = {openas::Kind::person, "ana", {}}});
        const Reply first = ask(session, R"({"op":"project.history.commit","message":"as it began"})");
        expect(fatal(first.done)) << first.text;
        expect(ask(session, R"({"op":"project.history.branch","name":"softer"})").done && ask(session, R"({"op":"project.history.switch","to":"softer"})").done);
        expect(ask(session, R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#ffcc00"})").done);
        expect(ask(session, R"({"op":"project.history.commit","message":"a warmer sun"})").done);
        expect(ask(session, R"({"op":"project.history.switch","to":"main"})").done);
        const std::string changed = ask(session, R"({"op":"project.history","branch":"softer"})").data;
        expect(changed.contains(R"("changed":["poster/poster.json"])") && changed.contains(R"("head":"main")") && changed.contains(R"("uncommitted":false)")) << changed;
        // Here meanwhile: the other domain, and another shape.
        expect(ask(session, R"({"op":"replay.set","step":1,"caption":"the start"})").done);
        expect(ask(session, R"({"op":"poster.set","at":"ground/house","property":"fill","value":"#112233"})").done);

        // Not committed: a switch says so; forced, it drops them, and its undo has them again.
        const auto dirty = held.texts();
        const Reply kept = ask(session, R"({"op":"project.history.switch","to":"softer"})");
        expect(!kept.done && kept.text.contains("project.history.commit") && held.texts() == dirty) << kept.text;
        expect(ask(session, R"({"op":"project.history.switch","to":"softer","force":true})").done && held.texts() != dirty);
        expect(ask(session, R"({"op":"undo"})").done && held.texts() == dirty);
        const std::string back = ask(session, R"({"op":"project.history"})").data;
        expect(back.contains(R"("head":"main")") && back.contains(R"("uncommitted":true)")) << back;

        expect(ask(session, R"({"op":"project.history.commit","message":"the start, a darker house"})").done);
        const auto ours = held.texts();
        const Reply merged = ask(session, R"({"op":"project.history.merge","from":"softer"})");
        expect(fatal(merged.done)) << merged.code << " " << merged.text;
        const std::string poster = held.texts().at("poster/poster.json");
        expect(poster.contains("#ffcc00") && poster.contains("#112233") && held.replay->replay().steps[0].caption == "the start") << poster;
        expect(ask(session, R"({"op":"undo"})").done && held.texts() == ours);

        // The same place on both sides: nothing merged, the place named with the request that takes theirs.
        expect(ask(session, R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#aa0000"})").done);
        expect(ask(session, R"({"op":"project.history.commit","message":"a redder sun"})").done);
        const auto red = held.texts();
        const Reply apart = ask(session, R"({"op":"project.history.merge","from":"softer"})");
        expect(!apart.done && apart.code == "conflict" && apart.text.contains("poster/sky/sun") && apart.next.contains("poster.set") && held.texts() == red) << apart.text << apart.next;
        const Reply settled = ask(session, R"({"op":"project.history.merge","from":"softer","keep":[{"address":"poster/sky/sun","property":"fill"}]})");
        expect(settled.done && held.texts().at("poster/poster.json").contains("#aa0000")) << settled.code << " " << settled.text;
    };

    "edits made offline come back as a branch at the commit they were made from, and a merge takes them in; a domain not served keeps what the commit has"_test = [] {
        Held held("project-offer");
        agent::SubjectSession session(held.subjects(), {.actor = {openas::Kind::person, "ana", {}}});
        const Reply left = ask(session, R"({"op":"project.history.commit","message":"when ben left"})");
        expect(fatal(left.done));
        auto offline = held.texts();
        std::string& replay = offline.at("replay/main.replay.xdef.json");
        replay.replace(replay.find("step 3"), 6, "the last");
        expect(ask(session, R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#ffcc00"})").done && ask(session, R"({"op":"project.history.commit","message":"meanwhile"})").done);
        const auto here = held.texts();

        agent::SubjectSession ben(held.subjects(), {.actor = {openas::Kind::person, "ben", {}}});
        std::string texts;
        for (const auto& [path, text] : offline) texts += std::format("{}{}:{}", texts.empty() ? "" : ",", agent::json_text(path), agent::json_text(text));
        const Reply offered = ask(ben, std::format(R"({{"op":"project.history.offer","base":"{}","texts":{{{}}},"name":"train"}})", left.member("id"), texts));
        expect(fatal(offered.done)) << offered.code << " " << offered.text;
        expect(held.texts() == here && offered.member("branch") == "offline/person-ben/train") << offered.data;
        const Reply merged = ask(session, R"({"op":"project.history.merge","from":"offline/person-ben/train"})");
        expect(fatal(merged.done)) << merged.code << " " << merged.text;
        expect(held.replay->replay().steps[2].caption == "the last" && held.texts().at("poster/poster.json").contains("#ffcc00"));

        // The replay's plugin off: its source stays in the project as committed, and what would change it is refused.
        held.with_replay = false;
        agent::SubjectSession fewer(held.subjects(), {.actor = {openas::Kind::person, "ana", {}}});
        expect(held.texts().contains("replay/main.replay.xdef.json"));
        expect(ask(fewer, R"({"op":"project.history"})").data.contains(R"("uncommitted":false)"));
        const Reply without = ask(fewer, R"({"op":"project.history.switch","to":"main~1"})");
        expect(!without.done && without.text.contains("no domain `replay` is served")) << without.text;
        expect(ask(fewer, R"({"op":"poster.set","at":"sky/sun","property":"x","value":40})").done && ask(fewer, R"({"op":"project.history.commit","message":"without the replay"})").done);
        expect(held.texts().at("replay/main.replay.xdef.json").contains("the last"));
    };
}};
