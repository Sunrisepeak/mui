// The hanim command's subject `rig` (HX7), as an agent reaches it: a rig checked and posed at moments of a clip (the
// IK reaching its target, the same answer in any order); over a directory a designed subject — the design service's
// suite, a bone's length written by its property's request and taken back to the very bytes, a key inserted into a
// track, an edit that would not read refused whole, its time the clips and their keys, its picture the pose with the
// mask cutting the arm.
import std;
import mcpplibs.mtest;
import mlibs.json;
import openas;
import hanim.rig.tool;
import meng.agent.cts;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;

namespace {

const std::filesystem::path examples = std::filesystem::path(__FILE__).parent_path().parent_path() / "examples";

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
        if (kind == "error") out.error = parsed->root()["code"].text().value_or("") + ": " + parsed->root()["text"].text().value_or("");
        if (kind == "data" && !out.data) out.data.emplace(std::move(*parsed));
    });
    return out;
}

std::string read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

// A fresh directory with the arm's rig in it.
std::filesystem::path fresh(std::string_view name) {
    const auto directory = std::filesystem::temp_directory_path() / "hanim-rig-tool" / name;
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    std::filesystem::copy_file(examples / "arm.rig.xdef.json", directory / "arm.rig.xdef.json");
    return directory;
}

}  // namespace

