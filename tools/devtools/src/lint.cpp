// The rules over the sources' text (the first group moved from tools/lint/lint.py):
// macros, headers, platform, thirdparty, legacy-import, testing, cmdline, naming,
// exceptions, paths, determinism and owner.
module mlibs.devtools.lint;

import std;
import mcpplibs.os;
import nlohmann.json;
import mlibs.devtools.api;
import mlibs.devtools.lead;
import mlibs.devtools.run;
import mlibs.xdef.tool;
import mlibs.devtools.repos;
import :tree;
import mlibs.ascii;

namespace mlibs::devtools::lint {

namespace fs = std::filesystem;
namespace lead = mlibs::devtools::lead;
using json = nlohmann::json;

namespace {

constexpr std::array source_suffixes{".cppm", ".cpp", ".ixx", ".cc", ".cxx", ".h", ".hpp", ".hh", ".hxx", ".inl"};
// The rules over the sources' text (check_source).
constexpr std::array<std::string_view, 13> source_rules{"macros", "headers", "platform", "thirdparty", "legacy-import", "testing",
                                                        "cmdline", "naming", "exceptions", "paths", "views", "determinism", "owner"};
constexpr std::array header_suffixes{".h", ".hpp", ".hh", ".hxx", ".inl"};
constexpr std::string_view the_header = "spec/include/openmui.h";
// Linux's process directory, spelled so this file does not name it in a literal (the rule reads literals too).
constexpr char proc_chars[]{'/', 'p', 'r', 'o', 'c', '/'};
constexpr std::string_view proc_dir{proc_chars, sizeof proc_chars};

// The forwarders M1 removed (D-106): code names the owner.
constexpr std::array legacy_modules{
    "openmui.raster", "openmui.simulation.cellular.rhi.cts", "openmui.rhi.cts", "openmui.memory", "openmui.geom", "openmui.unicode",
    "openmui.rhi.webgl", "openmui.image", "openmui.testing", "openmui.render.vector", "openmui.pipeline", "openmui.rhi",
    "openmui.simulation.cellular", "openmui.trace", "openmui.shader", "openmui.render", "openmui.shader.rules", "openmui.rhi.sdl",
    "openmui.rhi.webgpu", "openmui.log", "openmui.markdown", "openmui.i18n.cldr", "openmui.layout", "openmui.session", "openmui.text",
    "openmui.math", "openmui.hash", "openmui.render.effect", "openmui.i18n", "openmui.simulation.cellular.rhi", "openmui.simulation"};

constexpr Rule all_rules[]{
    {"macros", "no #define in our sources (spec/include/openmui.h is the one exception)"},
    {"headers", "no header files but openmui.h; #include only in native/ units"},
    {"platform", "no operating-system header, environment or process access: through mcpplibs.os"},
    {"thirdparty", "a wrapped C library (mcpplibs.mwrap.*) only in a native/ unit (D-83); no third-party header, no compat.* in a manifest, one wrap a library (D-355)"},
    {"legacy-import", "no removed forwarder, Lua or Python binding, omui:: alias of another owner, or the engine's old name (D-106, D-138, D-234)"},
    {"testing", "mlibs.testing only in test programs (tests/); a suite under tests/<name>/ is its file's own (`static`): the directory is one program"},
    {"cmdline", "a program's command line declared with mcpplibs.cmdline, never scanned by hand (D-56)"},
    {"naming", "no bare `mui`: the owner's name (openmui, omui, a product, mlibs, meng); the system's own files keep theirs"},
    {"exceptions", "no throw / try in runtime and module sources; a native/ unit may catch a library's"},
    {"paths", "no path::string() / generic_string() outside tests: utf8() / generic_utf8()"},
    {"views", "no std::string_view kept of a string that ends with its statement (a JSON node's text())"},
    {"split", "no path climbs from a file out of its repository, but into a repository beside it, and none names a place its repository's export moves: each is exported alone"},
    {"determinism", "deterministic members call no libm transcendental"},
    {"owner", "each capability has one owner (tools/lint/capabilities.owners.xdef.json)"},
    {"repeated", "no 100 words of implementation alike in two files, word for word (D-431; known ones said, not counted)"},
    {"toml", "every manifest is TOML (a child dependency's key beside its parent is quoted)"},
    {"members", "every listed member has an mcpp.toml, and every mcpp.toml is listed"},
    {"manifest", "namespaced dependencies are dotted keys of [dependencies], never tables of their own"},
    {"layering", "a member depends only on the layers below it (D-82)"},
    {"modules", "an independent component (mlibs, the kernels) depends on nothing above it (D-55)"},
    {"project-dag", "no project depends on one not below it, nor on a tier above its own, its tests included (D-161, D-231)"},
    {"member-dag", "no package reaches itself through its dependencies, its tests' and its build's among them: packages in a circle cannot be planned together"},
    {"repo-dag", "every file lands in one repository (system.repos.xdef.ts); a dependency into another repository is one its identity declares, at its layer or below, with no cycle (design 2026-12-17)"},
    {"layout", "a library's directory is its name; a directory with packages lists them in its README (D-80)"},
    {"licenses", "every index package is in tools/lint/licenses.toml; no GPL or AGPL; LGPL only dynamic (D-83)"},
    {"platforms", "a package on the Web depends only on packages that say they are (D-84)"},
    {"pins", "a root's graph-wide pin is declared, the same, by every member and template that reaches it"},
    {"closure", "the dependency closures the lint names stay small (D-55)"},
    {"imports", "a source imports only modules of packages its manifest reaches (tests: dev-dependencies too)"},
    {"module-closure", "a library's interface re-exports another package only where its manifest lists it (reexports)"},
    {"documents", "every view document, scenario and trace is valid against its committed schema (spec/schema)"},
    {"media", "a picture is under 1 MB; every showcase's README shows its own picture from media/"},
    {"ops", "a package that declares operations has their catalogs (<product>.ops.xdef.ts) with tasks, each catalog's committed outputs current, each whole name it gives another's found there; no hand-written skill (D-321)"},
    {"schema", "a schema's declaration (<name>.schema.xdef.ts) reads, and where it names its code that code is what schema-gen makes now (WO2)"},
    {"agent-surface", "every package of a project says how an agent reaches what it holds (D-174)"},
    {"data-format", "every declared data file's kind registered by one owner; every committed snapshot current (mlibs.xdef, D-209)"},
    {"typescript", "no *.omui.toml data file: data are TypeScript modules or their JSON snapshots (D-139)"},
    {"matter", "no law of a matter definition and no kernel source names a material (D-165)"},
    {"shader-inputs", "a vertex struct's TEXCOORD places run from 0 in order"},
    {"status", "STATUS: at most 200 lines of at most 600 characters; a task done names its evidence (D-202)"},
    {"maturity", "every package's label; a library depends by default only at its label or above (D-189, D-199)"},
    {"packages", "every package says why it stands apart: an isolation, a library two members use, or a product (D-194, plan §4.2)"},
    {"compose", "a slot has one owner and is in its sources; a provider names a declared slot; only a root depends on a provider (D-238)"},
    {"lead", "the signature features against the lead ledger; the lead pages are the ledger's (D-135)"},
    {"tooling", "a library or engine imports no toolkit (a member of kind \"tool\"); tools sit on top (plan §4.5)"},
    {"splittable", "a project reaches nothing of the repository's tools/ by a path: it can leave as a repository (plan §4.5)"},
    {"scripts", "no script but those a repository keeps (its identity's `lint.scripts`), each of a kind and with its reason (D-206)"},
    {"claims", "a public document's ratio against another project is a claim of docs/release.claims.xdef.json, with evidence (D-193)"},
    {"platform-table", "every cell of docs/release.platforms.xdef.json is real, software, unverified or unsupported, with its evidence or need (D-201)"},
    {"docs-code", "a guide's code is a member's file CI runs (<!-- code: file#region -->) or ```sh; en and zh keep the same headings (plan §6.3)"},
    {"api", "a package's committed api.omui.txt is its exported surface now (api -p MEMBER --write)"},
    {"readme", "every package has a README, each at most 50 lines; a repository's opens with its identity's sentence, beside it its zh twin, AGENTS.md (≤ 60) and STATUS.md (≤ 200) (design 2026-12-17 §4.3)"},
    {"root-shape", "a repository's root holds the files every one holds and only the directories §4.3 names (design 2026-12-17 §4.3)"},
    {"links", "a document's relative link names a file or directory that is there"},
    {"workflows", "a workflow's plain value holds no `: ` — the file would not parse, and nothing of it would run (quote it or say it otherwise)"},
};

bool starts_with_any(std::string_view text, std::span<const char* const> prefixes) {
    return std::ranges::any_of(prefixes, [&](const char* prefix) { return text.starts_with(prefix); });
}

// `re.match`: the pattern at the start of the text.
bool match_start(std::string_view text, const std::regex& pattern) {
    return std::regex_search(text.begin(), text.end(), pattern, std::regex_constants::match_continuous);
}

bool search(std::string_view text, const std::regex& pattern) { return std::regex_search(text.begin(), text.end(), pattern); }

std::vector<std::string_view> lines_of(std::string_view text) {
    std::vector<std::string_view> out;
    std::size_t at = 0;
    while (at <= text.size()) {
        const auto end = text.find('\n', at);
        if (end == std::string_view::npos) {
            if (at < text.size()) out.push_back(text.substr(at));
            break;
        }
        out.push_back(text.substr(at, end - at));
        at = end + 1;
    }
    return out;
}

// The sources under the root, as paths from it ("/" separated), in order.
std::vector<std::string> source_files(const fs::path& root) {
    std::vector<std::string> out;
    std::error_code error;
    for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, error);
         it != fs::recursive_directory_iterator(); it.increment(error)) {
        if (error) break;
        if (it->is_directory(error)) {
            if (skipped_directory(it->path())) it.disable_recursion_pending();
            continue;
        }
        const std::string suffix = mcpplibs::os::fs::generic_utf8(it->path().extension());
        if (!std::ranges::contains(source_suffixes, std::string_view(suffix))) continue;
        out.push_back(mcpplibs::os::fs::generic_utf8(it->path().lexically_relative(root)));
    }
    std::ranges::sort(out);
    return out;
}

