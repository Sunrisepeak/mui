// mlibs.ops: a position's form, a catalog's tasks and examples, and a malformed catalog line by line. That
// every catalog of a repository reads clean and its committed outputs are current is the lint's `ops` rule, run in
// each repository over its own catalogs.
import std;
import mcpplibs.mtest;
import mlibs.ops;
import mcpplibs.os;
import mlibs.ts;

using namespace mcpplibs::mtest;
namespace gen = mlibs::ops;

UTest cases{"mlibs.ops", [] {
    "a position says the form it is written in: in the listing as x-space, an unknown form refused"_test = [] {
        const auto text = [](std::string_view space) {
            return std::format(R"({{"$format": "ops@2", "ops": {{
  "product": "x",
  "module": "x.control",
  "namespace": "x::control",
  "operations": [
    {{"name": "x.look", "effect": "read", "summary": "looks", "result": "json", "params": [
      {{"name": "at", "type": "json", "doc": "[x, y]", "space": "{}"}},
      {{"name": "depth", "type": "integer"}}]}}
  ]
}}}})", space);
        };
        const auto catalog = gen::read_catalog(text("lattice-2d"), "x.ops.xdef.json");
        expect(fatal(catalog.has_value()));
        const std::string listing = gen::emit_catalog_json(*catalog);
        expect(listing.contains(R"("at": {"description": "[x, y]", "x-space": "lattice-2d"})")) << listing;
        expect(listing.contains(R"("depth": {"type": "integer"})")) << "a parameter that is no position says none";
        expect(gen::emit_catalog_markdown(*catalog).contains("`at`: json in lattice-2d"));
        const auto unknown = gen::read_catalog(text("somewhere"), "x.ops.xdef.json");
        expect(!unknown && std::ranges::any_of(unknown.error(), [](const std::string& problem) { return problem.contains("space `somewhere` (plane, lattice-2d)"); }));
    };

    "a catalog's tasks and examples are requests as they are sent: checked against its operations, written to the table, the listing and the reference (D-186)"_test = [] {
        const auto catalog = gen::read_catalog(R"({"$format": "ops@2", "ops": {
  "product": "x", "module": "x.control", "namespace": "x::control", "doc": "A thing to look at and move.",
  "operations": [
    {"name": "x.look", "effect": "read", "summary": "looks", "result": "json", "params": [{"name": "at", "type": "json"}],
     "examples": [{"at": [1, 2]}]},
    {"name": "x.move", "effect": "reversible", "undo": "the request before", "summary": "moves", "undo": "x.move back", "next": [{"why": "see where it is", "request": {"op": "x.look", "at": [0, 0]}}], "params": [
      {"name": "by", "type": "number"}, {"name": "note", "type": "string", "optional": true}]},
    {"name": "x.rest", "effect": "read", "summary": "rests", "keywords": ["sleep", "idle"]}
  ],
  "tasks": [
    {"name": "look-then-move", "summary": "Look at a place, move, look again", "doc": "The place is where it was left.", "steps": [
      {"op": "x.look", "at": [1, 2]}, {"op": "x.move", "by": 0.5, "note": "a \"small\" step"}, {"op": "x.rest"}]}
  ]
}})", "x.ops.xdef.json");
        expect(fatal(catalog.has_value())) << (catalog ? std::string() : catalog.error().front());
        expect(catalog->operations[0].examples == std::vector<std::string>{R"({"op":"x.look","at":[1,2]})"});
        expect(catalog->operations[1].examples == std::vector<std::string>{R"({"op":"x.move","by":0.5,"note":"a \"small\" step"})"})
            << "an operation that shows none of its own shows a task's step: written once";
        expect(catalog->operations[2].examples == std::vector<std::string>{R"({"op":"x.rest"})"});
        const std::string table = gen::emit_catalog_cpp(*catalog, "x.ops.xdef.json");
        for (const std::string_view wanted : {"inline constexpr std::array<std::string_view, 1> examples_x_look{{", "\"{\\\"op\\\":\\\"x.look\\\",\\\"at\\\":[1,2]}\",",
                                              "false, examples_x_move, ", "inline constexpr std::array<std::string_view, 3> steps_look_then_move{{",
                                              "inline constexpr std::array<meng::agent::control::Task, 1> guide_tasks{{",
                                              "{\"look-then-move\", \"Look at a place, move, look again\", steps_look_then_move, std::string_view{carried::words + ",
                                              "inline constexpr meng::agent::control::Guide guide{\"A thing to look at and move.\", guide_tasks};"})
            expect(table.contains(wanted)) << wanted << "\n" << table;
        expect(table.contains("examples_x_rest, \"sleep idle\"},")) << "words an intent may use for it: what find reads";
        // Its prose in one block after its mark, carried apart from a page's program: each view of the words points into it.
        const std::size_t begins = table.find("R\"words(");
        expect(table.contains("inline constexpr char words_block[] = \"\\0\" \"omui.apart\\0\" \"data\\0\"") && begins != std::string::npos) << table;
        if (begins != std::string::npos) {
            const std::string_view words = std::string_view(table).substr(begins + 8, table.find(")words\"", begins) - begins - 8);
            const std::size_t at = words.find("The place is where it was left.");
            expect(at != std::string_view::npos && table.contains(std::format("std::string_view{{carried::words + {}, 31}}", at))) << table;
        }
        expect(table.contains("inline constexpr std::array<meng::agent::control::Way, 1> next_x_move{{") && table.contains("examples_x_move, \"\", next_x_move},")) << table;
        const std::string listing = gen::emit_catalog_json(*catalog);
        expect(listing.contains(R"("next": [{"why": "see where it is", "request": {"op":"x.look","at":[0,0]}}],)")) << listing;
        expect(listing.contains(R"("keywords": ["sleep", "idle"],)"));
        expect(listing.contains(R"("examples": [{"op":"x.look","at":[1,2]}],)") && listing.contains(R"("tasks": [)") && listing.contains(R"({"name": "look-then-move", "summary": "Look at a place, move, look again", "doc": "The place is where it was left.", "steps": [)"))
            << listing;
        expect(gen::emit_catalog_markdown(*catalog).contains("## Tasks to begin with") && gen::emit_catalog_markdown(*catalog).contains("**look-then-move** — Look at a place, move, look again\n\nThe place is where it was left."));

        // What a catalog shows is accepted as shown: a step that is no operation, an argument that is no parameter, one it needs left out.
        const auto broken = gen::read_catalog(R"({"$format": "ops@2", "ops": {
  "product": "x",
  "operations": [
    {"name": "x.look", "effect": "read", "summary": "looks", "params": [{"name": "at", "type": "json"}], "examples": [{"near": 1}]}
  ],
  "tasks": [
    {"name": "Look Around", "summary": "", "steps": [{"op": "x.fly"}]},
    {"name": "nothing", "summary": "does nothing", "steps": []}
  ]
}})", "x.ops.xdef.json");
        expect(!broken);
        if (broken) return;
        const auto says = [&](std::string_view text) { return std::ranges::any_of(broken.error(), [&](const std::string& problem) { return problem.contains(text); }); };
        expect(says("an example: `x.look` has no parameter `near`") && says("an example: `x.look` needs `at`"));
        expect(says("a task's name is lowercase words joined by `-`") && says("`x.fly` is not one of its operations") && says("task `nothing` has the requests that do it"));
    };

    "a closed set, a rule and another catalog's operation by its whole name (D-322): read, checked, written to the table, the listing and the reference"_test = [] {
        const auto catalog = gen::read_catalog(R"({"$format": "ops@2", "ops": {
  "product": "x", "module": "x.control", "namespace": "x::control", "doc": "A picture.",
  "operations": [
    {"name": "x.draw", "effect": "read", "summary": "draws", "params": [{"name": "format", "type": "string", "values": ["png", "svg"]}],
     "examples": [{"format": "svg"}], "next": [{"why": "see it whole", "request": {"op": "omui/ui.capture", "format": "png"}}]}
  ],
  "tasks": [{"name": "draw-and-look", "summary": "Draw, then see the window", "steps": [{"op": "x.draw", "format": "png"}, {"op": "omui/ui.capture"}]}],
  "rules": [
    {"name": "known-formats", "summary": "A picture is PNG or SVG.", "why": "Nothing else is drawn.", "applies": ["x.draw"], "check": "x.draw",
     "bad": {"op": "x.draw", "format": "gif"}, "good": {"op": "x.draw", "format": "png"}},
    {"name": "ids-named", "summary": "Each node has an id.", "why": "Edits find it.", "applies": ["x.draw", "omui/design.apply"], "check": "lint ids"}
  ]
}})", "x.ops.xdef.json");
        expect(fatal(catalog.has_value())) << (catalog ? std::string() : catalog.error().front());
        expect(catalog->operations[0].parameters[0].values == std::vector<std::string>{"png", "svg"});
        expect(catalog->refers == std::vector<std::string>{"omui/ui.capture", "omui/design.apply"}) << "each whole name once, in the order met";
        expect(catalog->tasks[0].steps[1] == R"({"op":"ui.capture"})") << "sent by its own name";
        expect(fatal(eq(catalog->rules.size(), std::size_t{2})));
        expect(catalog->rules[0].bad == R"({"op":"x.draw","format":"gif"})") << "a refused example as it is sent, its word unchecked";
        const std::string table = gen::emit_catalog_cpp(*catalog, "x.ops.xdef.json");
        for (const std::string_view wanted : {"{\"format\", \"string\", \"\", false, \"png svg\"},", "inline constexpr std::array<std::string_view, 2> applies_ids_named{{",
                                              "inline constexpr std::array<meng::agent::control::Rule, 2> guide_rules{{",
                                              "inline constexpr meng::agent::control::Guide guide{\"A picture.\", guide_tasks, guide_rules};"})
            expect(table.contains(wanted)) << wanted << "\n" << table;
        const std::string listing = gen::emit_catalog_json(*catalog);
        expect(listing.contains(R"("format": {"type": "string", "enum": ["png", "svg"]})")) << "a set is the schema's enum: what MCP gives\n" << listing;
        expect(listing.contains(R"("rules": [)") && listing.contains(R"("check": "lint ids"})") && listing.contains(R"("refers": ["omui/ui.capture", "omui/design.apply"])")) << listing;
        const std::string reference = gen::emit_catalog_markdown(*catalog);
        expect(reference.contains("`format`: string (png svg)") && reference.contains("## Rules") && reference.contains("**known-formats** — A picture is PNG or SVG.")) << reference;

        // A word outside its set, a rule no checker holds, a lint's rule with requests, a rule on no operation of its own.
        const auto broken = gen::read_catalog(R"({"$format": "ops@2", "ops": {
  "product": "x",
  "operations": [{"name": "x.draw", "effect": "read", "summary": "draws", "params": [{"name": "format", "type": "string", "values": ["png", "svg"]},
                  {"name": "size", "type": "integer", "optional": true, "values": ["1", "2"]}], "examples": [{"format": "gif"}]}],
  "rules": [
    {"name": "be-nice", "summary": "Be nice.", "why": "It is nicer.", "applies": ["x.draw"]},
    {"name": "ids-named", "summary": "Ids.", "why": "Edits.", "applies": ["x.paint"], "check": "lint ids", "good": {"op": "x.draw", "format": "png"}}
  ]
}})", "x.ops.xdef.json");
        expect(!broken);
        if (broken) return;
        const auto says = [&](std::string_view text) { return std::ranges::any_of(broken.error(), [&](const std::string& problem) { return problem.contains(text); }); };
        expect(says("`format` is \"gif\", none of its set") && says("a set is of words (a string or a kind), not integer"));
        expect(says("rule `be-nice` names what holds it (check)") && says("rule `ids-named` is held by the lint") && says("rule `ids-named` applies to `x.paint`, not an operation of the catalog"));
    };

    "a catalog declared in no workspace (a plugin in a person's directory): read with defineOps alone"_test = [] {
        const auto directory = std::filesystem::temp_directory_path() / "mlibs-ops-alone";
        std::error_code error;
        std::filesystem::remove_all(directory, error);
        std::filesystem::create_directories(directory, error);
        const auto file = directory / "x.ops.xdef.ts";
        expect(fatal(mcpplibs::os::fs::write_atomic(file, R"(import { defineOps } from "mlibs/define";
export default defineOps({
  product: "x", module: "x.control", namespace: "x::control",
  operations: [{ name: "x.look", effect: "read", summary: "looks", result: "json", examples: [{ op: "x.look" }] }],
});
)").has_value()));
        const auto catalog = gen::read_catalog_file(file);
        expect(fatal(catalog.has_value())) << (catalog ? std::string() : catalog.error().front());
        expect(catalog->product == "x" && catalog->operations.size() == 1 && catalog->operations[0].name == "x.look");
        expect(fatal(mcpplibs::os::fs::write_atomic(file, R"(import { defineOps } from "mlibs/define";
export default { product: "x" };
)").has_value()));
        const auto plain = gen::read_catalog_file(file);
        expect(!plain && plain.error().front().starts_with("x.ops.xdef.ts: ")) << "refused, the file named: " << (plain ? std::string("read") : plain.error().front());
        std::filesystem::remove_all(directory, error);
    };

    "a page's interface (ML15): a method per operation, nested by its name, calling it by that name; its parameters typed"_test = [] {
        const auto catalog = gen::read_catalog(R"json({"$format": "ops@2", "ops": {
  "product": "hanim",
  "doc": "hanim's page runtime",
  "operations": [
    {"name": "hanim.load", "effect": "reversible", "undo": "the request before", "summary": "loads a document", "result": "json", "params": [
      {"name": "document", "type": "path", "doc": "the document"},
      {"name": "fit", "type": "string", "optional": true, "values": ["contain", "cover"]}]},
    {"name": "hanim.player.seek", "effect": "reversible", "undo": "seek back", "undoable": true, "summary": "moves to a moment */ (not a comment's end)", "params": [
      {"name": "at", "type": "seconds"}]},
    {"name": "hanim.player.play", "effect": "reversible", "undo": "the request before", "summary": "plays", "params": [
      {"name": "loop", "type": "bool", "optional": true}]},
    {"name": "hanim.player", "effect": "read", "summary": "the player's state"},
    {"name": "hanim.input.set", "effect": "reversible", "undo": "the request before", "summary": "sets an input", "params": [
      {"name": "name", "type": "string"}, {"name": "value", "type": "json"}, {"name": "frame", "type": "integer", "optional": true}]},
    {"name": "hanim.2d-view", "effect": "read", "summary": "a name that is no JavaScript name"}
  ]
}})json", "hanim.ops.xdef.json");
        expect(fatal(catalog.has_value())) << (catalog ? std::string() : catalog.error().front());
        const std::string js = gen::emit_catalog_js(*catalog);
        const std::string dts = gen::emit_catalog_dts(*catalog);
        // Run in a QuickJS: bind with a call that records, then call every method the object has.
        const std::string probe = R"js(import { bind, operations } from "hanim/ops";
const calls = [];
const api = bind((name, args) => { calls.push({ name, args }); return Promise.resolve(name); });
const paths = [];
const walk = (node, at) => {
  for (const key of Object.keys(node)) {
    const value = node[key];
    if (typeof value === "function") { paths.push([...at, key].join(".")); value({ probe: key }); }
    else walk(value, [...at, key]);
  }
};
walk(api, []);
export default { kind: "probe", format: "probe@1", value: { operations: [...operations], paths, calls } };
)js";
        const auto ran = mlibs::ts::evaluate_source(probe, "probe.js", mlibs::ts::DataOptions{.modules = {{"hanim/ops", js}}});
        expect(fatal(ran.has_value())) << (ran ? "" : ran.error().message);
        expect(ran->json.contains(R"("operations":["hanim.load","hanim.player.seek","hanim.player.play","hanim.player","hanim.input.set","hanim.2d-view"])"))
            << "every name, in the catalog's order: " << ran->json;
        expect(ran->json.contains(R"("paths":["load","player.$","player.seek","player.play","input.set","_2d_view"])"))
            << "a method per operation, nested by its name; a namespace's own call as `$`; a name made a JavaScript name: " << ran->json;
        for (const auto& operation : catalog->operations)
            expect(ran->json.contains(std::format(R"("name":"{}")", operation.name))) << operation.name << " is called by its name";
        expect(ran->json.contains(R"({"name":"hanim.player.seek","args":{"probe":"seek"}})")) << "the arguments as given";
        // The declarations: one method each, its parameters typed and optional as the catalog says.
        expect(dts.contains(R"(export interface HanimOps {)")) << dts;
        expect(dts.contains(R"("load"(args: { "document": string; "fit"?: "contain" | "cover"; }): Promise<unknown>;)")) << dts;
        expect(dts.contains(R"("seek"(args: { "at": number; }): Promise<unknown>;)")) << dts;
        expect(dts.contains(R"("play"(args?: { "loop"?: boolean; }): Promise<unknown>;)")) << "all optional: the argument too";
        expect(dts.contains(R"("set"(args: { "name": string; "value": unknown; "frame"?: number; }): Promise<unknown>;)")) << dts;
        expect(dts.contains(R"("$"(args?: Record<string, never>): Promise<unknown>;)")) << "the namespace's own call, taking nothing";
        expect(dts.contains("moves to a moment *\\/ (not a comment's end)") && !dts.contains("moment */ (not")) << "a summary does not close its comment";
        expect(dts.contains("Effect: reversible, undoable.")) << "the effect, and that it is undoable";
        expect(dts.contains(R"(export declare const operations: readonly ["hanim.load", "hanim.player.seek")"));
        expect(dts.contains("export declare function bind(call: Call): HanimOps;"));
        std::size_t methods = 0;
        for (std::size_t at = dts.find("): Promise<unknown>;"); at != std::string::npos; at = dts.find("): Promise<unknown>;", at + 1)) ++methods;
        expect(eq(methods, catalog->operations.size())) << "one method per operation and nothing else";
    };

    "a malformed catalog is reported line by line"_test = [] {
        const auto broken = gen::read_catalog(R"({"$format": "ops@2", "ops": {
  "product": "x",
  "module": "x.control",
  "namespace": "x::control",
  "operations": [
    {"name": "Bad Name", "effect": "maybe", "summary": "something"},
    {"name": "x.change", "effect": "reversible", "undo": "the request before", "summary": "changes"},
    {"name": "x.run", "effect": "read", "delegated": true, "summary": "runs what it names"},
    {"name": "x.peek", "effect": "read", "undoable": true, "summary": "reads"}
  ]
}})", "x.ops.xdef.json");
        expect(!broken) << "refused";
        if (broken) return;
        const auto& problems = broken.error();
        const auto says = [&](std::string_view text) { return std::ranges::any_of(problems, [&](const std::string& p) { return p.find(text) != std::string::npos; }); };
        expect(says("x.ops.xdef.json:6") && says("dotted lowercase")) << "the bad name at its line";
        expect(says("not read, reversible, irreversible or external")) << "the bad effect";
        expect(says("say how it is undone")) << "a change without its undo";
        expect(says("the most that can be")) << "a delegated operation's bound is above read";
        expect(says("only a reversible operation is in the history")) << "a read is not undoable";
    };
}};
