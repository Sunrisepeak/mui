// The hanim command's subject `timeline`, as an agent reaches it: a timeline checked and read at a moment; a clip split, the
// file written as the edit leaves it; the edit taken back to the very bytes; a dry run that writes nothing; refusals that say
// why — every answer through the tool kernel's session, as the command line and MCP give it.
import std;
import mcpplibs.mtest;
import mlibs.json;
import openas;
import hanim.timeline;
import hanim.timeline.tool;
import meng.agent.cts;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;

namespace {

constexpr std::string_view promo = R"({"$format": "timeline@1", "timeline": {
  "rate": 30,
  "tracks": [
    {"name": "picture", "kind": "video", "clips": [
      {"name": "title", "source": "views/title.view.xdef.json", "at": "0f", "length": "3s"},
      {"name": "fight", "source": "showcase/fighting", "at": "3s", "length": "120f", "in": "10s", "speed": 0.5}
    ]},
    {"name": "music", "kind": "audio", "clips": [
      {"name": "theme", "source": "menu.ts", "at": "0s", "length": "5s", "level": 0.8}
    ]}
  ]
}})";

struct Answered {
    std::optional<mlibs::json::Document> data;
    std::string                          error;
    [[nodiscard]] mlibs::json::Node operator[](std::string_view key) const { return data->root()["data"][key]; }
};

Answered ask(agent::SubjectSession& session, const std::string& line) {
    Answered out;
    session.request(line, [&](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        expect(fatal(parsed.has_value())) << record;
        const auto kind = parsed->root()["kind"].text();
        if (kind == "error") out.error = parsed->root()["code"].text().value_or("");
        if (kind == "data" && !out.data) out.data.emplace(std::move(*parsed));
    });
    return out;
}

std::string read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

std::string quoted(const std::filesystem::path& path) {
    std::string out;
    for (const char c : path.generic_string()) out += c == '\\' || c == '"' ? std::string{'\\', c} : std::string(1, c);
    return "\"" + out + "\"";
}

// The promo with keyed properties: the title's opacity and y, the fight's opacity.
constexpr std::string_view keyed = R"({"$format": "timeline@1", "timeline": {
  "rate": 30,
  "tracks": [
    {"name": "picture", "kind": "video", "clips": [
      {"name": "title", "at": "0f", "length": "2s", "properties": [
        {"name": "opacity", "keys": [["0f", 0], ["15f", 1, "out_cubic"], ["45f", 1]]},
        {"name": "y", "keys": [["0f", 40], ["18f", 0]]}
      ]},
      {"name": "fight", "at": "2s", "length": "90f", "properties": [{"name": "opacity", "keys": [["0f", 0], ["9f", 1]]}]}
    ]}
  ]
}})";
// A fresh directory with the promo's timeline in it.
std::filesystem::path fresh(std::string_view name, std::string_view text = promo) {
    const auto directory = std::filesystem::temp_directory_path() / std::format("hanim-timeline-tool-{}", name);
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    std::ofstream(directory / "promo.timeline.xdef.json", std::ios::binary) << text;
    return directory / "promo.timeline.xdef.json";
}

}  // namespace