std::vector<std::string_view> parts_of(std::string_view path) {
    std::vector<std::string_view> out;
    for (auto part : std::views::split(path, '/')) out.emplace_back(part.begin(), part.end());
    return out;
}

// What an ECMAScript pattern's matches must contain (`needles`), read the way the pattern is written: a run of plain
// characters, a group (its alternatives' texts together), each alternative its most telling one.
std::optional<std::vector<std::string>> alternation(std::string_view pattern, std::size_t& at, bool& unread);

// The least count of the quantifier at `at` (0 for ? and *, 1 for +, n for {n…}), moved past it and a lazy `?`; none
// where nothing quantifies.
std::optional<int> quantifier(std::string_view pattern, std::size_t& at, bool& unread) {
    if (at >= pattern.size()) return std::nullopt;
    int least = 0;
    switch (pattern[at]) {
        case '?': case '*': ++at; break;
        case '+': least = 1; ++at; break;
        case '{': {
            const std::size_t close = pattern.find('}', at);
            if (close == std::string_view::npos) {
                unread = true;
                return std::nullopt;
            }
            const auto count = pattern.substr(at + 1, close - at - 1);
            const auto digits = count.substr(0, count.find(','));
            if (digits.empty() || std::from_chars(digits.data(), digits.data() + digits.size(), least).ec != std::errc{}) unread = true;
            at = close + 1;
            break;
        }
        default: return std::nullopt;
    }
    if (at < pattern.size() && pattern[at] == '?') ++at;
    return least;
}

// One alternative, read to the `|` or `)` that ends it: its requirement whose shortest text is longest.
std::optional<std::vector<std::string>> sequence(std::string_view pattern, std::size_t& at, bool& unread) {
    std::optional<std::vector<std::string>> best;
    std::string run;
    const auto shortest = [](const std::vector<std::string>& texts) {
        return std::ranges::min(texts | std::views::transform([](const std::string& text) { return text.size(); }));
    };
    const auto consider = [&](std::vector<std::string> texts) {
        if (texts.empty() || shortest(texts) == 0) return;
        if (!best || shortest(texts) > shortest(*best)) best = std::move(texts);
    };
    const auto end_run = [&] {
        if (!run.empty()) consider({run});
        run.clear();
    };
    while (at < pattern.size() && !unread) {
        const char next = pattern[at];
        if (next == '|' || next == ')') break;
        char plain = 0;
        if (next == '(') {
            ++at;
            const bool look = pattern.substr(at).starts_with("?=") || pattern.substr(at).starts_with("?!");
            if (look || pattern.substr(at).starts_with("?:")) at += 2;
            auto inner = alternation(pattern, at, unread);
            if (at >= pattern.size() || pattern[at] != ')') {
                unread = true;
                break;
            }
            ++at;
            const auto least = quantifier(pattern, at, unread);
            end_run();
            if (!look && inner && least.value_or(1) >= 1) consider(std::move(*inner));
            continue;
        }
        if (next == '[') {
            end_run();
            ++at;
            if (at < pattern.size() && pattern[at] == '^') ++at;
            if (at < pattern.size() && pattern[at] == ']') ++at;
            while (at < pattern.size() && pattern[at] != ']') at += pattern[at] == '\\' ? 2 : 1;
            if (at >= pattern.size()) unread = true;
            ++at;
            (void)quantifier(pattern, at, unread);
            continue;
        }
        if (next == '\\') {
            if (at + 1 >= pattern.size()) {
                unread = true;
                break;
            }
            const char escaped = pattern[at + 1];
            at += 2;
            if (std::isalnum(static_cast<unsigned char>(escaped))) {  // a class (\d, \w, \s), a boundary (\b) or a code (\x, \u)
                at += escaped == 'x' ? 2 : escaped == 'u' ? 4 : escaped == 'c' ? 1 : 0;
                end_run();
                (void)quantifier(pattern, at, unread);
                continue;
            }
            plain = escaped;
        } else if (next == '.' || next == '^' || next == '$') {
            ++at;
            end_run();
            (void)quantifier(pattern, at, unread);
            continue;
        } else if (next == '?' || next == '*' || next == '+' || next == '{') {
            unread = true;
            break;
        } else {
            plain = next;
            ++at;
        }
        const auto least = quantifier(pattern, at, unread);
        if (!least) {
            run += plain;
        } else if (*least == 0) {
            end_run();  // it may be absent
        } else {
            run += plain;  // there at least once: the run ends with it
            end_run();
        }
    }
    end_run();
    return best;
}

std::optional<std::vector<std::string>> alternation(std::string_view pattern, std::size_t& at, bool& unread) {
    std::vector<std::string> all;
    bool every = true;
    while (!unread) {
        auto one = sequence(pattern, at, unread);
        if (one) all.insert(all.end(), std::make_move_iterator(one->begin()), std::make_move_iterator(one->end()));
        else every = false;
        if (at >= pattern.size() || pattern[at] != '|') break;
        ++at;
    }
    if (unread || !every) return std::nullopt;
    return all;
}

// One capability's owner and the signature of a re-implementation.
struct Capability {
    std::string name, owner, use, marker;
    std::vector<std::regex> expressions;  // one, or several that must appear together within `window` lines
    // Texts one of which a file holds where the first expression can match (lower case where it ignores case): a
    // file without any is not searched — std::regex unoptimized over libc++ took minutes over the tree (red 184).
    std::optional<std::vector<std::string>> needles;
    bool folded = false;
    bool strings = false;  // the signature is in literals (a protocol's constant, a format's keys): only comments removed
    std::size_t window = 1;
    std::vector<std::string> mine, within, skip;
    // Known duplicates: a path that still has it and the change that removes it (`until`), said and not counted.
    std::vector<std::pair<std::string, std::string>> known;
    std::string sample_path, sample_text;
};

// The marker any capability takes on a line that keeps a deliberate exception, its reason written beside it.
constexpr std::string_view owner_marker = "OWNER-OK:";

std::vector<Capability> owners_of(const fs::path& file) {
    std::vector<Capability> out;
    const auto text = mcpplibs::os::fs::read(file);
    if (!text) return out;
    const auto data = json::parse(*text, nullptr, false);
    if (data.is_discarded() || !data.contains("capability")) return out;
    for (const auto& row : data["capability"]) {
        Capability capability{.name = row.value("name", ""), .owner = row.value("owner", ""), .use = row.value("use", ""),
                              .marker = row.value("marker", "")};
        const bool folded = row.value("ignore_case", false);
        const auto flags = folded ? std::regex::ECMAScript | std::regex::icase : std::regex::ECMAScript;
        std::vector<std::string> patterns;
        if (row.contains("pattern")) patterns.push_back(row["pattern"].get<std::string>());
        else
            for (const auto& one : row["together"]) patterns.push_back(one.get<std::string>());
        for (const auto& pattern : patterns) capability.expressions.emplace_back(pattern, flags);
        if (!patterns.empty()) capability.needles = needles(patterns.front());
        if (capability.needles && folded)
            for (auto& needle : *capability.needles) std::ranges::transform(needle, needle.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        capability.folded = folded;
        capability.strings = row.value("strings", false);
        capability.window = row.value("window", std::size_t{1});
        for (const auto& path : row.value("paths", json::array())) capability.mine.push_back(path.get<std::string>());
        for (const auto& allow : row.value("allow", json::array())) {
            if (const auto until = allow.value("until", std::string()); !until.empty()) capability.known.emplace_back(allow["path"].get<std::string>(), until);
            else capability.mine.push_back(allow["path"].get<std::string>());
        }
        for (const auto& path : row.value("within", json::array())) capability.within.push_back(path.get<std::string>());
        for (const auto& part : row.value("skip", json::array())) capability.skip.push_back(part.get<std::string>());
        if (row.contains("sample")) {
            capability.sample_path = row["sample"].value("path", "");
            capability.sample_text = row["sample"].value("text", "");
        }
        out.push_back(std::move(capability));
    }
    return out;
}

struct Patterns {
    std::regex define{R"(#\s*define\b)"};
    std::regex include{R"(#\s*include\b)"};
    std::regex environment{R"(\bstd::(getenv|system|_Exit)\s*\(|\bgetenv\s*\()"};
    std::regex os_header{R"(#\s*include\s*[<"](windows\.h|winsock2?\.h|unistd\.h|pthread\.h|dlfcn\.h|fcntl\.h|sys/[^>"]+|mach/[^>"]+|)"
                         R"(CoreFoundation/[^>"]+|Cocoa/[^>"]+|AppKit/[^>"]+|linux/[^>"]+)[>"])"};
    std::regex mwrap{R"((export\s+)?import\s+mcpplibs\.mwrap\.)"};
    std::regex import_of{R"((export\s+)?import\s+([\w.]+)\s*;)"};
    std::regex openmui_module{R"((export\s+)?(?:module|import)\s+(openmui(?:[.:][\w.:]*)?)\s*;)"};
    std::regex removed_binding{R"(^omui\.(lang\.lua|lang\.python|entry\.python)(\.|:|$))"};
    // `(?<![\w])` in the script: std::regex has no look-behind, so the character before is matched.
    std::regex legacy_alias{R"((^|[^\w])omui::(cellular|effect|geom|hash|i18n|imageio|layout|math|md|pipeline|raster|render|rhi|session|shader|testing|trace|typeset|unicode)::)"};
    // Renamed code names (D-208): the engine's was xengine (D-234), the renderer's xrender (D-276; X11's library is
    // `compat.xrender`, no module and no namespace).
    std::regex renamed_engine{R"((^|[^\w])xengine(::|\.[a-z]))"};
    std::regex renamed_renderer{R"((^|[^\w])xrender(::|\.[a-z]))"};
    // The toolchain's total entry was xtools (its module `xtools`, namespace `xtools::`): meng.cli (D-305).
    std::regex renamed_toolchain{R"((^|[^\w])(xtools(::|\.[a-z])|(import|module) xtools;))"};
    // The designer, its catalog and the development host were omui's: Meng Studio's since the split (D-294).
    std::regex moved_designer{R"((^|[^\w])omui(\.designer\b|::designer::|\.entry\.devhost\b|::agent::design::))"};
    // The agent kernel and its control were mlibs': magent's since 2026-12-20 (`meng.agent`, `meng.agent.control`).
    std::regex moved_agent{R"((^|[^\w])mlibs(\.(agent|control|session)\b|::(agent|control|session)::))"};
    std::regex testing_import{R"((export\s+)?import\s+(mlibs|openmui)\.testing\b)"};
    std::regex shared_suite{R"((mcpplibs::mtest::)?UTest\s+\w+\s*[{(=])"};       // at the line's start: not `static`, not in a function
    std::regex directory_test{R"((^|.*/)tests/[^/]+/[^/]+\.cpp$)"};
    std::regex hand_parsed{R"(==\s*"--[A-Za-z]|starts_with\("--[A-Za-z]|\bargv\[[a-z_]\w*\])"};
    std::regex bare_mui{R"(\bmui(::|_[a-z])|\bMUI_|\bnamespace\s+mui\b|\bmodule\s+mui\b|import\s+mui\b)"};
    std::regex thrown{R"(\bthrow\b)"};
    std::regex thrown_or_caught{R"(\bthrow\b|\btry\s*\{|\bcatch\s*\()"};
    std::regex narrowed{R"(\.(generic_)?string\(\))"};
    std::regex kept_view{R"(\bstring_view\s+\w+\s*=[^;{}]*\.text\(\)\.value_or\()"};
    std::regex transcendental{
        R"(\bstd::(exp|exp2|expm1|log|log2|log10|log1p|pow|sin|cos|tan|asin|acos|atan|atan2|sinh|cosh|tanh|cbrt|hypot|lerp)\s*\()"};
};

