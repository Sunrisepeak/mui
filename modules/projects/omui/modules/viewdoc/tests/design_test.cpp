// The view documents' subject (VD1), as an agent and a generic editor reach it: the tree of a directory's interfaces,
// each element's properties typed by its component's contract, changes spliced into the author's own text — comments
// and layout kept — and taken back to the bytes, what would not read refused at its place; and the design service's
// suite over three of Meng Studio's plugins' views.
import std;
import mcpplibs.mtest;
import mcpplibs.mtest.bench;
import mcpplibs.os;
import mlibs.json;
import openas;
import mrender.vector;
import omui.host.headless;
import omui.view;
import omui.ui.base;
import omui.viewdoc.design;
import meng.agent.cts;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
using omui::viewdoc::design::Views;

namespace {

constexpr std::array<std::string_view, 3> plugins{"formula/ui/formula-designer", "vector/ui/vector-tools", "world/ui/world-panel"};

std::string read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

std::filesystem::path empty_directory(std::string_view name) {
    const auto directory = std::filesystem::temp_directory_path() / "omui-viewdoc-design" / name;
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    return directory;
}
void write(const std::filesystem::path& file, std::string_view text) {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

// A directory with three plugins' views, as their authors wrote them: the first in the directory's own `ui/`, the
// others where their plugins keep them.
std::filesystem::path fresh(std::string_view name) {
    omui::register_base_components();
    const auto directory = empty_directory(name);
    const auto from = std::filesystem::path(std::source_location::current().file_name()).parent_path() / "../../../../mstudio/modules/plugins";
    for (const std::string_view one : plugins) {
        const std::string text = read(from / (std::string(one) + ".view.xdef.ts"));
        const std::string_view file = one.substr(one.rfind('/') + 1);
        const std::string_view plugin = one.substr(0, one.find('/'));
        const auto at = plugin == "formula" ? directory / "ui" : directory / "plugins" / plugin / "ui";
        write(at / (std::string(file) + ".view.xdef.ts"), text);
    }
    return directory;
}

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

struct Desk {
    std::filesystem::path           directory;
    Views                           views;
    std::shared_ptr<agent::Changes> book = std::make_shared<agent::Changes>();
    agent::SubjectSession           session;

    explicit Desk(std::filesystem::path at)
        : directory(std::move(at)), views(directory), session({&views}, {.actor = {openas::Kind::person, "you", {}}, .changes = book}) {}
    Answered    ask(const std::string& line) { return ::ask(session, line); }
    std::string text(std::string_view file) const { return read(directory / file); }
    // A node's property as `props` gives it.
    std::optional<agent::DesignProperty> property(std::string_view address, std::string_view name) {
        const auto all = views.properties(address);
        expect(fatal(all.has_value())) << all.error_or("");
        for (const agent::DesignProperty& one : *all)
            if (one.name == name) return one;
        return std::nullopt;
    }
    std::vector<std::string> children(std::string_view address) {
        const auto all = views.children(address);
        expect(fatal(all.has_value())) << all.error_or("");
        std::vector<std::string> out;
        for (const agent::DesignNode& one : *all) out.push_back(one.address);
        return out;
    }
};

constexpr std::string_view formula = "ui/formula-designer.view.xdef.ts";

// A view that computes what it says: what a module computes is not written.
constexpr std::string_view computed_view = R"ts(import { defineView } from "openmui/define";

const gap = 4;
const caption = (of: string) => ({ expr: "tr('" + of + "')" });

export default defineView({
  omui: "0.1",
  view: {
    signals: { count: { type: "int", value: 2 } },
    root: {
      type: "column",
      id: "root",
      props: { gap: gap * 2, padding: 8 },
      children: [
        { type: "text", id: "title", props: { text: caption("title") } },
        { if: "count > 1", then: [{ type: "text", id: "many", props: { text: "Several" } }] },
      ],
    },
  },
});
)ts";

// A small view with a button, and its states.
constexpr std::string_view small = R"ts(import { defineView } from "openmui/define";

export default defineView({
  omui: "0.1",
  view: {
    signals: { who: { type: "string", provided: true } },
    models: { rows: "row" },
    root: {
      type: "column",
      id: "root",
      props: { padding: 10, gap: 8, background: "background" },
      children: [
        { type: "button", id: "go", props: { label: "Go" } },
        { type: "text", id: "greeting", props: { text: { expr: "'Hello ' + who" } } },
        { for: "row", in: "rows", body: [{ type: "text", props: { text: { expr: "row.name" } } }] },
      ],
    },
  },
});
)ts";