UTest cases{"hanim.timeline.tool", [] {
    "checked, read at a moment: its tracks and clips; what plays at 1s"_test = [] {
        const auto file = fresh("read");
        hanim::timeline::tool::Timelines timelines;
        agent::SubjectSession session({&timelines});
        const auto checked = ask(session, std::format(R"({{"op":"timeline.check","file":{}}})", quoted(file)));
        expect(fatal(checked.data.has_value())) << checked.error;
        expect(eq(checked["tracks"].size(), std::size_t{2}));
        expect(eq(checked["tracks"][0]["clips"].size(), std::size_t{2}));
        const auto now = ask(session, std::format(R"({{"op":"timeline.at","file":{},"time":"1s"}})", quoted(file)));
        expect(fatal(now.data.has_value())) << now.error;
        expect(eq(now["playing"].size(), std::size_t{2})) << "the title and the theme";
        expect(now["playing"][0]["clip"].text() == "title");
    };

    "a clip split: the file as the edit leaves it; taken back, the very bytes it had; a dry run writes nothing"_test = [] {
        const auto file = fresh("edit");
        const std::string before = read(file);
        hanim::timeline::tool::Timelines timelines;
        agent::SubjectSession session({&timelines});
        const auto dry = ask(session, std::format(R"({{"op":"timeline.edit","file":{},"edit":"split","track":0,"clip":0,"at":"1s","dry_run":true}})", quoted(file)));
        expect(fatal(dry.data.has_value())) << dry.error;
        expect(read(file) == before) << "a dry run only says";
        const auto split = ask(session, std::format(R"({{"op":"timeline.edit","file":{},"edit":"split","track":0,"clip":0,"at":"1s"}})", quoted(file)));
        expect(fatal(split.data.has_value())) << split.error;
        const auto after = ask(session, std::format(R"({{"op":"timeline.check","file":{}}})", quoted(file)));
        expect(fatal(after.data.has_value()));
        expect(eq(after["tracks"][0]["clips"].size(), std::size_t{3})) << "the title in two";
        const auto undone = ask(session, std::format(R"({{"op":"timeline.undo","file":{}}})", quoted(file)));
        expect(fatal(undone.data.has_value())) << undone.error;
        expect(read(file) == before) << "taken back to the very bytes";
        expect(!ask(session, std::format(R"({{"op":"timeline.undo","file":{}}})", quoted(file))).error.empty()) << "nothing left to take back";
    };

    "refusals say why: a clip that is not there, an edit that is not one, a time that is not one, a file that does not read"_test = [] {
        const auto file = fresh("refused");
        hanim::timeline::tool::Timelines timelines;
        agent::SubjectSession session({&timelines});
        expect(!ask(session, std::format(R"({{"op":"timeline.edit","file":{},"edit":"split","track":0,"clip":9,"at":"1s"}})", quoted(file))).error.empty());
        expect(!ask(session, std::format(R"({{"op":"timeline.edit","file":{},"edit":"fold","track":0,"clip":0}})", quoted(file))).error.empty());
        expect(!ask(session, std::format(R"({{"op":"timeline.at","file":{},"time":"soon"}})", quoted(file))).error.empty());
        std::ofstream(file, std::ios::binary) << R"({"$format": "timeline@1", "timeline": {"tracks": [{"name": "a", "kind": "vidoe"}]}})";
        expect(!ask(session, std::format(R"({{"op":"timeline.check","file":{}}})", quoted(file))).error.empty()) << "a kind of track that is not one";
    };

    // Over a directory, a designed subject: the design service's suite — structure, a clip's start written by its
    // property's request and taken back byte for byte, its sources, its time.
    meng::agent::cts::declare_design({.make = []() -> std::unique_ptr<agent::DesignSubject> {
                                          static int made = 0;
                                          // In the timeline's one written form (an edit writes the whole file so).
                                          const auto file = fresh(std::format("suite-{}", ++made));
                                          auto read_back = hanim::timeline::read_timeline(read(file), "promo.timeline.xdef.json");
                                          expect(fatal(read_back.has_value()));
                                          std::ofstream(file, std::ios::binary | std::ios::trunc) << hanim::timeline::write_timeline(*read_back);
                                          return std::make_unique<hanim::timeline::tool::Timelines>(file.parent_path());
                                      },
                                      .address = "promo/0/1",
                                      .property = "at",
                                      .value = "4",
                                      .picture = "promo"},
                                     {.subject = "hanim.timeline"});

    "over a directory: a clip's start set by its property's write is one change, undone to the very bytes; an undo after another's edit is stale"_test = [] {
        const auto file = fresh("design");
        hanim::timeline::tool::Timelines designed(file.parent_path());
        auto book = std::make_shared<agent::Changes>();
        agent::SubjectSession person({&designed}, {.actor = {openas::Kind::person, "you", {}}, .changes = book});
        agent::SubjectSession helper({&designed}, {.actor = {openas::Kind::agent, "helper", {}}, .changes = book});
        const std::string before = read(file);
        // The fight clip: tracks and clips by index, its start in seconds, written by a move.
        const Answered props = ask(person, R"({"op":"props","subject":"timeline","at":"promo/0/1"})");
        expect(fatal(props.data.has_value()));
        std::string write;
        for (const auto& property : props["properties"].items())
            if (property["name"].text() == "at") {
                expect(property["value"].number() == 3.0 && property["unit"].text() == "s") << property.dump();
                write = property["write"].dump();
            }
        expect(fatal(!write.empty()));
        const auto moved = agent::fill(write, {.value = "4.5"});
        expect(fatal(moved.has_value()));
        expect(ask(person, *moved).error.empty());
        expect(read(file) != before);
        const Answered now = ask(person, R"({"op":"props","subject":"timeline","at":"promo/0/1"})");
        for (const auto& property : now["properties"].items())
            if (property["name"].text() == "at") expect(property["value"].number() == 4.5) << property.dump();
        // Its time: each clip a span; the fight's from 4.5 s.
        const Answered time = ask(person, R"({"op":"time","subject":"timeline","at":"promo"})");
        expect(fatal(time.data.has_value()));
        expect(time["spans"].size() == 3 && time["spans"][1]["start"].number() == 4.5) << time.data->root().dump();
        // One edit, one step back: the very bytes the file had.
        expect(ask(person, R"({"op":"undo"})").error.empty());
        expect(read(file) == before) << "undone to the very bytes";
        // The person moves it again; the helper then moves the title: the person's undo would undo the helper's too.
        expect(ask(person, *moved).error.empty());
        expect(ask(helper, std::format(R"({{"op":"timeline.edit","file":"promo.timeline.xdef.json","edit":"move","track":0,"clip":0,"at_seconds":0.5}})")).error.empty());
        const Answered refused = ask(person, R"({"op":"undo"})");
        expect(!refused.error.empty()) << "refused: the file moved on since";
        const Answered title = ask(person, R"({"op":"props","subject":"timeline","at":"promo/0/0"})");
        for (const auto& property : title["properties"].items())
            if (property["name"].text() == "at") expect(property["value"].number() == 0.5) << "the helper's edit stands";
    };

    "its time in rows, a track each; a clip dragged whole keeps its length, by its beginning its end, by its end its beginning"_test = [] {
        const auto file = fresh("rows");
        hanim::timeline::tool::Timelines designed(file.parent_path());
        agent::SubjectSession person({&designed}, {.actor = {openas::Kind::person, "you", {}}});
        struct Drawn {
            double start, end;
            std::string row, write, starts, moves;
        };
        const auto fight = [&] {
            const Answered time = ask(person, R"({"op":"time","subject":"timeline","at":"promo"})");
            expect(fatal(time.data.has_value()));
            expect(time["rows"].size() >= 2 && time["rows"][0]["address"].text() == "promo/0" && time["rows"][0]["kind"].text() == "video") << time.data->root().dump();
            const auto span = time["spans"][1];
            return Drawn{*span["start"].number(), *span["end"].number(), std::string(*span["row"].text()), span["write"].dump(), span["starts"].dump(), span["moves"].dump()};
        };
        const Drawn first = fight();
        expect(first.start == 3 && first.end == 7 && first.row == "promo/0");
        expect(ask(person, *agent::fill(first.moves, {.value = "4"})).error.empty());
        const Drawn moved = fight();
        expect(moved.start == 4 && moved.end == 8);
        expect(ask(person, *agent::fill(moved.starts, {.value = "5"})).error.empty());
        const Drawn begun = fight();
        expect(begun.start == 5 && begun.end == 8);
        expect(ask(person, *agent::fill(begun.write, {.value = "2"})).error.empty());
        const Drawn ended = fight();
        expect(ended.start == 5 && ended.end == 7);
        expect(!ask(person, *agent::fill(ended.starts, {.value = "7.5"})).error.empty()) << "not past its end";
    };

    "a clip's keyed properties typed `keys` over its own time, each written by its request; two in one transaction are one undo, to the very bytes"_test = [] {
        const auto file = fresh("keys", keyed);
        hanim::timeline::tool::Timelines designed(file.parent_path());
        auto book = std::make_shared<agent::Changes>();
        agent::SubjectSession person({&designed}, {.actor = {openas::Kind::person, "you", {}}, .changes = book});
        const std::string before = read(file);
        std::map<std::string, std::string> writes;
        const Answered props = ask(person, R"({"op":"props","subject":"timeline","at":"promo/0/0"})");
        expect(fatal(props.data.has_value()));
        for (const auto& property : props["properties"].items())
            if (property["type"].text() == "keys") writes[std::string(*property["name"].text())] = property["write"].dump();
        expect(fatal(writes.size() == 2 && writes.contains("keys.opacity") && writes.contains("keys.y")));
        for (const auto& property : props["properties"].items())
            if (property["name"].text() == "keys.opacity") expect(eq(property["value"].dump(), std::string(R"([[0.0,0.0],[0.5,1.0,"out_cubic"],[1.5,1.0]])")));
        // Both moved later by a fifth of a second, together: one transaction, one edit of the history.
        expect(ask(person, R"({"op":"begin"})").error.empty());
        expect(ask(person, *agent::fill(writes["keys.opacity"], {.value = R"([[0,0],[0.7,1,"out_cubic"],[1.7,1]])"})).error.empty());
        expect(ask(person, *agent::fill(writes["keys.y"], {.value = "[[0,40],[0.8,0]]"})).error.empty());
        expect(ask(person, R"({"op":"commit"})").error.empty());
        const Answered now = ask(person, R"({"op":"props","subject":"timeline","at":"promo/0/0"})");
        for (const auto& property : now["properties"].items()) {
            if (property["name"].text() == "keys.opacity") expect(eq(property["value"].dump(), std::string(R"([[0.0,0.0],[0.7,1.0,"out_cubic"],[1.7,1.0]])")));
            if (property["name"].text() == "keys.y") expect(eq(property["value"].dump(), std::string("[[0.0,40.0],[0.8,0.0]]")));
        }
        expect(ask(person, R"({"op":"undo"})").error.empty());
        expect(read(file) == before) << "one undo: the very bytes";
        // Refused, the file as it was: keys out of order, an ease that is none, a key that is no pair.
        expect(!ask(person, *agent::fill(writes["keys.y"], {.value = "[[1,0],[0.5,1]]"})).error.empty());
        expect(!ask(person, *agent::fill(writes["keys.y"], {.value = R"([[0,0,"wobbly"],[1,1]])"})).error.empty());
        expect(!ask(person, *agent::fill(writes["keys.y"], {.value = "[[0],[1,1]]"})).error.empty());
        expect(read(file) == before);
    };

    "claim units: two agents on one track, each holding a stretch of its time; an edit reaches its clip before and after"_test = [] {
        const auto file = fresh("reach");
        hanim::timeline::tool::Timelines designed(file.parent_path());
        auto claims = std::make_shared<agent::Claims>();
        const auto now = [] { return 1.0; };
        agent::SubjectSession first({&designed}, {.actor = {openas::Kind::agent, "first", {}}, .claims = claims, .clock = now});
        agent::SubjectSession second({&designed}, {.actor = {openas::Kind::agent, "second", {}}, .claims = claims, .clock = now});
        const auto edit = [](int clip, std::string_view rest) {
            return std::format(R"({{"op":"timeline.edit","file":"promo.timeline.xdef.json","track":0,"clip":{},{}}})", clip, rest);
        };
        // The picture track's first three seconds are the first's: the title (0–3 s); the fight (3–7 s) is not in them.
        expect(ask(first, R"({"op":"claim","subject":"timeline","at":"promo/0","subtree":true,"span":[0,3],"intent":"the opening"})").error.empty());
        expect(ask(second, edit(1, R"("edit":"move","at_seconds":4)")).error.empty()) << "the fight moved later, outside the first's stretch";
        expect(eq(ask(second, edit(0, R"("edit":"trim","at_seconds":0,"length_seconds":2)")).error, std::string("refused"))) << "the title is held";
        // The second holds 6–10 s of the same track beside it; the fight (now 4–8 s) moved back to 2 s reaches 2–8 s: held.
        expect(ask(second, R"({"op":"claim","subject":"timeline","at":"promo/0","subtree":true,"span":[6,10]})").error.empty()) << "a stretch apart stands beside";
        expect(eq(ask(first, edit(1, R"("edit":"move","at_seconds":2)")).error, std::string("refused"))) << "the move reaches into both";
        expect(eq(ask(second, R"({"op":"claim","subject":"timeline","at":"promo/0","subtree":true,"span":[2,4]})").error, std::string("refused")));
    };
}};
