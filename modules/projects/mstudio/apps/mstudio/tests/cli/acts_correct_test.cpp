// What is shown never changes what is done (D-437; the participant motion design §9, points 2 and 4). One list of requests
// by two agents and the person (acts_correct.requests.xdef.json, beside this file) over a project with an animation, a
// world and a canvas behaviour, asked in the workbench four times: the participants shown in full; not at all; in full
// at a quarter of the pace; in full by a table whose every motion is four seconds long and draws every piece there is.
// Request by request the four are the same: how the request ended, every source's text, the answers about what it
// touched, the semantic tree but for the layer's own node and who is here, which the window's bar says; the drawing under
// the layer at every frame, in the three that show them (shown not at all, the rows and the bar have no marks either:
// `mstudio.shown` holds that window to one without a layer); a change is in the picture at the frame after its request; a
// still picture taken while motions run has nothing of them in it.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import openas;
import hanim.timeline;
import meng.agent;
import mlibs.hash;
import mlibs.json;
import mlibs.quote;
import mlibs.time;
import mlibs.text.harfbuzz;
import mrender.vector;
import mrender.raster;
import mrender.frame;
import mrender.text;
import omui.core;
import omui.view;
import omui.ui.base;
import omui.host.headless;
import mstudio.cli;
import mstudio.editors;
import mstudio.project;
import mstudio.project.worlds;
import mstudio.project.behaviors;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace editors = mstudio::editors;
namespace fs = std::filesystem;

namespace {

constexpr std::string_view bounce = R"json({
  "version": 1,
  "size": [240, 160],
  "objects": [{ "id": "ball", "shape": { "circle": 20 }, "fill": "#ff6600", "at": [40, 80] },
              { "id": "box", "shape": { "circle": 14 }, "fill": "#3366ff", "at": [150, 50] }],
  "program": { "do": "move_to", "object": "ball", "to": [200, 80], "duration": 1 }
}
)json";

constexpr std::string_view yard = R"({"$format":"world@2","world":{"settings":{"hz":60,"duration":2},"entities":[
  {"id":"floor","body":"fixed","shape":{"box":[6,0.5,6]},"at":[0,-0.5,0]},
  {"id":"crate","shape":{"box":[0.5,0.5,0.5]},"at":[0,2,0]},
  {"id":"hero","character":{},"at":[2,0.05,0],"seat":"player"}]}}
)";

constexpr std::string_view note = R"ts(import { defineBehavior } from "omui/define";

export default defineBehavior({
  note: {
    on: "canvas",
    initial: "idle",
    priority: 45,
    vars: { locked: "boolean" },
    states: {
      idle: {
        at: [40, 40],
        on: { pointer_down: { when: "hit != null && !vars.locked", to: "carrying", do: ["capture()"] } },
      },
      carrying: {
        at: [260, 40],
        on: {
          pointer_move: { do: ["move(hit.node, delta.world)"] },
          pointer_up: { to: "idle", do: ["commit('note.moved', hit.node)"] },
          pointer_cancel: { to: "idle" },
        },
      },
    },
  },
});
)ts";

// How much of the participants a run shows, how fast, and whether by the table of long motions.
struct Variant {
    std::string_view name, shown;
    double           pace = 1;
    bool             long_motions = false;
};
constexpr std::array<Variant, 4> variants{{{"shown full", "full"}, {"shown off", "off"}, {"full at pace 0.25", "full", 0.25}, {"full with long motions", "full", 1, true}}};
constexpr std::size_t off = 1;

constexpr int frames_a_request = 30;  // half a second: a long motion is still running when the next request comes

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection all = [] {
        mlibs::text::FontCollection out{mlibs::text::harfbuzz::shaper()};
        (void)out.add_defaults();
        return out;
    }();
    return all;
}

// Every motion four seconds long, its pointer four seconds on its way, every piece there is drawn.
std::string long_motions() {
    std::string pieces;
    for (const std::string_view draw : {"frame", "corners", "wash", "underline", "ring", "words", "ghost", "M0 0 L1 1 M1 0 L0 1"})
        pieces += std::format(R"({}{{"draw":"{}","play":"write_in","text":"{{operation}} {{before}} {{after}}","lasts":4,"stays":4}})", pieces.empty() ? "" : ",", draw);
    std::string out = R"({"travel":{"least":4,"most":4,"trail":"both","lasts":3})";
    for (const std::string_view kind : agent::act_kind_names()) out += std::format(R"(,"{}":{{"hand":"drag","pieces":[{}]}})", kind, pieces);
    return out + "}";
}

