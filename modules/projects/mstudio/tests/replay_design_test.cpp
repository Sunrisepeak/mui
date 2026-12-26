// A replay as a designed subject (the plan 2026-12-21's ED5 (2)(3)): the subject `replay` over a replay@1 file — its
// steps as the structure's nodes, a step's caption and time on screen as properties written by the request the facet
// names, the steps' spans as its time; a step moved, steps cut and put back, captions and the pace written, each
// taken back by the session's `undo` to the file's bytes; the owner's picture as its preview and the owner's film.
import std;
import mstudio;
import meng.agent;
import openas;
import mlibs.json;
import mcpplibs.mtest;
import mcpplibs.os;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;

namespace {

struct Reply {
    std::string data, code, text;
    bool done = false;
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
        if (kind == "result") out.done = root["exitCode"].integer() == 0;
    });
    return out;
}

// Four steps of a design, each the text of `app/main.ts` then.
std::filesystem::path written(std::string_view test) {
    const auto root = temp_dir() / std::string(test);
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    agent::Replay replay{.doc = "How the page was designed.", .subject = "org.openmui.page", .branch = "main", .steps = {}};
    for (int index = 1; index <= 4; ++index)
        replay.steps.push_back({.caption = std::format("{}/4 · step {}", index, index), .actor = index % 2 ? "agent:designer" : "person:ana", .seconds = 1.5,
                                .texts = {{"app/main.ts", std::format("export const step = {};\n", index)}}, .node = std::format("node{}", index)});
    const auto file = root / "main.replay.xdef.json";
    expect(fatal(mcpplibs::os::fs::write_atomic(file, agent::write_replay(replay)).has_value()));
    return file;
}

std::string read(const std::filesystem::path& file) { return mcpplibs::os::fs::read(file).value_or(""); }

std::vector<std::string> captions(const mstudio::ReplayDesign& design) {
    std::vector<std::string> out;
    for (const auto& step : design.replay().steps) out.push_back(step.caption);
    return out;
}

}  // namespace