// Whether a header may be included (in a native/ unit, the headers rule says): the standard library's (C++'s names
// have no suffix, C's are the standard's), the compiler's intrinsics and a platform's SDK — never a third-party
// library's, which is a module (D-355). openmui.h is the repository's own.
bool own_or_platform_header(std::string_view header) {
    static constexpr std::array<std::string_view, 24> c_standard{
        "assert.h", "complex.h", "ctype.h", "errno.h", "fenv.h", "float.h", "inttypes.h", "iso646.h", "limits.h", "locale.h", "math.h", "setjmp.h",
        "signal.h", "stdalign.h", "stdarg.h", "stdbool.h", "stddef.h", "stdint.h", "stdio.h", "stdlib.h", "string.h", "time.h", "uchar.h", "wchar.h"};
    static constexpr std::array<std::string_view, 18> intrinsics{
        "immintrin.h", "x86intrin.h", "xmmintrin.h", "emmintrin.h", "pmmintrin.h", "tmmintrin.h", "smmintrin.h", "nmmintrin.h", "wmmintrin.h",
        "avxintrin.h", "intrin.h", "cpuid.h", "arm_neon.h", "arm_acle.h", "arm_sve.h", "wasm_simd128.h", "sys/auxv.h", "x86gprintrin.h"};
    static constexpr std::array<std::string_view, 16> platform_prefixes{
        "android/", "emscripten/", "sys/", "mach/", "linux/", "CoreFoundation/", "CoreGraphics/", "Cocoa/", "AppKit/", "UIKit/", "Foundation/",
        "objc/", "Metal/", "QuartzCore/", "IOKit/", "ApplicationServices/"};
    static constexpr std::array<std::string_view, 14> platform_headers{
        "jni.h", "emscripten.h", "windows.h", "winsock2.h", "winsock.h", "ws2tcpip.h", "shellapi.h", "shlobj.h", "dwmapi.h", "unistd.h", "pthread.h",
        "dlfcn.h", "fcntl.h", "poll.h"};
    if (header == "openmui.h") return true;
    if (!header.contains('.') && !header.contains('/')) return true;  // <string>, <cstdio>
    if (std::ranges::contains(c_standard, header) || std::ranges::contains(intrinsics, header) || std::ranges::contains(platform_headers, header)) return true;
    return std::ranges::any_of(platform_prefixes, [&](std::string_view prefix) { return header.starts_with(prefix); });
}

