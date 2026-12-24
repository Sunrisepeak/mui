// dist-toy: a staged wasm32-emscripten program becomes a Toy package — a
// small index.html, the program and the fonts under content-hashed names,
// only file types Toy keeps, the licences as text it keeps, and a note
// beside it of every file's size; what is not a Toy package is refused.
import std;
import omui.gen.dist_toy;
import mlibs.text.subset;
import mlibs.testing;
import mcpplibs.mtest;
import mlibs.text;
import mlibs.text.harfbuzz;
import nlohmann.json;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
namespace gen = omui::gen;
namespace fs = std::filesystem;

namespace {

void put(const fs::path& file, std::string_view bytes) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << bytes;
}

std::string read(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

// A small no-post SFNT fixture. Basic loader tests need real directory /
// checksum structure, not a renderable typeface; coverage tests below use
// actual fonts. The 84-byte fixture stays below their tiny-face threshold.
std::string loader_font(std::uint32_t revision) {
    std::string font(84, '\0');
    const auto set = [&](std::size_t at, std::uint32_t value) {
        for (std::size_t i = 0; i < 4; ++i) font[at + i] = static_cast<char>(value >> (24 - i * 8));
    };
    const auto sum = [](std::string_view bytes) {
        std::uint32_t result = 0;
        for (std::size_t i = 0; i < bytes.size(); i += 4) {
            std::uint32_t word = 0;
            for (std::size_t k = 0; k < 4; ++k) word = word << 8 | (i + k < bytes.size() ? static_cast<unsigned char>(bytes[i + k]) : 0);
            result += word;
        }
        return result;
    };
    set(0, 0x00010000u); set(4, 0x00010010u); // 1 table, searchRange 16; selector/shift 0.
    font.replace(12, 4, "head"); set(20, 28); set(24, 54);
    set(28, 0x00010000u); set(32, revision); set(40, 0x5f0f3cf5u);
    font[46] = 3; font[47] = static_cast<char>(0xe8); // unitsPerEm 1000.
    set(16, sum(std::string_view(font).substr(28, 54)));
    set(36, 0xB1B0AFBAu - sum(font));
    return font;
}

struct Tree {
    fs::path root = fs::temp_directory_path() / std::format("omui-dist-toy-{}", std::chrono::steady_clock::now().time_since_epoch().count());
    Tree() {
        put(root / "stage" / "bin" / "game.js", "var Module; /* the launcher */");
        put(root / "stage" / "bin" / "game.wasm", std::string("\0asm\1\0\0\0", 8));
        put(root / "stage" / "licenses" / "compat.zlib" / "LICENSE", "zlib");
        put(root / "fonts" / "Inter.ttf", loader_font(1));
        put(root / "fonts" / "NotoSansSC.ttf", loader_font(2));
        put(root / "fonts" / "OFL-inter.txt", "ofl");
    }
    ~Tree() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    gen::ToyPackage package() const {
        return {.stage = root / "stage", .target = "game", .out = root / "out" / "game", .title = "<Game>", .fonts = {"Inter"}, .fonts_dir = root / "fonts"};
    }
};

}  // namespace