static UTest cases{"mstudio.replay_design", [] {
    "its steps as nodes, a step's caption and time as properties written by the request they name, its spans as time; undone to the byte"_test = [] {
        const auto file = written("replay-design-props");
        const std::string before = read(file);
        auto design = mstudio::ReplayDesign::open(file);
        expect(fatal(design.has_value())) << (design ? "" : design.error());
        agent::SubjectSession agent_session({design->get()}, {.actor = {openas::Kind::agent, "editor", {}}});
        const Reply tree = ask(agent_session, R"({"op":"tree","subject":"replay"})");
        expect(tree.data.contains(R"("address":"1","kind":"step","label":"1/4 · step 1")") && tree.data.contains(R"("address":"4")")) << tree.data;
        const Reply props = ask(agent_session, R"({"op":"props","subject":"replay","at":"2"})");
        auto parsed = mlibs::json::Document::parse(props.data, "props");
        expect(fatal(props.done && parsed.has_value())) << props.text;
        std::string write = parsed->root()["properties"][0]["write"].dump();
        expect(parsed->root()["properties"][0]["name"].text() == "caption") << props.data;
        write.replace(write.find(R"({"$value":{}})"), 13, R"("The heading arrives")");
        expect(fatal(ask(agent_session, write).done));
        expect(design->get()->replay().steps[1].caption == "The heading arrives");
        // Its time: the steps one after another, each span written by its time on screen.
        const Reply timed = ask(agent_session, R"({"op":"time","subject":"replay"})");
        expect(timed.data.contains(R"("duration":6)") && timed.data.contains(R"("address":"2","label":"The heading arrives","start":1.5,"end":3)")) << timed.data;
        expect(ask(agent_session, R"({"op":"replay.set","step":2,"seconds":3})").done);
        expect(eq(design->get()->starts().back(), 7.5));
        expect(ask(agent_session, R"({"op":"undo"})").done);
        expect(ask(agent_session, R"({"op":"undo"})").done);
        expect(read(file) == before) << "taken back to the byte";
        const Reply refused = ask(agent_session, R"({"op":"replay.set","step":2,"seconds":90})");
        expect(refused.code == "invalid-argument" && refused.text.contains("0.1 … 30")) << refused.text;
    };

    "reordered, cut and put back, paced: each answer's undo, and the bytes back at the end"_test = [] {
        const auto file = written("replay-design-edit");
        const std::string before = read(file);
        auto design = mstudio::ReplayDesign::open(file);
        expect(fatal(design.has_value()));
        agent::SubjectSession person({design->get()}, {.actor = {openas::Kind::person, "ana", {}}});
        expect(ask(person, R"({"op":"replay.move","step":3,"to":1})").done);
        expect(captions(**design) == std::vector<std::string>{"3/4 · step 3", "1/4 · step 1", "2/4 · step 2", "4/4 · step 4"});
        const Reply cut = ask(person, R"({"op":"replay.cut","step":2,"through":3})");
        expect(cut.done && cut.data.contains(R"("cut":2,"steps":2)")) << cut.data << cut.text;
        expect(captions(**design) == std::vector<std::string>{"3/4 · step 3", "4/4 · step 4"});
        const Reply all = ask(person, R"({"op":"replay.cut","step":1,"through":2})");
        expect(all.code == "invalid-argument" && all.text.contains("one step at least")) << all.text;
        expect(ask(person, R"({"op":"replay.pace","scale":0.5})").done);
        expect(eq(design->get()->starts().back(), 1.5));
        const Reply listed = ask(person, R"({"op":"replay.steps"})");
        expect(listed.data.contains(R"("step":2,"caption":"4/4 · step 4","actor":"person:ana","seconds":0.75,"start":0.75,"node":"node4","sources":["app/main.ts"])"))
            << listed.data;
        // Undone in turn: the pace, the cut (the steps put back in place, their texts too), the move.
        expect(ask(person, R"({"op":"undo"})").done);
        expect(ask(person, R"({"op":"undo"})").done);
        expect(captions(**design) == std::vector<std::string>{"3/4 · step 3", "1/4 · step 1", "2/4 · step 2", "4/4 · step 4"});
        expect(design->get()->replay().steps[1].texts.at("app/main.ts") == "export const step = 1;\n");
        expect(ask(person, R"({"op":"undo"})").done);
        expect(read(file) == before) << "taken back to the byte";
        // On record: the person's changes, by step.
        const Reply facts = ask(person, R"({"op":"log","subject":"replay"})");
        expect(facts.data.contains(R"("operation":"replay.move")") && facts.data.contains(R"("operation":"replay.cut")")) << facts.data;
    };

    "the owner's picture is its preview at a moment, and the owner films it; without an owner it says who films it"_test = [] {
        const auto file = written("replay-design-owner");
        {
            auto bare = mstudio::ReplayDesign::open(file);
            expect(fatal(bare.has_value()));
            expect(!bare->get()->facets().preview);
            agent::SubjectSession session({bare->get()}, {.actor = {openas::Kind::agent, "editor", {}}});
            const Reply refused = ask(session, R"({"op":"replay.film"})");
            expect(refused.code == "not-found" && refused.text.contains("films it as the page plays it")) << refused.text;
        }
        // The owner: a step's picture a pixel whose red is its number; a film one frame a step.
        std::vector<std::string> filmed;
        mstudio::ReplayOwner owner{
            .picture =
                [](const agent::Replay& replay, double time, double scale) -> std::expected<agent::Picture, std::string> {
                    (void)scale;
                    double start = 0;
                    std::size_t step = 0;
                    while (step + 1 < replay.steps.size() && time >= start + replay.steps[step].seconds) start += replay.steps[step++].seconds;
                    const char red = static_cast<char>(std::stoi(replay.steps[step].texts.at("app/main.ts").substr(20)));
                    return agent::Picture{.format = std::string(agent::rgba8), .width = 1, .height = 1, .bytes = std::string{red, 0, 0, '\xff'}};
                },
            .film =
                [&filmed](const agent::Replay& replay, const std::filesystem::path& out, int fps) -> std::expected<std::string, std::string> {
                    for (const auto& step : replay.steps) filmed.push_back(step.caption);
                    return std::format(R"({{"frames":{},"out":{}}})", replay.steps.size() * static_cast<std::size_t>(fps), agent::json_text(mcpplibs::os::fs::utf8(out)));
                }};
        auto design = mstudio::ReplayDesign::open(file, owner);
        expect(fatal(design.has_value()));
        agent::SubjectSession session({design->get()}, {.actor = {openas::Kind::agent, "editor", {}}});
        expect(ask(session, R"({"op":"replay.move","step":4,"to":1})").done);
        const Reply first = ask(session, R"({"op":"preview","subject":"replay","time":0.2})");
        const Reply third = ask(session, R"({"op":"preview","subject":"replay","time":3.4})");
        expect(first.done && third.done && first.data != third.data) << first.text << third.text;
        const auto picture = design->get()->preview({.at = {}, .asset = {}, .time = 3.4, .format = {}, .scale = 1});
        expect(fatal(picture.has_value()));
        expect(eq(static_cast<int>(picture->bytes[0]), 2)) << "at 3.4 s the third step, which was the second";
        const Reply film = ask(session, R"({"op":"replay.film","fps":10})");
        expect(film.done && film.data.contains(R"("frames":40)") && film.data.contains("main.film")) << film.data << film.text;
        expect(filmed.front() == "4/4 · step 4") << "the owner films the replay as edited";
    };

    "an annotation on a step follows it as the steps are reordered and cut"_test = [] {
        const auto file = written("replay-design-annotated");
        auto design = mstudio::ReplayDesign::open(file);
        expect(fatal(design.has_value()));
        agent::SubjectSession person({design->get()}, {.actor = {openas::Kind::person, "ana", {}}});
        expect(fatal(ask(person, R"({"op":"annotate","subject":"replay","at":"3","text":"this step first"})").done));
        expect(ask(person, R"({"op":"replay.move","step":3,"to":1})").done);
        expect(ask(person, R"({"op":"annotations"})").data.contains(R"("address":"1")")) << "moved with its step";
        expect(ask(person, R"({"op":"replay.cut","step":1})").done);
        const std::string detached = ask(person, R"({"op":"annotations"})").data;
        expect(detached.contains(R"("address":"1")") && detached.contains(R"("detached":true)")) << detached;
        expect(ask(person, R"({"op":"undo"})").done);
        expect(ask(person, R"({"op":"annotations"})").data.contains(R"("detached":false)")) << "its step put back: attached again";
    };
}};