void check_source(std::string_view rel, std::string_view text, const Patterns& re, std::span<const Capability> owners,
                  std::span<const std::string> deterministic, bool systems_own, std::span<const std::string> repositories,
                  std::vector<Problem>& problems) {
    const std::string code = strip_comments(text);
    const auto lines = lines_of(code);
    const auto raw = lines_of(text);
    const auto parts = parts_of(rel);
    const auto has_part = [&](std::string_view part) { return std::ranges::contains(parts, part); };
    const bool is_the_header = rel == the_header;
    const bool in_native = has_part("native");
    const bool in_tests = has_part("tests");
    const auto at = [&](std::size_t no) { return std::format("{}:{}", rel, no); };
    const auto add = [&](std::string_view rule, std::string where, std::string message, std::string until = {}) {
        problems.push_back({std::string(rule), std::move(where), std::move(message), std::move(until)});
    };

    const auto dot = rel.rfind('.');
    if (dot != std::string_view::npos && std::ranges::contains(header_suffixes, rel.substr(dot)) && !is_the_header)
        add("headers", std::string(rel), "a header file; openmui has one header (openmui.h), the rest are modules");

    const bool of_directory = in_tests && match_start(rel, re.directory_test);
    for (std::size_t index = 0; index < lines.size(); ++index) {
        const std::size_t no = index + 1;
        const std::string_view line = lines[index];
        const std::string_view stripped = mlibs::ascii::trimmed(line, " \t\r");
        const std::string_view original = index < raw.size() ? raw[index] : std::string_view{};
        if (stripped.starts_with('#')) {
            if (match_start(stripped, re.define) && !is_the_header) add("macros", at(no), "#define; use constexpr, consteval or a module partition");
            if (match_start(stripped, re.os_header)) add("platform", at(no), "an operating-system header; use mcpplibs.os");
            if (match_start(stripped, re.include) && !in_native && !is_the_header)
                add("headers", at(no), "#include outside a native/ unit; import a module instead");
            // A competitor's program (tests/bench/competitors) is that framework's own code, as it is written.
            if (match_start(stripped, re.include) && !is_the_header && !rel.starts_with("tests/bench/competitors/")) {
                const auto open = stripped.find_first_of("<\"");
                const auto close = open == std::string_view::npos ? open : stripped.find_first_of(">\"", open + 1);
                if (close != std::string_view::npos && !own_or_platform_header(stripped.substr(open + 1, close - open - 1)))
                    add("thirdparty", at(no), std::format("#include <{}>: a third-party library only as a module (import its wrap, D-355)",
                                                          stripped.substr(open + 1, close - open - 1)));
            }
        }
        if ((line.contains("getenv") || line.contains("system") || line.contains("_Exit")) && search(line, re.environment))
            add("platform", at(no), "environment and process access go through mcpplibs.os (env, process)");
        else if (original.contains(proc_dir))
            add("platform", at(no), "environment and process access go through mcpplibs.os (env, process)");
        if (stripped.contains("import") || stripped.contains("module")) {
            if (match_start(stripped, re.mwrap) && !in_native && !in_tests)
                add("thirdparty", at(no), "a wrapped C library (mcpplibs.mwrap.*) is used only in a native/ unit (D-83)");
            std::match_results<std::string_view::const_iterator> found;
            if (std::regex_search(stripped.begin(), stripped.end(), found, re.openmui_module, std::regex_constants::match_continuous)) {
                const std::string name = found[2].str();
                if (!name.starts_with("openmui.spec") && !rel.starts_with("spec/"))
                    add("legacy-import", at(no), std::format("`{}`: omui's modules are omui.* (D-107); openmui is the specification's", name));
            }
            if (std::regex_search(stripped.begin(), stripped.end(), found, re.import_of, std::regex_constants::match_continuous)) {
                const std::string name = found[2].str();
                if (std::ranges::contains(legacy_modules, std::string_view(name)))
                    add("legacy-import", at(no), std::format("`{}` was a forwarder (D-106): import its owner", name));
                if (search(name, re.removed_binding))
                    add("legacy-import", at(no), std::format("`{}`: the Lua and Python bindings are gone (D-138); write it in TypeScript", name));
            }
            if (match_start(stripped, re.testing_import) && !in_tests && !rel.starts_with("modules/base/utils/src/testing/"))
                add("testing", at(no), "mlibs.testing is for test programs (tests/): no artifact carries it");
        }
        if (of_directory && line.contains("UTest") && match_start(line, re.shared_suite))
            add("testing", at(no), "a suite seen by the other files of its directory's program: `static UTest …` (two of a name do not link)");
        if (line.contains("omui::") && search(line, re.legacy_alias))
            add("legacy-import", at(no), "an omui:: alias of another owner's namespace (D-106): name the owner");
        if (stripped.contains("xengine") && search(stripped, re.renamed_engine))
            add("legacy-import", at(no), "xengine is meng now (D-234): `meng.*` modules, `meng::` (the rename command did the rest)");
        if (stripped.contains("xrender") && search(stripped, re.renamed_renderer))
            add("legacy-import", at(no), "xrender is mrender now (D-276): `mrender.*` modules, `mrender::` (the rename command did the rest)");
        if (stripped.contains("mlibs") && search(stripped, re.moved_agent))
            add("legacy-import", at(no), "the agent kernel is magent's now: `meng.agent`, `meng.agent.control`, `meng::agent::`");
        if (stripped.contains("xtools") && search(stripped, re.renamed_toolchain))
            add("legacy-import", at(no), "xtools is meng.cli now (D-305): the module `meng.cli`, `meng::cli`, the command `meng`");
        if (stripped.contains("omui") && search(stripped, re.moved_designer))
            add("legacy-import", at(no),
                "the designer is Meng Studio's now (D-294): `mstudio.designer`, `mstudio::designer` (its catalog `mstudio::designer::ops`), "
                "the development host `mstudio.devhost`; omui keeps the slot (`omui::player::provide_designer`)");
        // Test programs (a package's tests/) are mtest's; the benchmark runners under tests/bench are programs.
        if ((line.contains("--") || line.contains("argv[")) && search(line, re.hand_parsed) && (!in_tests || rel.starts_with("tests/bench/")))
            add("cmdline", at(no),
                "a command line scanned by hand: declare its options with mcpplibs.cmdline (a program run by omui::run adds them beside "
                "RunOptions::declare) (D-56)");
        if (!systems_own && (line.contains("mui") || line.contains("MUI_")) && search(line, re.bare_mui))
            add("naming", at(no), "bare `mui`; use the owner: openmui (spec), omui (UI), a named product, mlibs or meng");
    }

    // A path a file builds from its own place and climbs out of its repository: exported alone (CI's split lanes, each
    // repository a workspace of its own) it is not there. A project is a repository (modules/projects/<name>), as are
    // showcase/, site/ and examples/. What a test reads is its repository's, a repository's beside it (the repositories
    // below sit beside each other, `lower`: one level up, then a project's name), or what a package installs beside the
    // program (FontCollection::default_file); `REPO-OK:` and why on the line where another climb is meant.
    const std::size_t repository_parts = rel.starts_with("modules/projects/") ? 3
                                         : (rel.starts_with("showcase/") || rel.starts_with("site/") || rel.starts_with("examples/")) ? 1
                                                                                                                                      : 0;
    if (repository_parts && parts.size() > repository_parts) {
        const std::size_t depth = parts.size() - repository_parts - 1;  // the file's directory below its repository's root
        for (std::size_t index = 0; index < lines.size(); ++index) {
            const std::string_view line = lines[index];
            if (!line.contains("parent_path()")) continue;
            const bool from_file = line.contains("__FILE__") || line.contains("file_name()");
            if (!from_file && !line.contains("here()")) continue;
            std::size_t climbs = 0;
            for (std::size_t at = line.find(".parent_path()"); at != std::string_view::npos; at = line.find(".parent_path()", at + 1)) ++climbs;
            if (from_file && climbs > 0) --climbs;  // the first takes the file to its directory
            // Up to the repositories' directory and into one of them: the same place in the tree and exported alone.
            const std::string_view written = index < raw.size() ? raw[index] : line;  // its literals as written
            const std::size_t after = written.rfind(".parent_path()");
            const std::size_t open = after == std::string_view::npos ? after : written.find('"', after);
            const std::size_t close = open == std::string_view::npos ? open : written.find('"', open + 1);
            const bool beside = repository_parts == 3 && climbs == depth + 1 && close != std::string_view::npos &&
                                std::ranges::contains(repositories, written.substr(open + 1, close - open - 1));
            if (climbs > depth && !beside && !(index < raw.size() && raw[index].contains("REPO-OK:")))
                add("split", at(index + 1),
                    std::format("a path climbs {} directories from this file's, {} above its repository ({}): exported alone it is not there; read "
                                "the repository's own files or what a package installs (FontCollection::default_file)",
                                climbs, climbs - depth, rel.substr(0, rel.find('/', repository_parts == 3 ? std::string_view("modules/projects/").size() : 0))));
        }
    }

    const std::string_view top = parts.empty() ? std::string_view{} : parts.front();
    // A project's toolkit and its programs (modules/projects/<project>/tools/ and apps/, plan §4.5, D-327) are tool code, as the
    // repository's tools/ is.
    const bool in_toolkit = rel.starts_with("modules/projects/") && (rel.contains("/tools/") || rel.contains("/apps/"));
    if ((top == "modules" || top == "mgame") && !in_tests && !in_toolkit) {
        // A native/ unit adapts a third-party library: it may catch what the library throws, to answer std::expected.
        const std::regex& pattern = in_native ? re.thrown : re.thrown_or_caught;
        for (std::size_t index = 0; index < lines.size(); ++index)
            if ((lines[index].contains("throw") || lines[index].contains("try") || lines[index].contains("catch")) && search(lines[index], pattern))
                add("exceptions", at(index + 1), "exceptions in core code; return std::expected");
    }

    for (std::size_t index = 0; index < lines.size(); ++index)
        if (lines[index].contains("string_view") && lines[index].contains(".text().value_or(") && search(lines[index], re.kept_view))
            add("views", at(index + 1), "text() gives a string of its own, gone at the end of the statement: keep a std::string");

    if (!rel.contains("/tests/") && !rel.starts_with("tests/"))
        for (std::size_t index = 0; index < lines.size(); ++index)
            if (lines[index].contains("string()") && search(lines[index], re.narrowed) && !(index < raw.size() && raw[index].contains("NARROW-OK:")))
                add("paths", at(index + 1), "path::string() narrows through the code page on Windows; use utf8() / generic_utf8()");

    // The code with its literals (comments removed), made once where a capability's signature is in literals.
    std::optional<std::string> literal;
    std::vector<std::string_view> literal_lines;
    const auto with_literals = [&]() -> const std::string& {
        if (!literal) {
            literal = strip_comments(text, true);
            literal_lines = lines_of(*literal);
        }
        return *literal;
    };
    std::optional<std::string> lowered, lowered_literal;  // in lower case, made once where a capability ignores case
    const auto folded = [&](bool strings) -> const std::string& {
        auto& made = strings ? lowered_literal : lowered;
        if (!made) {
            made = strings ? with_literals() : code;
            std::ranges::transform(*made, made->begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        }
        return *made;
    };
    for (const auto& capability : owners) {
        const auto under = [&](std::span<const std::string> prefixes) {
            return std::ranges::any_of(prefixes, [&](const std::string& prefix) { return rel.starts_with(prefix); });
        };
        if (under(capability.mine) || (!capability.within.empty() && !under(capability.within))) continue;
        if (std::ranges::any_of(capability.skip, [&](const std::string& part) { return has_part(part); })) continue;
        const std::string& searched = capability.strings ? with_literals() : code;
        if (capability.needles && std::ranges::none_of(*capability.needles, [&](const std::string& needle) {
                return std::string_view(capability.folded ? folded(capability.strings) : searched).contains(needle);
            }))
            continue;  // none of what a match holds: no search
        if (!search(searched, capability.expressions.front())) continue;  // one search a file; the lines only where it is
        const auto& rows = capability.strings ? literal_lines : lines;
        const auto known = std::ranges::find_if(capability.known, [&](const auto& entry) { return rel.starts_with(entry.first); });
        for (std::size_t index = 0; index < rows.size(); ++index) {
            if (index < raw.size() && ((!capability.marker.empty() && raw[index].contains(capability.marker)) || raw[index].contains(owner_marker))) continue;
            bool hit = search(rows[index], capability.expressions.front());
            if (hit && capability.expressions.size() > 1) {
                const std::size_t end = std::min(rows.size(), index + capability.window);
                for (std::size_t other = 1; other < capability.expressions.size() && hit; ++other) {
                    bool any = false;
                    for (std::size_t near = index; near < end && !any; ++near) any = search(rows[near], capability.expressions[other]);
                    hit = any;
                }
            }
            if (hit)
                add("owner", at(index + 1), std::format("{}: {} has it; use {}", capability.name, capability.owner, capability.use),
                    known == capability.known.end() ? std::string() : known->second);
        }
    }

    for (const std::string& member : deterministic) {
        // A conformance suite kept as its owner's feature (src/cts/) is a test's code: what it measures runs elsewhere.
        const std::string sources = member == "." ? "src/" : member + "/src/";
        if (!rel.starts_with(sources) || rel.starts_with(sources + "cts/")) continue;
        for (std::size_t index = 0; index < lines.size(); ++index) {
            std::match_results<std::string_view::const_iterator> found;
            if (lines[index].contains("std::") && std::regex_search(lines[index].begin(), lines[index].end(), found, re.transcendental))
                add("determinism", at(index + 1),
                    std::format("std::{} differs between platforms' libm; use mlibs.math's det (hanim::dm)", found[1].str()));
        }
    }
}

// `systems_own`: a file of the repository the repositories' table lands in (the system's own tool and records, which
// keep the system's name); none where there is no table.
std::vector<Problem> check_sources(const fs::path& root, std::span<const Capability> owners, std::span<const std::string> deterministic,
                                   const std::function<bool(std::string_view)>& systems_own) {
    static const Patterns patterns;
    const auto files = source_files(root);
    // The projects, each a repository of its own: what a path may climb into beside its own.
    std::vector<std::string> repositories;
    std::error_code missing;
    for (const auto& entry : fs::directory_iterator(root / "modules" / "projects", missing))
        if (entry.is_directory()) repositories.push_back(mcpplibs::os::fs::generic_utf8(entry.path().filename()));
    // The files are independent: shared out among the machine's threads, each its own list, joined in the files' order.
    const std::size_t workers = std::clamp<std::size_t>(std::thread::hardware_concurrency(), 1, 32);
    std::vector<std::vector<Problem>> found(files.size());
    std::atomic<std::size_t> next{0};
    {
        std::vector<std::jthread> threads;
        for (std::size_t worker = 0; worker < workers; ++worker)
            threads.emplace_back([&] {
                for (std::size_t index = next++; index < files.size(); index = next++) {
                    const auto& rel = files[index];
                    const auto text = mcpplibs::os::fs::read(root / mcpplibs::os::fs::from_utf8(rel));
                    if (text) check_source(rel, *text, patterns, owners, deterministic, systems_own(rel), repositories, found[index]);
                }
            });
    }
    std::vector<Problem> problems;
    for (auto& one : found) std::ranges::move(one, std::back_inserter(problems));
    return problems;
}

fs::path owners_file(const fs::path& root) { return root / "tools" / "lint" / "capabilities.owners.xdef.json"; }

// The owners' paths in this tree. `<repository>:<path>` is a path of that repository (design 2026-12-17 §5.1), found
// here through the system's table or a repository's own root; one of a repository this tree does not hold is left out,
// and a capability whose `within` names only such paths looks nowhere here. A path without a repository is the tree's.
std::optional<std::string> local_path(const std::string& entry, const Workspace& workspace) {
    const auto colon = entry.find(':');
    if (colon == std::string::npos || entry.substr(0, colon).contains('/')) return entry;
    std::string_view rest = std::string_view(entry).substr(colon + 1);
    const bool directory = rest.ends_with('/');
    if (directory) rest.remove_suffix(1);
    const auto here = workspace.here(entry.substr(0, colon), rest);
    if (!here) return std::nullopt;
    if (*here == ".") return std::string();  // the tree's root: every path
    return directory ? *here + "/" : *here;
}

std::vector<Capability> localised(std::vector<Capability> owners, const Workspace& workspace) {
    const auto local = [&](const std::string& entry) { return local_path(entry, workspace); };
    std::vector<Capability> out;
    for (auto& capability : owners) {
        std::vector<std::string> mine, within;
        std::vector<std::pair<std::string, std::string>> known;
        for (const auto& entry : capability.mine)
            if (auto path = local(entry)) mine.push_back(std::move(*path));
        for (const auto& entry : capability.within)
            if (auto path = local(entry)) within.push_back(std::move(*path));
        for (const auto& [entry, until] : capability.known)
            if (auto path = local(entry)) known.emplace_back(std::move(*path), until);
        if (!capability.within.empty() && within.empty()) continue;
        capability.mine = std::move(mine);
        capability.within = std::move(within);
        capability.known = std::move(known);
        out.push_back(std::move(capability));
    }
    return out;
}

// What `repeated` reads of the owners' table: its `repeated.except` pairs, and its rows' signatures, by which a run
// is named its owner.
Repeats repeats_of(const fs::path& file, std::vector<Capability> owners, const Workspace& workspace) {
    Repeats out;
    if (const auto text = mcpplibs::os::fs::read(file)) {
        const auto data = json::parse(*text, nullptr, false);
        if (!data.is_discarded() && data.contains("repeated"))
            for (const auto& row : data["repeated"].value("except", json::array())) {
                const auto first = local_path(row["between"].at(0).get<std::string>(), workspace);
                const auto second = local_path(row["between"].at(1).get<std::string>(), workspace);
                if (first && second) out.except.emplace_back(*first, *second);
            }
    }
    out.owner = [owners = std::move(owners)](std::string_view text) {
        const std::string code = strip_comments(text), literals = strip_comments(text, true);
        for (const Capability& capability : owners) {
            const std::string& read = capability.strings ? literals : code;
            if (std::ranges::all_of(capability.expressions, [&](const std::regex& expression) { return search(read, expression); }))
                return std::format("{} is {}'s: use {}", capability.name, capability.owner, capability.use);
        }
        return std::string();
    };
    return out;
}

}  // namespace