constexpr std::string_view full = R"ts(import { defineFixture } from "omui/viewdoc";

export default defineFixture({ width: 200, height: 120, theme: "dark", signals: { who: "Ada" }, models: { rows: [{ key: "a", name: "First" }] } });
)ts";

std::filesystem::path small_directory(std::string_view name) {
    omui::register_base_components();
    const auto directory = empty_directory(name);
    write(directory / "small.view.xdef.ts", small);
    write(directory / "fixtures" / "small.full.fixture.xdef.ts", full);
    write(directory / "fixtures" / "small.default.fixture.xdef.json", R"({"$format":"fixture@1","fixture":{"width":200,"height":120}})");
    return directory;
}

std::array<std::uint8_t, 4> pixel(const agent::Picture& picture, std::size_t x, std::size_t y) {
    std::array<std::uint8_t, 4> out{};
    for (std::size_t channel = 0; channel < 4; ++channel) out[channel] = static_cast<std::uint8_t>(picture.bytes[(y * picture.width + x) * 4 + channel]);
    return out;
}

agent::Picture drawn(Views& views, std::string_view at, double scale = 1) {
    auto picture = views.preview({.at = std::string(at), .asset = {}, .format = {}, .scale = scale, .let_go = {}});
    expect(fatal(picture.has_value())) << picture.error_or("");
    return std::move(*picture);
}

}  // namespace

