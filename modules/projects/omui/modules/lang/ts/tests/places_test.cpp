// A source by its places (omui.lang.ts:places, D-488): what two texts differ in, and three merged —
// two neighbours of a list, two properties of one call, a definition; a component moved while
// another changes inside it; one place changed both ways.
import std;
import mcpplibs.mtest;
import omui.lang.ts;

using namespace mcpplibs::mtest;
namespace ts = omui::lang::ts;

namespace {

constexpr std::string_view page = R"ts(import { column, row, text, button, mount } from "openmui";
const accent = "#3366ff";  // the theme's
function title(): string { return "Settings" }

mount("main", column({ id: "page", gap: 8 }, [
  text({ id: "title", text: title() }),
  row({ id: "bar" }, [button({ id: "save", text: "Save" }), button({ id: "cancel", text: "Cancel" })]),
  column({ id: "card", padding: 4 }, [
    text({ id: "note", text: "Note", color: accent }),
    text({ id: "hint", text: "Hint" }),
  ]),
]));
)ts";

std::string with(std::string text, std::string_view find, std::string_view put) {
    const auto at = text.find(find);
    expect(at != std::string::npos) << find;
    if (at != std::string::npos)
        text.replace(at, find.size(), put);
    return text;
}
std::string page_with(std::string_view find, std::string_view put) {
    return with(std::string(page), find, put);
}

std::string said(const std::vector<ts::PlaceChange>& changes) {
    constexpr std::array<std::string_view, 4> names{"changed", "added", "removed", "moved"};
    std::string out;
    for (const ts::PlaceChange& change : changes)
        out += std::format("{}{} {}", out.empty() ? "" : "; ",
                           names[static_cast<std::size_t>(change.edit)], change.place.said());
    return out;
}

std::string changes_of(std::string_view after) {
    const auto changes = ts::place_changes(page, after);
    expect(changes.has_value());
    return changes ? said(*changes) : std::string();
}

// Both changes made from `page`, put together: what comes out, "" where they meet.
std::string both(const std::string& mine, const std::string& theirs) {
    const auto merged = ts::merge_places(page, mine, theirs);
    expect(merged.has_value());
    if (!merged)
        return {};
    for (const ts::PlaceConflict& conflict : merged->conflicts)
        expect(false) << conflict.place.said() << conflict.base << conflict.mine << conflict.theirs;
    return merged->text;
}

std::string met(const std::string& mine, const std::string& theirs) {
    const auto merged = ts::merge_places(page, mine, theirs);
    expect(merged.has_value());
    if (!merged)
        return {};
    std::string out;
    for (const ts::PlaceConflict& conflict : merged->conflicts)
        out += std::format("{}{}", out.empty() ? "" : "; ", conflict.place.said());
    return out;
}

}  // namespace