std::vector<agent::Requested> the_list() {
    const fs::path file = fs::path(__FILE__).parent_path() / "acts_correct.requests.xdef.json";
    const auto text = mcpplibs::os::fs::read(file);
    expect(fatal(text.has_value())) << "the list beside the test";
    const auto read = agent::read_requests(std::string(*text), "acts_correct.requests.xdef.json");
    expect(fatal(read.has_value())) << (read ? "" : read.error());
    return read->requests;
}

fs::path fresh_project(std::string_view under) {
    const fs::path directory = temp_dir() / "acts-correct" / std::string(under) / "project";
    std::error_code error;
    fs::remove_all(directory.parent_path(), error);
    fs::create_directories(directory);
    expect(fatal(mcpplibs::os::fs::write_atomic(directory / "bounce.animation.xdef.json", bounce).has_value()));
    expect(fatal(mcpplibs::os::fs::write_atomic(directory / "yard.world.xdef.json", yard).has_value()));
    expect(fatal(mcpplibs::os::fs::write_atomic(directory / "note.behavior.xdef.ts", note).has_value()));
    return directory;
}

// A window's semantic nodes by their ids, each member as JSON.
using Tree = std::map<std::string, std::map<std::string, std::string>>;

// How a request ended, and what it answered.
struct Said {
    bool        done = false;
    std::string code, text, data;
    [[nodiscard]] std::string ended() const { return done ? std::string("done") : std::format("{}: {}", code, text); }
};

