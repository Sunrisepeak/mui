// The subject `part` through the session an agent has: the catalog's own task played — a four-hole plate drawn, the pitch
// measured, the thickness changed, written out — and its acceptance (D-417): a dimension changed and everything follows,
// faces keeping their names; areas and volumes to 10⁻⁹ of their closed forms; a contradiction refused by number and an open
// outline told; every change taken back byte for byte; dragging a point; and the design service's and the sources' suites.
import std;
import meng.agent;
import meng.agent.cts;
import mlibs.json;
import mlibs.testing;
import mstudio.part;
import openas;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace contract = meng::agent::cts;
namespace part = mstudio::part;

namespace {

constexpr double pi = std::numbers::pi;

struct Answered {
    std::optional<mlibs::json::Document> data;
    std::string                          error, text;
    [[nodiscard]] mlibs::json::Node operator[](std::string_view key) const { return data->root()["data"][key]; }
};
Answered ask(agent::Session& session, std::string_view line) {
    Answered out;
    session.request(line, [&](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        expect(fatal(parsed.has_value())) << record;
        const auto kind = parsed->root()["kind"].text();
        if (kind == "error") out.error = parsed->root()["code"].text().value_or(""), out.text = record;
        if (kind == "data" && !out.data) {
            out.text = record;
            out.data.emplace(std::move(*parsed));
        }
    });
    return out;
}
Answered told(agent::Session& session, std::string_view line, std::source_location at = std::source_location::current()) {
    Answered out = ask(session, line);
    expect(fatal(out.data.has_value() && out.error.empty()), at) << line << " → " << out.text;
    return out;
}

std::filesystem::path project() {
    static const std::filesystem::path root = mlibs::testing::scratch_dir("mstudio-part");
    static int made = 0;
    const std::filesystem::path out = root / std::format("project-{}", made++);
    std::filesystem::remove_all(out);
    std::filesystem::create_directories(out);
    std::ofstream(out / "mcpp.toml") << "[package]\nname = \"parts\"\nversion = \"0.1.0\"\n";
    return out;
}
std::string read_file(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
bool close_to(double value, double wanted, double share = 1e-9) { return std::abs(value - wanted) <= share * std::max(1.0, std::abs(wanted)); }

// The catalog's four-hole plate, as its task is played.
void plate(agent::Session& session) {
    told(session, R"({"op":"part.make","part":"plate","thickness":6})");
    told(session, R"({"op":"part.draw","part":"plate","shape":"rectangle","at":[0,0],"size":[120,80]})");
    told(session, R"({"op":"part.draw","part":"plate","shape":"disc","at":[[10,10],[110,10],[110,70],[10,70]],"radius":4,"how":"subtract","name":"hole"})");
}

}  // namespace

static UTest cases{"mstudio.part service", [] {

    "the catalog's task: a four-hole plate drawn, its pitch measured, thinner, written out"_test = [] {
        const auto directory = project();
        part::Parts parts(directory);
        agent::SubjectSession session({&parts});
        for (const auto& task : parts.guide().tasks) {
            expect(eq(task.name, std::string_view("four-hole-plate")));
            for (const auto& step : task.steps) told(session, step);
        }
        const auto measured = told(session, R"({"op":"part.measure","part":"plate","face":"hole-1","to":"hole-2"})");
        expect(close_to(*measured["between_middles"].number(), 100) && close_to(*measured["distance"].number(), 92)) << measured.text;
        const double face = 120 * 80 - 4 * pi * 16;
        expect(close_to(*measured["area"].number(), face) && close_to(*measured["volume"].number(), 3 * face)) << measured.text;
        expect(std::filesystem::file_size(directory / "out" / "plate.stl") > 84u);
        const auto read = told(session, R"({"op":"part.read","part":"plate"})");
        std::set<std::string> faces;
        for (const auto& each : read["faces"].items()) faces.insert(each.text().value_or(""));
        expect(faces == std::set<std::string>{"top", "bottom", "lower", "right", "upper", "left", "hole-1", "hole-2", "hole-3", "hole-4"});
        expect(eq(*read["freedom"].integer(), std::int64_t{0})) << read.text;
        // The file alone is the part: read again from disk, the same answers.
        part::Parts again(directory);
        agent::SubjectSession fresh({&again});
        expect(close_to(*told(fresh, R"({"op":"part.measure","part":"plate"})")["area"].number(), face));
    };

    "a dimension changed: the outline, the solid and the measures follow, each face keeps its name; undone byte for byte"_test = [] {
        const auto directory = project();
        part::Parts parts(directory);
        agent::SubjectSession session({&parts});
        plate(session);
        const std::string before = read_file(directory / "data" / "plate.part.xdef.json");
        const auto wider = told(session, R"({"op":"part.set","part":"plate","parameter":"width","value":150})");
        expect(close_to(*wider["area"].number(), 150 * 80 - 4 * pi * 16)) << wider.text;
        // The holes are held where drawn, the right side moves: their names stay.
        const auto pitch = told(session, R"({"op":"part.measure","part":"plate","face":"hole-2","to":"right"})");
        expect(close_to(*pitch["distance"].number(), 40 - 4)) << pitch.text;
        told(session, R"({"op":"part.set","part":"plate","parameter":"hole-radius","value":5})");
        expect(close_to(*told(session, R"({"op":"part.measure","part":"plate","face":"hole-3"})")["face"]["radius"].number(), 5));
        told(session, R"({"op":"undo"})"), told(session, R"({"op":"undo"})");
        expect(read_file(directory / "data" / "plate.part.xdef.json") == before) << "byte for byte";
    };

    "what cannot all hold is refused by number with the way out; an open outline is told, not refused"_test = [] {
        const auto directory = project();
        part::Parts parts(directory);
        agent::SubjectSession session({&parts});
        plate(session);
        const std::string before = read_file(directory / "data" / "plate.part.xdef.json");
        // The rectangle's corners 1 and 2 are already "width" apart.
        const auto refused = ask(session, R"({"op":"part.constrain","part":"plate","step":1,"relation":"distance","of":[1,2],"value":100})");
        expect(refused.error == "invalid-argument" && refused.text.contains("cannot all hold") && refused.text.contains("plate/steps/1/") && refused.text.contains("part.remove")) << refused.text;
        expect(read_file(directory / "data" / "plate.part.xdef.json") == before) << "nothing changed";
        told(session, R"({"op":"part.make","part":"open"})");
        const auto lines = told(session, R"({"op":"part.draw","part":"open","shape":"elements","elements":[{"kind":"point","as":"a","at":[0,0]},{"kind":"point","as":"b","at":[10,0]},{"kind":"point","as":"c","at":[10,8]},
                                          {"kind":"line","of":["a","b"]},{"kind":"line","of":["b","c"]}]})");
        expect(lines["incomplete"].text().value_or("").contains("close the outline") && *lines["freedom"].integer() == 6) << lines.text;
        const auto closed = told(session, R"({"op":"part.draw","part":"open","step":1,"shape":"elements","elements":[{"kind":"line","of":[3,1]}]})");
        expect(!closed["incomplete"] && close_to(*closed["area"].number(), 40)) << closed.text;
        // A slot, a polygon and a path; a part removed and put back.
        told(session, R"({"op":"part.draw","part":"open","shape":"slot","from":[30,4],"to":[50,4],"radius":3,"how":"unite"})");
        told(session, R"({"op":"part.draw","part":"open","shape":"polygon","points":[[60,0],[70,0],[65,9]],"how":"unite"})");
        const auto path = told(session, R"({"op":"part.draw","part":"open","shape":"path","path":"M80 0 L90 0 L90 10 Z"})");
        expect(close_to(*path["area"].number(), 40 + 20 * 6 + 9 * pi + 45 + 50)) << path.text;
        const std::string text = read_file(directory / "data" / "open.part.xdef.json");
        told(session, R"({"op":"part.remove","at":"open"})");
        expect(!std::filesystem::exists(directory / "data" / "open.part.xdef.json"));
        told(session, R"({"op":"undo"})");
        expect(read_file(directory / "data" / "open.part.xdef.json") == text);
        const auto absent = ask(session, R"({"op":"part.measure","part":"plate","face":"hole-9"})");
        expect(absent.error == "not-found" && absent.text.contains("hole-1")) << absent.text;
    };

