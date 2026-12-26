// openmui:app — an application, and the ways to run it (component-binding
// §10.2): a window by default; `--headless` for CI (frames on a virtual
// clock, a PNG); `--serve` to keep a headless session open for agents.
export module omui:app;

import std;
import mcpplibs.cmdline;
import omui.core;
import omui.view;
import omui.agent;
import omui.generate;
import omui.ui.base;
import omui.ui.window;

export namespace omui {

struct VerbSpec {
    VerbDesc desc;
    VerbFn   fn;
};

// The self-check agent.md gives an agent once it is linked (agent connect
// §5.2): activate one node, and another's name then says `expect`.
struct AgentCheck {
    std::string activate;
    std::string read;
    std::string expect;
};

// More windows of the application beside its first (a workbench's detached areas, WB1), on a host that has them.
class Windows {
public:
    virtual ~Windows() = default;
    // One more window by its id (1–32 of [a-z0-9_-]) and title, open at once with a runtime of its own and an agent
    // endpoint `<app>.<id>`: its runtime, to mount the window's view in. Error: why not (an id taken).
    virtual std::expected<Runtime*, std::string> open(std::string_view id, std::string_view title) = 0;
    // The window of that id closed (none: nothing happens).
    virtual void close(std::string_view id) = 0;
};

struct AppSpec {
    std::string            id = "openmui-app";   // reverse-DNS: org.example.notes
    std::string            title = "openmui";
    Size                   size{960, 640};
    std::function<View()>  view;                 // what the window shows (mounted at "main")
    // The application's own bar: a row of its elements that is the window's title bar, at the slot "window" (its
    // nodes under "window/bar"), `frame.title_bar` high. The window's frame is then the interface's unless `window` or
    // --window says native, which keeps the system's, the bar the first row of the content; on the Web, headless and
    // in a terminal it is the first row, without window buttons. Its empty parts move the window, what can be operated in
    // it is operated. It keeps clear of the window's buttons by window().room_start() and room_end(); a view document
    // by a `"provided": true` signal its host gives window().bar_room ({"start", "end"}).
    std::function<View()>  bar;
    std::vector<VerbSpec>  verbs;                // the application's verbs (S-1: their effects classify actions)
    // Tasks to begin with (D-186): what an agent that has never seen the application can get done here, each
    // made of the verbs above and of nodes' actions; listed by `describe`, found by intent, run as written.
    std::vector<TaskDesc>  tasks;
    // The base components a view document, a script or an agent may create by name, registered before the view
    // mounts: all of them, unless the application's build derived fewer (omui.build's closure(), B7b) — then the
    // others are not in the program.
    void (*components)() = &register_base_components;
    Theme                  theme = Theme::light();
    // Its theme for a person who prefers a dark appearance. Given, the application follows that preference
    // (Runtime::dark_preferred, as the host reads it from the system or the page): `theme` while light is
    // preferred, this while dark is, turning when the setting does. `--dark` shows it outright (the default dark
    // theme where none is given). An application themed by omui.theme names a scheme instead (`theme: ["system"]`).
    std::optional<Theme>   dark_theme;
    // A directory of the application's own effects (*.effect.xdef.ts, or their
    // JSON): loaded with the window, loaded again when one changes
    // (mrender.effect). A module is read through `effect_data`.
    std::filesystem::path  effects;
    std::function<std::expected<std::string, std::string>(const std::filesystem::path&)> effect_data;
    // Called once the runtime exists, before the view mounts (timers, more slots).
    std::function<void(Runtime&)> setup;
    // What the application reads before it has anything to show, on the runtime's thread, once its window is there and before
    // `setup`: a project, a document. An error ends the run, its exit code 1; it is said, but an empty one the
    // application said itself.
    std::function<std::expected<void, std::string>()> opens;
    // A file that keeps what the first window showed as it closed: shown again from the moment the window is there until its
    // first frame (a desktop's; empty: nothing is kept).
    std::filesystem::path launch_picture;
    // A frame of the interface's own keeps its rounded corners and its shadow where a device draws the window
    // (DesktopOptions::transparent_frame); without it such a window is square.
    bool                  transparent_frame = false;
    // Called before the runtime goes, whichever way the run ends: what setup
    // made that holds on to the runtime (a player, its timers) lets go here.
    std::function<void(Runtime&)> teardown;
    // Once the first window is open, what opens and closes more beside it (a desktop's; given until the run ends). A
    // host with one window — headless, a page, a terminal — gives none.
    std::function<void(Windows&)> windows;
    // Whether what setup started (scripts on their threads) is done for now:
    // a headless run settles until it is, and a page's first screen is the first frame after it.
    std::function<bool()> ready;
    // The application's languages (D-74): the language its keys are written
    // in, a directory of catalogs (`<tag>.messages.xdef.json`, what a
    // `.messages.xdef.ts` evaluates to), and catalogs carried in the program
    // (tag, JSON). CLDR's packs come with openmui.
    std::string            source_language = "en";
    std::filesystem::path  messages;
    std::vector<std::pair<std::string, std::string_view>> catalogs;
    // What agents may do over the bus (spec S-11, openas §5): the cap —
    // "none", "read", "reversible", "irreversible" or "external" — and the
    // grants the person gave before (openas's text form, from the
    // application's settings). The person gives more through the
    // application's own interface: Runtime::agent_access().give(…).
    std::string              agent = "external";
    // Whether agents may also give input as a person's devices would —
    // point, click, drag, scroll, type (the protocol's `input`) — what it
    // does decided as their requests are (S-10, S-11). On by default, as
    // the endpoint is; --no-agent-input turns it off for a run.
    bool                     agent_input = true;
    // What serves a page's agents (window.omui, a linked agent, the page's WebMCP tools), made when one first asks;
    // none, and a page's program carries neither the agent kernel nor the protocol (no desktop's: its endpoint).
    agent::PortFactory       page_agents = agent::page_port;
    // Whether agents may join as players where a game offers it (plan §8.4:
    // the application allows; --no-agent-player turns it off for a run).
    bool                     agent_players = false;
    // Whether a window shows another actor at work over the application (D-160): an agent's frame at the node it
    // acts on, its name and what it says, carried from node to node by the style's motion — the host's default,
    // mounted at `agent_presence_slot` where the agent surface is built in. A headless run leaves it out (its pixels are
    // the application's). Off: the application shows agents its own way, or not.
    bool                     agent_presence = true;
    std::vector<std::string> grants;
    // Deployment mode is independent of the effect cap above. Automatic
    // consumes the mcpp build profile: dev is development, others dual-user.
    AgentMode                agent_mode = AgentMode::automatic;
    // Settings supplied by the developer and the person; session limits
    // belong to the trusted Protocol/provider session, never request JSON.
    AgentRestrictions        agent_developer, agent_user;
    // Whether the platform's assistive technology is served the tree (a
    // screen reader, a magnifier, voice control: UI Automation,
    // NSAccessibility, AT-SPI). On by default; --no-accessibility turns it
    // off for a run.
    bool                     accessibility = true;
    // Who draws the window's frame (D-75): "native" — the system; "framework"
    // — the interface (window_frame, its look in `frame`, its title `title`
    // unless set); "switchable" — the system's, and the person may switch
    // (the verb window.frame). Empty: "framework" with a `bar`, else
    // "native". --window overrides.
    std::string              window;
    WindowFrameOptions       frame;
    // Who draws its frames, on the desktop and in a page: "automatic" (a
    // hardware GPU when there is one, else the CPU), "cpu" — the reference,
    // the same bytes on every machine — or "gpu" (insisted on). --gpu and
    // --cpu override it.
    std::string              renderer = "automatic";
    // What agent.md says of it (`--agent-guide`): a line on what it is, and
    // the self-check an agent does once linked.
    std::string              description;
    AgentCheck               agent_check;
    // Its own short skill (markdown): what an agent should know beyond its
    // verbs and places — a figure that is its body on the page, a step that
    // needs the person — under "This application" in agent.md.
    std::string              agent_skill;
    // Runtime generation (D-144, omui.config.ts's `generation`): the
    // surfaces generated interface may go into and how open it is — the
    // generate.* verbs, for as long as the application runs. None: none.
    std::optional<generate::GenerationOptions> generation;
};

// How to run, from the command line:
//
//   (nothing)                 a desktop window
//   --terminal                in this terminal's character cells: the same view, keys and mouse (omui.host.terminal)
//   --headless                no display: frames on a virtual clock
//     --frames N              run N frames (default: until settled)
//     --png FILE              write the last frame
//     --level h0|h1|h2|h3     the headless level (default h2; --serve means h3)
//   --serve                   headless, and keep serving the agent endpoint until closed
//   --agent-dir DIR           where the endpoint listens
//   --agent-name NAME         the endpoint's name (default: the application id; another for a second copy)
//   --agent-mode MODE         trusted startup preset: automatic, development, dual-user
//   --no-agent                no endpoint
//   --no-agent-input          agents act on nodes only, giving no input as a person's devices would
//   --agent-input             they may (the default unless the application turns it off)
//   --no-accessibility        the tree not served to the platform's assistive technology
//   --no-devices              the window takes no input from the system's devices (a window under test)
//   --dark                    the dark theme
//   --gpu | --cpu             who draws the window (default: the GPU when the machine has one)
//   --reduce-transparency     see-through materials (glass) drawn as opaque panels
//   --size WxH                the window's size in logical pixels
//   --debug LIST              overlays: bounds,repaints,inspector,hud (the runtime's DebugOptions)
//   --log FILTER              log levels per category: layout=debug,*=info (also OMUI_LOG)
//   --profile FILE            record a trace of the run (Chrome / Perfetto JSON)
//   --lang TAGS               the person's languages, best first: zh-CN,en (default: the system's)
//   --window MODE             who draws the window's frame: native, framework, switchable (default: the application's)
//   --agent-guide DIR         write what an agent needs to operate it — agent.md, .well-known/openmui-agent.json — into DIR, and link its page there
//   --static-look             with --static-html: each element with the look the frame gave its node (layout, faces, colours)
//   --static-html FILE        write its first screen as static HTML, its semantic tree projected (D-236): what a reader without JavaScript reads
struct RunOptions {
    bool                  terminal = false;
    bool                  headless = false;
    bool                  serve = false;
    std::optional<int>    frames;
    std::filesystem::path png;
    int                   level = 2;
    std::filesystem::path agent_dir;
    std::string           agent_name;  // --agent-name
    bool                  agent = true;
    std::optional<AgentMode> agent_mode; // trusted startup override, not a remote field
    std::optional<bool>   agent_input;  // --agent-input / --no-agent-input (default: the application's)
    bool                  no_agent_player = false;  // --no-agent-player: no agent joins as a player
    bool                  accessibility = true;  // --no-accessibility
    bool                  devices = true;        // --no-devices: the window takes nothing from the system's devices
    bool                  dark = false;
    std::optional<bool>   gpu;  // --gpu / --cpu
    bool                  reduce_transparency = false;
    std::optional<Size>   size;
    std::optional<std::array<int, 2>> position;  // --position X,Y: where the window opens, in the screen's coordinates
    DebugOptions          debug;
    std::string           log;
    std::filesystem::path profile;
    std::vector<std::string> languages;  // --lang
    std::string           window;          // --window native|framework|switchable
    std::filesystem::path agent_guide;     // --agent-guide DIR (a headless run that writes it, then ends)
    std::filesystem::path static_html;     // --static-html FILE (a headless run that writes it, then ends)
    bool                  static_look = false;  // --static-look: that HTML with the look of the frame it was read from (UI5)
    std::filesystem::path present_to;      // --present-to SOCKET: drawn in a host's window (omui dev, W16)
    std::filesystem::path replay;          // --replay FILE: a recording (ui.record) played headless, its end checked (W12)