// The workbench over a project in a window without a screen, the layer over it as its host mounts it.
class Desk {
public:
    Desk(const Variant& variant, const fs::path& directory, bool record = false)
        : window([] {
              omui::HeadlessOptions options;
              options.size = {1152, 648};
              options.fonts = &fonts();
              return options;
          }()) {
        auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation(), mstudio::behaviors(), mstudio::worlds()}, .record = record});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        project = std::move(*opened);
        omui::Runtime& runtime = window.runtime();
        project->attach(runtime);
        window.mount("main", editors::window(project->studio()));
        runtime.set_slot_presented(omui::agent_presence_slot, false);
        runtime.mount(omui::agent_presence_slot, omui::agent_presence({.id = "presence"}));
        const omui::NodeId layer = runtime.find(omui::agent_presence_slot);
        runtime.set(layer, "shown", omui::Value(std::string(variant.shown)));
        runtime.set(layer, "pace", omui::Value(variant.pace));
        if (variant.long_motions) {
            omui::Theme theme = runtime.theme();
            const auto table = omui::parse_json(long_motions());
            expect(fatal(table.has_value()));
            const auto put = omui::put_acts(theme, *table);
            expect(fatal(put.has_value())) << (put ? "" : put.error().front().pointer + ": " + put.error().front().message);
            runtime.set_theme(std::move(theme));
        }
        (void)window.settle();
    }
    ~Desk() { project->detach(window.runtime()); }
    Desk(const Desk&) = delete;
    Desk& operator=(const Desk&) = delete;

    // The person asks through the window's studio.
    Said person(std::string_view request) {
        const auto reply = project->studio().ask(request);
        return {reply.done, reply.code, reply.text, reply.data};
    }
    // Each agent through a session of its own on the books the window keeps.
    Said ask(const agent::Requested& asked) {
        if (asked.by.kind == openas::Kind::person) return person(asked.request);
        auto& session = agents_[openas::format(asked.by)];
        if (!session) {
            const mstudio::Governance rule = project->workbench().governance();
            auto& books = window.runtime().kernel_books();
            session = std::make_unique<agent::SubjectSession>(project->studio().held(),
                                                              agent::SessionOptions{.access = rule.access, .actor = asked.by, .facts = rule.facts, .changes = rule.changes,
                                                                                    .annotations = rule.annotations, .claims = rule.claims, .clock = rule.clock,
                                                                                    .presence = rule.presence, .acts = rule.acts, .wake = books.wake,
                                                                                    .approvals = rule.approvals, .levels = rule.levels, .role_of = books.role_of});
        }
        Said out;
        bool ended = false;
        session->request(asked.request, [&](std::string_view record) {
            const auto parsed = mlibs::json::Document::parse(record, "record");
            if (!parsed) return;
            const auto root = parsed->root();
            const auto kind = root["kind"].text().value_or("");
            if (kind == "data" && out.data.empty()) out.data = root["data"].dump();
            if (kind == "error") out.code = root["code"].text().value_or(""), out.text = root["text"].text().value_or("");
            if (kind == "result") ended = true, out.done = root["exitCode"].integer().value_or(1) == 0;
        });
        if (!ended) (void)window.wait([&] { return session->poll(), ended; }, std::chrono::seconds(60));
        return out;
    }

    // The frame's drawing in two: what lies under the layer, and the layer's own.
    struct Drawn {
        mrender::DisplayList under, layer;
    };
    [[nodiscard]] Drawn drawn() {
        omui::Runtime& runtime = window.runtime();
        const omui::NodeId node = runtime.find(omui::agent_presence_slot);
        Drawn out;
        int inside = 0;
        for (const mrender::Command& command : runtime.display_list().commands()) {
            const auto* begin = std::get_if<mrender::BeginNode>(&command);
            if (inside > 0 ? begin != nullptr : begin && runtime.node_at_index(begin->node) == node) ++inside;
            (inside > 0 ? out.layer : out.under).append_command(command);
            if (inside > 0 && std::holds_alternative<mrender::EndNode>(command)) --inside;
        }
        return out;
    }
    // The pixels of what lies under the layer.
    [[nodiscard]] mrender::raster::Surface pixels_under() {
        omui::Runtime& runtime = window.runtime();
        const Drawn now = drawn();
        mrender::raster::Surface surface(1152, 648);
        const mrender::Resources resources{&runtime.images(), &glyphs_};
        const mrender::FrameLayer layer{.name = "ui", .list = &now.under, .resources = resources, .scale = 1};
        mrender::FrameOptions how;
        how.background = window.options().background;
        how.external = [&runtime](std::uint64_t number) { return runtime.picture(number); };
        (void)renderer_.render({&layer, 1}, surface, how);
        return surface;
    }
    // The semantic tree, each node's members by its id, but for the layer's own node and who is here: at the top of the
    // window, in an area's head, and on the outline's rows, which say it, and whose dots come and go.
    [[nodiscard]] Tree tree() {
        Tree out;
        const auto left = [](const std::string& id) { return id.starts_with(omui::agent_presence_slot) || id.contains("/people.") || id.contains(".here"); };
        for (auto node : window.tree().snapshot().nodes) {
            if (left(node.id)) continue;
            std::erase_if(node.children, left);
            if (node.id.contains("/outline.outline")) node.description.clear(), node.states.set(omui::State::animating, false);
            auto& members = out[node.id];
            const omui::Value value = omui::spec::to_value(node);
            for (const auto& [name, member] : *value.map()) members.insert_or_assign(std::string(name), member.json());
        }
        return out;
    }
    [[nodiscard]] std::string sources() {
        std::string out;
        for (const auto& [path, text] : project->history().sources()->texts()) out += std::format("{} {:016x}\n", path, mlibs::hash::fnv1a(text));
        return out;
    }

    omui::Headless window;
    std::unique_ptr<mstudio::Project> project;

private:
    mrender::text::GlyphCache glyphs_{fonts()};
    mrender::CpuFrame         renderer_;
    std::map<std::string, std::unique_ptr<agent::SubjectSession>> agents_;
};