    "a change taken back after another changed the part: theirs stays; where both changed one value, refused and nothing changed"_test = [] {
        const auto directory = project();
        part::Parts parts(directory);
        agent::SubjectSession session({&parts});
        plate(session);
        const auto undo_of = [](const Answered& answered) { return answered["undo"].dump(); };
        const auto number = [&](std::string_view name) { return *told(session, R"({"op":"part.read","part":"plate"})")["parameters"][name].number(); };
        const std::string wider = undo_of(told(session, R"({"op":"part.set","part":"plate","parameter":"width","value":150})"));
        const std::string hole = undo_of(told(session, R"({"op":"part.draw","part":"plate","shape":"disc","at":[60,40],"radius":6,"how":"subtract","name":"middle"})"));
        told(session, R"({"op":"part.set","part":"plate","parameter":"hole-radius","value":5})");
        // The width back: the hole drawn and the radius set since stay.
        const auto back = told(session, wider);
        expect(close_to(*back["area"].number(), 120 * 80 - 4 * pi * 25 - pi * 36)) << back.text;
        // The hole back, a whole step of the list: the radius stays.
        told(session, hole);
        expect(close_to(*told(session, R"({"op":"part.measure","part":"plate"})")["area"].number(), 120 * 80 - 4 * pi * 25));
        expect(number("width") == 120 && number("hole-radius") == 5);
        // One value both set: refused as stale, with the way on.
        const std::string taller = undo_of(told(session, R"({"op":"part.set","part":"plate","parameter":"height","value":90})"));
        told(session, R"({"op":"part.set","part":"plate","parameter":"height","value":100})");
        const auto stale = ask(session, taller);
        expect(stale.error == "stale" && stale.text.contains("/parameters/height") && stale.text.contains("part.read")) << stale.text;
        expect(number("height") == 100);
        // A part made, drawn in by another since: not taken away under them.
        const std::string made = undo_of(told(session, R"({"op":"part.make","part":"bracket"})"));
        told(session, R"({"op":"part.draw","part":"bracket","shape":"rectangle","at":[0,0],"size":[10,10]})");
        expect(ask(session, made).error == "stale" && std::filesystem::exists(directory / "data" / "bracket.part.xdef.json"));
    };