std::span<const Rule> rules() noexcept { return all_rules; }

std::optional<std::vector<std::string>> needles(std::string_view pattern) {
    std::size_t at = 0;
    bool unread = false;
    auto all = alternation(pattern, at, unread);
    if (unread || at != pattern.size() || !all || all->empty()) return std::nullopt;
    if (std::ranges::any_of(*all, [](const std::string& text) { return text.size() < 3; })) return std::nullopt;
    return all;
}

void cpp_pieces(
    std::string_view text,
    const std::function<void(CppPiece, std::string_view whole, std::string_view inside)>& take) {
    const std::size_t size = text.size();
    std::size_t at = 0, code = 0;
    const auto emit = [&](CppPiece kind, std::size_t end, std::string_view inside = {}) {
        if (code < at)
            take(CppPiece::code, text.substr(code, at - code), {});
        take(kind, text.substr(at, end - at), inside);
        at = code = end;
    };
    while (at < size) {
        const char c = text[at];
        if (text.substr(at).starts_with("//")) {
            const auto end = text.find('\n', at);
            emit(CppPiece::comment, end == std::string_view::npos ? size : end);
        } else if (text.substr(at).starts_with("/*")) {
            const auto end = text.find("*/", at + 2);
            emit(CppPiece::comment, end == std::string_view::npos ? size : end + 2);
        } else if (c == 'R' && text.substr(at).starts_with("R\"") &&
                   (at == 0 || !(std::isalnum(static_cast<unsigned char>(text[at - 1])) || text[at - 1] == '_'))) {
            // A raw string literal: R"delim( … )delim"
            const auto open = text.find('(', at + 2);
            std::size_t end = size;
            if (open != std::string_view::npos) {
                const std::string closing = std::format("){}\"", text.substr(at + 2, open - at - 2));
                const auto close = text.find(closing, open + 1);
                if (close != std::string_view::npos)
                    end = close + closing.size();
            }
            emit(CppPiece::raw_string, end);
        } else if (c == '"' ||
                   (c == '\'' &&
                    !(at > 0 && std::isalnum(static_cast<unsigned char>(text[at - 1]))))) {
            // A string or a character literal ('"', '\''); a quote after a digit is a digit
            // separator (1'000). One that is not closed ends at its line.
            std::size_t end = at + 1;
            while (end < size && text[end] != c && text[end] != '\n')
                end += text[end] == '\\' ? 2 : 1;
            const std::string_view inside = text.substr(at + 1, std::min(end, size) - at - 1);
            emit(c == '"' ? CppPiece::string : CppPiece::character,
                 std::min(end + (end < size && text[end] == c ? 1 : 0), size), inside);
        } else {
            ++at;
        }
    }
    if (code < size)
        take(CppPiece::code, text.substr(code), {});
}

std::string strip_comments(std::string_view text, bool keep_literals) {
    std::string out;
    out.reserve(text.size());
    cpp_pieces(text, [&](CppPiece kind, std::string_view whole, std::string_view) {
        if (kind == CppPiece::code || (keep_literals && kind != CppPiece::comment))
            out += whole;
        else {
            if (kind == CppPiece::string || kind == CppPiece::raw_string)
                out += "\"\"";
            if (kind == CppPiece::character)
                out += "''";
            out.append(static_cast<std::size_t>(std::ranges::count(whole, '\n')), '\n');
        }
    });
    return out;
}

namespace {

// The rules over a tree: the closures and the owed list its repositories' identities say, unless a case plants its own.
std::vector<Problem> run_with(const fs::path& root, std::span<const std::string> only, const std::vector<Closure>* planted_closures,
                              const std::vector<std::pair<std::string, std::string>>* planted_owed, std::vector<Spent>* spent = nullptr) {
    auto since = std::chrono::steady_clock::now();
    const auto lap = [&](std::string_view part) {
        const auto now = std::chrono::steady_clock::now();
        if (spent) spent->push_back({std::string(part), now - since});
        since = now;
    };
    auto workspace = Workspace::read(root);
    if (spent) workspace.lap = lap;
    const auto owners = localised(owners_of(owners_file(root)), workspace);
    const auto closures = planted_closures ? *planted_closures : repository_closures(workspace);
    const auto owed = planted_owed ? *planted_owed : repository_owed(workspace);
    lap("the tree read");
    auto problems = check_manifests(workspace);
    lap("manifests");
    const bool readable = std::ranges::none_of(problems, [](const Problem& problem) { return problem.rule == "toml"; });
    if (readable) {  // the other rules read the manifests
        const auto checked = [&](std::string_view part, std::vector<Problem> found) {
            std::ranges::move(found, std::back_inserter(problems));
            lap(part);
        };
        checked("projects", check_projects(workspace));
        checked("members", check_members(workspace));
        checked("repositories", check_repos(workspace));
        checked("layout", check_layout(workspace));
        checked("licences", check_licences(workspace));
        checked("wraps", check_wraps(workspace));
        checked("platforms", check_platforms(workspace));
        checked("pins", check_pins(workspace));
        checked("closures", check_closures(workspace, closures));
        checked("modules", check_modules(workspace));
        checked("data", check_data(workspace, owed));
        checked("docs", check_docs(workspace));
        checked("shape", check_shape(workspace));
    }
    const auto system = workspace.table ? workspace.table->place(repos::table_file) : std::nullopt;
    const auto systems_own = [&](std::string_view rel) {
        const auto at = system ? workspace.table->place(rel) : std::nullopt;
        return at && at->repository == system->repository;
    };
    // The sources' text is the costliest read: only where one of its rules is asked for (closure asks agent-surface).
    if (only.empty() || std::ranges::any_of(only, [](const std::string& rule) { return std::ranges::contains(source_rules, rule); }))
        std::ranges::move(check_sources(root, owners, deterministic_members(workspace), systems_own), std::back_inserter(problems));
    lap("sources");
    if (only.empty() || std::ranges::contains(only, std::string("repeated")))
        std::ranges::move(check_repeated(root, repeats_of(owners_file(root), owners, workspace)), std::back_inserter(problems));
    lap("repeated");
    if (fs::exists(root / ".agents/docs/evaluation/lead.features.xdef.json"))
        for (auto& [where, what] : lead::problems(root)) problems.push_back({"lead", std::move(where), std::move(what)});
    lap("lead");
    // api: a listing committed beside a package is the surface its interface units export now — a change to one is
    // a change to the other in the same commit (the devtools' own test holds the same; this says it before a push).
    for (const Member& member : workspace.members) {
        if (member.text.empty()) continue;
        const fs::path directory = root / mcpplibs::os::fs::from_utf8(member.path);
        const auto committed = mcpplibs::os::fs::read(directory / "api.omui.txt");
        if (!committed) continue;
        if (*committed != api::surface(directory, api::interface_globs(member.text)))
            problems.push_back({"api", member.path + "/api.omui.txt", std::format("not the package's surface now: {} api -p {} --write", run::program_name(), member.path)});
    }
    lap("api");
    // workflows: a value written plain (not quoted, not a block) that holds a colon and a space ends there as YAML
    // reads it — the file is then no workflow, none of its jobs run, and the push says so only on the host. Found
    // before the push: a step's `name:` with a colon in its sentence is the usual one.
    {
        std::error_code walked;
        std::vector<fs::path> files;
        for (const auto& entry : fs::directory_iterator(root / ".github/workflows", walked))
            if (entry.path().extension() == ".yml" || entry.path().extension() == ".yaml") files.push_back(entry.path());
        std::ranges::sort(files);
        static const std::regex keyed(R"(^( *)(- )?([A-Za-z0-9_.-]+): +(.*)$)");
        for (const fs::path& file : files) {
            const auto text = mcpplibs::os::fs::read(file);
            if (!text) continue;
            int line_number = 0;
            std::optional<std::size_t> block;  // the indentation of the key whose value is a block (`run: |`): its lines are text
            for (const auto part : std::views::split(*text, '\n')) {
                ++line_number;
                const std::string line(part.begin(), part.end());
                const std::size_t indent = line.find_first_not_of(' ');
                if (indent == std::string::npos) continue;
                if (block && indent > *block) continue;
                block.reset();
                if (line[indent] == '#') continue;
                std::smatch found;
                if (!std::regex_match(line, found, keyed)) continue;
                const std::string value = found[4].str();
                if (value.starts_with('|') || value.starts_with('>')) {
                    block = indent + found[2].length();
                    continue;
                }
                if (std::string_view("'\"[{&*!").contains(value.front())) continue;
                const std::string plain = value.substr(0, value.find(" #"));
                if (plain.contains(": ") || plain.ends_with(':'))
                    problems.push_back({"workflows", std::format(".github/workflows/{}:{}", mcpplibs::os::fs::generic_utf8(file.filename()), line_number),
                                        std::format("`{}:` is written plain and holds a colon and a space: YAML ends the value there and the file does not parse — quote it or say it otherwise", found[3].str())});
            }
        }
    }
    lap("workflows");
    return select(std::move(problems), only);
}

}  // namespace

