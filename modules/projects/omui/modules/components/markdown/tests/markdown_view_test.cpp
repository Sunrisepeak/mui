// The Markdown component as a person, an agent and a renderer meet it: the
// semantic tree is the document's structure; links reach outside only with an
// answer (a person's click is one, S-2a); tasks rewrite their mark in the
// source; streaming keeps the nodes of unchanged blocks; the pixels are pinned.
import std;

import omui.ui.markdown;
import omui.host.headless;
import mlibs.markdown;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;

namespace {

constexpr std::string_view readme = R"(# openmui

A UI framework where **pixels, accessibility, agents and tests** are renderings
of one semantic tree. See [the spec](https://example.com/spec "Spec") or jump to [usage](#usage).

> Quoted *wisdom*.

## Usage

1. Install with `xlings`
2. Build with `mcpp`

- [x] parse
- [ ] render

| Feature | Status |
|:--------|-------:|
| tables  | done   |
| math    | later  |

```cpp
import omui;
```

---
)";

// Every construct a document's node states as a property or a mark (S-16, S-17), text outside ASCII among them.
constexpr std::string_view everything = R"(# The 文档 as the tree holds it

<!-- code: examples/02-hello-ts/app/main.ts#view -->

Plain, *stressed*, **strong**, ***both***, `code`, ~~gone~~, and **a *nested* run** — “quoted” text.
A [link](https://example.com/a?b=1&c=2 "Its title") with *[stress inside](#lists)*, an image ![a 图片](media/shot.png "Shot"), and
a hard break\
after it.

## Lists

- tight one
- tight two with `code`
  - nested

1. loose one

2. loose two

7) starts at seven
8) eight

- [x] done
- [ ] open

## A table

| Left | Centre | Right | None |
|:-----|:------:|------:|------|
| a *b* | [c](https://example.com/c) | 1.5 | `x` |
| 第二行 | — | 22 | |

```ts
import { column, text } from "openmui";

export default () => column({}, [text({ text: "a < b && c" })]);
```

    indented code

> A quote with a [link](https://example.com/q).
>
> Its second paragraph.

![a lone picture](media/lone.png "Lone")

---

Last paragraph.
)";

// The source's own HTML as the tree can say it: a line's end inside a paragraph is the space it reads as (the tree's
// text has that space; a hard break is its line feed).
std::string html_of(std::string_view source) {
    mlibs::markdown::Document document = mlibs::markdown::parse(source);
    const auto unbroken = [](this auto const& self, mlibs::markdown::Block& block) -> void {
        std::erase_if(block.content.marks, [](const mlibs::markdown::Mark& mark) { return mark.op == mlibs::markdown::Op::soft_break; });
        for (mlibs::markdown::Block& child : block.children) self(child);
    };
    unbroken(document.root);
    return mlibs::markdown::to_html(document);
}

// What a reader of HTML makes of the tree's writing, written again as CommonMark's own HTML: the buttons a view adds
// around the document (to copy a block of code) are no part of it.
std::string read_back(std::string html) {
    for (std::size_t at = html.find("<button"); at != std::string::npos; at = html.find("<button", at)) {
        const std::size_t end = html.find("</button>", at);
        if (end == std::string::npos) break;
        html.erase(at, end + 9 - at);
    }
    return mlibs::markdown::to_html(mlibs::markdown::from_html(html));
}

// The documents the writings are held to: the two above, and the repository's own pages where they are (a split
// tree has none).
std::vector<std::pair<std::string, std::string>> documents() {
    std::vector<std::pair<std::string, std::string>> out{{"readme", std::string(readme)}, {"everything", std::string(everything)}};
    // REPO-OK: the tree's own pages read where it is one, none when this repository is exported alone (checked below).
    const auto root = std::filesystem::path(std::source_location::current().file_name()).parent_path().parent_path().parent_path().parent_path().parent_path().parent_path().parent_path().parent_path();  // REPO-OK: as said above
    if (std::filesystem::exists(root / "docs" / "en" / "guide"))
        for (const auto& entry : std::filesystem::recursive_directory_iterator(root / "docs")) {
            if (entry.path().extension() != ".md") continue;
            std::ifstream in(entry.path(), std::ios::binary);
            out.emplace_back(entry.path().lexically_relative(root).generic_string(), std::string{std::istreambuf_iterator<char>(in), {}});
        }
    return out;
}

std::int64_t act(Headless& h, std::string_view id, std::string_view action, Value args = {}, std::string answer = {}) {
    Invocation call;
    call.args = std::move(args);
    call.answer = std::move(answer);
    call.actor = {"agent", "test", {}};
    auto e = h.tree().act(id, action, call);
    h.step();
    return e.exit_code().value_or(-1);
}

std::optional<spec::SemanticNode> find_role(Headless& h, Role r, std::string_view name = {}) {
    for (const auto& n : h.tree().snapshot({}).nodes)
        if (n.role == r && (name.empty() || n.name == name)) return n;
    return std::nullopt;
}

// A table whose cells hold sentences (the operations reference's shape) and one that fits anywhere.
constexpr std::string_view wide_table = R"(| Operation | What it does | Effect |
|:--|:--|--:|
| `site.build` | Builds every route of the site into a folder of static pages that a reader's browser opens before any program has arrived, and writes its documents for agents beside them | write |
| `site.check` | Checks every link of the site | read |
)";