    "no request writes outside the project or a file that does not read; a face's name is its own"_test = [] {
        const auto directory = project();
        part::Parts parts(directory);
        agent::SubjectSession session({&parts});
        plate(session);
        const std::string before = read_file(directory / "data" / "plate.part.xdef.json");
        for (const std::string_view file : {"/tmp/away.part.xdef.json", "../away.part.xdef.json", "C:\\away.part.xdef.json", "data/plate.part.xdef.json", ".."})
            expect(!parts.apply({{std::string(file), before}}, {}).has_value()) << file;
        for (const std::string_view at : {R"(out/..)", R"(out/C:\\\\x)", R"(out/)"}) expect(ask(session, std::format(R"({{"op":"part.remove","at":"{}"}})", at)).error == "not-found") << at;
        // An address deeper than an element names nothing: the element it passes through is not taken out.
        expect(ask(session, R"({"op":"part.remove","at":"plate/steps/1/5/radius"})").error == "invalid-argument");
        // A name with a `/` in raw elements, a corner's list of the wrong kind: refused before the file.
        const auto refused = ask(session, R"({"op":"part.draw","part":"plate","shape":"elements","elements":[{"kind":"point","at":[0,0],"name":"a/b"}]})");
        expect(refused.error == "invalid-argument" && refused.text.contains("a/b") == false) << refused.text;
        const auto taken = ask(session, R"({"op":"part.edit","part":"plate","step":1,"element":5,"name":"hole-1"})");
        expect(taken.error == "invalid-argument" && taken.text.contains("hole-1")) << taken.text;
        expect(read_file(directory / "data" / "plate.part.xdef.json") == before) << "nothing changed";
    };