std::vector<Problem> select(std::vector<Problem> problems, std::span<const std::string> only) {
    if (!only.empty()) std::erase_if(problems, [&](const Problem& problem) { return !std::ranges::contains(only, problem.rule); });
    return problems;
}

std::vector<Problem> run(const fs::path& root, std::span<const std::string> only, std::vector<Spent>* spent) {
    return run_with(root, only, nullptr, nullptr, spent);
}

namespace {

// The small workspace every case plants into (the script's): hanim, its core, a UI core and the specification,
// each with a manifest and the READMEs that list them. A case may add a dependency, rename a package or
// replace a file.
struct Planted {
    std::string rule, path, text, capability;
    std::map<std::string, std::string> dependencies;  // a member's extra manifest tables
    std::map<std::string, std::string> names;         // a member's [package] name lines, instead of its own
    std::vector<std::string> also_unexpected;         // rules a case breaks as well (and may)
    std::string root_prefix;                          // before the root's [workspace]
    std::string licences;                             // more lines for tools/lint/licenses.toml
    std::vector<Closure> closures;                    // the closure rules the case runs with
    std::map<std::string, std::string> files;         // more files the case needs
    std::string label = "stable";                     // the UI core's maturity
    std::string separate = "dependency: the fixture";  // the UI core's reason to be a package (lint packages)
    std::string ui_kind;                              // the UI core's kind, when it is planted as one
    bool project = false;                             // a project's package that says nothing of its agent surface
    bool view_schema = false;                         // the repository's view schema, copied in
    std::string silent;                               // a package planted without its README
};

void plant(const fs::path& root, const Planted& planted, const fs::path& owners_table) {
    std::error_code error;
    fs::remove_all(root, error);
    fs::create_directories(root / "tools" / "lint", error);
    if (fs::exists(owners_table)) fs::copy_file(owners_table, root / "tools" / "lint" / "capabilities.owners.xdef.json", fs::copy_options::overwrite_existing, error);
    std::vector<std::string> members{"modules/gfx/hanim", "modules/base/hanim/core", "modules/ui/core", "spec"};
    if (planted.project) members.push_back("modules/projects/thing");
    std::map<std::string, std::string> names{{"modules/gfx/hanim", "name = \"hanim\""},
                                             {"modules/base/hanim/core", "namespace = \"hanim\"\nname = \"core\""},
                                             {"modules/ui/core", "namespace = \"openmui\"\nname = \"core\""},
                                             {"spec", "namespace = \"openlifa\"\nname = \"openmui\""},
                                             {"modules/projects/thing", "name = \"thing\""}};
    for (const auto& [member, name] : planted.names) names[member] = name;
    const auto write = [&](const fs::path& file, std::string_view text) {
        fs::create_directories(file.parent_path(), error);
        (void)mcpplibs::os::fs::write(file, text);
    };
    std::string listed;
    for (const auto& member : members) listed += std::format("{}\"{}\"", listed.empty() ? "" : ", ", member);
    write(root / "mcpp.toml", std::format("{}[workspace]\nmembers = [{}]\n", planted.root_prefix, listed));
    write(root / "tools" / "lint" / "licenses.toml",
          "[packages]\n\"ns.kernel\" = [\"MIT\"]\n\"ns.os\" = [\"MIT\"]\n\"compat.sdl3\" = [\"Zlib\"]\n" + planted.licences);
    std::map<std::string, std::string> readmes{{"modules", "[base](base) [gfx](gfx) [ui](ui)"},
                                               {"modules/base", "[hanim](hanim)"},
                                               {"modules/base/hanim", "[core](core)"},
                                               {"modules/gfx", "[hanim](hanim)"},
                                               {"modules/ui", "[core](core)"}};
    if (planted.project) {
        readmes["modules"] += " [projects](projects)";
        readmes["modules/projects"] = "[thing](thing)";
    }
    for (const auto& [directory, text] : readmes)
        write(root / mcpplibs::os::fs::from_utf8(directory) / "README.md", text + "\n");
    // Every kind the repository registers, registered in the planted workspace too (data-format, D-209).
    std::string kinds;
    std::map<std::string, std::string> modules;  // a define module → its kinds, quoted
    std::set<std::string> registered;
    if (const auto registry = mlibs::xdef::Registry::read(owners_table.parent_path().parent_path().parent_path()))
        for (const auto& kind : registry->kinds) {
            registered.insert(kind.name);
            kinds += std::format("{}{} = {}", kinds.empty() ? "" : ", ", kind.name, kind.major);
            if (!kind.module.empty()) modules[kind.module] += std::format("{}\"{}\"", modules[kind.module].empty() ? "" : ", ", kind.name);
        }
    // … and the kinds the cases plant, where the repository is one below their owners (mlibs: omui's view, meng's matter).
    for (const std::string_view kind : {"view", "matter", "ops"})
        if (!registered.contains(std::string(kind))) kinds += std::format("{}{} = 1", kinds.empty() ? "" : ", ", kind);
    std::string defined;
    for (const auto& [module, names] : modules) defined += std::format("{}\"{}\" = [{}]", defined.empty() ? "" : ", ", module, names);
    for (const auto& member : members) {
        fs::create_directories(root / mcpplibs::os::fs::from_utf8(member) / "src", error);
        const bool hanim = member == "modules/gfx/hanim" || member == "modules/base/hanim/core";
        const auto extra = planted.dependencies.find(member);
        write(root / mcpplibs::os::fs::from_utf8(member) / "mcpp.toml",
              std::format("[package]\n{}\nversion = \"0.1.0\"\n{}{}\n[package.metadata.openmui]\nmaturity = \"{}\"\nseparate = \"{}\"\n{}", names[member],
                          hanim ? "[build]\ncxxflags = [\"-ffp-contract=off\"]\n" : "", extra == planted.dependencies.end() ? "" : extra->second,
                          member == "modules/ui/core" ? planted.label : std::string("stable"),
                          member == "modules/ui/core" ? planted.separate : std::string("dependency: the fixture"),
                          member == "modules/ui/core" && !planted.ui_kind.empty() ? std::format("kind = \"{}\"\n", planted.ui_kind) : std::string())
                  + (member == "modules/ui/core" ? std::format("[package.metadata.openmui.xdef]\nkinds = {{ {} }}\nmodules = {{ {} }}\n", kinds, defined) : std::string()));
    }
    for (const auto& [path, text] : planted.files) write(root / mcpplibs::os::fs::from_utf8(path), text);
    if (planted.view_schema) {
        fs::create_directories(root / "spec" / "schema", error);
        // The specification in the repository (a submodule), or beside it (a repository of the split).
        const fs::path repository = fs::absolute(owners_table).lexically_normal().parent_path().parent_path().parent_path();
        const fs::path schema = fs::exists(repository / "spec" / "schema" / "view.schema.json", error) ? repository / "spec" / "schema" / "view.schema.json"
                                                                                                   : repository.parent_path() / "spec" / "schema" / "view.schema.json";
        fs::copy_file(schema, root / "spec" / "schema" / "view.schema.json", fs::copy_options::overwrite_existing, error);
    }
    if (!planted.path.empty()) write(root / mcpplibs::os::fs::from_utf8(planted.path), planted.text);
    // Each project the case plants says who it is (D-208, evaluated, D-310): one below omui alone.
    for (const auto& child : fs::directory_iterator(root / "modules" / "projects", error)) {
        const std::string leaf = mcpplibs::os::fs::generic_utf8(child.path().filename());
        const fs::path identity = child.path() / mcpplibs::os::fs::from_utf8(leaf + ".project.xdef.ts");
        if (fs::exists(identity, error)) continue;
        // Its packages each say their agent surface (`lint.agentSurface`), as a project's do.
        write(identity, std::format("import {{ defineProject }} from \"mlibs/define\";\nexport default defineProject({{ name: \"{}\", tier: \"foundation\", "
                                    "dependsOn: [\"mlibs\"], lint: {{ agentSurface: [\".\"] }} }});\n",
                                    leaf));
    }
    // Every package says what it is (lint readme), but the one a case plants without.
    std::vector<fs::path> packages;
    for (const auto& entry : fs::recursive_directory_iterator(root, error))
        if (entry.path().filename() == "mcpp.toml" && (entry.path().parent_path() != root || mcpplibs::os::fs::read(entry.path()).value_or("").contains("[package]")))
            packages.push_back(entry.path().parent_path());
    for (const auto& package : packages)
        if (!fs::exists(package / "README.md", error) && package != root / mcpplibs::os::fs::from_utf8(planted.silent.empty() ? "-" : planted.silent))
            write(package / "README.md", "# a package\n");
}

}  // namespace