// A table as a document in a view `width` wide lays it out: the view it scrolls in, the table, its cells by row.
struct TableSeen {
    spec::Rect                     view, table;
    double                         max_x = 0;  // how far its view scrolls sideways
    std::vector<std::vector<spec::Rect>> cells;  // by row, by column
    std::vector<std::vector<std::size_t>> lines;  // each cell's lines of text
};
TableSeen table_seen(std::string_view source, float width) {
    Headless h({.size = {width, 900}});
    h.mount("main", column({}, {markdown({.id = "doc", .source = std::string(source)})}));
    h.settle();
    TableSeen seen;
    const auto nodes = h.tree().snapshot({}).nodes;
    const auto table = std::ranges::find(nodes, Role::table, &spec::SemanticNode::role);
    if (table == nodes.end() || !table->bounds) return seen;
    seen.table = *table->bounds;
    const std::string view = table->id.substr(0, table->id.rfind('/'));
    if (const auto scroll = h.tree().node(view); scroll && scroll->bounds) {
        seen.view = *scroll->bounds;
        if (const Value* max = scroll->value.get("max_x")) seen.max_x = max->as_double();
    }
    for (const auto& n : nodes) {
        if (!n.id.starts_with(table->id + "/") || !n.bounds) continue;
        if (n.role == Role::row) {
            seen.cells.emplace_back();
            seen.lines.emplace_back();
        } else if ((n.role == Role::cell || n.role == Role::column_header) && !seen.cells.empty()) {
            seen.cells.back().push_back(*n.bounds);
            seen.lines.back().push_back(h.runtime().text_lines(h.runtime().find(n.id)).size());
        }
    }
    return seen;
}

}  // namespace