UTest cases{"hanim.rig.tool", [] {
    "checked and posed: the bones as a tree, the IK at its target over the clip, the mask before what it cuts, the same answer in any order"_test = [] {
        const auto directory = fresh("check");
        hanim::rig::tool::Rigs rigs(directory);
        agent::SubjectSession session({&rigs});
        const Answered checked = ask(session, R"({"op":"rig.check","file":"arm.rig.xdef.json"})");
        expect(fatal(checked.data.has_value())) << checked.error;
        expect(checked["bones"].size() == 1 && checked["bones"][0]["bones"].size() == 2) << "root, with upper and target under it: " << checked.data->root().dump();
        expect(checked["slots"].size() == 4 && checked["clips"][0]["name"].text() == "wave" && checked["pictures"].size() == 3) << checked.data->root().dump();
        for (const double time : {0.0, 0.25, 0.5, 0.75, 1.0}) {
            const Answered at = ask(session, std::format(R"({{"op":"rig.at","file":"arm.rig.xdef.json","clip":"wave","time":{}}})", time));
            expect(fatal(at.data.has_value())) << at.error;
            expect(at["ik"][0]["apart"].number().value_or(1) < 0.01) << "the hand reaches the target at " << time << ": " << at["ik"].dump();
            const auto drawn = at["drawn"].items();
            expect(fatal(drawn.size() == 4));
            expect(drawn[1]["kind"].text() == "mask" && drawn[3]["ends_mask"].boolean() == true) << at["drawn"].dump();
        }
        const Answered middle = ask(session, R"({"op":"rig.at","file":"arm.rig.xdef.json","clip":"wave","time":0.5})");
        const Answered start = ask(session, R"({"op":"rig.at","file":"arm.rig.xdef.json","clip":"wave","time":0})");
        const Answered again = ask(session, R"({"op":"rig.at","file":"arm.rig.xdef.json","clip":"wave","time":0.5})");
        expect(middle.data && again.data && middle.data->root()["data"].dump() == again.data->root()["data"].dump()) << "a pose is a function of its moment";
        expect(start.data && start["bones"][3]["at"].dump() == "[60.0,20.0]") << "the target at setup: " << (start.data ? start["bones"].dump() : start.error);
        // A clip the rig has not: refused with the ones it has.
        const Answered missing = ask(session, R"({"op":"rig.at","file":"arm.rig.xdef.json","clip":"walk"})");
        expect(missing.error.contains("`wave`")) << missing.error;
    };

    // The design service's suite: structure, a bone's length written by its property's request and taken back byte for
    // byte, its sources, its time, its picture.
    meng::agent::cts::declare_design({.make = []() -> std::unique_ptr<agent::DesignSubject> {
                                          static int made = 0;
                                          return std::make_unique<hanim::rig::tool::Rigs>(fresh(std::format("suite-{}", ++made)));
                                      },
                                      .address = "arm/bones/lower",
                                      .property = "length",
                                      .value = "30",
                                      .picture = "arm",
                                      // The setup pose's frame starts at the card's corner (−50, 55) less 8: the card at (−40, −40).
                                      .x = 18,
                                      .y = 103,
                                      .time = 0,
                                      .drawn = "arm/skins/default/0"},
                                     {.subject = "hanim.rig"});

    "designed: a length set by its property's write and undone to the bytes; a key inserted; a broken edit refused; the clips' time; the pose drawn"_test = [] {
        const auto directory = fresh("design");
        const auto file = directory / "arm.rig.xdef.json";
        hanim::rig::tool::Rigs rigs(directory);
        auto book = std::make_shared<agent::Changes>();
        agent::SubjectSession person({&rigs}, {.actor = {openas::Kind::person, "you", {}}, .changes = book});
        const std::string before = read(file);
        const Answered tree = ask(person, R"({"op":"tree","subject":"rig","depth":4})");
        expect(fatal(tree.data.has_value())) << tree.error;
        expect(tree.data->root().dump().contains("arm/skins/default/1")) << "a skin's attachments are its nodes";
        const Answered props = ask(person, R"({"op":"props","subject":"rig","at":"arm/bones/lower"})");
        expect(fatal(props.data.has_value())) << props.error;
        std::string write;
        for (const auto& property : props["properties"].items())
            if (property["name"].text() == "length") {
                expect(property["value"].number() == 36.0) << property.dump();
                write = property["write"].dump();
            }
        expect(fatal(!write.empty()));
        const auto filled = agent::fill(write, {.value = "30"});
        expect(fatal(filled.has_value()));
        expect(ask(person, *filled).error.empty());
        expect(read(file).contains(R"("length": 30)")) << "the text changed there alone";
        expect(ask(person, R"({"op":"undo"})").error.empty());
        expect(read(file) == before) << "undone to the very bytes";
        // A mask's properties: where it ends, which side shows.
        const Answered mask = ask(person, R"({"op":"props","subject":"rig","at":"arm/skins/default/1"})");
        expect(fatal(mask.data.has_value())) << mask.error;
        expect(mask.data->root().dump().contains(R"("mask/until")")) << mask.data->root().dump();
        // A key into the target's track, by its node: in time order it reads.
        const Answered key = ask(person, R"({"op":"rig.insert","node":"arm/clips/wave/bones/0","index":2,"value":{"time":0.75,"value":[-10,14]}})");
        expect(key.error.empty()) << key.error;
        // One out of order: refused whole, the file as it was.
        const std::string kept = read(file);
        const Answered broken = ask(person, R"({"op":"rig.insert","node":"arm/clips/wave/bones/0","index":0,"value":{"time":0.9,"value":[0,0]}})");
        expect(!broken.error.empty() && broken.error.contains("time order")) << broken.error;
        expect(read(file) == kept);
        // A slot on a bone the rig has not: refused, with the bones it has.
        const Answered stray = ask(person, R"({"op":"rig.set","node":"arm/slots/hand","property":"bone","value":"foot"})");
        expect(stray.error.contains("no bone") && read(file) == kept) << stray.error;
        // Its time: the clip's second; the target's track a span from its first key to its last, a marker a key.
        const Answered rig_time = ask(person, R"({"op":"time","subject":"rig","at":"arm"})");
        expect(fatal(rig_time.data.has_value())) << rig_time.error;
        expect(rig_time["spans"].size() == 1 && rig_time["spans"][0]["address"].text() == "arm/clips/wave") << rig_time.data->root().dump();
        const Answered clip_time = ask(person, R"({"op":"time","subject":"rig","at":"arm/clips/wave"})");
        expect(fatal(clip_time.data.has_value())) << clip_time.error;
        expect(clip_time["duration"].number() == 1.0 && clip_time["markers"].size() == 6) << clip_time.data->root().dump();
        // Its picture: the pose at the clip's middle, framed by where the clip goes.
        const Answered picture = ask(person, R"({"op":"preview","subject":"rig","at":"arm/clips/wave","time":0.5,"scale":2})");
        expect(fatal(picture.data.has_value())) << picture.error;
        expect(picture["width"].integer().value_or(0) > 200 && picture["height"].integer().value_or(0) > 150) << picture.data->root().dump().substr(0, 200);
    };
}};