static UTest cases{"gen.dist_toy", [] {

    "a Toy package: index.html, hashed names, the fonts asked for, licences Toy keeps, the note beside it"_test = [] {
        Tree t;
        auto r = gen::package_for_toy(t.package());
        expect(r.has_value()) << (r ? "" : r.error());
        if (!r) return;
        const fs::path out = t.root / "out" / "game";
        const std::string index = read(out / "index.html");
        expect(r->index == index.size() && r->index < gen::toy_index_limit);
        expect(index.contains("<title>&lt;Game&gt;</title>")) << "the title, escaped";
        expect(index.contains("toy-sdk.js")) << "the page loads Toy's SDK";
        expect(!index.contains("location.hash")) << "no URL mutation for Toy's doctor to warn of";
        std::vector<std::string> names;
        for (const gen::ToyFile& f : r->files) names.push_back(f.path);
        auto has = [&](auto pred) { return std::ranges::any_of(names, pred); };
        expect(has([](const std::string& n) { return n.starts_with("game-") && n.ends_with(".js") && n.size() == 20; })) << std::format("{}", names);
        expect(has([](const std::string& n) { return n.starts_with("game-") && n.ends_with(".wasm"); }));
        expect(std::ranges::count_if(names, [](const std::string& n) { return n.starts_with("assets/") && n.ends_with(".ttf"); }) == 1) << "Inter only";
        expect(has([](const std::string& n) { return n == "licenses/compat.zlib/LICENSE.md"; })) << "a licence without an extension, as .md";
        expect(has([](const std::string& n) { return n == "licenses/fonts/OFL-inter.txt.md"; }));
        for (const std::string& n : names) expect(gen::toy_keeps(fs::path(n).extension().string())) << n;
        const std::string note = read(t.root / "out" / "game.toy.xdef.json");
        expect(note.contains("\"index_bytes\"") && note.contains("\"total_bytes\""));
        // The same input, the same names.
        auto again = gen::package_for_toy(t.package());
        expect(again && again->files.size() == r->files.size() && again->files[0].path == r->files[0].path);
    };

    "a split program: the first half replaces the .wasm, the second lands beside it, the page says where and for which routes"_test = [] {
        Tree t;
        auto p = t.package(); p.sdk = false;
        auto r = gen::package_for_toy(p);
        expect(r.has_value()) << (r ? "" : r.error());
        if (!r) return;
        const fs::path out = p.out;
        const std::string before = read(out / "index.html");
        expect(before.contains("var omuiDeferred = null;\n")) << "an unsplit page carries the line a split replaces";
        expect(before.contains("omuiSplitImports(imports)") && before.contains("omuiPrimary = result.instance")) << "the loader adds the placeholders and keeps the first half's instance";
        std::string old_wasm;
        for (const auto& f : r->files) if (f.path.ends_with(".wasm")) old_wasm = f.path;
        put(t.root / "primary.wasm", std::string("\0asm\1\0\0\0first", 13));
        put(t.root / "deferred.wasm", std::string("\0asm\1\0\0\0second half", 19));
        auto split = gen::adopt_split({.dir = out, .primary = t.root / "primary.wasm", .deferred = t.root / "deferred.wasm", .lazy = {"", "home"}});
        expect(split.has_value()) << (split ? "" : split.error());
        if (!split) return;
        const std::string after = read(out / "index.html");
        std::string primary, deferred;
        for (const auto& f : split->files) {
            if (f.path.ends_with(".deferred.wasm")) deferred = f.path;
            else if (f.path.ends_with(".wasm")) primary = f.path;
        }
        expect(primary.starts_with("game-") && primary != old_wasm && !fs::exists(out / old_wasm)) << std::format("{} replaced {}", primary, old_wasm);
        expect(deferred.starts_with("game-") && fs::file_size(out / deferred) == 19) << deferred;
        expect(after.contains(std::format("var omuiWasm = \"{}\";", primary)) && after.contains(std::format("\"{}\":13", primary))) << "the page loads the first half and checks its decoded size";
        expect(after.contains(std::format("var omuiDeferred = {{\"bytes\":19,\"lazy\":[\"\",\"home\"],\"url\":\"{}\"}};", deferred))) << "where the second half is";
        expect(!after.contains(old_wasm)) << "no trace of the unsplit program";
        expect(read(t.root / "out" / "game.toy.xdef.json").contains(deferred)) << "the list beside the package names both halves";
        auto twice = gen::adopt_split({.dir = out, .primary = t.root / "primary.wasm", .deferred = t.root / "deferred.wasm", .lazy = {""}});
        expect(!twice.has_value()) << "a page is split once";
    };

    "a page as a document before its program runs (D-236): the projection over the canvas's place until presented; what a search engine and a share card read"_test = [] {
        Tree t;
        auto p = t.package(); p.sdk = false; p.background = "#fbfbfa";
        auto r = gen::package_for_toy(p);
        expect(r.has_value()) << (r ? "" : r.error());
        if (!r) return;
        const std::string fragment = "<main data-omui-target=\"main\" lang=\"en\">\n  <h1 data-omui-target=\"main/title\">Notes &amp; lists</h1>\n</main>\n";
        put(t.root / "first.html", fragment);
        auto adopted = gen::adopt_document({.dir = p.out, .static_html = t.root / "first.html", .lang = "en", .description = "Notes, \"kept\" & found",
                                            .canonical = "https://example.org/notes/", .image = "https://example.org/notes/card.png",
                                            .alternates = {{"zh-CN", "https://example.org/notes/zh/"}}});
        expect(adopted.has_value()) << (adopted ? "" : adopted.error());
        if (!adopted) return;
        const std::string page = read(p.out / "index.html");
        expect(adopted->index == page.size());
        expect(page.starts_with("<!doctype html>\n<html lang=\"en\">")) << "the document's language";
        const auto document = page.find("<div data-omui=\"static\">\n" + fragment + "</div>"), canvas = page.find("<canvas id=\"canvas\"");
        expect(document != std::string::npos && document < canvas) << "the projection as it was written, before the canvas";
        expect(page.contains("<meta name=\"description\" content=\"Notes, &quot;kept&quot; &amp; found\">")) << "escaped";
        expect(page.contains("<link rel=\"canonical\" href=\"https://example.org/notes/\">"));
        expect(page.contains("<link rel=\"alternate\" hreflang=\"zh-CN\" href=\"https://example.org/notes/zh/\">"));
        expect(page.contains("<meta property=\"og:title\" content=\"&lt;Game&gt;\">")) << "the page's title, once escaped";
        expect(page.contains("<meta property=\"og:image\" content=\"https://example.org/notes/card.png\">") && page.contains("summary_large_image"));
        expect(page.contains("color:#16161a")) << "dark text on a light page";
        expect(!page.contains("prefers-color-scheme")) << "a page that names no dark colour is the same whatever is preferred";
        expect(page.contains("@media print{html,body{height:auto!important;overflow:visible!important}[data-omui=static]{position:static;overflow:visible;padding:0}}"))
            << "printed before the program has it: the document whole";
        expect(page.contains("e.detail.presented") && page.contains("page.hidden = true")) << "it steps aside once the program presents";
        expect(page.find("addEventListener('omui-load'") < page.find("<script defer src=")) << "listening before the loader runs";
        auto twice = gen::adopt_document({.dir = p.out, .static_html = t.root / "first.html"});
        expect(!twice.has_value()) << "a page gets its document once";
        // A page whose program follows the person's preference: dark behind the canvas from the first paint where dark
        // is preferred, and its document's text light there.
        auto night = t.package(); night.sdk = false; night.background = "#fbfbfa"; night.background_dark = "#0b1120"; night.out = t.root / "out" / "night";
        expect(gen::package_for_toy(night).has_value());
        expect(gen::adopt_document({.dir = night.out, .static_html = t.root / "first.html"}).has_value());
        const std::string dusk = read(night.out / "index.html");
        expect(dusk.contains("<style>@media (prefers-color-scheme:dark){html,body{color-scheme:dark;background:#0b1120}}</style>")) << "dark from the first paint";
        expect(dusk.contains("color:#16161a") && dusk.contains("<style>@media (prefers-color-scheme:dark){[data-omui=static]{color:#f4f4f6}}</style>"))
            << "the document's text: dark on the light page, light on the dark one";
        // A document with a look: its sheet is the page's, once, in the head; the document is laid out by it (the
        // window's box its root's), not as plain text in a column.
        auto looked = t.package(); looked.sdk = false; looked.out = t.root / "out" / "looked";
        expect(gen::package_for_toy(looked).has_value());
        put(t.root / "looked.html", "<style data-omui=\"look\">[data-omui-look]{margin:0}@media (prefers-color-scheme:dark){[data-omui-look]{--o0:#fff!important;}}</style>\n"
                                    "<div data-omui-target=\"app\" data-omui-look=\"omui-inter\" style=\"--o0:#000;display:grid;\"><p data-omui-target=\"app/p\" style=\"color:var(--o0);\">Notes</p></div>\n");
        expect(gen::adopt_document({.dir = looked.out, .static_html = t.root / "looked.html"}).has_value());
        const std::string styled = read(looked.out / "index.html");
        expect(styled.contains("<div data-omui=\"static\">\n<div data-omui-target=\"app\" data-omui-look=\"omui-inter\"")) << "the document without its sheet";
        expect(styled.contains("[data-omui-look]{margin:0}@media (prefers-color-scheme:dark){[data-omui-look]{--o0:#fff!important;}}@media screen{[data-omui=static]>[data-omui-look]{width:100%!important;height:100%!important}}") &&
               styled.find("[data-omui-look]{margin:0}") == styled.rfind("[data-omui-look]{margin:0}") && styled.find("[data-omui-look]{margin:0}") < styled.find("</head>"))
            << "its sheet in the head, once";
        expect(styled.contains("overflow:hidden;color:") && !styled.contains("calc((100vw - 760px) / 2)")) << "set by its look";
        auto unended = t.package(); unended.sdk = false; unended.out = t.root / "out" / "unended";
        expect(gen::package_for_toy(unended).has_value());
        put(t.root / "unended.html", "<style data-omui=\"look\">[data-omui-look]{margin:0}<div data-omui-target=\"app\"></div>\n");
        expect(!gen::adopt_document({.dir = unended.out, .static_html = t.root / "unended.html"}).has_value()) << "a sheet that does not end";
        // A projection runs nothing.
        auto q = t.package(); q.sdk = false; q.out = t.root / "out" / "other";
        expect(gen::package_for_toy(q).has_value());
        put(t.root / "scripted.html", "<main><script>alert(1)</script></main>");
        expect(!gen::adopt_document({.dir = q.out, .static_html = t.root / "scripted.html"}).has_value()) << "no script in a projection";
        // No language given: the projection's root says it.
        put(t.root / "chinese.html", "<main data-omui-target=\"main\" lang=\"zh-CN\"><p data-omui-target=\"main/note\">笔记</p></main>\n");
        expect(gen::adopt_document({.dir = q.out, .static_html = t.root / "chinese.html"}).has_value());
        expect(read(q.out / "index.html").starts_with("<!doctype html>\n<html lang=\"zh-CN\">")) << "the root's language";
    };

    "when a page takes its program (D-260): at once, once idle, or when the reader first operates something"_test = [] {
        Tree t;
        auto eager = t.package(); eager.sdk = false;
        expect(gen::package_for_toy(eager).has_value());
        const std::string now = read(eager.out / "index.html");
        expect(now.contains("<script defer src=\"") && !now.contains("takePress")) << "eager: the program's script is the page's, as before";
        for (const std::string_view strategy : {"idle", "interaction"}) {
            auto p = t.package(); p.sdk = false; p.load = strategy; p.out = t.root / "out" / strategy;
            auto made = gen::package_for_toy(p);
            expect(made.has_value()) << (made ? "" : made.error());
            if (!made) continue;
            const std::string page = read(p.out / "index.html");
            expect(!page.contains("<script defer src=")) << strategy << ": nothing of the program is asked for by the page as it loads";
            expect(page.contains(std::format("idle = {};", strategy == "idle" ? "true" : "false"))) << strategy;
            const auto launcher = page.find("var launcher = \"");
            expect(launcher != std::string::npos && page.find(".js\"", launcher) != std::string::npos) << "the program's script by its hashed name, added when it is time";
            expect(page.contains("window.addEventListener(type, operated, true)") && page.contains("target.closest('a[href]')")) << "an operable element takes it; a link does not";
            expect(page.contains("Object.defineProperty(window.omuiLoad, 'takePress'") && page.contains("Object.defineProperty(window.omuiLoad, 'start'"))
                << "the press kept for the program, and a way for the page to take the program itself";
            expect(page.contains("omuiPublish('waiting')")) << "the page says it waits";
            expect(page.ends_with("</script>\n</body>\n</html>\n"));
        }
        auto wrong = t.package(); wrong.load = "soon"; wrong.out = t.root / "out" / "soon";
        auto refused = gen::package_for_toy(wrong);
        expect(!refused && refused.error().contains("`soon` is not when a page takes its program (eager, idle, interaction)")) << (refused ? "" : refused.error());
    };

    "a world: a page waiting for its document — one program for every page of a site, each page made from this one by replacing text"_test = [] {
        Tree t;
        auto p = t.package(); p.sdk = false; p.world = true; p.out = t.root / "out" / "world";
        auto made = gen::package_for_toy(p);
        expect(made.has_value()) << (made ? "" : made.error());
        if (!made) return;
        const std::string page = read(p.out / "index.html");
        const auto once = [&](std::string_view text) { return page.find(text) != std::string::npos && page.find(text, page.find(text) + 1) == std::string::npos; };
        expect(once(gen::world_head) && once(gen::world_document) && once(gen::world_root) && once(gen::world_takes) && once(gen::world_faces)) << "each place there once";
        expect(page.find(gen::world_head) < page.find("</head>") && page.find("<div data-omui=\"static\">\n<!--omui:document-->\n</div>") < page.find("<canvas id=\"canvas\""))
            << "the head's place in the head, the document's over the canvas's";
        expect(page.contains("[data-omui=static]>[data-omui-look]{width:100%!important;height:100%!important}")) << "the document is set by its look";
        expect(page.contains("var launcher = omuiRoot + omuiLauncher, idle = omuiTakes === 'idle', eager = omuiTakes === 'eager';") && page.contains("if (eager) start(); else omuiPublish('waiting');") &&
               !page.contains("<script defer src="))
            << "the program is found from the world's directory, and taken when the page says";
        expect(page.contains("await fetch(/^[a-z][a-z0-9+.-]*:/i.test(a.url) ? a.url : omuiRoot + a.url, {") && page.contains("new URL(omuiRoot + omuiLauncher, document.URL)"))
            << "every file of the world from its directory, a face of the page's own from where the page says";
        expect(page.contains("var own = omuiFaces['omui-' + f[0].replace(/\\.[^.]*$/, '').toLowerCase().replace(/[^0-9a-z]/g, '')];") &&
               page.contains("f[3] = own ? new URL(own, document.baseURI).href : null; f[5] = true;"))
            << "the page's own cut of a face first, the world's whole face when a character wants it";
        expect(page.contains("function omuiArguments() {\n  return [];") && !page.contains("location.reload(); });")) << "what follows # is a place in the document: no flag, no reload";
        expect(page.contains("function omuiPartUrl(part) { return omuiRoot + part.about.url; }"))
            << "the program's other parts, where it is in parts, are files of the world's too";
        expect(page.contains("window.omuiFontLanguage = document.documentElement.lang;")) << "a language's font by the document's language";
        expect(page.contains("document.querySelectorAll('[data-omui=static] img')") && page.contains("if (!left) return take();")) << "the program is taken once the document's pictures are there";
        expect(!page.contains("data-omui=\"faces\"") && !page.contains("user-scalable=no")) << "a page's look names its own faces; a reader may zoom a document";
        // One page of a site: made by replacing text, and nothing else of the world changes.
        std::string one = page;
        const auto fill = [&](std::string_view at, std::string_view text) { one.replace(one.find(at), at.size(), text); };
        fill(gen::world_document, "<main data-omui-target=\"page/main\"><p data-omui-target=\"page/main/doc/b0\">Read me.</p></main>");
        fill(gen::world_root, "var omuiRoot = \"../../engine/\";");
        fill(gen::world_takes, "var omuiTakes = \"interaction\";");
        expect(one.contains("<div data-omui=\"static\">\n<main data-omui-target=\"page/main\">") && one.size() > page.size());
        // A document of its own is another kind of page's: a world waits for a builder's.
        put(t.root / "own.html", "<main data-omui-target=\"main\"><p data-omui-target=\"main/note\">A note.</p></main>\n");
        const auto refused = gen::adopt_document({.dir = p.out, .static_html = t.root / "own.html"});
        expect(!refused && refused.error().contains("a world's page")) << (refused ? "" : refused.error());
    };

    "a world in parts: the second part on need — fetched before main where the page's document holds what needs it, never elsewhere"_test = [] {
        Tree t;
        auto p = t.package(); p.sdk = false; p.world = true; p.out = t.root / "out" / "world";
        auto made = gen::package_for_toy(p);
        expect(made.has_value()) << (made ? "" : made.error());
        if (!made) return;
        put(t.root / "first.wasm", std::string("\0asm\1\0\0\0reading", 15));
        put(t.root / "second.wasm", std::string("\0asm\1\0\0\0examples", 16));
        auto split = gen::adopt_split({.dir = p.out, .primary = t.root / "first.wasm", .deferred = t.root / "second.wasm", .lazy = {}, .needs = "code.language-view"});
        expect(split.has_value()) << (split ? "" : split.error());
        if (!split) return;
        const std::string page = read(p.out / "index.html");
        std::string second;
        for (const auto& f : split->files) if (f.path.ends_with(".deferred.wasm")) second = f.path;
        expect(page.contains(std::format("var omuiDeferred = {{\"bytes\":16,\"lazy\":[],\"needs\":\"code.language-view\",\"url\":\"{}\"}};", second))) << "the part says what needs it";
        expect(page.contains("if (omuiDeferred.needs) return !!document.querySelector(omuiDeferred.needs);") && page.contains("if (omuiDeferredNeeded()) {"))
            << "a page whose document holds an example waits for the part before main";
        expect(page.contains("if (omuiDeferred && !omuiDeferred.needs) omuiFetchDeferred()")) << "and no page fetches it after its first frame just because it is packed";
    };

    "a world in three parts: what serves an agent is a part of its own, fetched when one first asks"_test = [] {
        Tree t;
        auto p = t.package(); p.sdk = false; p.world = true; p.out = t.root / "out" / "world";
        auto made = gen::package_for_toy(p);
        expect(made.has_value()) << (made ? "" : made.error());
        if (!made) return;
        put(t.root / "first.wasm", std::string("\0asm\1\0\0\0quiet", 13));
        put(t.root / "second.wasm", std::string("\0asm\1\0\0\0examples", 16));
        put(t.root / "asked.wasm", std::string("\0asm\1\0\0\0agents", 14));
        auto split = gen::adopt_split({.dir = p.out, .primary = t.root / "first.wasm", .deferred = t.root / "second.wasm", .lazy = {},
                                       .needs = "code.language-view", .asked = t.root / "asked.wasm"});
        expect(split.has_value()) << (split ? "" : split.error());
        if (!split) return;
        const std::string page = read(p.out / "index.html");
        std::string asked;
        for (const auto& f : split->files) if (f.path.ends_with(".asked.wasm")) asked = f.path;
        expect(!asked.empty() && page.contains(std::format("\"asked\":{{\"bytes\":14,\"url\":\"{}\"}}", asked))) << "the page says where the agents' part is";
        expect(page.contains("window.omuiAsked = function () {") && page.contains("name === 'placeholder.asked' ? agents"))
            << "an agent's request waits for it, and a call into it before it is in brings that part";
        expect(!page.contains("omuiFetchPart(omuiAgents).then(function () { Module")) << "no page fetches it before main";
        // A half the browser's main thread refuses at once is instantiated as it arrives, what needs it waiting (by its size, in
        // the page: mstudio.page's tests open one).
        expect(page.contains("part.about.bytes > 8 * 1024 * 1024") && page.contains("window.omuiHeld = function (later)")) << "a large second half";
    };

    "--lazy's routes: the bare page is a route, an empty field too"_test = [] {
        expect(gen::lazy_routes("") == std::vector<std::string>{""}) << "--lazy \"\": the bare page (the site's split)";
        expect(gen::lazy_routes("home") == std::vector<std::string>{"home"});
        expect(gen::lazy_routes(",home") == std::vector<std::string>{"", "home"});
        expect(gen::lazy_routes("a,") == std::vector<std::string>{"a", ""});
    };

    "refused: no program, a .data file, a font that is not there"_test = [] {
        Tree t;
        auto p = t.package();
        p.target = "other";
        expect(!gen::package_for_toy(p).has_value()) << "no other.js";
        p = t.package();
        p.fonts = {"Missing"};
        expect(!gen::package_for_toy(p).has_value());
        put(t.root / "stage" / "bin" / "game.data", "preloaded");
        expect(!gen::package_for_toy(t.package()).has_value()) << "--preload-file's .data is not how a Toy page gets its files";
    };

    "resolved canonical and legacy text packages deliver real default fonts"_test = [] {
        Tree t;
        fs::copy_file(mlibs::text::FontCollection::default_directory() / "Inter.ttf", t.root / "fonts" / "Inter.ttf",
                      fs::copy_options::overwrite_existing);
        for (const std::string owner : {"mlibs", "openmui"}) {
            const auto package = [&](std::string_view ns, const fs::path& dir) {
                return nlohmann::json{{"package", {{"namespace", ns}, {"name", "text"}}}, {"manifest_dir", dir.generic_string()}};
            };
            const nlohmann::json graph{{"packages", {package("unrelated", t.root / "absent"), package(owner, t.root)}}};
            auto p = t.package();
            p.fonts_dir.clear();
            p.graph = t.root / "graph.json";
            p.out = t.root / "out" / owner;
            put(p.graph, graph.dump());
            auto result = gen::package_for_toy(p);
            expect(result.has_value()) << (result ? owner : result.error());
            if (!result) continue;
            std::size_t fonts = 0;
            for (const auto& asset : result->files) {
                if (!asset.path.ends_with(".ttf")) continue;
                ++fonts;
                mlibs::text::FontCollection faces{mlibs::text::harfbuzz::shaper()};
                const auto face = faces.add_file(p.out / asset.path);
                expect(face.has_value()) << "the packaged asset is a loadable font";
                if (face) expect(faces.covers(*face, U'A')) << "actual Latin glyph retained";
            }
            expect(eq(fonts, std::size_t{1}));
            put(p.graph, nlohmann::json{{"packages", {package("unrelated", t.root)}}}.dump());
            expect(!gen::package_for_toy(p).has_value()) << "unrelated text package is not the font owner";
        }
    };

    "files fetched once the program is drawn: hashed assets, listed with where they go, written by the page after it starts"_test = [] {
        Tree t;
        put(t.root / "art" / "b.webp", "b picture");
        put(t.root / "art" / "a.webp", "a picture");
        put(t.root / "art" / "notes.txt", "not a picture");
        auto p = t.package();
        p.later = {{t.root / "art", ".webp", "/later/fighters-art"}};
        auto r = gen::package_for_toy(p);
        expect(r.has_value()) << (r ? "" : r.error());
        if (!r) return;
        const std::string index = read(t.root / "out" / "game" / "index.html");
        const auto a = index.find("[\"/later/fighters-art/a.webp\", \"assets/"), b = index.find("[\"/later/fighters-art/b.webp\", \"assets/");
        expect(a != std::string::npos && b != std::string::npos && a < b) << "both pictures, in order, each with its asset";
        expect(!index.contains("notes.txt")) << "only the suffix asked for";
        expect(index.contains("window.omuiFirstFrame = omuiFetchLater;") && index.contains("FS.writeFile('/later/.ready', String(++omuiReadyGeneration))")) << "fetched once the program's first frame is shown, .ready last (its content the batch)";
        expect(std::ranges::count_if(r->files, [](const gen::ToyFile& f) { return f.path.ends_with(".webp"); }) == 2);
        p.later = {{t.root / "art", ".webp", "/elsewhere"}};
        expect(!gen::package_for_toy(p).has_value()) << "only under /later/";
    };

    "the application's own files (a TS app's manifest and scripts; a data module as its snapshot): in the page, written into the program's file system before main"_test = [] {
        Tree t;
        put(t.root / "app" / "mcpp.toml", "[package]\nname = \"tsdemo\"\n");
        put(t.root / "app" / "app" / "main.ts", "const greeting: string = \"</script> \\\\ \u00e9\";\nexport {};\n");
        auto p = t.package();
        p.files = {{"/mcpp.toml", t.root / "app" / "mcpp.toml"}, {"/app/main.ts", t.root / "app" / "app" / "main.ts"}};
        auto r = gen::package_for_toy(p);
        expect(r.has_value()) << (r ? "" : r.error());
        if (!r) return;
        const std::string index = read(t.root / "out" / "game" / "index.html");
        const auto at = index.find("var omuiFiles = "), end = index.find(";\n", at);
        expect(at != std::string::npos && end != std::string::npos) << "the files are in the page";
        if (at == std::string::npos || end == std::string::npos) return;
        const std::string listed = index.substr(at + 16, end - at - 16);
        expect(!listed.contains("</script>") && listed.contains("\\u003c/script>")) << "never closes the page's script: " << listed;
        const auto files = nlohmann::json::parse(listed, nullptr, false);
        expect(!files.is_discarded() && files.value("/app/main.ts", "") == "const greeting: string = \"</script> \\\\ \u00e9\";\nexport {};\n")
            << "each file's text as it is, by its path in the program: " << listed;
        // A TOML file goes as its JSON snapshot beside its path: a page parses no TOML.
        const auto manifest = files.is_discarded() ? nlohmann::json() : nlohmann::json::parse(files.value("/mcpp.toml.json", ""), nullptr, false);
        expect(!files.is_discarded() && !files.contains("/mcpp.toml") && !manifest.is_discarded() && manifest.value("package", nlohmann::json::object()).value("name", "") == "tsdemo")
            << "the manifest as JSON: " << listed;
        put(t.root / "app" / "broken.toml", "[package\n");
        p.files = {{"/broken.toml", t.root / "app" / "broken.toml"}};
        const auto not_toml = gen::package_for_toy(p);
        expect(!not_toml.has_value() && not_toml.error().contains("broken.toml:")) << "a TOML file that is not TOML says where";
        p.files = {{"/mcpp.toml", t.root / "app" / "mcpp.toml"}, {"/app/main.ts", t.root / "app" / "app" / "main.ts"}};
        expect(index.contains("FS.mkdirTree(dir); FS.writeFile(path, omuiFiles[path]);") && index.find("omuiFiles[path]") < index.find("omuiStartupFonts.forEach(function (j) { j.depend(); });"))
            << "written in preRun, before main";
        expect(!std::ranges::any_of(r->files, [](const gen::ToyFile& f) { return f.path.ends_with(".ts") || f.path.ends_with(".toml"); })) << "no files of their own";
        p.files = {{"app/main.ts", t.root / "app" / "app" / "main.ts"}};
        expect(!gen::package_for_toy(p).has_value()) << "a path in the program is absolute";
        // A data module goes as its snapshot, evaluated as the page is made: a page does not evaluate data modules.
        put(t.root / "app" / "omui.config.ts",
            "import { defineConfig } from \"omui/define\";\nexport default defineConfig({ generation: { open: { release: \"data\" } } });\n");
        p.files = {{"/omui.config.json", t.root / "app" / "omui.config.ts", true}};
        const auto config = gen::package_for_toy(p);
        expect(config.has_value()) << (config ? "" : config.error());
        const std::string with_config = read(t.root / "out" / "game" / "index.html");
        const auto config_at = with_config.find("var omuiFiles = "), config_end = with_config.find(";\n", config_at);
        const auto carried = nlohmann::json::parse(with_config.substr(config_at + 16, config_end - config_at - 16), nullptr, false);
        const auto snapshot = nlohmann::json::parse(carried.is_object() ? carried.value("/omui.config.json", "") : std::string(), nullptr, false);
        expect(!snapshot.is_discarded() && snapshot.contains("config") && snapshot["config"]["generation"]["open"]["release"] == "data")
            << "the snapshot, not the module: " << carried.dump();
        put(t.root / "app" / "broken.config.ts", "export default 1 +;\n");
        p.files = {{"/omui.config.json", t.root / "app" / "broken.config.ts", true}};
        const auto broken = gen::package_for_toy(p);
        expect(!broken.has_value() && broken.error().contains("broken.config.ts")) << (broken ? "packed" : broken.error());
        put(t.root / "app" / "logo.bin", std::string("\xff\xfe\x00", 3));
        p.files = {{"/logo.bin", t.root / "app" / "logo.bin"}};
        const auto binary = gen::package_for_toy(p);
        expect(!binary.has_value() && binary.error().contains("not UTF-8 text")) << (binary ? "packed" : binary.error());
    };

    "a font for some languages: before main only when the page opens in one, else once the program is drawn; a program that follows its route is not reloaded"_test = [] {
        Tree t;
        auto p = t.package();
        p.font_languages = {{"Inter", {"zh"}}};
        auto r = gen::package_for_toy(p);
        expect(r.has_value()) << (r ? "" : r.error());
        if (!r) return;
        const std::string index = read(t.root / "out" / "game" / "index.html");
        expect(index.contains("[\"Inter.ttf\", \"assets/") && index.contains("[\"zh\"]]")) << "its languages listed with it";
        expect(index.contains("omuiWants(f[2])") && index.contains("'/later/fonts/' + f[0]")) << "else in /later/fonts";
        expect(index.contains("full.job.demand = full.asset.demand = deferred && (f[2].length > 0 || f[5] === true)") && index.contains("window.omuiWantFonts = function")) << "another language's face waits until the program asks for it";
        expect(index.contains("if (!window.omuiFollowsRoute) location.reload();")) << "reloaded on a new hash only when the program does not follow its route";
    };

    "another language's face says the blocks it covers: Han, not emoji — fetched only for a character it could draw"_test = [] {
        std::ifstream in(*mlibs::text::FontCollection::default_file("NotoSansSC.ttf"), std::ios::binary);
        const std::string bytes{std::istreambuf_iterator<char>(in), {}};
        const auto blocks = mlibs::text::subset::font_blocks(std::span(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()));
        expect(blocks.has_value()) << (blocks ? "" : blocks.error());
        if (!blocks) return;
        const auto covers = [&](char32_t cp) { return std::ranges::any_of(*blocks, [&](const auto& r) { return (cp >> 8) >= r.first && (cp >> 8) <= r.second; }); };
        expect(covers(U'中') && covers(U'文') && !covers(U'\U00002705') && !covers(U'\U0001F600')) << std::format("{} ranges", blocks->size());
        expect(blocks->size() < 64) << "a few ranges: small enough for the page";
        Tree t;
        fs::copy_file(*mlibs::text::FontCollection::default_file("NotoSansSC.ttf"), t.root / "fonts" / "NotoSansSC.ttf", fs::copy_options::overwrite_existing);
        auto p = t.package();
        p.fonts = {"Inter", "NotoSansSC"};
        p.font_languages = {{"NotoSansSC", {"zh"}}};
        expect(gen::package_for_toy(p).has_value());
        const std::string index = read(p.out / "index.html");
        const auto entry = index.find("[\"NotoSansSC.ttf\"");
        expect(entry != std::string::npos && index.substr(entry, index.find('\n', entry) - entry).contains("[\"zh\"], null, [[")) << "its entry: no initial file, then its blocks";
        expect(index.contains("j.blocks.some(function (r) { return block >= r[0] && block <= r[1]; })")) << "the page fetches by block";
    };

    "a face on demand: its initial cut holds the page's own text, its full face waits for a character the cut lacks, asked by family"_test = [] {
        Tree t;
        fs::copy_file(mlibs::text::FontCollection::default_directory() / "Inter.ttf", t.root / "fonts" / "Inter.ttf", fs::copy_options::overwrite_existing);
        fs::create_directories(t.root / "words");
        {
            std::ofstream words(t.root / "words" / "page.md", std::ios::binary);
            words << "Read me: ≤ ÷ √ §";
        }
        auto p = t.package();
        p.font_initial = {{"Inter", "Hello"}};
        p.font_initial_text = {{"Inter", {t.root / "words"}}};
        p.fonts_on_demand = {"Inter"};
        auto r = gen::package_for_toy(p);
        expect(r.has_value()) << (r ? "" : r.error());
        if (!r) return;
        const std::string index = read(p.out / "index.html");
        const auto entry = index.find("[\"Inter.ttf\"");
        const std::string line = entry == std::string::npos ? std::string() : index.substr(entry, index.find(']', index.find("]]", entry) + 2) + 1 - entry);
        expect(line.contains(", [[") && line.ends_with(", true]")) << "its blocks and the on-demand flag: " << line;
        expect(index.contains("window.omuiWantFace = function (family, codePoint)") && index.contains("j.family !== key")) << "fetched when text in its family asks";
        // The initial cut has the page's text: its cmap maps ≤ (from the file) and H (from the literal), not Ж.
        // The entry: [name, the full face's file, [languages], the initial cut's file, …].
        const auto initial = index.find("\"assets/", index.find("\"assets/", entry) + 1);
        expect(initial != std::string::npos);
        const std::string asset = index.substr(initial + 1, index.find('"', initial + 1) - initial - 1);
        const std::string bytes = read(p.out / asset);
        mlibs::text::FontCollection collection{mlibs::text::harfbuzz::shaper()};
        const auto face = collection.add_data(std::vector<std::uint8_t>(bytes.begin(), bytes.end()));
        expect(fatal(face.has_value())) << asset;
        expect(collection.covers(*face, U'≤') && collection.covers(*face, U'H') && !collection.covers(*face, U'Ж')) << asset;
        p.fonts_on_demand = {"Inter"};
        p.font_initial.clear();
        expect(!gen::package_for_toy(p).has_value()) << "on demand needs an initial cut";
    };

    "the file types Toy keeps"_test = [] {
        expect(gen::toy_keeps(".wasm") && gen::toy_keeps(".ttf") && gen::toy_keeps(".webp") && gen::toy_keeps(".md"));
        expect(!gen::toy_keeps(".txt") && !gen::toy_keeps(".mjs") && !gen::toy_keeps(".map") && !gen::toy_keeps(""));
    };

    "initial font coverage is a separate hashed asset, selected only while the full font is deferred"_test = [] {
        Tree t;
        fs::copy_file(*mlibs::text::FontCollection::default_file("NotoSansSC.ttf"), t.root / "fonts" / "NotoSansSC.ttf", fs::copy_options::overwrite_existing);
        auto p = t.package();
        p.fonts = {"Inter", "NotoSansSC"};
        p.font_languages = {{"NotoSansSC", {"zh"}}};
        p.font_initial = {{"NotoSansSC", "中文"}};
        auto r = gen::package_for_toy(p);
        expect(r.has_value()) << (r ? "" : r.error());
        if (!r) return;
        const auto index = read(p.out / "index.html");
        const auto entry = index.find("[\"NotoSansSC.ttf\"");
        expect(entry != std::string::npos && index.substr(entry, index.find('\n', entry) - entry).contains("[\"zh\"], \"assets/"));
        expect(index.contains("omuiFontRecord('initial-font:' + f[0], f[3], f[0])") && index.contains("var startup = deferred ? initial : full") &&
              index.contains("(deferred && font[3] ? 'initial-font:' : 'font:') + name") && index.contains("window.omuiFontLanguage")) << "both native startup and DOM consumers select the actual locale-dependent initial/full source";
        expect(index.contains("FS.symlink('/fonts/' + name, alias)") && index.contains("FS.unlink('/fonts/.partial')")) << "later fonts refresh the canonical source, then clear readiness";
        std::optional<fs::path> tiny;
        for (const auto& f : r->files) if (f.path.ends_with(".ttf") && f.size > 100 && f.size < 1000000) tiny = p.out / f.path;
        expect(tiny.has_value()) << "a small, separately addressable initial font";
        if (tiny) {
            mlibs::text::FontCollection fonts{mlibs::text::harfbuzz::shaper()};
            auto face = fonts.add_file(*tiny);
            expect(face && fonts.covers(*face, U'中') && !fonts.covers(*face, U'龙'));
        }
        put(t.root / "only.txt", "A");
        p.subsets = {{"NotoSansSC", {t.root / "only.txt"}}};
        const auto subset = gen::package_for_toy(p);
        expect(subset.has_value()) << (subset ? "" : subset.error());
        int full_faces = 0;
        if (subset) for (const auto& f : subset->files) if (f.path.ends_with(".ttf")) {
            mlibs::text::FontCollection fonts{mlibs::text::harfbuzz::shaper()};
            const auto face = fonts.add_file(p.out / f.path);
            if (face && fonts.covers(*face, U'A')) {
                ++full_faces;
                expect(fonts.covers(*face, U'中') && fonts.covers(*face, U'文') && !fonts.covers(*face, U'龙')) << "the full subset includes declared initial characters even when its source text does not";
            }
        }
        expect(full_faces == 1);
        p.font_initial = {{"Missing", "中文"}};
        expect(!gen::package_for_toy(p)) << "an unselected initial font is a configuration error";
        p.font_initial = {{"NotoSansSC", "中文"}}; p.font_languages.clear();
        expect(gen::package_for_toy(p).has_value()) << "initial coverage without language rules defers the full font for every language";
        p.font_initial = {{"NotoSansSC", ""}};
        expect(!gen::package_for_toy(p)) << "initial coverage remains nonempty";
        p.font_initial = {{"NotoSansSC", "中文"}, {"NotoSansSC", "文"}};
        expect(!gen::package_for_toy(p)) << "duplicate initial coverage remains a configuration error";
    };

    "decoded asset sizes and an executable loading fixture accompany the actual package"_test = [] {
        Tree t;
        fs::copy_file(*mlibs::text::FontCollection::default_file("NotoSansSC.ttf"), t.root / "fonts" / "NotoSansSC.ttf", fs::copy_options::overwrite_existing);
        put(t.root / "words.txt", "A readable page 中文 龙");
        put(t.root / "art" / "later.webp", "deferred picture bytes");
        auto p = t.package(); p.sdk = false; p.out = scratch_dir("dist-toy-loading");
        p.fonts = {"Inter", "NotoSansSC"}; p.font_languages = {{"NotoSansSC", {"zh"}}}; p.font_initial = {{"NotoSansSC", "中文"}};
        p.subsets = {{"NotoSansSC", {t.root / "words.txt"}}}; p.later = {{t.root / "art", ".webp", "/later/art"}};
        const auto result = gen::package_for_toy(p); expect(result.has_value()) << (result ? "" : result.error()); if (!result) return;
        const auto html = read(p.out / "index.html");
        expect(html.contains("var omuiAssetBytes = {") && html.contains("window.omuiLoad = {") && html.contains("new CustomEvent('omui-load'"));
        expect(html.contains("this.focus(); });\n</script>\n<script defer src=\"")) << "the inline loader closes before the external launcher script, deferred (fetched once)";
        expect(html.contains("fontBytes: omuiFontBytes") && html.contains("omuiFontRecords[url]") && html.contains("record.buffer = null")) << "explicit DOM font consumers share URL transfers and release installed byte buffers";
        expect(html.contains("basis: 'decoded'") && html.contains("WebAssembly.instantiateStreaming(body.response, imports)"));
        expect(html.contains("headers.delete('Content-Length')") && html.contains("headers.delete('Content-Encoding')"));
        expect(html.contains("runtimeInitialized: omuiInitialized, presented: omuiPresented") && html.contains("omuiPublish('presented')"));
        expect(html.contains("omuiPlanFonts();\n    imports = omuiSplitImports(imports);") && html.contains("var job = omuiJob(omuiWasmAsset") && html.contains("if (omuiPreRan) return; omuiPlanFonts(); omuiPreRan = true;")) << "font plans follow bootstrap and are rechecked before ordinary startup installation";
        expect(html.contains("setTimeout(function () { omuiFetchLater(); }, 4000)") && !html.contains("window.omuiFirstFrame = null;")) << "the timer never impersonates a native presentation";
        for (const auto& file : result->files) if (file.path.ends_with(".ttf") || file.path.ends_with(".wasm") || file.path.ends_with(".webp"))
            expect(html.contains(std::format("\"{}\":{}", file.path, file.size))) << file.path;
        std::println("dist-toy loading fixture: {}", (p.out / "index.html").string());

        // Keep the existing mixed-language fixture intact and add a real
        // Inter package for the all-language first-paint typography branch.
        fs::copy_file(mlibs::text::FontCollection::default_directory() / "Inter.ttf", t.root / "fonts" / "Inter.ttf", fs::copy_options::overwrite_existing);
        auto initial = t.package(); initial.sdk = false; initial.out = p.out / "all-language-initial"; initial.font_initial = {{"Inter", "omui"}};
        const auto packed = gen::package_for_toy(initial); expect(packed.has_value()) << (packed ? "" : packed.error());
        bool tiny_face = false, full_face = false;
        if (packed) for (const auto& file : packed->files) if (file.path.ends_with(".ttf")) {
            mlibs::text::FontCollection faces{mlibs::text::harfbuzz::shaper()}; const auto face = faces.add_file(initial.out / file.path); expect(face.has_value());
            if (face) {
                const bool full = faces.covers(*face, U'Z');
                tiny_face = tiny_face || (faces.covers(*face, U'o') && !full); full_face = full_face || full;
            }
        }
        expect(tiny_face && full_face) << "real Inter initial coverage and the complete face both travel in the package";
        if (packed) expect(read(initial.out / "index.html").contains("[], \"assets/")) << "the initial asset needs no artificial language rule";

        // Different selected basenames can have identical content hashes.
        // They share a transfer but each must exist under its own FS name.
        fs::copy_file(t.root / "fonts" / "Inter.ttf", t.root / "fonts" / "InterAlias.ttf");
        auto aliases = t.package(); aliases.sdk = false; aliases.out = p.out / "shared-font-url"; aliases.fonts = {"Inter", "InterAlias"};
        const auto shared = gen::package_for_toy(aliases); expect(shared.has_value()) << (shared ? "" : shared.error());
        if (shared) {
            expect(std::ranges::count_if(shared->files, [](const auto& file) { return file.path.ends_with(".ttf"); }) == 1) << "two basenames package as one actual content-hashed TTF asset";
            expect(read(aliases.out / "index.html").contains("InterAlias.ttf")) << "the shared-content fixture retains the second logical font name";
        }
    };
}};