// What a request is about: the subject, and the address in it.
struct Touched {
    std::string subject, address;
};
Touched touched_by(const agent::Requested& one, Touched before) {
    const auto parsed = mlibs::json::Document::parse(one.request, "request");
    if (!parsed) return before;
    const auto root = parsed->root();
    std::string subject = root["subject"].text().value_or("");
    for (const std::string_view domain : {"document", "world", "behavior"})
        if (subject.empty() && one.op.starts_with(std::format("{}.", domain))) subject = domain;
    std::string address = root["node"].text().value_or("");
    if (address.empty()) address = root["at"].text().value_or("");
    if (address.empty() && root["at"].is_array() && root["at"].size() > 0)
        for (const auto& first : root["at"].items()) {
            address = first.text().value_or("");
            break;
        }
    if (subject.empty() || address.empty()) return before;  // an undo, a commit: still about what was touched last
    return {subject, address};
}

// The readings asked after a request, about what it touched.
std::vector<std::string> readings(const Touched& of) {
    std::vector<std::string> out{R"({"op":"presence"})"};
    if (of.subject.empty()) return out;
    const std::string subject = agent::json_text(of.subject), address = agent::json_text(of.address);
    out.push_back(std::format(R"({{"op":"describe","subject":{}}})", subject));
    out.push_back(std::format(R"({{"op":"tree","subject":{},"at":{},"depth":0}})", subject, address));
    out.push_back(std::format(R"({{"op":"props","subject":{},"at":{}}})", subject, address));
    const std::string document = agent::json_text(of.address.substr(0, of.address.find('/')));
    out.push_back(std::format(R"({{"op":"time","subject":{},"at":{}}})", subject, document));
    out.push_back(std::format(R"({{"op":"space","subject":{},"of":{},"time":0}})", subject, document));
    return out;
}

// An answer without the clocks in it.
std::string without_clocks(std::string text) {
    for (std::size_t at = 0; (at = text.find("\"age\":", at)) != std::string::npos;) {
        std::size_t end = at + 6;
        while (end < text.size() && (std::isdigit(static_cast<unsigned char>(text[end])) || text[end] == '.' || text[end] == '-' || text[end] == 'e' || text[end] == '+')) ++end;
        text.replace(at, end - at, "\"age\":_");
        at += 6;
    }
    return text;
}

// The value a `props` answer gives a property.
std::string value_of(const std::string& answer, std::string_view property) {
    const auto parsed = mlibs::json::Document::parse(answer, "props");
    if (!parsed) return "no answer";
    const auto root = parsed->root();
    for (const auto& one : root["properties"].items())
        if (one["name"].text().value_or("") == property) return one["value"].dump();
    return "no such property";
}

// The request of a preview of a whole document at a moment: the hash of its picture.
std::string still(Desk& desk, std::string_view subject, std::string_view document) {
    const Said said = desk.person(std::format(R"({{"op":"preview","subject":"{}","at":"{}","time":0.5,"bytes":false}})", subject, document));
    return std::format("{} {}", said.ended(), said.data);
}

// What one request came to in one run.
struct Step {
    std::string ended, sources, stills;
    Tree tree;
    std::vector<std::pair<std::string, std::string>> answers;  // each reading, and what it answered
    std::string end_value;                                     // of a set: the property as asked while its change is being shown
    std::vector<std::uint64_t> under;                          // the drawing under the layer, a hash a frame
    std::vector<std::uint64_t> layer;                          // … and the layer's own
    std::optional<bool> at_the_next_frame;                     // a change to see: its pixels differ at the frame after
};

struct Trace {
    std::vector<Step> steps;
};

// The changes that are seen in the preview: the request's place there, and whether its pixels change at the next frame.
bool is_seen(const agent::Requested& one, const Touched& of) {
    if (of.subject != "document") return false;
    return one.op == "document.set" || one.op == "document.insert" || one.op == "document.remove";
}

// Where the thing a request changes is shown: what it sets or takes out, or what it puts in by the id it gives.
std::optional<omui::Rect> place_of(Desk& desk, const agent::Requested& one, const Touched& of) {
    std::string address = of.address;
    if (one.op == "document.insert") {
        const auto parsed = mlibs::json::Document::parse(one.request, "request");
        address += std::format("/{}", parsed->root()["value"]["id"].text().value_or(""));
    }
    return omui::place_shown(desk.window.runtime(), {of.subject, address});
}