UTest cases{"omui.viewdoc.design", [] {
    static const auto measured = omui::headless_fonts();  // the program's text measure, which a host installs
    "the tree: a directory's documents, their elements by id as they nest, if and for, signals and models"_test = [] {
        Desk desk(fresh("tree"));
        expect(desk.children("") == std::vector<std::string>{"formula-designer", "vector-tools", "world-panel"}) << desk.children("");
        expect(desk.children("formula-designer") == std::vector<std::string>{"formula-designer/formula", "formula-designer/signals", "formula-designer/models"})
            << desk.children("formula-designer");
        const auto inside = desk.children("formula-designer/formula");
        expect(fatal(inside.size() == 4)) << inside;
        expect(inside[0] == "formula-designer/formula/title" && inside[3] == "formula-designer/formula/3") << inside;
        expect(desk.children("formula-designer/formula/3") == std::vector<std::string>{"formula-designer/formula/3/0"});
        expect(desk.children("formula-designer/signals") == std::vector<std::string>{"formula-designer/signals/of", "formula-designer/signals/moment"});
        for (const std::string_view file : {"ui/formula-designer.view.xdef.ts", "plugins/vector/ui/vector-tools.view.xdef.ts", "plugins/world/ui/world-panel.view.xdef.ts"}) {
            const Answered checked = desk.ask(std::format(R"({{"op":"view.check","file":"{}"}})", file));
            expect(checked.error.empty() && checked.data.has_value()) << file << checked.error;
        }
        const auto written = desk.views.source_of("formula-designer/formula/title");
        expect(fatal(written.has_value())) << written.error_or("");
        expect(written->path == formula && written->line > 10) << written->path << written->line;
    };

    "properties: typed by the contract, an expression shown as one, what the module computes not written"_test = [] {
        Desk desk(fresh("props"));
        const auto text = desk.property("formula-designer/formula/title", "text");
        expect(fatal(text.has_value()));
        expect(text->type == agent::ValueType::text && text->unit == "expr" && text->value.contains("formula.designer.title") && !text->write.empty()) << text->value;
        const auto gap = desk.property("formula-designer/formula", "gap");
        expect(fatal(gap.has_value()));
        expect(gap->type == agent::ValueType::number && gap->value == "6") << gap->value;
        const auto type = desk.property("formula-designer/formula/title", "type");
        expect(fatal(type.has_value()));
        expect(type->type == agent::ValueType::choice && type->values.contains("button"));
        const auto align = desk.property("formula-designer/formula", "align");
        expect(fatal(align.has_value()));
        expect(align->type == agent::ValueType::choice && align->value == "null" && align->values.contains("center")) << align->values;

        const auto directory = empty_directory("computed");
        write(directory / "computed.view.xdef.ts", computed_view);
        Desk made(directory);
        const auto computed = made.property("computed/root", "gap");
        expect(fatal(computed.has_value()));
        expect(computed->write.empty() && computed->computed.starts_with("computed.view.xdef.ts:") && computed->value == "8") << computed->computed;
        const auto padding = made.property("computed/root", "padding");
        expect(padding && !padding->write.empty() && padding->computed.empty());
        expect(made.property("computed/root/title", "text")->write.empty());
        expect(made.children("computed/root") == std::vector<std::string>{"computed/root/title", "computed/root/1"});
        expect(made.children("computed/root/1") == std::vector<std::string>{"computed/root/1/then", "computed/root/1/else"});
        // Put into an else that is not there: it is made, and goes with it.
        const std::string before = made.text("computed.view.xdef.ts");
        expect(made.ask(R"({"op":"view.insert","node":"computed/root/1/else","value":{"type":"text","props":{"text":"One"}}})").error.empty());
        expect(made.children("computed/root/1/else") == std::vector<std::string>{"computed/root/1/else/text"});
        expect(made.ask(R"({"op":"undo"})").error.empty());
        expect(made.text("computed.view.xdef.ts") == before) << made.text("computed.view.xdef.ts");
    };

    // The design service's suite: structure, types, writes, a value written and taken back, the sources.
    agent::cts::declare_design({.make = []() -> std::unique_ptr<agent::DesignSubject> {
                                    static int made = 0;
                                    return std::make_unique<Views>(fresh(std::format("suite-{}", ++made)));
                                },
                                .address = "formula-designer/formula/terms.title",
                                .property = "style",
                                .value = R"json("caption")json",
                                .picture = "formula-designer",
                                .x = 20,
                                .y = 18,
                                .drawn = "formula-designer/formula/title"},
                               {.subject = "omui.viewdoc"});

    "a value set by an agent's request and by the properties panel's: written where it is, comments kept, undone to the bytes"_test = [] {
        Desk desk(fresh("set"));
        const std::string before = desk.text(formula);
        // The panel's: the property's own request, filled.
        const auto gap = desk.property("formula-designer/formula", "gap");
        expect(fatal(gap.has_value()));
        const auto request = agent::fill(gap->write, {.value = "20", .parent = {}, .address = {}, .index = {}});
        expect(fatal(request.has_value())) << request.error_or("");
        expect(desk.ask(*request).error.empty());
        expect(desk.text(formula).contains("gap: 20, padding: 12") && desk.text(formula).starts_with("// The formula designer's view")) << desk.text(formula);
        expect(desk.ask(R"({"op":"undo"})").error.empty() && desk.text(formula) == before);
        // An agent's, of an expression: its text inside its `expr`.
        expect(desk.ask(R"({"op":"view.set","node":"formula-designer/formula/title","property":"text","value":"of"})").error.empty());
        expect(desk.text(formula).contains(R"(text: { expr: "of" }, style: "label")")) << desk.text(formula);
        expect(desk.ask(R"({"op":"undo"})").error.empty() && desk.text(formula) == before);
        // A member it did not have, and one taken out.
        expect(desk.ask(R"({"op":"view.set","node":"formula-designer/formula/title","property":"grow","value":1})").error.empty());
        expect(desk.text(formula).contains("grow: 1 }")) << desk.text(formula);
        expect(desk.ask(R"({"op":"undo"})").error.empty() && desk.text(formula) == before);
        expect(desk.ask(R"({"op":"view.set","node":"formula-designer/formula/title","property":"style","value":null})").error.empty());
        expect(!desk.property("formula-designer/formula/title", "style")->value.contains("label"));
        expect(desk.ask(R"({"op":"undo"})").error.empty() && desk.text(formula) == before);
    };

    "an element put in, moved, copied and taken out: each told by its node and undone to the bytes"_test = [] {
        Desk desk(fresh("structure"));
        const std::string before = desk.text(formula);
        const auto done = [&](const std::string& line, std::string_view node, std::vector<std::string> inside, std::source_location at = std::source_location::current()) {
            const Answered answer = desk.ask(line);
            expect(answer.error.empty(), at) << line << answer.error;
            expect(desk.children(node) == inside, at) << line << desk.children(node);
            expect(desk.ask(R"({"op":"undo"})").error.empty(), at);
            expect(desk.text(formula) == before, at) << "undone to the bytes: " << desk.text(formula);
        };
        const std::string root = "formula-designer/formula";
        const auto under = [&](std::initializer_list<std::string_view> words) {
            std::vector<std::string> out;
            for (const std::string_view word : words) out.push_back(root + "/" + std::string(word));
            return out;
        };
        // Given no id and no content: an id of its kind, and its name shown.
        done(R"({"op":"view.insert","node":"formula-designer/formula","index":1,"value":{"type":"button"}})", root, under({"title", "button", "source", "terms.title", "4"}));
        expect(desk.ask(R"({"op":"view.insert","node":"formula-designer/formula","value":{"type":"button"}})").error.empty());
        expect(desk.text(formula).contains(R"(props: { text: "Button" })")) << desk.text(formula);
        expect(desk.ask(R"({"op":"undo"})").error.empty() && desk.text(formula) == before);
        done(R"({"op":"view.move","node":"formula-designer/formula/terms.title","into":"formula-designer/formula","index":0})", root,
             under({"terms.title", "title", "source", "3"}));
        done(R"({"op":"view.insert","node":"formula-designer/formula","index":2,"from":"formula-designer/formula/source"})", root,
             under({"title", "source", "source-2", "terms.title", "4"}));
        done(R"({"op":"view.remove","node":"formula-designer/formula/source"})", root, under({"title", "terms.title", "2"}));
        done(R"({"op":"view.insert","node":"formula-designer/signals","value":{"name":"shown","type":"bool","value":true}})", "formula-designer/signals",
             {"formula-designer/signals/of", "formula-designer/signals/moment", "formula-designer/signals/shown"});
        // Several as one: a row and what goes in it.
        const Answered row = desk.ask(
            R"({"op":"view.edit","edits":[{"op":"view.insert","node":"formula-designer/formula","value":{"type":"row","id":"bar"}},{"op":"view.insert","node":"formula-designer/formula/bar","value":{"type":"button","props":{"text":"Derive"}}}]})");
        expect(row.error.empty()) << row.error;
        expect(desk.children(root + "/bar") == std::vector<std::string>{root + "/bar/button"});
        expect(desk.ask(R"({"op":"undo"})").error.empty() && desk.text(formula) == before) << desk.text(formula);
    };

    "what would not read is refused at its place, and the text stays"_test = [] {
        Desk desk(fresh("refused"));
        const std::string before = desk.text(formula);
        const Answered unknown = desk.ask(R"({"op":"view.set","node":"formula-designer/formula/title","property":"type","value":"buton"})");
        expect(unknown.error.contains("formula-designer.view.xdef.ts:") && unknown.error.contains("button")) << unknown.error;
        const Answered bad = desk.ask(R"({"op":"view.set","node":"formula-designer/formula/title","property":"text","value":"of +"})");
        expect(bad.error.contains("formula-designer.view.xdef.ts:")) << bad.error;
        for (const std::string_view line : {R"({"op":"view.remove","node":"formula-designer/formula"})", R"({"op":"view.remove","node":"formula-designer/signals"})",
                                            R"({"op":"view.move","node":"formula-designer/formula/3","into":"formula-designer/formula/3","index":0})",
                                            R"({"op":"view.insert","node":"formula-designer/formula/3","value":{"type":"text"}})"}) {
            const Answered refused = desk.ask(std::string(line));
            expect(!refused.error.empty()) << line;
        }
        // A signal an expression still names stays.
        const Answered named = desk.ask(R"({"op":"view.remove","node":"formula-designer/signals/of"})");
        expect(named.error.contains("of")) << named.error;
        expect(desk.text(formula) == before);
    };

    "states: drawn as their fixtures say, side by side and named; the node at a point; values as they are now"_test = [] {
        Desk desk(small_directory("states"));
        const auto one = drawn(desk.views, "small");
        expect(one.width == 200 && one.height == 120 && one.bytes.size() == 200u * 120u * 4u) << one.width << one.height;
        const auto twice = drawn(desk.views, "small", 2);
        expect(twice.width == 400 && twice.height == 240);
        const auto extent = desk.views.extent("small@default,full");
        expect(extent && extent->width == 416 && extent->height == 142) << (extent ? extent->width : 0);
        const auto board = drawn(desk.views, "small@default,full");
        expect(board.width == 416 && board.height == 142);
        // The first light, the second dark as its fixture says.
        const auto light = pixel(board, 190, 130), dark = pixel(board, 406, 130);
        expect(light[0] > 200 && dark[0] < 80) << int(light[0]) << int(dark[0]);
        expect(drawn(desk.views, "small@*").width == 416);
        expect(!desk.views.preview({.at = "small@none", .asset = {}, .format = {}, .let_go = {}}).has_value());
        const auto at = desk.views.at("small", 20, 20, 0);
        expect(fatal(at.has_value() && !at->empty())) << at.error_or("nothing there");
        expect(at->front() == "small/root/go" && std::ranges::contains(*at, std::string("small/root"))) << at->front();
        const auto boxes = desk.views.boxes("small", 0);
        expect(boxes && std::ranges::contains(*boxes, std::string("small/root/go"), &agent::DesignBox::address));
        // What only one of the states has is found where that one is drawn; what each has, in the first.
        const auto both = desk.views.boxes("small@default,full", 0);
        expect(fatal(both.has_value()));
        for (const agent::DesignBox& box : *both) {
            const bool everywhere = std::ranges::contains(*boxes, box.address, &agent::DesignBox::address);
            expect(everywhere ? box.x + box.width <= 200 : box.x >= 216 && box.width > 0) << box.address << box.x;
        }
        expect(both->size() > boxes->size()) << "the row its list has in one state alone";
        const auto now = desk.views.properties("small/root/greeting");
        expect(fatal(now.has_value()));
        const auto found = std::ranges::find(*now, "text.now", &agent::DesignProperty::name);
        expect(fatal(found != now->end()));
        expect(found->value == R"("Hello ")" && found->write.empty()) << found->value;
        const auto full_now = desk.views.at("small@full", 15, 90, 0);
        expect(full_now.has_value() && !full_now->empty()) << full_now.error_or("nothing there");
    };

    "a fixture's variants are states of their own: its data, looked at otherwise; a file of the same name is the state"_test = [] {
        Desk desk(small_directory("variants"));
        write(desk.directory / "fixtures" / "small.default.fixture.xdef.json",
              R"({"$format":"fixture@1","fixture":{"width":200,"height":120,"variants":{"narrow":{"width":100},"night":{"theme":"dark"},"full":{"width":50}}}})");
        const auto narrow = drawn(desk.views, "small@narrow"), night = drawn(desk.views, "small@night");
        expect(narrow.width == 100 && narrow.height == 120 && night.width == 200) << narrow.width << night.width;
        expect(pixel(night, 190, 110)[0] < 80);
        // The default, its two, and the file's `full`: four on the board, two by two, each 200 by 120 under its name.
        const auto all = desk.views.extent("small@*");
        expect(all && all->width == 2 * 200 + 16 && all->height == 2 * (22 + 120) + 16) << (all ? all->width : 0) << (all ? all->height : 0);
        write(desk.directory / "fixtures" / "small.default.fixture.xdef.json", R"({"$format":"fixture@1","fixture":{"variants":{"narrow":{"signals":{}}}}})");
        const auto wrong = desk.views.preview({.at = "small@narrow", .asset = {}, .format = {}, .let_go = {}});
        expect(!wrong.has_value() && wrong.error().contains("narrow") && wrong.error().contains("signals")) << (wrong ? "" : wrong.error());
    };

    "the list a window draws: glyphs as their outlines, the same size as the picture"_test = [] {
        Desk desk(small_directory("list"));
        const auto shown = desk.views.drawing("small@default,full", 0);
        expect(fatal(shown.has_value())) << shown.error_or("");
        expect(shown->width == 416 && shown->height == 142 && !shown->list->empty() && shown->list->balanced());
        expect(std::ranges::none_of(shown->list->commands(), [](const mrender::Command& one) { return std::holds_alternative<mrender::DrawGlyphs>(one); }));
        expect(std::ranges::any_of(shown->list->commands(), [](const mrender::Command& one) { return std::holds_alternative<mrender::FillPath>(one); }));
    };

    "a document that stops reading keeps its picture and says why; one that never read says why"_test = [] {
        Desk desk(small_directory("broken"));
        const auto good = drawn(desk.views, "small");
        std::string text(small);
        text.replace(text.find(R"(type: "button")"), 14, R"(type: "buttom")");
        write(desk.directory / "small.view.xdef.ts", text);
        const auto kept = drawn(desk.views, "small");
        expect(kept.width == good.width && kept.bytes != good.bytes);
        // Below what says why, the picture is the last good one.
        const std::size_t below = 60u * 200u * 4u;
        expect(kept.bytes.substr(below) == good.bytes.substr(below));
        const auto never = empty_directory("never");
        write(never / "small.view.xdef.ts", text);
        Views other(never);
        const auto refused = other.preview({.at = "small", .asset = {}, .format = {}, .let_go = {}});
        expect(!refused.has_value() && refused.error().contains("small.view.xdef.ts:") && refused.error().contains("button")) << refused.error_or("");
    };
}};