UTest cases{"lang.ts.places", [] {
    "a change is at its place: a property of a component, a definition, an item"_test = [] {
        expect(eq(changes_of(page_with(R"(text: "Save")", R"(text: "Keep")")),
                  std::string("changed `save`.text")));
        expect(eq(changes_of(page_with("#3366ff", "#ff0000")), std::string("changed `accent`")));
        expect(eq(changes_of(page_with(R"("Settings")", R"("Options")")),
                  std::string("changed `title`")));
        expect(eq(changes_of(page_with(R"(, color: accent)", "")),
                  std::string("removed `note`.color")));
        expect(eq(changes_of(page_with(R"(    text({ id: "hint", text: "Hint" }),
)",
                                       "")),
                  std::string("removed `hint`")));
        expect(eq(changes_of(std::string(page)), std::string()));
        // Indentation alone is no change.
        expect(eq(changes_of(page_with("  text({ id: \"title\"", "      text({ id: \"title\"")),
                  std::string()));
    };

    "two neighbours of one line, two properties of one call: two places, both kept"_test = [] {
        const std::string mine = page_with(R"(text: "Save")", R"(text: "Keep")"),
                          theirs = page_with(R"(text: "Cancel")", R"(text: "Back")");
        const std::string merged = both(mine, theirs);
        expect(merged.contains(R"(text: "Keep")") && merged.contains(R"(text: "Back")")) << merged;
        const std::string props = both(page_with(R"(gap: 8)", R"(gap: 12)"),
                                       page_with(R"(gap: 8 })", R"(gap: 8, padding: 2 })"));
        expect(props.contains(R"(column({ id: "page", gap: 12, padding: 2 }, [)")) << props;
    };

    "two put items into one list: both, each where its writer put it; the rest byte for byte"_test =
        [] {
            const std::string mine = page_with(
                R"(    text({ id: "hint", text: "Hint" }),
)",
                R"(    text({ id: "hint", text: "Hint" }),
    text({ id: "last", text: "Last" }),
)");
            const std::string theirs = page_with(
                R"(    text({ id: "note")", R"(    text({ id: "first", text: "First" }),
    text({ id: "note")");
            const std::string merged = both(mine, theirs);
            const auto first = merged.find("\"first\""), hint = merged.find("\"hint\""),
                       last = merged.find("\"last\"");
            expect(first < hint && hint < last && last != std::string::npos) << merged;
            expect(merged.contains("const accent = \"#3366ff\";  // the theme's\n")) << merged;
        };

    "one place changed both ways is told, with all three; `over` puts mine's there"_test = [] {
        const std::string mine = page_with(R"(text: "Save")", R"(text: "Keep")"),
                          theirs = page_with(R"(text: "Save")", R"(text: "Store")");
        const auto merged = ts::merge_places(page, mine, theirs);
        expect(merged && merged->conflicts.size() == 1u);
        if (!merged || merged->conflicts.size() != 1)
            return;
        const ts::PlaceConflict& conflict = merged->conflicts.front();
        expect(eq(conflict.place.said(), std::string("`save`.text")));
        expect(eq(conflict.base, std::string(R"(text: "Save")")));
        expect(eq(conflict.mine, std::string(R"(text: "Keep")")));
        expect(eq(conflict.theirs, std::string(R"(text: "Store")")));
        expect(eq(merged->text, theirs)) << "theirs kept";
        const auto over = ts::merge_places(page, mine, theirs, true);
        expect(over && over->conflicts.size() == 1u && eq(over->text, mine));
    };

    "a component moved while another changes inside it: moved, with the change"_test = [] {
        const std::string moved = with(page_with(R"(    text({ id: "note", text: "Note", color: accent }),
)",
                                                 ""),
                                       R"(row({ id: "bar" }, [)",
                                       R"(row({ id: "bar" }, [text({ id: "note", text: "Note", color: accent }), )");
        const std::string changed = page_with(R"(text: "Note")", R"(text: "A note")");
        for (const std::string& merged : {both(moved, changed), both(changed, moved)}) {
            expect(merged.contains(R"(row({ id: "bar" }, [text({ id: "note", text: "A note")"))
                << merged;
            expect(merged.find("\"note\"") == merged.rfind("\"note\"")) << merged;
        }
        expect(eq(changes_of(moved), std::string("moved `note`")));
    };

    "wrapped in a new one by one, given other words by the other: wrapped, with those words, either way round"_test = [] {
        const std::string note = R"(    text({ id: "note", text: "Note", color: accent }),
)";
        const std::string wrapped = page_with(note, R"(    row({ gap: 4 }, [
      text({ id: "note", text: "Note", color: accent }),
      text({ id: "mark", text: "!" }),
    ]),
)");
        const std::string changed = page_with(R"(text: "Note")", R"(text: "A note")");
        for (const std::string& merged : {both(wrapped, changed), both(changed, wrapped)}) {
            expect(merged.contains(R"(    row({ gap: 4 }, [
      text({ id: "note", text: "A note", color: accent }),
      text({ id: "mark", text: "!" }),
    ]),
)")) << merged;
            expect(merged.find("\"note\"") == merged.rfind("\"note\"")) << merged;
        }
        // Wrapped by one and taken out by the other is told.
        const std::string gone = page_with(note, "");
        expect(eq(met(wrapped, gone), std::string("`note`")));
        expect(eq(met(gone, wrapped), std::string("`note`")));
    };

    "a text written over several lines keeps them as they are, wrapped by the other; a change of only its blanks is a change"_test = [] {
        const std::string base = "const all = [\n  verse({ id: \"v\", text: `one\n    two\n\n  three` }),\n  last,\n];\n";
        const std::string wrapped = "const all = [\n  row([\n    verse({ id: \"v\", text: `one\n    two\n\n  three` }),\n  ]),\n  last,\n];\n";
        const std::string spaced = "const all = [\n  verse({ id: \"v\", text: `one\n      two\n\n  three` }),\n  last,\n];\n";
        const std::string whole = "const all = [\n  row([\n    verse({ id: \"v\", text: `one\n      two\n\n  three` }),\n  ]),\n  last,\n];\n";
        for (const auto& [my, running] : {std::pair{wrapped, spaced}, std::pair{spaced, wrapped}}) {
            const auto merged = ts::merge_places(base, my, running);
            expect(fatal(merged && merged->conflicts.empty()));
            expect(eq(merged->text, whole));
        }
    };

    "what is said of an item at the end of its line, or over it, goes with the item"_test = [] {
        const std::string base = "const all = [\n  one,  // first\n  two,  // second\n];\n";
        const std::string mine = "const all = [\n  one,  // first\n  two,  // second\n  // the last\n  three,  // third\n];\n";
        const std::string theirs = "const all = [\n  zero,  // none\n  one,  // first\n  two,  // second\n];\n";
        const std::string whole = "const all = [\n  zero,  // none\n  one,  // first\n  two,  // second\n  // the last\n  three,  // third\n];\n";
        for (const auto& [my, running] : {std::pair{mine, theirs}, std::pair{theirs, mine}}) {
            const auto merged = ts::merge_places(base, my, running);
            expect(merged && merged->conflicts.empty());
            if (merged) expect(eq(merged->text, whole));
        }
        // Only what is said changed, by one; an item added by the other: both.
        const std::string reworded = "const all = [\n  one,  // the first\n  two,  // the last\n];\n";
        const std::string all = "const all = [\n  zero,  // none\n  one,  // the first\n  two,  // the last\n];\n";
        for (const auto& [my, running] : {std::pair{reworded, theirs}, std::pair{theirs, reworded}}) {
            const auto merged = ts::merge_places(base, my, running);
            expect(merged && merged->conflicts.empty());
            if (merged) expect(eq(merged->text, all));
        }
        // The last without a comma after it, one more put in after it.
        const std::string bare = "const all = [\n  one,  // first\n  two  // second\n];\n";
        const auto more = ts::merge_places(bare, "const all = [\n  one,  // first\n  two,  // second\n  three\n];\n",
                                           "const all = [\n  uno,  // first\n  two  // second\n];\n");
        expect(more && more->text.contains("two,  // second\n  three\n]")) << (more ? more->text : std::string("not read"));
    };

    "one taken out while another changes inside it is told, either way round"_test = [] {
        const std::string gone = page_with(R"(    text({ id: "hint", text: "Hint" }),
)",
                                           ""),
                          changed = page_with(R"(text: "Hint")", R"(text: "A hint")");
        expect(eq(met(gone, changed), std::string("`hint`")));
        expect(eq(met(changed, gone), std::string("`hint`")));
        const auto kept = ts::merge_places(page, gone, changed);
        expect(kept && kept->text.contains("A hint")) << "nothing of theirs is taken out unasked";
    };

    "sixty changes by two, turn about, at components of a file of 500 lines: all there"_test = [] {
        std::string base = "import { column, text, mount } from \"openmui\";\nmount(\"main\", column({ id: \"all\" }, [\n";
        for (int index = 0; index < 500; ++index)
            base += std::format("  text({{ id: \"t{}\", text: \"line {}\" }}),\n", index, index);
        base += "]));\n";
        std::string running = base;
        std::array<std::string, 2> had{base, base};  // what each last wrote or read
        std::vector<double> took;
        for (int turn = 0; turn < 60; ++turn) {
            const int writer = turn % 2, at = turn * 7 % 500;
            // Its change is made on what it had: the other's since are not in it.
            std::string mine = with(had[writer], std::format("\"line {}\"", at),
                                    std::format("\"changed {}\"", at));
            const auto start = std::chrono::steady_clock::now();
            const auto merged = ts::merge_places(had[writer], mine, running);
            took.push_back(std::chrono::duration<double, std::milli>(
                               std::chrono::steady_clock::now() - start)
                               .count());
            expect(fatal(merged.has_value()));
            expect(merged->conflicts.empty()) << turn;
            running = merged->text;
            had[writer] = std::move(mine);
        }
        for (int turn = 0; turn < 60; ++turn)
            expect(running.contains(std::format("\"changed {}\"", turn * 7 % 500))) << turn;
        std::optional<std::vector<ts::PlaceChange>> changes;
        std::vector<double> compared;
        for (int turn = 0; turn < 20; ++turn) {
            const auto start = std::chrono::steady_clock::now();
            changes = ts::place_changes(base, running);
            compared.push_back(std::chrono::duration<double, std::milli>(
                                   std::chrono::steady_clock::now() - start)
                                   .count());
        }
        expect(changes && changes->size() == 60u);
        std::ranges::sort(took);
        std::ranges::sort(compared);
        std::println("a 500-line file: compared in {:.2f} ms (median of 20; least {:.2f}), merged in "
                     "{:.2f} ms (median of 60; least {:.2f})",
                     compared[compared.size() / 2], compared.front(), took[took.size() / 2],
                     took.front());
    };

    "a text that does not read is left to the lines"_test = [] {
        const std::string broken = page_with("]));", "]);");
        expect(!ts::place_changes(page, broken).has_value());
        expect(!ts::merge_places(page, broken, page).has_value());
        expect(!ts::place_text(broken, "accent").has_value());
    };
}};
