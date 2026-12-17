// omui.generate:generation — runtime generation as an application ships (D-144,
// convergence plan W5): interface an Agent makes while the application runs,
// put into the surfaces the application declares, through stages each asked
// for and each readable —
//
//     draft → validated → prepared → previewed → committed
//
// A draft is a view document (or, where generation is open to code, code that
// makes one, evaluated sandboxed). It is checked against what the application
// registers, the limits and how open generation is; built without being shown;
// shown unseen for a picture before and after; then made its surface's next
// version, which undo takes back. Nothing a draft says runs before it is
// validated, and a draft that fails changes nothing.
//
//     omui::generate::Generation generation(runtime, {
//         .openness = omui::generate::Openness::data,
//         .surfaces = {{"extras", "cards the user's agent adds under the plan"}},
//     });
//
// The operations are generate.ops.xdef.ts's (the application's verbs, served
// over the protocol and MCP); the class's functions are the same steps for a
// host's own code.
export module omui.generate:generation;

import std;
import omui.core;
import omui.view;
import omui.viewdoc;
import omui.agent;  // the protocol's types, background tasks
import mlibs.compose;
import :a2ui;
import :replay;

export namespace omui::generate {

// Names of omui.agent this interface uses unqualified.
using agent::CaptureFn;
using agent::TaskBroker;


// How open runtime generation is (the convergence plan §2.8): the developer
// sets it in omui.config.ts for development and a release, the user's
// settings and the session only narrow it.
//   off      nothing generated is taken
//   data     view documents only: no code, no verbs invoked
//   limited  code may make the document; only the components and verbs listed
//   all      code and documents, with every registered component and verb
enum class Openness : std::uint8_t { off, data, limited, all };
[[nodiscard]] std::string_view openness_name(Openness openness) noexcept;
[[nodiscard]] std::optional<Openness> parse_openness(std::string_view text) noexcept;

// A place generated interface may go, and what it is for: a slot the application's view shows (a view document's
// `slot`, a script's slot()), or its theme (G8, D-253: a draft is an overlay — the tokens it changes — over the theme
// it shows with none; its versions, preview, commit and undo are a view surface's).
struct Surface {
    enum class Kind : std::uint8_t { view, theme };
    std::string name;
    std::string doc;
    Kind        kind = Kind::view;
};

// Code that makes a view document (limited, all): its language ("ts") and
// text in, the document's JSON out, or why not. The host gives it, sandboxed
// and bounded (the player's QuickJS: memory, time).
using EvaluateFn = std::function<std::expected<std::string, std::string>(std::string_view language, std::string_view code)>;

struct GenerationOptions {
    Openness             openness = Openness::data;
    std::vector<Surface> surfaces;
    // A draft's limits: its document's bytes, and its nodes (elements,
    // conditions, lists, slots).
    std::size_t max_bytes = 256 * 1024;
    std::size_t max_nodes = 2000;
    // limited: the components a draft may use and the verbs it may invoke.
    std::vector<std::string> components, verbs;
    // The previews' pictures: the runtime's (Runtime::capture_png, what its
    // host draws) unless given.
    CaptureFn  capture;
    EvaluateFn evaluate;
    // A theme surface's drafts: an overlay (`{ "colors": { "accent": "#7c3aed" } }`, as a theme file's layer writes
    // tokens) composed over the application's theme, "" its theme with none — or why not (every mistake at its JSON
    // pointer). The application gives it (omui.theme composes); none: a theme surface takes no draft.
    std::function<std::expected<Theme, std::string>(std::string_view overlay)> theme;
    // The host's signals a document's `"provided": true` ones bind to.
    std::function<std::optional<Signal<Value>>(std::string_view name)> provide;
    // Where the versions are kept (their documents and an index), to be
    // shown again when the application starts — each one checked again
    // first, against what is registered and how open generation is then; one
    // that no longer passes is not shown, and generate.surfaces says why.
    // Empty: kept only while it runs.
    std::filesystem::path directory;
    // Or kept in the host's store of text by key, each a file's name ("index.json", "look-1.overlay.json") and its
    // text: the Web host's page storage, where a page's files do not outlive it.
    std::function<std::optional<std::string>(std::string_view name)>             read_kept;
    std::function<std::expected<void, std::string>(std::string_view name, std::string_view text)> write_kept;
    // Where a draft asked for in the background runs (generate.draft
    // {background}): the application's task broker. None: drafts are made at once.
    TaskBroker* tasks = nullptr;
    // The design shown in place (G8, D-253; generate.replay): how the application was designed — a replay
    // (mlibs.agent's replay@1, which design.history.export writes) the developer ships — played in it, each
    // step's texts run by `show` in place of its scripts', `restore` its own again. It is the application's own,
    // shown whatever generation's openness. Empty: generate.replay says it ships none, and how to.
    std::string           replay;       // the replay's text
    std::string           replay_file;  // its name, in problems
    std::string           replay_course;  // the id of a path of the application's its course lies on (else the card's line)
    std::string           replay_sound;   // where its show's sound is (generation.replay.sound: the page serves it), off until turned on
    std::string           replay_show;       // its show's text (a hanim.timeline, design.show): each step for its beat
    std::string           replay_show_file;  // its name, in problems
    ShowTextsFn           show;
    std::function<void()> restore;
};

// Registers the generate.* verbs with the runtime for as long as it lives.
class Generation {
public:
    Generation(Runtime& runtime, GenerationOptions options);
    ~Generation();
    Generation(const Generation&) = delete;
    Generation& operator=(const Generation&) = delete;

    // The verbs' steps (generate.ops.xdef.ts says each one's arguments and answer).
    VerbResult surfaces() const;
    VerbResult draft(const Value& args);
    VerbResult preview(const Value& args);
    VerbResult commit(const Value& args);
    VerbResult restore(const Value& args);
    VerbResult versions(const Value& args) const;
    VerbResult drafts() const;
    VerbResult discard(const Value& args);
    VerbResult a2ui(const Value& args);
    VerbResult actions(const Value& args) const;
    VerbResult keep(const Value& args);
    VerbResult pieces() const;
    VerbResult forget(const Value& args);
    // The customization as a layer of data (G8, D-253: customization@1, this package's kind): each surface's version
    // shown; and a layer put over the application again, all of it or nothing.
    [[nodiscard]] Value export_layer() const;
    VerbResult import_layer(const Value& args);

    struct Impl;

private:
    std::shared_ptr<Impl> impl_;  // shared with what the history keeps to undo a commit
};

// The slot runtime generation is installed at (mlibs.compose, D-238): an application's root makes its
// generation through this table, so a program built without the capability (omui.sdk's feature `generate`) names
// none of it and does not carry it; an application that asks for generation there is told how to have it. The
// provider is this package's own (`install`): only a program's root calls it.
struct GenerationService {
    std::string_view name;  // "omui"
    Generation* (*make)(Runtime& runtime, GenerationOptions options) = nullptr;
    void (*destroy)(Generation* generation) noexcept = nullptr;
};

inline constexpr mlibs::compose::Slot<GenerationService> generation_slot{
    {.id = "omui.sdk.generation",
     .summary = "runtime generation: interface an agent makes while the application runs (generate.*)",
     .absent = "build with omui.sdk's feature `generate` (the world `full` has it), or call omui::generate::install() before omui::run"}};

void install();

}  // namespace omui::generate