bool differ_within(const mrender::raster::Surface& before, const mrender::raster::Surface& after, const omui::Rect& box) {
    const int left = std::max(0, static_cast<int>(box.x)), top = std::max(0, static_cast<int>(box.y));
    const int right = std::min(before.width(), static_cast<int>(std::ceil(box.x + box.width))), bottom = std::min(before.height(), static_cast<int>(std::ceil(box.y + box.height)));
    for (int y = top; y < bottom; ++y)
        for (int x = left; x < right; ++x)
            if (!(before.at(x, y) == after.at(x, y))) return true;
    return false;
}

Trace run(const Variant& variant) {
    const std::vector<agent::Requested> list = the_list();
    Desk desk(variant, fresh_project("played"));  // the same path for every run: nothing of the tree may name it apart
    Trace out;
    Touched of;
    for (std::size_t number = 0; number < list.size(); ++number) {
        const agent::Requested& one = list[number];
        of = touched_by(one, of);
        Step step;
        const bool seen = is_seen(one, of);
        const std::optional<omui::Rect> was = seen ? place_of(desk, one, of) : std::nullopt;
        std::optional<mrender::raster::Surface> before;
        if (seen) before = desk.pixels_under();
        step.ended = desk.ask(one).ended();
        for (const std::string& reading : readings(of)) {
            const Said said = desk.person(reading);
            step.answers.emplace_back(reading, without_clocks(std::format("{} {}", said.ended(), said.data)));
        }
        step.stills = std::format("{}\n{}", still(desk, "document", "bounce"), still(desk, "world", "yard"));
        step.sources = desk.sources();
        for (int frame = 0; frame < frames_a_request; ++frame) {
            (void)desk.window.step();
            const Desk::Drawn drawn = desk.drawn();
            step.under.push_back(drawn.under.hash());
            step.layer.push_back(drawn.layer.hash());
            if (frame == 0) {
                step.tree = desk.tree();
                if (seen && step.ended == "done") {
                    std::optional<omui::Rect> box = place_of(desk, one, of);
                    if (!box) box = was;
                    else if (was) {
                        const float right = std::max(box->x + box->width, was->x + was->width), bottom = std::max(box->y + box->height, was->y + was->height);
                        box->x = std::min(box->x, was->x), box->y = std::min(box->y, was->y);
                        box->width = right - box->x, box->height = bottom - box->y;
                    }
                    step.at_the_next_frame = box && differ_within(*before, desk.pixels_under(), *box);
                }
            }
            // While the change is being shown (a tenth of a second on), the property answers where it has come to.
            if (frame == 6 && one.op.ends_with(".set")) {
                const auto parsed = mlibs::json::Document::parse(one.request, "request");
                const auto root = parsed->root();
                const Said props = desk.person(std::format(R"({{"op":"props","subject":{},"at":{}}})", agent::json_text(of.subject), agent::json_text(of.address)));
                step.end_value = value_of(props.data, root["property"].text().value_or(""));
            }
        }
        out.steps.push_back(std::move(step));
    }
    return out;
}

// One session of the list in the workbench, recorded as a window's is: the record it left.
fs::path session_of(const Variant& variant, std::string_view under) {
    const std::vector<agent::Requested> list = the_list();
    fs::path record;
    {
        Desk desk(variant, fresh_project(under), true);
        record = desk.project->record();
        for (const agent::Requested& one : list) {
            (void)desk.ask(one);
            for (int frame = 0; frame < frames_a_request; ++frame) (void)desk.window.step();
        }
    }
    expect(fatal(!record.empty())) << "the session is recorded";
    return record;
}

// A record's text but for when the session began.
std::string but_for_began(const fs::path& record) {
    std::string text(mcpplibs::os::fs::read(record).value_or(""));
    const std::size_t at = text.find("\"began\":\"");
    expect(fatal(at != std::string::npos)) << "a record says when it began";
    const std::size_t end = text.find('"', at + 9);
    text.erase(at, end - at + 1);
    return text;
}

