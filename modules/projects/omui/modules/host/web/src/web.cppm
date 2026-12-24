// omui.host.web — openmui in the browser (D-84 §6.2).
//
//     omui::Web w({.title = "Notes", .app = "org.example.notes"});
//     w.mount("main", notes());
//     return w.run();   // the page's frame loop from now on
//
// A Web owns a runtime on the interactive clock and a canvas. The page calls
// it once a display frame (requestAnimationFrame): it takes the input that
// came since — pointer, touch, wheel, keys, the gamepads sampled — and runs a
// frame when something wants one (D-70: none while nothing moves, at the rate
// a lease asks while something does), draws it with the CPU renderer (only
// the rows that changed) and puts it on the canvas. One thread: the page's.
//
// The page hears more than the canvas (src/js/omui_web.js): a hidden
// textarea at the caret, where input methods compose (their composition is
// openmui's preedit, their result its text); the clipboard, as the page last
// knew it, written through the Async Clipboard API; the semantic tree as the
// page's document layer after each batch of changes (DomMirror: each node the
// HTML element it is, its text found and selected, links, ARIA for what is
// operated, focus, a live region), which a screen reader reads and
// moves the focus in; window.omui, through which the page's agents use
// openmui.tree@0.1 as the desktop's agents do — over the bus, so openas
// decides (S-11), and never as the person: the person is present only in
// the page's own input (isTrusted events; openas §2.7). The program's store
// is the page's localStorage.
//
// Off the Web the host has no page: no input arrives and nothing is shown,
// but step(), synthesize() and request() run the same loop (its tests).
export module omui.host.web;

import std;
import omui.agent;
export import omui.core;
export import omui.view;
export import omui.semantic;
export import mrender.raster;
export import omui.native.store;
export import :mirror;

export namespace omui {

// Who draws the frames (D-84 §6.3), as the desktop's host decides it: the
// page's WebGPU, its WebGL2, or the CPU. `automatic` takes the first GPU the
// page has — a software adapter (SwiftShader, llvmpipe) counting as none:
// the CPU draws faster than it; `gpu` insists on one (either, software too);
// `webgpu` and `webgl` on that one. Without what they ask for, the CPU draws.
// The CPU's pixels are the reference, the same bytes everywhere; a GPU's are
// within the renderer's stated tolerances of them.
enum class Renderer : std::uint8_t { automatic, cpu, gpu, webgpu, webgl };

struct WebOptions {
    std::string             title = "openmui";   // the document's
    std::string             app = "openmui-app";
    std::string             canvas = "#canvas";  // the canvas's selector
    Size                    size{960, 640};      // until the canvas says its own (off the Web: always)
    Theme                   theme = Theme::light();
    mlibs::text::FontCollection* fonts = nullptr;     // nullptr: the default fonts (the page's /fonts)
    // Asked for by the application whatever the person's settings say. The host reads the page's own —
    // prefers-reduced-motion, prefers-reduced-transparency and prefers-color-scheme (Runtime::dark_preferred: a
    // theme that follows it turns with it) — when it starts and again whenever one changes while the page is open.
    bool                    reduce_motion = false;
    bool                    reduce_transparency = false;
    Color                   background = Color::white();
    Renderer                renderer = Renderer::automatic;
    // A GPU's frames shown on the canvas; false: drawn on a device made
    // without it and kept, for read_frame (a capture, a page whose GPU cannot
    // show them — headless Chromium's software WebGPU sometimes cannot).
    bool                    present = true;
    // Show a runtime that exists already (the host does not own it).
    Runtime*                runtime = nullptr;
    // The person may link their own agent (agent connect, D-95): link_agent()
    // looks for a bridge on their machine. False: it never does (the
    // application's choice; openas decides what a linked agent may do either way).
    bool                    agent_link = true;
    // Trusted host switch; the effective Runtime policy can narrow it.
    bool                    agent_input = true;
    // Whether what the application began with is done (a project opened): its first screen is there once a frame has it and
    // nothing more is due (platform.cppm: ready()). None: it is from the first frame on.
    std::function<bool()>   ready;
    // What serves the page's agents, made when one first asks. None: a request is answered that the program serves no
    // agent, and the program carries neither the agent kernel nor the protocol.
    agent::PortFactory      agents = &agent::make_page_port;
};

class Web {
public:
    explicit Web(WebOptions options = {});
    ~Web();
    Web(const Web&) = delete;
    Web& operator=(const Web&) = delete;

    [[nodiscard]] Runtime& runtime() noexcept;
    [[nodiscard]] semantic::Tree& tree() noexcept;
    NodeId mount(std::string_view slot, View view);

    // Hands the loop to the page: on the Web it does not come back (the page
    // calls step() once a display frame from now on); off the Web it steps
    // until quit(). Answers the exit code.
    int run();
    // One turn: the input since the last, a frame, shown when it changed
    // (the page's own turns frame only when one is wanted). Whether a frame ran.
    bool step();
    // The page's next turn runs a frame (a change made outside a frame: a
    // promise of the page's that settled, say).
    void wake();
    void quit(int code = 0);