int self_test(const fs::path& repository, const fs::path& scratch, std::ostream& out) {
    // repeated: one body of over a hundred words, standing in two files.
    std::string twice = "module x;\nint total(int first) {\n    int sum = first;\n";
    for (int step = 0; step < 20; ++step) twice += std::format("    sum += first * {};\n", step);
    twice += "    return sum;\n}\n";
    std::vector<Planted> cases{
        {.rule = "repeated", .path = "modules/ui/core/src/one.cpp", .text = twice, .files = {{"modules/gfx/hanim/src/other.cpp", twice}}},
        {"macros", "modules/base/hanim/core/src/bad.cpp", "module x;\n#define BAD 1\n"},
        {"headers", "modules/ui/core/src/util.h", "int f();\n"},
        {"naming", "modules/ui/core/src/a.cpp", "namespace mui { }\n"},
        {"exceptions", "modules/base/hanim/core/src/e.cpp", "void f() { throw 1; }\n"},
        {"paths", "modules/ui/core/src/p.cpp", "std::string f(const std::filesystem::path& p) { return p.string(); }\n"},
        {"views", "modules/ui/core/src/v.cpp", "void f() { if (const std::string_view name = node[\"name\"].text().value_or(\"\"); name.empty()) return; }\n"},
        // a test that reads a file of the tree above its repository (gone when the repository is exported alone)
        {"split", "modules/projects/x/modules/y/tests/f_test.cpp",
         "const auto file = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path().parent_path() / \"content\";\n"},
        // a test that builds a place of its own repository which the export moves (the package to modules/, tools/ at the root)
        {.rule = "split",
         .path = "modules/projects/moved/tools/t/tests/t_test.cpp",
         .text = "const auto file = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path() / \"src\" / \"x.cpp\";\n",
         .also_unexpected = {"readme"},
         .files = {{"system.repos.xdef.ts", "import { defineRepos } from \"mlibs/devtools\";\nexport default defineRepos({ shared: [], external: { spec: \"https://example.org/spec\" }, "
                    "repos: [{ name: \"system\", paths: { \"system.repos.xdef.ts\": \"system.repos.xdef.ts\" } }, { name: \"low\", paths: { \"\": \"\" } }, "
                    "{ name: \"moved\", paths: { \"modules/projects/moved\": \"modules\", \"modules/projects/moved/tools\": \"tools\", "
                    "\"modules/projects/moved/moved.project.xdef.ts\": \"moved.project.xdef.ts\" } }] });\n"},
                   {"low.project.xdef.ts", "import { defineProject } from \"mlibs/define\";\nexport default defineProject({ name: \"low\", tier: \"foundation\", "
                    "layer: 0, repository: \"https://example.org/low\", dependsOn: [\"spec\"] });\n"},
                   {"modules/projects/moved/moved.project.xdef.ts", "import { defineProject } from \"mlibs/define\";\nexport default defineProject({ name: \"moved\", "
                    "tier: \"foundation\", layer: 1, repository: \"https://example.org/moved\", dependsOn: [\"low\"] });\n"},
                   {"modules/projects/moved/src/x.cpp", "module x;\n"}}},
        // a member its repository's identity calls deterministic (`lint.deterministic`)
        {.rule = "determinism", .path = "modules/base/math/src/d.cpp", .text = "double f(double x) { return std::sin(x); }\n",
         .files = {{"modules/base/math/math.project.xdef.ts", "import { defineProject } from \"mlibs/define\";\nexport default defineProject({ name: \"math\", "
                                                             "tier: \"foundation\", dependsOn: [], lint: { deterministic: [\".\"] } });\n"}}},
        {"platform", "modules/ui/core/src/native/io.cpp", "module;\n#include <unistd.h>\nmodule x;\n"},
        {"testing", "modules/ui/core/src/t.cpp", "module x;\nimport mlibs.testing;\n"},
        {"testing", "modules/ui/core/tests/core/t_test.cpp", "import mcpplibs.mtest;\nUTest cases{\"core\", [] {}};\n"},
        {"cmdline", "tools/x/src/main.cpp",
         "int main(int argc, char** argv) {\n    for (int i = 1; i < argc; ++i) if (std::string_view(argv[i]) == \"--json\") return 1;\n}\n"},
        {"legacy-import", "modules/ui/core/src/l.cpp", "module x;\nimport openmui.geom;\n"},
        {"legacy-import", "modules/ui/core/src/e.cpp", "module x;\nimport xengine.dynamics;\n"},
        {"legacy-import", "modules/ui/core/src/r.cpp", "module x;\nimport xrender.vector;\n"},
        {"legacy-import", "modules/ui/core/src/t.cpp", "module x;\nimport xtools;\n"},
        {"legacy-import", "modules/ui/core/src/d.cpp", "module x;\nimport omui.designer;\n"},
        {"thirdparty", "modules/base/hanim/core/src/w.cpp", "module x;\nimport mcpplibs.mwrap.md4c;\n"},
        // D-355: a third-party header, even in a native/ unit; a member naming compat.*, by a dependency and by a feature's
        // forward; one library through two wraps
        {"thirdparty", "modules/ui/core/src/native/h.cpp", "module;\n#include <taskflow/taskflow.hpp>\nmodule x;\n"},
        {.rule = "thirdparty", .dependencies = {{"modules/ui/core", "[dependencies]\ncompat.harfbuzz = \"14.3.0\"\n"}}, .also_unexpected = {"licenses"}},
        {.rule = "thirdparty", .dependencies = {{"modules/ui/core", "[features]\nlean = { forward = [\"compat.sdl3/no-hidapi\"] }\n"}}},
        {.rule = "thirdparty", .dependencies = {{"modules/ui/core", "[dependencies]\nmcpplibs.mwrap.harfbuzz = \"14.3.0\"\n"},
                                                {"modules/gfx/hanim", "[dependencies]\nmcpplibs.mwrap = { version = \"2026.12.20.1\", features = [\"harfbuzz-math\"] }\n"}},
         .also_unexpected = {"licenses"}},
        // the manifests'
        {"toml", "modules/ui/core/mcpp.toml", "[package]\nnamespace = \"omui\"\nname = \"core\"\n[dependencies]\na.b = \"1\"\na.b.c = \"2\"\n"},
        {"members", "modules/stray/mcpp.toml", "[package]\nname = \"stray\"\nversion = \"0.1.0\"\n"},
        {.rule = "manifest", .dependencies = {{"modules/ui/core", "[dependencies.compat]\nsdl3 = \"3.4.18\"\n"}}, .also_unexpected = {"thirdparty"}},
        // a member that inherits what the root's table does not name (and an entry of it no member inherits)
        {.rule = "manifest", .dependencies = {{"modules/ui/core", "[dependencies]\nns.os.workspace = true\n"}},
         .root_prefix = "[workspace.dependencies]\nns.kernel = \"1.0.0\"\n"},
        // a specification that depends on a library breaks the projects' order too
        {.rule = "layering", .dependencies = {{"spec", "[dependencies]\ncore = { path = \"../modules/ui/core\" }\n"}}, .also_unexpected = {"project-dag"}},
        {.rule = "modules", .dependencies = {{"modules/gfx/hanim", "[dependencies]\ncore = { path = \"../../ui/core\" }\n"}}},
        {.rule = "project-dag", .dependencies = {{"modules/base/hanim/core", "[dev-dependencies]\nopenlifa.openmui = { path = \"../../../../spec\" }\n"}}},
        // two packages of one project, each needing the other for its tests
        {.rule = "member-dag", .dependencies = {{"modules/gfx/hanim", "[dependencies]\nhanim.core = { path = \"../../base/hanim/core\" }\n"},
                                                {"modules/base/hanim/core", "[dev-dependencies]\nhanim = { path = \"../../../gfx/hanim\" }\n"}}},
        // a project of the foundation whose part above it is reached: allowed by the project's list, refused by the tiers (D-231)
        {.rule = "project-dag", .dependencies = {{"modules/projects/thing", "[dependencies]\ntop = { path = \"top\" }\n"}},
         .also_unexpected = {"agent-surface"},
         .files = {{"modules/projects/thing/thing.project.xdef.ts", "import { defineProject } from \"mlibs/define\";\nexport default defineProject({ name: \"thing\", tier: \"foundation\", "
                    "dependsOn: [\"mlibs\", \"thing.top\"], parts: [{ path: \"top\", name: \"thing.top\", tier: \"engine\", dependsOn: [\"mlibs\"] }] });\n"}},
         .project = true},
        // the split (design 2026-12-17): a repository depends on one its identity does not declare
        {.rule = "repo-dag", .dependencies = {{"modules/ui/core", "[dependencies]\nhanim = { path = \"../../gfx/hanim\" }\n"}},
         .also_unexpected = {"project-dag", "readme"},
         .files = {{"system.repos.xdef.ts", "import { defineRepos } from \"mlibs/devtools\";\nexport default defineRepos({ shared: [], external: { spec: \"https://example.org/spec\" }, "
                    "repos: [{ name: \"system\", paths: { \"system.repos.xdef.ts\": \"system.repos.xdef.ts\" } }, { name: \"low\", paths: { \"\": \"\" } }, "
                    "{ name: \"high\", paths: { \"modules/gfx\": \"modules\", "
                    "\"modules/gfx/high.project.xdef.ts\": \"high.project.xdef.ts\" } }] });\n"},
                   {"low.project.xdef.ts", "import { defineProject } from \"mlibs/define\";\nexport default defineProject({ name: \"low\", tier: \"foundation\", "
                    "layer: 0, repository: \"https://example.org/low\", dependsOn: [\"spec\"] });\n"},
                   {"modules/gfx/high.project.xdef.ts", "import { defineProject } from \"mlibs/define\";\nexport default defineProject({ name: \"high\", tier: \"foundation\", "
                    "layer: 1, repository: \"https://example.org/high\", dependsOn: [\"low\"] });\n"}}},
        // a repository's shape (design 2026-12-17 §4.3): a README over 50 lines, through the table
        {.rule = "readme",
         .files = {{"system.repos.xdef.ts", "import { defineRepos } from \"mlibs/devtools\";\nexport default defineRepos({ shared: [], external: { spec: \"https://example.org/spec\" }, "
                    "repos: [{ name: \"lone\", paths: { \"\": \"\" } }] });\n"},
                   {"lone.project.xdef.ts", "import { defineProject } from \"mlibs/define\";\nexport default defineProject({ name: \"lone\", tier: \"foundation\", "
                    "layer: 0, summary: \"One sentence.\", repository: \"https://example.org/lone\", dependsOn: [\"spec\"] });\n"},
                   {"README.md", "# lone\n\nOne sentence.\n" + std::string(50, '\n')},
                   {"README.zh.md", "# lone\n"}, {"AGENTS.md", "# AGENTS.md\n"}, {"STATUS.md", "# STATUS\n"}}},
        {.rule = "readme", .silent = "modules/gfx/hanim"},  // a package that does not say what it is
        // a repository of its own without its licence
        {.rule = "root-shape",
         .also_unexpected = {"agent-surface", "packages", "project-dag"},
         .files = {{"lone.project.xdef.ts", "import { defineProject } from \"mlibs/define\";\nexport default defineProject({ name: \"lone\", tier: \"foundation\", "
                    "layer: 0, summary: \"One sentence.\", repository: \"https://example.org/lone\", dependsOn: [\"spec\"] });\n"},
                   {"README.md", "# lone\n\nOne sentence.\n"}, {"README.zh.md", "# lone\n"}, {"AGENTS.md", "# AGENTS.md\n"}, {"STATUS.md", "# STATUS\n"},
                   {".clang-format", "BasedOnStyle: LLVM\n"}, {".xlings.json", "{}\n"}}},
        // a document's link to nothing
        {.rule = "links", .files = {{"notes/a.md", "# a\n\nSee [b](b.md).\n"}}},
        {.rule = "layout", .names = {{"modules/gfx/hanim", "name = \"anim\""}}},
        // what the manifests reach
        {.rule = "licenses", .dependencies = {{"modules/ui/core", "[dependencies]\nacme.copyleft = \"1.0.0\"\n"}},
         .licences = "\"acme.copyleft\" = [\"GPL-3.0-only\"]\n"},
        {.rule = "platforms", .dependencies = {{"modules/ui/core", "[dependencies]\nhanim = { path = \"../../gfx/hanim\" }\n"}},
         .names = {{"modules/ui/core", "namespace = \"openmui\"\nname = \"core\"\nplatforms = [\"linux\", \"emscripten\"]"}}},
        {.rule = "pins", .dependencies = {{"modules/ui/core", "[dependencies]\nns.os = \"0.1.0\"\n"}},  // reaches ns.os, does not pin ns.kernel
         .root_prefix = "[package]\nname = \"root\"\nversion = \"0.1.0\"\n[package.metadata.openmui]\nmaturity = \"stable\"\nseparate = \"dependency: the planted tree's root, its pins\"\n"
                        "[package.metadata.openmui.pins]\n\"ns.kernel\" = \"ns.os\"\n[dependencies]\nns.kernel = \"1.0.0\"\n"},
        {.rule = "closure", .dependencies = {{"modules/gfx/hanim", "[dependencies]\nhanim.core = { path = \"../../base/hanim/core\" }\n"}},
         .closures = {{"hanim", {}, {"hanim.core"}}}},  // planted: hanim may not reach its core
        // what the sources import: a module of a package the manifest does not reach; a re-export not listed
        {.rule = "imports", .path = "modules/ui/core/tests/i_test.cpp", .text = "import std;\nimport hanim.core;\n",
         .files = {{"modules/base/hanim/core/src/core.cppm", "export module hanim.core;\n"}}},
        {.rule = "module-closure", .path = "modules/gfx/hanim/src/hanim.cppm", .text = "export module hanim;\nexport import hanim.core;\n",
         .dependencies = {{"modules/gfx/hanim", "[dependencies]\nhanim.core = { path = \"../../base/hanim/core\" }\n"}},
         .files = {{"modules/base/hanim/core/src/core.cppm", "export module hanim.core;\n"}}},
        // the data and the documents
        {"media", "docs/huge.png", std::string(1024 * 1024 + 1, 'x')},
        {.rule = "agent-surface", .project = true},
        {"data-format", "modules/ui/core/x.stray.xdef.json", "{}\n"},
        {"typescript", "modules/ui/core/contract/x.contract.omui.toml", "[contract.x]\nrole = \"button\"\n"},
        {"ops", "modules/ui/core/src/o.cpp", "module x;\nconstexpr auto op = meng::agent::control::Operation{\"ui.wipe\", openas::Effect::irreversible};\n"},
        {"schema", "modules/ui/core/parts.schema.xdef.ts", "export default { components: 3 };\n"},
        {.rule = "documents", .path = "examples/x/ui/bad.view.xdef.json", .text = R"({"omui": "0.1", "view": {"root": {"typ": "text"}}})", .view_schema = true},
        {"matter", "modules/ui/core/x.matter.xdef.json",
         R"({"$format": "matter@1", "matter": {"materials": {"wood": {}, "ash": {}}, "laws": [{"when": "material == wood && temperature >= 500", "become": "burnt"}]}})"},
        {"shader-inputs", "modules/ui/core/x.slang", "struct VIn {\n    float3 position : TEXCOORD0;\n    float2 second : TEXCOORD4;\n};\n"},
        {.rule = "maturity", .label = "experimental"},
        {.rule = "packages", .separate = "library: a library no other member uses"},
        {.rule = "compose", .dependencies = {{"modules/ui/core", "[package.metadata.openmui.compose]\nprovides = [\"nobody.slot\"]\n"}}},
        {"scripts", "tools/x/run.sh", "#!/bin/sh\nmcpp build\n"},
        {"claims", "modules/projects/hanim/README.md", "# hanim\n\nIt plays 3.5× faster than GSAP.\n"},
        {.rule = "tooling", .dependencies = {{"modules/gfx/hanim", "[dependencies]\ncore = { path = \"../../ui/core\" }\n"}}, 
         .also_unexpected = {"layering", "modules", "project-dag"}, .ui_kind = "tool"},
        {.rule = "splittable", .path = "modules/projects/hanim/README.md", .text = "# hanim\n\nSee [the probe](../../../tools/ci/probe/README.md).\n",
         .also_unexpected = {"links"}},  // the link names nothing in the fixture, too
        {"platform-table", "docs/release.platforms.xdef.json",
         R"({"platforms": [{"id": "a"}], "capability": [{"id": "x", "label": "stable", "cells": {"a": {"status": "passed"}}}]})"},
        {.rule = "docs-code", .path = "docs/en/guide/x.md", .text = "# X\n\n```cpp\nint main() {}\n```\n", .files = {{"docs/zh/guide/x.md", "# X\n"}}},
        {"status", ".agents/docs/STATUS.md", "# STATUS\n\n| Task | State | Evidence |\n|---|---|---|\n| RC0.1 push | done | pushed |\n"},
        {"status", ".agents/docs/STATUS.md", "# STATUS\n\n| Task | State | Evidence |\n|---|---|---|\n| FE0 (C5) the name | done | renamed |\n"},
        {"lead", ".agents/docs/evaluation/lead.features.xdef.json",
         R"({"feature": [{"id": "A", "project": "omui", "line": "use-safely", "title": "x", "status": "claimed"}]})"},
        {"api", "modules/ui/core/api.omui.txt", "module openmui.core\n  void gone();\n"},
        {"workflows", ".github/workflows/x.yml", "name: X\njobs:\n  a:\n    steps:\n      - name: Built, then checked: one answer\n        run: |\n          echo \"a: b\"\n"},
    };
    // The owners' samples come from the repository's own table.
    const fs::path table = owners_file(repository);
    for (const auto& capability : owners_of(table)) cases.push_back({"owner", capability.sample_path, capability.sample_text + "\n", capability.name});

    int failures = 0;
    const fs::path root = scratch / "lint-self-test";
    for (const auto& planted : cases) {
        plant(root, planted, table);
        std::vector<Problem> found, other;
        const std::vector<std::pair<std::string, std::string>> none_owed;
        for (auto& problem : run_with(root, {}, &planted.closures, &none_owed)) {
            const bool mine = problem.rule == planted.rule && (planted.capability.empty() || problem.message.starts_with(planted.capability + ":"));
            if (mine) found.push_back(std::move(problem));
            else if (!std::ranges::contains(planted.also_unexpected, problem.rule)) other.push_back(std::move(problem));
        }
        const bool ok = !found.empty() && other.empty();
        const std::string name = planted.capability.empty() ? planted.rule : planted.rule + ":" + planted.capability;
        out << std::format("  {}  {}: {}\n", ok ? "ok  " : "FAIL", name, found.empty() ? std::string("not caught") : found.front().text());
        for (const auto& problem : other) out << "        unexpected: " << problem.text() << '\n';
        failures += ok ? 0 : 1;
    }
    std::error_code error;
    fs::remove_all(root, error);
    out << std::format("lint self-test: {} of {} rules catch their violation\n", cases.size() - failures, cases.size());
    return failures;
}

}  // namespace mlibs::devtools::lint
