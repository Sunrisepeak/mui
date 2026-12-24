// openmui.gen.dist_toy — a program built for wasm32-emscripten, packaged for
// Bilibili Toy (D-84 §6.5): what `mcpp pack --pkg-format dist-toy` runs
// (openmui.build.toy's dist_toy(), the format's provider).
//
//   omui-gen dist-toy <staged tree> --target <name> --out <dir> [--title T]
//                     [--fonts Inter,NotoSansSC | all] [--fonts-dir <dir>]
//                     [--graph <mcpp graph file>] [--background #rrggbb] [--background-dark #rrggbb] [--load eager|idle|interaction] [--no-sdk]
//                     [--later <dir>|<suffix>|</later/mount>]… [--subset <font>=<path>,<path>…]…
//                     [--part-program <program> --part-first <program> [--part-asked <program>] [--part-needs <selector>]]
//
// The package (Toy's rules, from github.com/bilibili/toy at ae156ec — its
// skill's content checklist and toy_doctor.py — and the publishing guide's
// FAQ): a small `index.html` (at most 1 MiB, Toy's hard limit) that loads
// everything else by relative paths; the program as `<name>-<hash>.js` and
// `<name>-<hash>.wasm`, the fonts as `assets/<hash>.ttf` (content hashes:
// what has not changed is not fetched again); only the file types Toy
// keeps; hash routes: `#/training` is the program's `--training`. The page
// fills the program's /fonts before `main` and loads the Toy SDK
// (`window.toy`). Toy has no manifest file: what `toy create` asks (title,
// slug, cover) is written beside the package, in `<name>.toy.xdef.json`,
// with every file's size.
//
// Generated pages expose window.omuiLoad and synchronous `omui-load` events
// (detail is a data-only snapshot, version 1). Byte counts are decoded bodies
// of managed wasm/fonts/later assets; they exclude the launcher script and
// reset per asset attempt. Unknown total/ratio is null. `startup` excludes
// deferred assets, while the top-level count includes them. The presented
// phase is emitted only from the native first-frame hook, never the fallback
// timer. retry(id?) retries failed assets without initializing main twice;
// a fatal runtime/launcher error instead returns reason `reload_required`.
// fontBytes(basename) explicitly starts a shared decoded font transfer before
// wasm/preRun. It returns a Promise of {id, url, buffer: ArrayBuffer, release()}.
// Each lease owns a mutable copy, isolated from pending native FS bytes.
// release is idempotent and clears lease.buffer; callers must release after
// FontFace.load finishes. Native FS installation shares the transfer. Late
// calls use the installed full face when available, otherwise startup coverage;
// id/url always describe the returned bytes. Errors have code font_not_found,
// font_deferred, font_fetch_failed, or reload_required (network errors also
// expose id/url/retryable). retry(id) then a new fontBytes call recovers errors.
// No DOM consumer means font downloads still begin only in preRun. Byte caches
// are released after FS installation and the last outstanding DOM lease.
// Multiple basenames sharing one content URL have independent FS/dependency
// installations and one decoded-byte progress entry (with names[]). Retrying
// its physical error.id resumes every currently eligible installation, even
// when the failed basename differs from the one naming the shared URL. A started
// font no longer required after a preRun locale replan is reported as retired:
// its transferState/error history remains, but it is excluded from the current
// plan totals, current error, completion barrier, and automatic retry selection.
export module omui.gen.dist_toy;

import std;
import mcpplibs.cmdline;