// The answer to an edit is within a frame: `OMUI_BENCH=1 mcpp test --profile release -p modules/projects/omui/modules/viewdoc design_test`.
static Bench large_edit{"omui.viewdoc.design/a change of a 200-element document",
                        skip_if{mcpplibs::os::env::get("OMUI_BENCH").value_or("").empty(), "a budget is of a release build: OMUI_BENCH=1"},
                        at_most{"edit", 0.016}, [] {
    const auto directory = empty_directory("large");
    std::string rows;
    for (int index = 0; index < 199; ++index)
        rows += std::format("        {{ type: \"text\", id: \"row-{}\", props: {{ text: \"Row {}\" }} }},\n", index, index);
    write(directory / "large.view.xdef.ts",
          std::format("// Many rows.\nimport {{ defineView }} from \"openmui/define\";\n\nexport default defineView({{\n  omui: \"0.1\",\n  view: {{\n    root: {{\n"
                      "      type: \"column\",\n      id: \"list\",\n      children: [\n{}      ],\n    }},\n  }},\n}});\n",
                      rows));
    omui::register_base_components();
    Desk desk(directory);
    std::vector<double> times;
    int count = 0;
    bench::each("edit", [&](bench::lap&) {
        const std::string line = std::format(R"({{"op":"view.set","node":"large/list/row-{}","property":"text","value":"Changed {}"}})", count % 199, count);
        ++count;
        const auto begun = std::chrono::steady_clock::now();
        const Answered answer = desk.ask(line);
        times.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count());
        expect(answer.error.empty()) << answer.error;
    });
    std::ranges::sort(times);
    std::println("view.set of a 200-element document: median {:.2f} ms, worst {:.2f} ms of {}", times[times.size() / 2], times.back(), times.size());
}};