    // Events as the page would give them, taken at the next step (tests, automation).
    void synthesize(std::span<const InputEvent> events);

    // What a person did in the page's hidden DOM, through assistive
    // technology: moved the focus to a node, or activated it (as a press of
    // its middle). Taken at the next step, as the page's are.
    // Or what the page did to a view's element that scrolls: scrolled it (the browser's find-in-page brought a
    // match into view, an anchor was followed) — the view goes there.
    // Or a setting of the person's the page says changed (media): x which (0 a dark appearance, 1 reduced motion,
    // 2 reduced transparency), y whether it holds now.
    struct PageAction {
        enum class Kind : std::uint8_t { focus, activate, scroll, media };
        Kind        kind = Kind::activate;
        std::string node;
        int         x = 0, y = 0;  // scroll: the offset; media: which, and whether
    };
    void synthesize(std::span<const PageAction> actions);

    // A request as window.omui makes it (openmui.tree@0.1, one JSON line),
    // served at the next step, between frames, with its records to `reply`.
    // It comes over the bus: openas decides it (S-11), and a person's own
    // action is refused to it whatever actor it names (S-10).
    void request(std::string_view line, std::function<void(std::string_view record)> reply);

    // The program's store (omui::store() while this host lives): the page's
    // localStorage, under the application's id; memory without a page.
    [[nodiscard]] Store& store() noexcept;

    // The person's own agent, through a bridge on their machine (agent
    // connect §3): starts looking for one and answers the pairing code the
    // person gives their agent (with the prompt); the same code while it
    // still looks. Empty off the Web, or when the application turned it off.
    // The same as the runtime's (Runtime::link_agent, agent_link), which an
    // application's own controls use; its state is omui::AgentLink.
    std::string link_agent();
    void unlink_agent();
    [[nodiscard]] const AgentLink& agent_link() const noexcept;
    // Told each time the link's state changes (before the step's frame).
    void on_agent_link(std::function<void(const AgentLink&)> fn);
    // Called with true when the page is hidden (another tab, the app in the
    // background) and false when it shows again — before the runtime hears
    // it as the window's focus. Toy's lifecycle hangs here.
    void on_visibility(std::function<void(bool hidden)> fn);

    // What the canvas shows, when the CPU draws it.
    [[nodiscard]] const mrender::raster::Surface& pixels() const noexcept;
    // Who draws: "webgpu", "webgl" or "cpu".
    [[nodiscard]] std::string_view renderer() const noexcept;
    // The last frame shown, read back from whoever drew it — a GPU's texture
    // (a program linked to wait for it: rhi::webgpu::can_wait), the CPU's
    // frame: what a test compares with the reference, a screenshot keeps.
    [[nodiscard]] std::expected<mrender::raster::Surface, ViewFailure> read_frame();
    [[nodiscard]] std::size_t frames_shown() const noexcept;
    [[nodiscard]] bool hidden() const noexcept;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

// Whether this program runs in a page (wasm32-emscripten, with a document: not node).
[[nodiscard]] bool in_browser() noexcept;

// The person's languages as the browser states them (navigator.languages).
[[nodiscard]] std::vector<std::string> browser_locales();

// The page's own document as it was written, read back (D-284: a written page's HTML is its data): every written
// node in order as JSON ({"lang", "nodes": [{"id", "label", "href", "text"}]}), and one node's element as markup.
// Read before the program's first frame; empty off the Web or where the page was written with no document.
[[nodiscard]] std::string page_projection();
[[nodiscard]] std::string page_projected(std::string_view id);

// What the page's document says is at a relation to it (`<link rel="search" href>` in its head): the address as the document
// says it (from where the page is: what `page_file` takes, and what a link of the page's own is written with);
// empty where it says none, or off the Web. And a file of the page's own site by its address (from the page),
// fetched by the page: `done` is called before a frame with its text, or with why it did not come — at once off
// the Web; an address of another origin is refused.
[[nodiscard]] std::string page_link(std::string_view relation);
void page_file(std::string_view address, std::function<void(std::expected<std::string, std::string>)> done);

// The page's address: a parameter of its query (empty when absent or off
// the Web), and the page loaded again with one set (empty: removed) —
// false off the Web.
[[nodiscard]] std::string page_query(std::string_view name);
// The switches the page's address gave the program (#/dark: its arguments, without their dashes); none off the Web.
[[nodiscard]] std::vector<std::string> browser_switches();
// What the person asked of every page (CSS media queries): less motion,
// less transparency — false off the Web.
[[nodiscard]] bool page_prefers(std::string_view media);
bool reload_page_with(std::string_view name, std::string_view value);

}  // namespace omui