export namespace omui::gen {

struct ToyPackage {
    std::filesystem::path stage;          // `mcpp pack`'s staged tree: bin/<target>.js, .wasm, licenses/
    std::string           target;
    std::filesystem::path out;            // the package's directory (emptied first)
    std::string           title;
    std::vector<std::string> fonts;       // font file stems of openmui.text's defaults; empty: all of them
    std::filesystem::path fonts_dir;      // empty: openmui.text's, found through `graph`
    std::filesystem::path graph;          // mcpp's resolved graph (graph_file()), may be empty
    std::string           background = "#000000";
    // When the page takes its program (D-260): "eager" at once; "idle" once the page has loaded and is idle;
    // "interaction" when the reader first operates something the program answers (a button, a field) or the page
    // calls omuiLoad.start() — reading (scrolling, finding, selecting, following links) never takes it. Until then
    // the page is its document (the static projection).
    std::string           load = "eager";
    // Behind the canvas where the person prefers a dark appearance (a page whose program follows it: the system
    // scheme); empty: the same as `background`.
    std::string           background_dark;
    bool                  sdk = true;     // load the Toy SDK in the page
    // A world (0.1.0 plan ST2; oweb's design §3.3): the page of a program that draws documents it was not built
    // with — one program for every page of a site. Its index.html is a page waiting for its document: a site's
    // builder makes each of its pages from it by replacing text at the places below, and serves the other files
    // once, from one directory. Such a page's address after `#` is a place in its document, not the program's flags;
    // its fonts' languages are chosen by the document's own (`<html lang>`); it declares no faces (a page's look
    // names its own); a reader may zoom it.
    bool                  world = false;
    // Files fetched once the program is drawn: a directory's files with a
    // suffix, written under `mount` (/later/…) in its file system.
    struct Later {
        std::filesystem::path dir;
        std::string           suffix, mount;
    };
    std::vector<Later>    later;
    // The application's own files, in the program's file system before main at the paths given: a script-first
    // application's manifest and scripts, which the player reads from its working directory (/). Written into the
    // page itself (they are small: no request of their own).
    struct File {
        std::string           path;    // in the program's file system: /mcpp.toml
        std::filesystem::path source;  // read when the page is made
        // A TypeScript data module (omui.config.ts): evaluated when the page is made, its JSON snapshot at `path` —
        // a page reads data, it does not evaluate data modules (mlibs.ts.not-here).
        bool data = false;
    };
    std::vector<File>     files;
    // Files served beside the page at `path` (relative to it, as the program names them), which the page never
    // fetches itself — only the program, when it is asked to (a show's sound, the person turning it on).
    struct Asset {
        std::string           path;    // sound/show.webm
        std::filesystem::path source;
    };
    std::vector<Asset>    assets;
    // A font cut down to the characters these files hold (text: .md, .cpp,
    // .cppm, .toml, .json, .txt, .js — a directory's, recursively), with its
    // `<stem>.common.txt` beside it (characters people type) and the
    // punctuation and Latin every page has (mlibs.text.subset).
    struct Subset {
        std::string                        font;  // a stem of `fonts`
        std::vector<std::filesystem::path> text;
    };
    std::vector<Subset>   subsets;
    // A font for some languages (NotoSansSC: zh): before main only when the
    // page opens in one of them (its route's first part, or the browser's
    // first language); else fetched once the program is drawn, into
    // /later/fonts, where the Web host takes it.
    std::vector<std::pair<std::string, std::vector<std::string>>> font_languages;
    // Tiny initial coverage when a font is deferred. Literal UTF-8; full-language
    // visits fetch only the regular asset. Without font_languages this always
    // uses initial coverage before main and defers the full face until the
    // first frame, for every language. Mounted under the same /fonts basename.
    std::vector<std::pair<std::string, std::string>> font_initial;
    // The characters these files hold (as `subsets` reads them), added to a font's initial coverage: a page
    // whose own text the initial cut draws, all of it.
    std::vector<std::pair<std::string, std::vector<std::filesystem::path>>> font_initial_text;
    // Fonts with an initial cut whose full face is fetched only when asked — when text in its family has a
    // character the cut lacks (or no face has), as another language's face is — not once the program is drawn.
    std::vector<std::string> fonts_on_demand;
};

// A world page's places (ToyPackage::world), each there once: where the builder writes what the page's head says
// more (its sheet, its faces, its other languages), its document (the projection, `data-omui-target` on each
// node's element); the directory the world's files are served from, as the page finds it ("../../engine/"); and
// when the page takes its program (eager, idle, interaction); and the faces its document is set in, each by its
// key (`omui-inter`) with its file as the page finds it — the page's own cut of the face, fetched for the document
// already, is then the program's first, the world's whole face asked for only when a character the cut lacks is
// wanted, and a face the document is not set in waits the same way (`null`: the world's faces as the world plans
// them). Its `<title>` and `<html lang>` are replaced too.
inline constexpr std::string_view world_head = "<!--omui:head-->";
inline constexpr std::string_view world_document = "<!--omui:document-->";
inline constexpr std::string_view world_root = "var omuiRoot = \"\";";
inline constexpr std::string_view world_takes = "var omuiTakes = \"eager\";";
inline constexpr std::string_view world_faces = "var omuiFaces = null;";

struct ToyFile {
    std::string   path;   // relative to the package
    std::uintmax_t size = 0;
};

struct ToyReport {
    std::vector<ToyFile> files;
    std::uintmax_t       total = 0;
    std::uintmax_t       index = 0;  // index.html's size
    std::string          program;    // the program's file in the package (<target>-<hash>.wasm), as packed
    std::uintmax_t       apart = 0;  // the bytes the program carries apart (carry_apart), beside it
};

inline constexpr std::uintmax_t toy_index_limit = 1024 * 1024;  // Toy: the entry index.html, unpacked

// The file types Toy keeps (anything else is silently left out of a package).
[[nodiscard]] bool toy_keeps(std::string_view extension) noexcept;

[[nodiscard]] std::expected<ToyReport, std::string> package_for_toy(const ToyPackage& p);

// The command line's `dist-toy`, as omui-gen parsed it; the exit code.
int dist_toy_main(const mcpplibs::cmdline::ParsedArgs& args);

// A package's program cut in two by wasm-split (omui-devtools page split): the
// first half (the functions a profiled first screen ran) replaces the
// package's .wasm, the second half lands beside it as
// `<target>-<hash>.deferred.wasm`, and the page's `var omuiDeferred` says
// where it is, its size and the routes (their first part; "" the bare page)
// whose first screen the first half covers — there the second half is
// compiled after the first frame, elsewhere main waits for it.
struct ToySplit {
    std::filesystem::path    dir;       // the package (its index.html)
    std::filesystem::path    primary;   // wasm-split's -o1
    std::filesystem::path    deferred;  // wasm-split's -o2
    std::vector<std::string> lazy;      // routes; omui-gen's default: "", "home"
    // A part on need (a world's live examples): a selector of the page's document — where it holds what matches, the
    // page waits for the second half before main; elsewhere the half is never fetched unless a function of it is
    // called. Empty: a half by the first screen (`lazy`).
    std::string              needs;
    // A third part (omui.gen.part's `asked`: what serves an agent), fetched when an agent first asks. Empty: none.
    std::filesystem::path    asked;
};

[[nodiscard]] std::expected<ToyReport, std::string> adopt_split(const ToySplit& split);

// `--lazy`'s routes: every field between commas, an empty one too — "" is the
// bare page, "a," the route a and the bare page.
[[nodiscard]] std::vector<std::string> lazy_routes(std::string_view list);

// The command line's `dist-toy-split`, as omui-gen parsed it; the exit code.
int dist_toy_split_main(const mcpplibs::cmdline::ParsedArgs& args);

// A packed page as a document before its program runs (D-236, G2): the application's first screen as static HTML —
// its semantic tree projected (`<program> --static-html FILE`, omui.semantic's static_html) — in the page's body,
// shown until the program presents its first frame, then hidden, the Web host's mirror speaking from then on; the
// canvas's place kept beneath it, so nothing moves. With it what a search engine and a share card read: a
// description, the page's address, a picture, the same page in other languages.
struct ToyDocument {
    std::filesystem::path dir;          // the package (its index.html)
    std::filesystem::path static_html;  // the projection: one element, the root's
    std::string           lang;         // the document's language ("en", "zh-CN"); empty: as the page says
    std::string           description;
    std::string           canonical;    // the page's address
    std::string           image;        // a share card's picture, an absolute address
    std::vector<std::pair<std::string, std::string>> alternates;  // the page in another language: its hreflang, its address
};

[[nodiscard]] std::expected<ToyReport, std::string> adopt_document(const ToyDocument& document);

// The command line's `dist-toy-document`, as omui-gen parsed it; the exit code.
int dist_toy_document_main(const mcpplibs::cmdline::ParsedArgs& args);

}  // namespace omui::gen
