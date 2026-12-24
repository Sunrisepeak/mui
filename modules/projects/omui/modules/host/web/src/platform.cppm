// omui.host.web:platform — the page, as the rest of the host sees it: no
// Emscripten type crosses this line (the page is native/browser/html5.cpp;
// off the Web, native/elsewhere/none.cpp).
module omui.host.web:platform;

import std;
import omui.core;
import mrender.raster;

namespace omui::page {

// Whether the program runs in a page (not node, not a native target).
[[nodiscard]] bool exists();

// Listens to the page's input on the canvas (keys on the window); false
// where there is no page.
bool open(std::string_view canvas, std::string_view title);

struct Canvas {
    Size  size;           // CSS pixels: logical
    float scale = 1.0f;   // the device's pixel ratio
};
[[nodiscard]] Canvas canvas(std::string_view selector);

// What a person did through the page's hidden DOM (assistive technology
// moved the focus, or activated an element), or a request of window.omui's.
struct Request {
    enum class Kind : std::uint8_t { agent, focus, activate, link, scroll, media, file };
    Kind        kind = Kind::agent;
    std::string text;  // agent: the request's line; link: the agent link's state (JSON); else the node's id
    int         x = 0, y = 0;  // scroll: where the page's element is scrolled to; media: which setting (0 dark, 1 reduced
                               // motion, 2 reduced transparency) and whether it holds; file: which asking (`fetch`'s
                               // number) and whether it came — `text` its text, or why it did not
};

// What came since the last call: the page's events in order (the canvas's,
// the keys', the hidden textarea's text and composition), then the gamepads'
// changes since their last sample (spec §6.1); and the requests.
void take(std::vector<InputEvent>& out, std::vector<Request>& requests);

// The hidden textarea input methods compose in: at the caret (logical
// pixels on the canvas), named for the field; none: put away.
void text_input(std::optional<Rect> caret, std::string_view label);
// A batch of the semantic DOM mirror's (DomMirror), as JSON.
void mirror(std::string_view batch);
// A record line answering a window.omui request.
void agent_reply(std::string_view line);
// The agent link (agent connect §3): the page looks for a bridge on this
// machine with a pairing code it made (returned; empty off the Web), and
// says how it goes as Requests of kind link; stop ends it.
[[nodiscard]] std::string link_start(std::string_view app);
void link_stop();

// The clipboard as the page last knew it (what was pasted or copied);
// writing goes to the Async Clipboard API as well.
[[nodiscard]] std::string clipboard();
void set_clipboard(std::string_view text);
// An address in a new tab (where the person's last input still allows a
// window), else in this one.
bool open_url(std::string_view url);
// A recording the page plays (AG8: a show's sound), `url` relative to the page, from `at` seconds at `rate` (0:
// held there), kept within a frame of that clock; an empty url stops it. False where there is no page.
bool play_recording(std::string_view url, double at, double rate);
// A frame begins: the time the program's clock reads for it, in the page's own time — what a recording's clock is
// anchored to (a call made later in the same frame means this moment, not the moment of the call).
void frame_began();
// A file given to the person: the browser's download of it.
bool offer_file(std::string_view name, std::string_view type, std::string_view bytes);

// localStorage, where the page has it (keys as given: the caller prefixes them).
[[nodiscard]] bool storage();
[[nodiscard]] std::optional<std::string> storage_get(std::string_view key);
[[nodiscard]] bool storage_set(std::string_view key, std::string_view value);  // false: full
bool storage_remove(std::string_view key);
[[nodiscard]] std::vector<std::string> storage_keys(std::string_view prefix);

void present(std::string_view selector, const mrender::raster::Surface& frame);
// The canvas taken by a new one in its place, the program's listeners on it: what a context's loss leaves. False: there is
// no canvas.
bool renew_canvas(std::string_view selector);
// The canvas's backing store the frame's size (a GPU presents into it).
void backing(std::string_view selector, int width, int height);
[[nodiscard]] bool hidden();

// The page calls `tick(user)` once a display frame, from now on; on the Web
// it does not return. False where there is no page.
bool loop(void (*tick)(void*), void* user);

[[nodiscard]] std::vector<std::string> locales();
// The page's address: a parameter of its query (empty when absent), and the
// page loaded again with one set (empty value: removed).
[[nodiscard]] std::string query(std::string_view name);
// The program's arguments, the switches its address gave (#/dark), without their dashes, a space apart.
[[nodiscard]] std::string switches();
// What the program owes after a step, for a hidden page, which gets no frames: 1 input still to be given, 2 a condition
// waited for, 0 nothing.
void owes(int kind);
// A media query the page matches now: "(prefers-reduced-motion: reduce)" …
[[nodiscard]] bool matches(std::string_view media);
bool reload_with(std::string_view name, std::string_view value);
// The page's route: its address's hash without "#/" ("zh/features"); how
// many times the person moved it (back, forward, a link); set as a step of
// the browser's history (none when it is that already).
[[nodiscard]] std::string route();
[[nodiscard]] int route_moves();
void set_route(std::string_view route);
// Where the application's agent.md is: beside the page (its address without the hash).
[[nodiscard]] std::string agent_guide();
// The program's first frame is shown: the page's hook (window.omuiFirstFrame, once).
void first_frame();
// Its first screen is: the frames of a program that comes in halves wait for the second from here on, not before
// (window.omuiReady, dist-toy's omuiWaits).
void ready();
// Where the reader is in the page's own document (the views they scrolled before the program): said as the page's
// scrolls are, taken with the next `take`. Asked until the first frame is shown, so that frame is at their place.
void reading();
// The page's own document as it was written, read back (D-284: a page's HTML is its data — the program that draws a
// written page is sent nothing else). `projection`: every written node, in order — its id, its element's label
// and address, and the words of an element that holds only words — as JSON
// ({"lang": "en", "nodes": [{"id", "label", "href", "text"}]}). `projected`: one node's element, as markup. Read
// before the first frame (the layer takes the elements over then); empty where there is no page or no document.
[[nodiscard]] std::string projection();
[[nodiscard]] std::string projected(std::string_view id);
// A picture of the page's own document, as its browser decoded it: the `<img>` whose source is `source` as written,
// straight-alpha RGBA at its natural size. Nothing: the page's document has no such picture (it is a file's then);
// an error: it has one that did not load.
struct Pixels {
    int                       width = 0, height = 0;
    std::vector<std::uint8_t> rgba;
};
[[nodiscard]] std::optional<std::expected<Pixels, std::string>> picture(std::string_view source);
// What the page's document says is at a relation to it (`<link rel="search" href>` in its head): the address as the
// document says it, from where the page is.
// Empty: it says none.
[[nodiscard]] std::string link(std::string_view relation);
// A file of the page's own site, fetched by the page (an address from the page; another origin's is refused): it
// comes as a Request of kind file with `number`.
void fetch(std::string_view address, int number);
// The program needs a face the page deferred until asked (another
// language's): one that draws `code_point`, or every one (none) — the page's
// hook (window.omuiWantFonts); they arrive as later fonts do.
void want_fonts(std::optional<char32_t> code_point);
// The family a text asked for has no face for `code_point` here (another family's drew it, or none): the page
// fetches that family's full face if it holds one back until asked (a cut of it being what the program has) —
// the page's hook (window.omuiWantFace).
void want_face(std::string_view family, char32_t code_point);

}  // namespace omui::page