// Stills of a record or a cut of it at `moments` (seconds into the film), as one program that goes on from the last
// asks them (`walked`: each is come to frame by frame) or as a program each asks its own (which seeks): the pictures.
std::vector<std::string> stills_of(const fs::path& work, const fs::path& project, std::span<const double> moments, bool walked) {
    std::vector<std::string> out;
    std::optional<mstudio::cli::Studio> studio;
    std::optional<agent::SubjectSession> session;
    const fs::path picture = project.parent_path() / "still.png";
    for (const double at : moments) {
        if (!walked || !studio) {
            session.reset();
            studio.emplace();
            session.emplace(std::vector<agent::Subject*>{&*studio});
        }
        std::string said;
        session->request(std::format(R"({{"op":"mstudio.work.still","work":{},"dir":{},"at":{},"out":{},"size":"640x400","device":"cpu"}})", mlibs::quote::json(mcpplibs::os::fs::utf8(work)),
                                     mlibs::quote::json(mcpplibs::os::fs::utf8(project)), at, mlibs::quote::json(mcpplibs::os::fs::utf8(picture))),
                         [&](std::string_view record) { said += record, said += '\n'; });
        out.push_back(mcpplibs::os::fs::read(picture).value_or(""));
        expect(fatal(out.back().size() > 1000u)) << at << said;
        std::error_code error;
        fs::remove(picture, error);
    }
    return out;
}

// The session of one of the ways, recorded once for the cases that read it.
const fs::path& recorded(std::size_t variant) {
    static std::array<fs::path, variants.size()> records;
    if (records[variant].empty()) records[variant] = session_of(variants[variant], variant == off ? "session-off" : "session-shown");
    return records[variant];
}

// The moments sought, where a moment come to otherwise than by every frame before it shows: past the first two seconds,
// and near the end (each is a program of its own, stepping to it).
std::vector<double> moments_of(double length) { return {std::floor(3.3 * 60) / 60, std::floor(length * 0.97 * 60) / 60}; }

// The list played in one of the four ways, once for every case that reads it.
const Trace& played(std::size_t variant) {
    static std::array<std::optional<Trace>, variants.size()> traces;
    if (!traces[variant]) traces[variant] = run(variants[variant]);
    return *traces[variant];
}

std::string said_of(std::size_t number) {
    static const std::vector<agent::Requested> list = the_list();
    return std::format("request {} ({}, {})", number, openas::format(list[number].by), list[number].request);
}

// The first line two texts differ in.
std::string first_apart(const std::string& one, const std::string& other) {
    std::size_t at = 0;
    while (at < one.size() && at < other.size() && one[at] == other[at]) ++at;
    const std::size_t begin = one.rfind('\n', at == 0 ? 0 : at - 1);
    const std::size_t from = begin == std::string::npos ? 0 : begin + 1;
    return std::format("\n  {}\n  {}", one.substr(from, 300), other.substr(std::min(from, other.size()), 300));
}

// `what` of every request is the same in all four runs; or in those that show the participants.
void same_in_all(std::string_view what, const std::function<std::string(const Step&)>& of, bool shown_alone = false) {
    const Trace& full = played(0);
    for (std::size_t variant = 1; variant < variants.size(); ++variant) {
        if (shown_alone && variant == off) continue;
        const Trace& other = played(variant);
        expect(fatal(full.steps.size() == other.steps.size()));
        for (std::size_t number = 0; number < full.steps.size(); ++number) {
            const std::string one = of(full.steps[number]), two = of(other.steps[number]);
            if (one == two) continue;
            expect(false) << std::format("{}: {} differs between `{}` and `{}`:{}", said_of(number), what, variants[0].name, variants[variant].name, first_apart(one, two));
            break;  // the first is the one to read; what follows it follows from it
        }
    }
}

}  // namespace