UTest cases{"ui.markdown", [] {

    "the semantic tree is the document's structure"_test = [] {
        Headless h({.size = {720, 900}});
        auto src = signal(std::string(readme));
        h.mount("main", column({.padding = 16}, {markdown({.id = "doc", .source = src})}));
        h.settle();
        auto doc = h.tree().node("main/doc");
        expect(doc && doc->role == Role::document && doc->name == "openmui") << "a document named by its first heading";
        const auto h1 = h.tree().node("main/doc/b0");
        expect(h1 && h1->role == Role::heading && h1->value == Value(std::int64_t{1}) && h1->name == "openmui");
        const auto usage = find_role(h, Role::heading, "Usage");
        expect(usage && usage->value == Value(std::int64_t{2}) && usage->properties.get("level") && *usage->properties.get("level") == Value(std::int64_t{2}) &&
               usage->properties.get("anchor") && *usage->properties.get("anchor") == Value("usage") && usage->description.empty())
            << "level and anchor, its properties (S-16)";
        expect(find_role(h, Role::blockquote).has_value()) << "quotes are blockquotes";
        expect(find_role(h, Role::list) && find_role(h, Role::list_item)) << "lists and items";
        expect(find_role(h, Role::table) && find_role(h, Role::row) && find_role(h, Role::column_header, "Feature") &&
                  find_role(h, Role::cell, "later")) << "tables, rows, headers, cells";
        const auto code = find_role(h, Role::code);
        expect(code && code->name == "import omui;" && code->properties.get("language") && *code->properties.get("language") == Value("cpp") && code->description.empty())
            << "code with its language";
        expect(find_role(h, Role::button, "Copy code").has_value()) << "and a copy button";
        expect(find_role(h, Role::separator).has_value()) << "rules are separators";
        const auto spec_link = find_role(h, Role::link, "the spec");
        expect(spec_link && spec_link->properties.get("href") && *spec_link->properties.get("href") == Value("https://example.com/spec") && spec_link->value.is_null())
            << "links are link nodes with their address";
        expect(spec_link && spec_link->action("activate") && spec_link->action("activate")->effect == Effect::external) << "following a link reaches outside (S-1)";
        const auto jump = find_role(h, Role::link, "usage");
        expect(jump && jump->action("activate") && jump->action("activate")->effect == Effect::reversible && jump->action("activate")->answer.empty()) << "a heading of the document is inside: no answer asked";
        expect(h.tree().violations().empty()) << std::format("{} violations", h.tree().violations().size());
    };

    "a document's node states what it is: properties and marks over its text (S-16, S-17)"_test = [] {
        Headless h({.size = {720, 2400}});
        h.mount("main", column({.padding = 16}, {markdown({.id = "doc", .source = std::string(everything)})}));
        h.settle();
        expect(h.tree().violations().empty()) << std::format("{} violations: {}", h.tree().violations().size(),
                                                             h.tree().violations().empty() ? "" : h.tree().violations().front().message);
        const auto nodes = h.tree().snapshot({}).nodes;
        const auto named = [&](Role role, std::string_view begins) -> const spec::SemanticNode* {
            for (const auto& n : nodes)
                if (n.role == role && n.name.starts_with(begins)) return &n;
            return nullptr;
        };
        const auto stated = [](const spec::SemanticNode* n, std::string_view key) { return n && n->properties.get(key) ? *n->properties.get(key) : Value{}; };
        // The text of a mark: its range, counted in code points, cut from the node's bytes.
        const auto cut = [](const spec::SemanticNode& n, const spec::Mark& mark) {
            const std::size_t from = spec::byte_of_code_point(n.name, mark.start), to = spec::byte_of_code_point(n.name, mark.end);
            return n.name.substr(from, to - from);
        };
        const auto marked = [&](const spec::SemanticNode* n, spec::MarkKind kind, std::string_view text) {
            return n && std::ranges::any_of(n->marks, [&](const spec::Mark& mark) { return mark.kind == kind && cut(*n, mark) == text; });
        };

        const auto* title = named(Role::heading, "The 文档");
        expect(title && stated(title, "level") == Value(std::int64_t{1}) && stated(title, "anchor").as_string().starts_with("the-")) << "a heading's level and anchor";
        const auto* plain = named(Role::paragraph, "Plain, ");
        expect(plain != nullptr);
        if (!plain) return;
        expect(marked(plain, spec::MarkKind::emphasis, "stressed") && marked(plain, spec::MarkKind::strong, "strong") && marked(plain, spec::MarkKind::code, "code") &&
               marked(plain, spec::MarkKind::deletion, "gone"))
            << "each inline format a range of the text";
        expect(marked(plain, spec::MarkKind::strong, "a nested run") && marked(plain, spec::MarkKind::emphasis, "nested")) << "one inside another";
        expect(marked(plain, spec::MarkKind::emphasis, "both") && marked(plain, spec::MarkKind::strong, "both")) << "two over one range";
        expect(plain->name.contains("“quoted” text. A link")) << "a line's end in the source is the space it reads as: " << plain->name;
        expect(plain->name.contains("a hard break\nafter it.")) << "a hard break is the line feed in the text";
        // A link's place is a mark naming the child node that is the link; the address is the child's property.
        const auto link = std::ranges::find_if(plain->marks, [&](const spec::Mark& mark) { return mark.kind == spec::MarkKind::link && cut(*plain, mark) == "link"; });
        expect(link != plain->marks.end() && !link->node.empty());
        if (link != plain->marks.end()) {
            const auto child = std::ranges::find(nodes, link->node, &spec::SemanticNode::id);
            expect(child != nodes.end() && child->role == Role::link && stated(&*child, "href") == Value("https://example.com/a?b=1&c=2") &&
                   stated(&*child, "title") == Value("Its title") && child->description == "Its title" && child->value.is_null())
                << "where it leads and its title are the link's own";
        }
        const auto picture = std::ranges::find_if(plain->marks, [&](const spec::Mark& mark) { return mark.kind == spec::MarkKind::image; });
        expect(picture != plain->marks.end() && cut(*plain, *picture) == "a 图片") << "an image's range is its text alternative, past text outside ASCII";
        if (picture != plain->marks.end()) {
            const auto child = std::ranges::find(nodes, picture->node, &spec::SemanticNode::id);
            expect(child != nodes.end() && child->role == Role::image && stated(&*child, "source") == Value("media/shot.png") && stated(&*child, "title") == Value("Shot"));
        }
        // Lists, a table's cells, code.
        std::vector<const spec::SemanticNode*> lists;
        for (const auto& n : nodes)
            if (n.role == Role::list) lists.push_back(&n);
        expect(lists.size() == 5u) << lists.size();
        if (lists.size() == 5u) {
            expect(stated(lists[0], "tight") == Value(true) && stated(lists[0], "ordered").is_null()) << "a tight bullet list";
            expect(stated(lists[2], "ordered") == Value(true) && stated(lists[2], "start") == Value(std::int64_t{1}) && stated(lists[2], "tight").is_null()) << "a loose ordered list";
            expect(stated(lists[3], "start") == Value(std::int64_t{7})) << "an ordered list says where it starts";
        }
        expect(stated(named(Role::column_header, "Left"), "align") == Value("left") && stated(named(Role::column_header, "Centre"), "align") == Value("center") &&
               stated(named(Role::cell, "1.5"), "align") == Value("right") && stated(named(Role::column_header, "None"), "align").is_null())
            << "a cell's alignment";
        expect(marked(named(Role::cell, "a b"), spec::MarkKind::emphasis, "b")) << "a cell's text has its marks";
        expect(stated(named(Role::code, "import {"), "language") == Value("ts") && stated(named(Role::code, "indented"), "language").is_null());
        const auto* lone = named(Role::image, "a lone picture");
        expect(lone && stated(lone, "source") == Value("media/lone.png") && stated(lone, "title") == Value("Lone")) << "a picture alone: its source as the document wrote it";
        // A comment: in the tree (the compact one too), hidden, shown by nothing.
        const auto comment = std::ranges::find_if(nodes, [&](const spec::SemanticNode& n) { return n.properties.get("comment") != nullptr; });
        expect(comment != nodes.end() && comment->role == Role::none && comment->states.has(State::hidden) && comment->name.empty() &&
               stated(&*comment, "comment") == Value(" code: examples/02-hello-ts/app/main.ts#view "))
            << "a comment is kept and not shown";
        expect(!named(Role::code, "<!--")) << "and is no block of code any more";
    };

    "the document written as HTML from the tree reads back as the document (UI1)"_test = [] {
        std::size_t same = 0, held = 0;
        for (const auto& [name, source] : documents()) {
            // Markup a document embeds (but a comment) is written as text unless the application wrote it (S-3): a
            // reader of the HTML then reads text, another document. Those pages are counted, not held.
            bool embeds = false;
            mlibs::markdown::walk(mlibs::markdown::parse(source).root, [&](const mlibs::markdown::Block& block) {
                embeds = embeds || (block.kind == mlibs::markdown::Kind::html && !block.content.text.starts_with("<!--")) ||
                         std::ranges::any_of(block.content.marks, [](const mlibs::markdown::Mark& mark) { return mark.span == mlibs::markdown::Span::html; });
            });
            Headless h({.size = {720, 2400}});
            h.mount("main", column({.padding = 16}, {markdown({.id = "doc", .source = source})}));
            h.settle();
            const std::string html = semantic::static_html(h.tree().snapshot({.root = "main/doc"}), {});
            const std::string ours = read_back(html), theirs = html_of(source);
            std::size_t at = 0;
            while (at < ours.size() && at < theirs.size() && ours[at] == theirs[at]) ++at;
            same += ours == theirs;
            if (embeds) continue;
            ++held;
            expect(ours == theirs) << std::format("{} differs at {}:\n  the tree's: …{}\n  the source's: …{}", name, at, ours.substr(at > 60 ? at - 60 : 0, 200),
                                                  theirs.substr(at > 60 ? at - 60 : 0, 200));
            // What the old projection lost, each by name.
            if (name == "everything") {
                expect(html.contains("href=\"https://example.com/a?b=1&amp;c=2\" title=\"Its title\"")) << "a link's address and title";
                expect(html.contains("<pre data-omui-target=") && html.contains("<code class=\"language-ts\">import { column, text } from \"openmui\";\n\nexport default"))
                    << "a block of code keeps its lines and says its language";
                expect(html.contains("align=\"right\">1.5</td>") && html.contains("<th data-omui-target=") && html.contains("<thead") && html.contains("<tbody")) << "a table's cells";
                expect(html.contains("<!-- code: examples/02-hello-ts/app/main.ts#view -->") && !html.contains("&lt;!--")) << "a comment is a comment, not text";
                expect(html.contains("<em>stressed</em>") && html.contains("<strong>a <em>nested</em> run</strong>") && html.contains("<del>gone</del>")) << "inline formats";
                expect(html.contains(" id=\"lists\"")) << "a heading's anchor is its element's id: `#lists` leads there before the program runs";
            }
        }
        std::println("    written as HTML and read back: {} documents, {} the same ({} held: no embedded markup)", documents().size(), same, held);
        expect(held >= 2u);
    };

    "the page written with its look draws what the frame drew: inline code's ground, an ordered list's numbers (UI5)"_test = [] {
        Headless h({.level = HeadlessLevel::pixels, .size = {720, 600}});
        h.mount("main", column({.padding = 16}, {markdown({.id = "doc", .source = "Add `index.md` to its address.\n\n1. one\n2. two\n\n- a bullet\n\n3) three\n"})}));
        h.settle();
        const semantic::Snapshot snapshot = h.tree().snapshot({});
        const semantic::Look look = semantic::html_look(h.runtime(), snapshot);
        // The code's ground: its element's own background, 2 px past its glyphs on each side by a padding its margin
        // takes back (no word moves), from a line's top to its bottom less a pixel (a padding over its face's ascent).
        // The ground is the code's alone: the words after it begin inside it, where it runs on past the code.
        std::vector<std::string> grounds;
        for (const auto& [id, parts] : look.spans)
            for (const semantic::Look::Span& part : parts)
                if (part.style.contains("background-color:")) grounds.push_back(std::format("{} {}-{} {}", id, part.begin, part.end, part.style));
        expect(grounds.size() == 1u) << grounds.size() << (grounds.size() > 1 ? grounds[1] : std::string());
        const std::string code = grounds.empty() ? std::string() : grounds.front();
        expect(code.contains(" 4-12 ") && code.contains("border-radius:4px;") && code.contains(" 2px ") && code.contains("margin:0 -2px;") && code.contains("box-decoration-break:clone;") &&
               code.contains("font-size:13.5px;"))
            << code;
        // Each item of an ordered list says the number it drew, figures and delimiter as drawn; an item of a list of
        // bullets says none.
        std::vector<std::string> numbers;
        for (const spec::SemanticNode& n : snapshot.nodes) {
            if (n.role != Role::list_item) continue;
            const std::string_view style = look.style(n.id);
            const auto at = style.find("--omui-marker:");
            numbers.push_back(at == std::string_view::npos ? std::string("-") : std::string(style.substr(at + 14, style.find(';', at) - at - 14)));
            if (at != std::string_view::npos)
                expect(style.contains("--omui-marker-numeric:tabular-nums;") && style.contains("--omui-marker-font:400 15px/") && style.contains("--omui-marker-left:")) << style;
        }
        expect(numbers == std::vector<std::string>{"\"1.\"", "\"2.\"", "-", "\"3)\""}) << numbers.size() << " " << (numbers.empty() ? "" : numbers.back());
        const std::string sheet = semantic::look_sheet(look);
        expect(sheet.contains("[data-omui-look] li[style*='--omui-marker:']::before{content:var(--omui-marker);position:absolute;")) << sheet;
        // Nothing a reader reads is added: the page's words are the document's.
        const std::string written = semantic::static_html(snapshot, {.look = &look}), plain = semantic::static_html(snapshot, {});
        const auto words = [](std::string_view markup) {
            std::string out;
            bool tag = false;
            for (const char c : markup) {
                if (c == '<') tag = true;
                else if (c == '>') tag = false;
                else if (!tag && c != ' ' && c != '\n') out += c;
            }
            return out;
        };
        expect(written.contains("<code style=\"background-color:") && words(written) == words(plain)) << written;
    };

    "the tree read back as the document, written as Markdown, parses to the document it was given (UI2)"_test = [] {
        const auto sources = documents();
        std::size_t same = 0;
        for (const auto& [name, source] : sources) {
            Headless h({.size = {720, 2400}});
            h.mount("main", column({.padding = 16}, {markdown({.id = "doc", .source = source})}));
            h.settle();
            const auto snapshot = h.tree().snapshot({.root = "main/doc"});
            const std::string written = markdown_of(snapshot.nodes);
            const std::string ours = html_of(written), theirs = html_of(source);
            std::size_t at = 0;
            while (at < ours.size() && at < theirs.size() && ours[at] == theirs[at]) ++at;
            expect(ours == theirs) << std::format("{} differs at {}:\n  written and parsed: …{}\n  the source's: …{}", name, at, ours.substr(at > 80 ? at - 80 : 0, 240),
                                                  theirs.substr(at > 80 ? at - 80 : 0, 240));
            same += ours == theirs;
            if (name == "everything") {
                expect(written.contains("<!-- code: examples/02-hello-ts/app/main.ts#view -->")) << "a comment is written back as it was";
                expect(written.contains("[link](https://example.com/a?b=1\\&c=2 \"Its title\")") && written.contains("```ts\n") && written.contains("| :-- | :-: | --: | --- |"))
                    << written;
            }
        }
        std::println("    read back and written as Markdown: {} of {} documents parse to what they were", same, sources.size());
        expect(sources.size() >= 2u);
    };

    "links: an agent needs the answer, a person's click is it (S-2, S-2a)"_test = [] {
        Headless h({.size = {720, 900}});
        std::vector<std::string> opened;
        h.mount("main", column({.padding = 16}, {markdown({.id = "doc", .source = std::string(readme),
                                                           .on_link_activated = [&](std::string href) { opened.push_back(href); }})}));
        h.settle();
        const auto link = find_role(h, Role::link, "the spec");
        expect(link.has_value());
        if (!link) return;
        const std::string id = link->id;
        expect(eq(act(h, id, "activate"), std::int64_t{spec::exit_code::needs_answer}));
        expect(opened.empty()) << "nothing opened without the answer";
        expect(eq(act(h, id, "activate", {}, "yes"), std::int64_t{0}));
        expect(opened == std::vector<std::string>{"https://example.com/spec"});
        // A person clicks the link itself: no question asked.
        expect(h.click(id));
        h.settle();
        expect(eq(opened.size(), std::size_t{2}));
        // The document's own action only follows the document's links.
        expect(eq(act(h, "main/doc", "open_link", Value{}.set("href", "https://evil.example"), "yes"), std::int64_t{spec::exit_code::failure}));
        expect(eq(act(h, "main/doc", "open_link", Value{}.set("href", "https://example.com/spec"), "yes"), std::int64_t{0}));
        expect(eq(opened.size(), std::size_t{3}));
    };

    "an in-document link and scroll_to_anchor bring the heading into view"_test = [] {
        Headless h({.size = {720, 260}});
        std::string long_doc = std::string(readme);
        for (int i = 0; i < 40; ++i) {
            long_doc += std::format("\nParagraph {} of filler text to scroll past.\n", i);
            if (i == 15) long_doc += "\n## Middle\n";
        }
        long_doc += "\n## Appendix\n\nThe end.\n";
        std::vector<std::string> seen;
        h.mount("main", scroll({.id = "view", .grow = 1}, {markdown({.id = "doc", .source = long_doc,
                                                                     .on_heading_visible = [&](std::string a) { seen.push_back(a); }})}));
        h.settle();
        const auto appendix = find_role(h, Role::heading, "Appendix");
        expect(appendix && appendix->states.has(State::offscreen)) << "the appendix starts below the view";
        {
            Invocation call;
            call.args = Value{}.set("anchor", "appendix");
            call.actor = {"agent", "test", {}};
            auto e = h.tree().act(find_role(h, Role::document)->id, "scroll_to_anchor", call);
            expect(e.exit_code() == 0) << e.ndjson();
        }
        h.settle();
        const auto after = find_role(h, Role::heading, "Appendix");
        expect(after && !after->states.has(State::offscreen)) << "and is in view after scroll_to_anchor";
        expect(!seen.empty() && seen.front() == "openmui") << "heading_visible reports the first heading in view";
        // A heading the view can scroll to the top of: its section is read from the top, not glimpsed at the bottom.
        expect(eq(act(h, find_role(h, Role::document)->id, "scroll_to_anchor", Value{}.set("anchor", "middle")), std::int64_t{0}));
        h.settle();
        const auto middle = find_role(h, Role::heading, "Middle");
        expect(middle && middle->bounds && middle->bounds->y < 4) << (middle && middle->bounds ? std::format("at y {}", middle->bounds->y) : "no bounds");
        expect(eq(act(h, find_role(h, Role::document)->id, "scroll_to_anchor", Value{}.set("anchor", "nope")),
                 std::int64_t{spec::exit_code::failure}));
    };

    "selecting text: pressed and dragged across a paragraph and into the next, the text between is selected; Ctrl+C copies it; an agent selects too"_test = [] {
        Headless h({.size = {720, 900}});
        h.mount("main", column({.padding = 16}, {markdown({.id = "doc", .source = std::string("A paragraph to select some words from.\n\nAnd a second one after it.\n")})}));
        h.settle();
        const auto para = find_role(h, Role::paragraph, "A paragraph to select some words from.");
        expect(para.has_value()) << "the paragraph";
        if (!para) return;
        const Rect r = h.runtime().screen_bounds(h.runtime().find(para->id));
        const Point from{r.x + 2, r.y + r.height / 2}, to{r.x + 70, r.y + r.height / 2};  // a few words in
        h.step({PointerEvent{.kind = PointerKind::down, .position = from, .button = MouseButton::left, .buttons = 1}});
        h.step({PointerEvent{.kind = PointerKind::move, .position = to, .buttons = 1}});
        h.step({PointerEvent{.kind = PointerKind::up, .position = to, .button = MouseButton::left}});
        h.settle();
        h.key(Key::c, Modifier::ctrl);
        h.settle();
        const std::string copied = h.runtime().clipboard_text();
        expect(copied.starts_with("A para") && copied.size() < std::string("A paragraph to select some words from.").size()) << copied;
        expect(h.tree().node(para->id)->states.has(State::selected)) << "selected";
        // Into the next paragraph: one selection over both, a line apart.
        const auto second = find_role(h, Role::paragraph, "And a second one after it.");
        expect(second.has_value()) << "the second paragraph";
        if (second) {
            const Rect next = h.runtime().screen_bounds(h.runtime().find(second->id));
            h.step({PointerEvent{.kind = PointerKind::down, .position = from, .button = MouseButton::left, .buttons = 1}});
            h.step({PointerEvent{.kind = PointerKind::move, .position = {next.x + 40, next.y + next.height / 2}, .buttons = 1}});
            h.step({PointerEvent{.kind = PointerKind::up, .position = {next.x + 40, next.y + next.height / 2}, .button = MouseButton::left}});
            h.settle();
            const std::string both = h.runtime().selected_text();
            expect(both.starts_with("A paragraph to select some words from.\nAnd")) << both;
        }
        expect(eq(act(h, para->id, "set_selection", Value{}.set("anchor", 2).set("focus", 11)), std::int64_t{0}));
    };

    "tasks: toggling rewrites the mark in the source and tells the binding"_test = [] {
        Headless h({.size = {720, 900}});
        auto src = signal(std::string(readme));
        std::vector<std::pair<std::int32_t, bool>> toggled;
        h.mount("main", column({.padding = 16}, {markdown({.id = "doc", .source = src,
                                                           .on_task_toggled = [&](bool checked, std::int32_t i) { toggled.emplace_back(i, checked); }})}));
        h.settle();
        const auto render_task = find_role(h, Role::checkbox, "render");
        expect(render_task && !render_task->states.has(State::checked));
        if (!render_task) return;
        expect(eq(act(h, render_task->id, "toggle"), std::int64_t{0}));
        h.settle();
        expect(src.peek().contains("- [x] render")) << "the source has the new mark";
        expect((toggled == std::vector<std::pair<std::int32_t, bool>>{{1, true}}));
        const auto now = find_role(h, Role::checkbox, "render");
        expect(now && now->states.has(State::checked));
        expect(eq(act(h, "main/doc", "toggle_task", Value{}.set("index", std::int64_t{0})), std::int64_t{0}));
        h.settle();
        expect(src.peek().contains("- [ ] parse"));        // A person's click toggles it as well (activate), and undo takes it back.
        const auto again = find_role(h, Role::checkbox, "render");
        expect(again && h.click(again->id)) << "clicked";
        h.settle();
        expect(src.peek().contains("- [ ] render")) << "a click unchecked it";
        expect(eq(h.runtime().undo({}).exit_code().value_or(-1), std::int64_t{0}));
        h.settle();
        expect(src.peek().contains("- [x] render")) << "undone";
    };

    "streaming: unchanged blocks keep their nodes, the stream re-parses the tail"_test = [] {
        Headless h({.size = {720, 900}});
        auto src = signal(std::string());
        h.mount("main", column({.padding = 16}, {markdown({.id = "doc", .source = src})}));
        h.settle();
        const std::string full(readme);
        NodeId first;
        for (std::size_t pos = 0; pos < full.size(); pos += 7) {
            src.set(full.substr(0, std::min(full.size(), pos + 7)));
            h.step();
            if (!first && pos > 20) first = h.runtime().find("main/doc/b0");  // the heading is complete
        }
        h.settle();
        expect(first && h.runtime().find("main/doc/b0") == first) << "the first heading's node survived every append";
        Markdown* m = nullptr;
        (void)m;
        const auto doc = h.tree().node("main/doc");
        expect(doc && doc->name == "openmui");
        expect(find_role(h, Role::table) && find_role(h, Role::code)) << "the whole document arrived";
        // The `append` action streams too.
        expect(eq(act(h, "main/doc", "append", Value{}.set("chunk", "\n## More\n\nappended\n")), std::int64_t{0}));
        h.settle();
        expect(find_role(h, Role::heading, "More").has_value());
        expect(src.peek().ends_with("appended\n")) << "the binding learns the appended source";
    };

    "copy, find and the code block's copy button"_test = [] {
        Headless h({.size = {720, 900}});
        std::string clipboard;
        h.runtime().set_clipboard([&] { return clipboard; }, [&](std::string_view t) { clipboard = std::string(t); });
        h.mount("main", column({.padding = 16}, {markdown({.id = "doc", .source = std::string(readme)})}));
        h.settle();
        expect(eq(act(h, "main/doc", "copy"), std::int64_t{0}));
        expect(clipboard.starts_with("openmui\n") && clipboard.contains("Quoted wisdom.")) << clipboard.substr(0, 80);
        Invocation call;
        call.args = Value{}.set("query", "MCPP");
        call.actor = {"agent", "test", {}};
        auto e = h.tree().act("main/doc", "find", call);
        const Value* hits = e.data_value();
        expect(hits && hits->list() && hits->list()->size() == 1) << "one block mentions mcpp";
        const auto copy_button = find_role(h, Role::button, "Copy code");
        expect(copy_button.has_value());
        if (!copy_button) return;
        expect(h.click(copy_button->id));
        h.step();
        expect(eq(clipboard, std::string("import omui;")));
        expect(find_role(h, Role::button, "Copied").has_value()) << "the button says so";
    };

    "a table is no wider than its view while its columns' longest words fit: its cells wrap; past that it scrolls (red 162)"_test = [] {
        // Wide enough for every cell on one line: the table's natural size, narrower than its view.
        const TableSeen roomy = table_seen(wide_table, 2400);
        expect(eq(roomy.cells.size(), std::size_t{3}) && roomy.view.width == 2400.0f) << "three rows in a view as wide as the window";
        if (roomy.cells.size() != 3) return;
        const float natural = roomy.table.width;
        expect(natural < roomy.view.width && roomy.max_x == 0) << std::format("natural {} in a view of {}", natural, roomy.view.width);
        for (const auto& row : roomy.lines)
            for (const std::size_t n : row) expect(eq(n, std::size_t{1})) << "every cell on one line at its natural size";

        // In a view of 480: the table is the view's width, the sentence wraps, every row has the same columns.
        const TableSeen narrow = table_seen(wide_table, 480);
        expect(eq(narrow.table.width, 480.0f) && narrow.max_x == 0) << std::format("{} wide, scrolls {}", narrow.table.width, narrow.max_x);
        expect(narrow.lines.size() == 3 && narrow.lines[1].size() == 3 && narrow.lines[1][1] > 2u) << "the sentence in more than two lines";
        for (std::size_t column = 0; column < 3; ++column)
            for (const auto& row : narrow.cells)
                expect(row.size() == 3 && row[column].x == narrow.cells[0][column].x && row[column].width == narrow.cells[0][column].width)
                    << std::format("column {} the same in every row", column);
        float cells = 0;
        for (const spec::Rect& cell : narrow.cells[0]) cells += cell.width;
        expect(eq(cells, 480.0f - 2)) << "the cells fill the table inside its border";
        // Each column gives what lies between its longest word and its widest content, in proportion: the one
        // with a sentence gives most, a column of one word nothing.
        expect(narrow.cells[0][1].width < roomy.cells[0][1].width && eq(narrow.cells[0][2].width, roomy.cells[0][2].width)) << "the sentence's column narrows, the one-word column keeps its width";

        // Narrower than its columns' longest words: it keeps those and scrolls by what is left over.
        const TableSeen least = table_seen(wide_table, 120);
        expect(least.table.width > 120.0f && eq(least.max_x, static_cast<double>(least.table.width - 120.0f))) << std::format("{} wide, scrolls {}", least.table.width, least.max_x);
        const TableSeen at_least = table_seen(wide_table, least.table.width);
        expect(eq(at_least.table.width, least.table.width) && eq(at_least.max_x, 0.0)) << "a view as wide as that: no scrolling";
        const TableSeen under = table_seen(wide_table, least.table.width - 10);
        expect(eq(under.table.width, least.table.width) && eq(under.max_x, 10.0)) << "10 px narrower: it scrolls 10";
        // The table in a narrow view is the one at its least: no column under its longest word.
        if (least.cells.size() == 3)
            for (std::size_t column = 0; column < 3; ++column) expect(least.cells[0][column].width <= narrow.cells[0][column].width);

        // The readme's table fits as it is: its natural size, unchanged by the view (the pinned pixels say the rest).
        const TableSeen small = table_seen(readme, 720), smaller = table_seen(readme, 320);
        expect(small.table.width < 320.0f && eq(small.table.width, smaller.table.width) && small.max_x == 0) << small.table.width;
        std::println("    natural {} px; in a view of 480: {} px, the sentence in {} lines; at least {} px (scrolls {} in a view of 120)", natural,
                     narrow.table.width, narrow.lines.size() == 3 && narrow.lines[1].size() == 3 ? narrow.lines[1][1] : 0, least.table.width, least.max_x);
    };

    "a block's lines are of one height, as a page sets them: Chinese with a Latin word, a cell whose last line is code alone (UI5)"_test = [] {
        constexpr std::string_view source = R"(构建用 mcpp，经 xlings 安装；编译器等由项目钉住，第一次构建时取回。窗口开着的时候改界面并保存：界面随之改变，计数保留，不用重新启动它。

| 属性 | 动作 |
|:--|:--|
| `disabled`, `label`, `max`, `min`, `step`, `value` | `decrement`, `increment` |
)";
        Headless h({.size = {300, 900}});
        h.mount("main", column({}, {markdown({.id = "doc", .source = std::string(source)})}));
        h.settle();
        std::size_t blocks = 0;
        for (const auto& n : h.tree().snapshot({}).nodes) {
            const auto lines = h.runtime().text_lines(h.runtime().find(n.id));
            if (lines.size() < 2) continue;
            ++blocks;
            for (const auto& line : lines)
                expect(eq(line.bounds.height, lines.front().bounds.height)) << std::format("{} ({}): a line {} after one {}", n.id, n.name.substr(0, 24), line.bounds.height, lines.front().bounds.height);
        }
        expect(blocks >= 2u) << "the paragraph and a cell wrap";
    };

    "remote text is marked so on every node"_test = [] {
        Headless h({.size = {720, 600}});
        h.mount("main", column({.padding = 16}, {markdown({.id = "doc", .origin = MarkdownOrigin::remote, .source = std::string(readme)})}));
        h.settle();
        for (const auto& n : h.tree().snapshot({.root = "main/doc"}).nodes)
            expect(n.origin == spec::Origin::remote) << std::format("{} is not marked remote", n.id);
    };

    "glyph motion reaches the document's text; the component does nothing for it (D-68)"_test = [] {
        Headless h({.size = {720, 600}});
        h.mount("main", column({.padding = 16}, {markdown({.id = "doc", .source = std::string(readme)})}));
        h.settle();
        auto hash = [&] {
            Hash x;
            const auto& px = h.pixels();
            for (int y = 0; y < px.height(); ++y) x.bytes(std::as_bytes(std::span(px.row(y), static_cast<std::size_t>(px.width()))));
            return x.value();
        };
        const auto rest = hash();
        // A paragraph's words rise and the heading's letters gather: set on the
        // document's own nodes, as an agent or a script would.
        h.runtime().set(h.runtime().find("main/doc/b1"), "glyph_motion", to_value(GlyphMotion::rise()));
        h.runtime().set(h.runtime().find("main/doc/b0"), "glyph_motion", to_value(GlyphMotion::gather(5)));
        h.step();
        h.step();
        expect(hash() != rest) << "on their way";
        expect(h.tree().node("main/doc/b1")->states.has(State::animating));
        h.settle();
        expect(hash() == rest) << "and back to the document's own pixels";
        expect(!h.tree().node("main/doc/b1")->states.has(State::animating));
    };

    "the same pixels on every platform"_test = [] {
        HeadlessOptions o;
        o.size = {640, 820};
        o.scale = 2;
        Headless h(o);
        h.mount("main", column({.padding = 16, .background = "background"}, {markdown({.id = "doc", .source = std::string(readme)})}));
        h.settle();
        Hash hash;
        const auto& px = h.pixels();
        for (int y = 0; y < px.height(); ++y) hash.bytes(std::as_bytes(std::span(px.row(y), static_cast<std::size_t>(px.width()))));
        expect(h.save_png(scratch_dir("ui-markdown") / "readme@2x.png").has_value());
        std::println("    pixels {}", hash.hex());
        // Pinned: GCC and LLVM, Linux, macOS and Windows draw these bytes.
        // Re-pinned with M1 ⑤b: the sample's code block reads `import omui;` (was `import openmui;`).
        // Re-pinned with UI5 step 2: a block of text is as tall as its lines (no rounding up to a whole pixel).
        expect(eq(hash.hex(), std::string("2b0b19fd6b3386ab")));
    };

    "HTML as the source (format html, D-141): the same document as its Markdown — the same tree, the same pixels; appended to; its tasks as written"_test = [] {
        const auto picture = [](Headless& h) {
            Hash hash;
            const auto& px = h.pixels();
            for (int y = 0; y < px.height(); ++y) hash.bytes(std::as_bytes(std::span(px.row(y), static_cast<std::size_t>(px.width()))));
            return hash.hex();
        };
        const auto tree = [](Headless& h) {
            std::string out;
            for (const auto& n : h.tree().snapshot({}).nodes) out += std::format("{} {} {} {}\n", n.id, spec::name(n.role), n.name, n.value.json());
            return out;
        };
        const std::string html = mlibs::markdown::to_html(mlibs::markdown::parse(readme));
        Headless as_markdown({.size = {640, 820}}), as_html({.size = {640, 820}});
        as_markdown.mount("main", column({.padding = 16, .background = "background"}, {markdown({.id = "doc", .source = std::string(readme)})}));
        as_html.mount("main", column({.padding = 16, .background = "background"}, {markdown({.id = "doc", .format = MarkdownFormat::html, .source = html})}));
        as_markdown.settle();
        as_html.settle();
        expect(eq(tree(as_html), tree(as_markdown))) << "the same semantic tree";
        expect(eq(picture(as_html), picture(as_markdown))) << "the same pixels";
        expect(as_html.save_png(scratch_dir("ui-markdown") / "from-html.png").has_value());
        // Appended to: read again whole.
        expect(eq(act(as_html, "main/doc", "append", Value{}.set("chunk", "<p>More <em>after</em>.</p>")), 0));
        as_html.settle();
        expect(find_role(as_html, Role::paragraph, "More after.").has_value()) << "the appended paragraph";
        // Its task boxes are as written (no Markdown mark to rewrite).
        expect(act(as_html, "main/doc", "toggle_task", Value(std::int64_t{0})) != 0);
        // What is not content: gone.
        Headless page({.size = {480, 300}});
        page.mount("main", markdown({.id = "doc", .format = MarkdownFormat::html,
                                     .source = std::string(R"html(<h1>Hi</h1><script>alert(1)</script><p onclick="x()">Body <span>text</span></p>)html")}));
        page.settle();
        expect(find_role(page, Role::heading, "Hi") && find_role(page, Role::paragraph, "Body text")) << tree(page);
        expect(!tree(page).contains("alert")) << "a script is not content";
    };
}};
