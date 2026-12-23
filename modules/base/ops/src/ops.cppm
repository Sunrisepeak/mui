// mlibs.ops — a product's operation catalog (`<product>.ops.xdef.ts`,
// convergence plan §10.3; read as its JSON) to its generated code and listings:
//
//   - (when the catalog names a module) a C++ partition `<module>:catalog` holding `catalog`, an
//   array of
//     meng::agent::control::CatalogEntry (names, openas effects, parameters, result,
//     cost, undo, cancellation), which the product's control adapter uses;
//   - `<product>.ops.json`: the operations as tools (name, description, a JSON
//     schema of the parameters), what CLI and MCP bindings list;
//   - `<product>.ops.md`: the reference a person reads;
//   - with `--js`, a page's interface: `<product>.ops.js` (`bind(call)`, a method per operation) and its
//     declarations, `<product>.ops.d.ts` (ML15).
//
// Every problem is reported with its line, before anything is written.
export module mlibs.ops;

import std;

export namespace mlibs::ops {

struct OpParameter {
    std::string name, type, doc;
    bool optional = false;
    // Of a position: the form it is written in, which belongs to the subject's interface and not to every
    // world (the foundation plan's §6.13). `plane`: a point of a flat view, each coordinate 0 to 1;
    // `lattice-2d`: a cell [x, y] or a region [x, y, width, height] of a lattice of two dimensions. A world of
    // three dimensions adds forms (a ray, a volume) beside these; an operation's existing parameter keeps its own.
    std::string space;
    // A closed set: the words it takes (`values`), none outside them; empty, any value of its type.
    std::vector<std::string> values;
};
struct Operation {
    std::string name, effect, summary, result, cost = "instant", undo;
    bool person = false, cancellable = false;
    bool undoable = false;  // the host's history takes it back (undo, redo)
    // Its effect is that of what it runs (a node's action, an application's verb),
    // decided where that runs; `effect` is the most it can be.
    bool delegated = false;
    // It holds a terminal or a window while it runs (a development session, a server): a person's command line
    // runs it; an agent's entries (MCP, the protocol) list it not and refuse it, with the command to type.
    bool terminal = false;
    // Its subject tells every place it writes (Design::places_of): its parameters name none.
    bool places = false;
    std::vector<OpParameter> parameters;
    std::vector<std::string> examples;  // requests of it, each a JSON object on one line
    std::vector<std::string> keywords;  // words an intent may use for it that its summary does not
    std::vector<std::pair<std::string, std::string>> next;  // what to send next when it is done: why, and the request (a JSON object on one line)
    int line = 0;
};
// A task to begin with (D-186): the requests that do it, in order, each a JSON object on one line; `doc`, when to
// do it and how to tell it worked.
struct Task {
    std::string name, summary, doc;
    std::vector<std::string> steps;
    int line = 0;
};
// What must hold of a kind of request (D-324): the operations it applies to, the checker that holds it (`lint <rule>`,
// or an operation, `<product>/<operation>` when it is another catalog's), and a request it refuses and one it takes.
struct Rule {
    std::string name, summary, why, check, bad, good;
    std::vector<std::string> applies;
    int line = 0;
};
// An agent player's tier (plan §8.4): what it is shown, how soon its actions
// take effect after what it saw, how often it may act, which operations it uses.
struct Tier {
    std::string name, view = "drawn", doc;
    int reaction_ms = 0, actions_per_second = 0;
    std::vector<std::string> operations;
    int line = 0;
};
struct Catalog {
    std::string product, module, ns, doc;
    std::string partition = "catalog";  // the C++ partition (and its file's name)
    std::string generated = "src/control";  // where its outputs go, beside the catalog
    std::vector<Operation> operations;
    std::vector<Tier> tiers;
    std::vector<Task> tasks;
    std::vector<Rule> rules;
    // What it names of other catalogs, by whole name (`omui/ui.capture`): a step, a request sent next, what a rule
    // applies to. The workspace's lint finds each in its catalog; a program that carries both resolves it.
    std::vector<std::string> refers;
};

// A catalog's data kind is `ops`, at this version (its manifest's `kinds = { ops = 2 }`; a snapshot's `$format`).
inline constexpr int catalog_version = 2;

// The catalog in `text` — its JSON snapshot, `{"ops": {…}}` — (named `file`
// in messages), or every problem in it.
[[nodiscard]] std::expected<Catalog, std::vector<std::string>> read_catalog(std::string_view text,
                                                                            std::string_view file);
// The catalog file: <product>.ops.xdef.ts (defineOps, D-139: evaluated with the define modules its
// workspace's registry gives, mlibs.xdef; in no workspace — a plugin in a project or a person's directory — with
// `defineOps` alone), or its JSON.
[[nodiscard]] std::expected<Catalog, std::vector<std::string>> read_catalog_file(const std::filesystem::path& file);
[[nodiscard]] std::string emit_catalog_cpp(const Catalog& catalog, std::string_view source);
[[nodiscard]] std::string emit_catalog_json(const Catalog& catalog);
[[nodiscard]] std::string emit_catalog_markdown(const Catalog& catalog);
// A page's interface to the catalog (ML15): an ES module `<product>.ops.js` whose `bind(call)` gives an object with a
// method per operation, nested by the dots of its name after the product (`hanim.player.seek` → `player.seek`), each
// calling `call(name, args)` --- the page's transport to the program in its wasm module (an export that takes a
// request, a page endpoint, a worker) --- and `operations`, every name; and its declarations `<product>.ops.d.ts`: each
// method's parameters typed from the catalog (string, number, integer, bool, path, seconds, json; a closed set as a
// union of its words), optional where the catalog says, each documented with the operation's summary, effect and
// result. One method per operation, in the catalog's order, and nothing else.
[[nodiscard]] std::string emit_catalog_js(const Catalog& catalog);
[[nodiscard]] std::string emit_catalog_dts(const Catalog& catalog);

}  // namespace mlibs::ops