static UTest cases{"mstudio.acts_correct", [] {
    omui::register_base_components();

    "the list does what it says, and the layer is at work where it is shown"_test = [] {
        const std::vector<agent::Requested> list = the_list();
        expect(list.size() >= 40u) << list.size() << " requests";
        const Trace& full = played(0);
        std::vector<std::size_t> refused;
        std::size_t moving = 0;
        for (std::size_t number = 0; number < full.steps.size(); ++number) {
            if (full.steps[number].ended != "done") {
                refused.push_back(number);
                std::println("{} ended {}", said_of(number), full.steps[number].ended);
            }
            for (std::size_t frame = 1; frame < full.steps[number].layer.size(); ++frame) moving += full.steps[number].layer[frame] != full.steps[number].layer[frame - 1] ? 1 : 0;
        }
        // The one value that is no colour, and the write where another holds the place.
        expect(refused == std::vector<std::size_t>{20, 38}) << std::format("requests refused: {}", refused);
        expect(moving > 500u) << std::format("the layer moved in {} frames", moving);
        // The readings compared are answers, not the same refusal four times.
        std::map<std::string, std::size_t> answered;
        std::map<std::string, std::string> first_refused;
        for (const Step& step : full.steps)
            for (const auto& [reading, answer] : step.answers) {
                const auto parsed = mlibs::json::Document::parse(reading, "reading");
                const std::string op = parsed->root()["op"].text().value_or("");
                if (answer.starts_with("done")) ++answered[op];
                else first_refused.try_emplace(op, std::format("{} -> {}", reading, answer));
            }
        for (const auto& [op, refusal] : first_refused) std::println("{} of `{}` answered; the first that was not: {}", answered[op], op, refusal);
        for (const std::string_view op : {"presence", "describe", "tree", "props", "time", "space"})
            expect(answered[std::string(op)] >= 25u) << std::format("`{}` answered {} times of {}", op, answered[std::string(op)], full.steps.size());
        std::size_t still = 0;
        for (const Step& step : played(off).steps)
            for (std::size_t frame = 1; frame < step.layer.size(); ++frame) still += step.layer[frame] != step.layer[frame - 1] ? 1 : 0;
        expect(still == 0u) << std::format("shown off, the layer moved in {} frames", still);
    };

    "every request ends the same, and leaves every source's text the same"_test = [] {
        same_in_all("how it ended", [](const Step& step) { return step.ended; });
        same_in_all("a source's text", [](const Step& step) { return step.sources; });
    };

    "what is asked about what a request touched is answered the same"_test = [] {
        same_in_all("an answer", [](const Step& step) {
            std::string out;
            for (const auto& [reading, answer] : step.answers) out += std::format("{} -> {}\n", reading, answer);
            return out;
        });
    };

    "a property asked for while its change is being shown answers the end value"_test = [] {
        const std::vector<agent::Requested> list = the_list();
        std::size_t asked = 0;
        for (std::size_t variant = 0; variant < variants.size(); ++variant)
            for (std::size_t number = 0; number < list.size(); ++number) {
                const Step& step = played(variant).steps[number];
                if (step.end_value.empty() || step.ended != "done") continue;
                const auto parsed = mlibs::json::Document::parse(list[number].request, "request");
                const auto root = parsed->root();
                const std::string wanted = root["value"].dump();
                ++asked;
                expect(step.end_value == wanted) << std::format("{} in `{}`: set to {}, answers {} while it is shown", said_of(number), variants[variant].name, wanted, step.end_value);
            }
        expect(asked >= 30u) << asked;
    };

    "the semantic tree is the same but for the layer's own node and who is here"_test = [] {
        const Trace& full = played(0);
        for (std::size_t variant = 1; variant < variants.size(); ++variant) {
            const Trace& other = played(variant);
            std::map<std::string, std::string> apart;  // each node or member that differs, and where it first does
            const auto look = [&](std::size_t number, const Tree& these, const Tree& those) {
                for (const auto& [id, members] : these) {
                    const auto found = those.find(id);
                    if (found == those.end()) apart.try_emplace(id, std::format("request {}: in one alone", number));
                    else
                        for (const auto& [name, member] : members)
                            if (const auto same = found->second.find(name); same == found->second.end() || same->second != member)
                                apart.try_emplace(std::format("{} {}", id, name), std::format("request {}: {} | {}", number, member.substr(0, 120), same == found->second.end() ? "-" : same->second.substr(0, 120)));
                }
            };
            for (std::size_t number = 0; number < full.steps.size(); ++number)
                look(number, full.steps[number].tree, other.steps[number].tree), look(number, other.steps[number].tree, full.steps[number].tree);
            std::string said;
            for (const auto& [what, where] : apart | std::views::take(20)) said += std::format("\n  {} ({})", what, where);
            expect(apart.empty()) << std::format("`{}` and `{}` differ in {} places:{}", variants[0].name, variants[variant].name, apart.size(), said);
        }
    };

    "the drawing under the layer is the same at every frame, however the participants are shown"_test = [] {
        same_in_all("the drawing under the layer", [](const Step& step) {
            std::string out;
            for (std::size_t frame = 0; frame < step.under.size(); ++frame) out += std::format("frame {}: {:016x}\n", frame + 1, step.under[frame]);
            return out;
        }, true);
    };

    "a change is in the picture at the frame after its request, in all four"_test = [] {
        std::size_t seen = 0;
        for (std::size_t variant = 0; variant < variants.size(); ++variant)
            for (std::size_t number = 0; number < played(variant).steps.size(); ++number) {
                const Step& step = played(variant).steps[number];
                if (!step.at_the_next_frame) continue;
                ++seen;
                expect(*step.at_the_next_frame) << std::format("{} in `{}`: its place's pixels are as they were at the frame after it", said_of(number), variants[variant].name);
            }
        expect(seen >= 40u) << seen << " changes looked at";
    };

    "a session worked with the participants off and one with them shown give the same record, and the same film"_test = [] {
        const fs::path shown = recorded(0), hidden = recorded(off);
        const std::string one = but_for_began(shown), two = but_for_began(hidden);
        expect(one == two) << std::format("the records differ but for when they began:{}", first_apart(one, two));
        const auto filmed = [](const fs::path& record) {
            const fs::path film = temp_dir() / "acts-correct" / std::format("{}.webp", record.parent_path().parent_path().parent_path().parent_path().filename().string());
            std::ostringstream out, err;
            const std::vector<std::string> arguments{"mstudio", "work", "film", mcpplibs::os::fs::utf8(record), "--size", "640x400", "--fps", "5", "--out", mcpplibs::os::fs::utf8(film)};
            const int code = mstudio::cli::run(arguments, out, err);
            expect(fatal(code == 0)) << out.str() << err.str();
            return std::string(mcpplibs::os::fs::read(film).value_or(""));
        };
        const std::string full = filmed(shown), dark = filmed(hidden);
        expect(full.size() > 1000u) << full.size() << " bytes";
        expect(full == dark) << std::format("the films differ: {} and {} bytes", full.size(), dark.size());
    };

    "a moment sought is the picture a film shows there, to the byte, of the record and of a cut that follows"_test = [] {
        const fs::path record = recorded(0);
        const fs::path project = record.parent_path().parent_path().parent_path();
        // The director's cut of it, its camera left to the film.
        const fs::path cut = project.parent_path() / "follows.timeline.xdef.json";
        std::ostringstream out, err;
        const std::vector<std::string> arguments{"mstudio", "work", "cut", mcpplibs::os::fs::utf8(record), "--dir", mcpplibs::os::fs::utf8(project), "--size", "640x400", "--out",
                                                 mcpplibs::os::fs::utf8(cut)};
        expect(fatal(mstudio::cli::run(arguments, out, err) == 0)) << out.str() << err.str();
        auto made = hanim::timeline::read_timeline(mcpplibs::os::fs::read(cut).value_or(""), "follows.timeline.xdef.json");
        expect(fatal(made.has_value())) << (made ? "" : std::format("{}: {}", made.error().front().at, made.error().front().message));
        for (hanim::timeline::Track& track : made->tracks)
            if (track.name == "camera") track.clips.clear();
        expect(fatal(mcpplibs::os::fs::write_atomic(cut, hanim::timeline::write_timeline(*made)).has_value()));

        const double of_cut = mlibs::time::to_seconds(made->duration());
        for (const auto& [work, length] : {std::pair{record, 21.0}, std::pair{cut, of_cut}}) {
            const std::vector<double> moments = moments_of(length);
            const std::vector<std::string> walked = stills_of(work, project, moments, true), sought = stills_of(work, project, moments, false);
            for (std::size_t each = 0; each < moments.size(); ++each)
                expect(walked[each] == sought[each]) << std::format("{} at {} s: the picture sought is not the one walked to", work.filename().string(), moments[each]);
        }
    };

    "a still picture of a document taken while motions run has nothing of them"_test = [] {
        same_in_all("a preview's picture", [](const Step& step) { return step.stills; });
        expect(played(0).steps.front().stills.starts_with("done")) << played(0).steps.front().stills;
    };
}};