    // The switches above, declared on a program's command line (mcpplibs.cmdline,
    // D-56): a program with switches of its own declares them beside these on
    // the same App, parses once, and reads these back with from().
    static void declare(mcpplibs::cmdline::App& app);
    // What the switches say; a value an option does not take is refused.
    [[nodiscard]] static std::expected<RunOptions, Failure> from(const mcpplibs::cmdline::ParsedArgs& parsed);
    // Both, over the arguments after the program's name (a program with none of its own, tests).
    [[nodiscard]] static std::expected<RunOptions, Failure> parse(std::span<const std::string_view> args);
};

// Build metadata is generated by mcpp, not guessed from assertions/macros.
[[nodiscard]] std::string_view application_build_profile() noexcept;
// Resolve the reusable core preset and the application's narrowing layers.
// Outer omui host/provider adapters can reuse core's agent_policy_for_profile.
// Independent base/gfx engines cannot depend on this UI package; extracting
// their neutral control/preset contract remains separate work.
[[nodiscard]] std::expected<AgentPolicy, Failure> application_agent_policy(
    const AppSpec& app, std::optional<AgentMode> startup_mode = {});

// Who draws, as the person chooses it while the application runs:
// "automatic", "gpu" or "cpu". On the Web the page loads again with
// ?renderer=NAME, which it then follows over the application's choice; on
// the desktop the choice is the next start's (--gpu, --cpu), and the answer
// says so.
std::expected<void, Failure> choose_renderer(std::string_view name);

// A program's command line: its own switches, declared on `line`, beside
// RunOptions's, parsed once (mcpplibs.cmdline, D-56). --help says them all and
// ends with 0; a mistake is said on standard error and ends with 2 — the
// error is the exit code to end with.
//
//     mcpplibs::cmdline::App line{"md-stream"};
//     (void)line.option("rate").takes_value().value_name("N").help("pieces a second");
//     auto command = omui::command_line(std::move(line), argc, argv);
//     if (!command) return command.error();
//     const double rate = command->args.value_as<double>("rate").value_or(30);
//     return omui::run(app, command->options);
struct CommandLine {
    mcpplibs::cmdline::ParsedArgs args;
    RunOptions                    options;
};
[[nodiscard]] std::expected<CommandLine, int> command_line(mcpplibs::cmdline::App line, int argc, char** argv);
// A tool's command line (an inspector, a player, a development host): as command_line, and each command's
// `--agent-skill-doc` a sheet written from its tree (mcpplibs.cmdline's agent skills) — what it does, the line
// that calls it, its options and the values they take. In a unit of its own (tool_line.cpp): an application that
// calls command_line does not carry the sheets (the smallest application's budget, B3).
[[nodiscard]] std::expected<CommandLine, int> tool_command_line(mcpplibs::cmdline::App line, int argc, char** argv);
// A page's switches are the flags of its address (#/dark), never a value: no command line to parse, so a page links no
// parser. `shown_switches` gives them, without dashes (none off the Web); `page_switches` reads RunOptions from them,
// a program's own flags named in `more` and those given answered in `given`. `help` says them and ends with 0; one
// that is neither is said on standard error and ends with 2.
[[nodiscard]] std::vector<std::string> shown_switches();
[[nodiscard]] std::expected<RunOptions, int> page_switches(std::span<const std::string> switches, std::span<const std::string_view> more,
                                                           std::vector<std::string_view>& given);

// Runs the application as the options say; answers the process's exit code.
int run(AppSpec app, const RunOptions& options);
int run(AppSpec app, int argc, char** argv);

// The document the host showed before the program was there: a Web page's own HTML, read back by the page (D-284:
// a written page is its own data — a program that draws it is sent nothing else). Every written node in order as
// JSON ({"lang", "nodes": [{"id", "label", "href", "text"}]}: a node's id, its element's label and address, the
// words of an element that holds only words); and one node's element as markup. Read while the view is made (the
// layer over the canvas takes the elements over at the first frame). Empty on a host that shows no document.
[[nodiscard]] std::string shown_document();
[[nodiscard]] std::string shown_document(std::string_view id);
// What that document says is at a relation to it (a page's `<link rel="search" href>`: where its site's index is):
// the address; empty where it says none. And a file of the document's own site by its address, fetched by the host
// that showed the document (the page): `done` hears its text, or why it did not come — before a frame, on the
// application's thread; at once on a host that showed no document. An address of another site is refused.
[[nodiscard]] std::string shown_link(std::string_view relation);
void shown_file(std::string_view address, std::function<void(std::expected<std::string, std::string>)> done);

// The capabilities this program carries — its world's, by the providers installed (agent, generate, gpu,
// accessibility-bridge: the features of [package.metadata.openmui.compose.installs]) — installing them first as
// `run` does. What a runtime says it can do (`omui-player --runtime`, E3b), sorted.
[[nodiscard]] std::vector<std::string> capabilities();

}  // namespace omui