    "a point dragged goes where it is dragged as far as it is held; a fixed one is dragged to where it is put"_test = [] {
        const auto directory = project();
        part::Parts parts(directory);
        agent::SubjectSession session({&parts});
        plate(session);
        const auto read = told(session, R"({"op":"part.read","part":"plate"})");
        // The first hole's middle is held where drawn: dragged, it is drawn there.
        std::int64_t middle = 0;
        for (const auto& element : read["steps"][1]["elements"].items())
            if (element["kind"].text() == "point") {
                middle = *element["id"].integer();
                break;
            }
        told(session, std::format(R"({{"op":"part.edit","part":"plate","step":2,"element":{},"to":[20,15]}})", middle));
        const auto pitch = told(session, R"({"op":"part.measure","part":"plate","face":"hole-1","to":"hole-2"})");
        expect(close_to(*pitch["between_middles"].number(), std::hypot(90.0, 5.0))) << pitch.text;
        // The top right corner of the rectangle cannot move: the sides are sized and the other corner fixed.
        const auto corner = told(session, R"({"op":"part.edit","part":"plate","step":1,"element":3,"to":[200,200]})");
        expect(close_to(*corner["area"].number(), 9600 - 4 * pi * 16)) << corner.text;
    };

    "the design service's facets: the tree, properties typed and written by the catalog, the picture"_test = [] {
        const auto directory = project();
        part::Parts parts(directory);
        agent::SubjectSession session({&parts});
        plate(session);
        const auto tree = told(session, R"({"op":"tree","subject":"part","depth":8,"limit":200})");
        std::set<std::string> kinds;
        for (const auto& node : tree["nodes"].items()) kinds.insert(node["kind"].text().value_or(""));
        for (const std::string_view kind : {"part", "parameters", "parameter", "steps", "step", "point", "line", "circle", "constraint", "faces", "face"}) expect(kinds.contains(std::string(kind))) << kind;
        const auto face = told(session, R"({"op":"props","subject":"part","at":"plate/faces/hole-2"})");
        expect(face.text.contains("radius") && face.text.contains("\"mm\"")) << face.text;
        told(session, R"({"op":"preview","subject":"part","at":"plate"})");
        const auto hit = told(session, R"({"op":"at","subject":"part","x":60,"y":40,"of":"plate"})");
        expect(hit.text.contains("plate/faces/top")) << hit.text;
    };
}};

namespace {

// The design suite's probe over a fresh plate.
contract::DesignProbe plate_probe() {
    contract::DesignProbe out;
    out.make = [] {
        auto parts = std::make_unique<part::Parts>(project());
        agent::SubjectSession session({parts.get()});
        plate(session);
        return parts;
    };
    out.address = "plate/parameters/width", out.property = "value", out.value = "130";
    out.picture = "plate", out.x = 60, out.y = 40, out.drawn = "plate/faces/top";
    return out;
}

}  // namespace

static UTest suites{"mstudio.part contracts", [] {
    contract::declare_design(plate_probe(), {.subject = "part"});
    const std::string text = [] {
        const auto directory = project();
        part::Parts parts(directory);
        agent::SubjectSession session({&parts});
        plate(session);
        return read_file(directory / "data" / "plate.part.xdef.json");
    }();
    std::string wider = text;
    wider.replace(wider.find("\"width\": 120"), 12, "\"width\": 130");
    contract::declare_sources({.make =
                                   [text] {
                                       const auto directory = project();
                                       std::ofstream(directory / "plate.part.xdef.json", std::ios::binary) << text;
                                       return std::make_unique<part::Parts>(directory);
                                   },
                               .change = {{"plate.part.xdef.json", wider}},
                               .refused = {{"plate.part.xdef.json", "{\"$format\": \"part@1\"}"}}},
                              {.subject = "part"});
}};
