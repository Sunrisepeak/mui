// omui.lang.ts:places — a source by its places (D-488): a definition, an item of a list, a property
// of a builder call. Two texts compared and three merged by that syntax, so that two neighbours of a
// list and two properties of one call are two places, whatever lines they are on. A comment and a
// type before a place are part of it.
export module omui.lang.ts:places;

import std;

export namespace omui::lang::ts {

// Where in a source. `key` is its address by the syntax ("default/@0/#save/label"): the same in two
// texts for the same place, whatever lines it is on. A place holds the places whose keys begin with
// its own and a "/".
struct SourcePlace {
    std::string key;
    std::string component;   // the id written in the innermost call or object around it, "" none
    std::string inner;       // the items below it that have no id of their own ("text")
    std::string property;    // the property within it (`style.color`), "" the whole
    std::string definition;  // the top-level statement it is in, "" none
    // In words: "`save`.label", "`accent`".
    [[nodiscard]] std::string said() const;
};

struct Bytes {
    std::size_t begin = 0, end = 0;
};

enum class PlaceEdit : std::uint8_t { changed, added, removed, moved };

struct PlaceChange {
    SourcePlace place;  // in `after`; a removed one's, in `before`
    PlaceEdit edit = PlaceEdit::changed;
    std::string before, after;  // its text, lines without their indentation ("" not there)
    Bytes was, is;  // where in `before` and in `after` (not there: none, where it was taken from)
};

// Where `after` differs from `before`, by syntax. None: one of them does not read (compare by
// lines).
[[nodiscard]] std::optional<std::vector<PlaceChange>> place_changes(std::string_view before,
                                                                    std::string_view after);

// The text of the place `key` in `source`, lines without their indentation. None: it is not there,
// or the source does not read.
[[nodiscard]] std::optional<std::string> place_text(std::string_view source, std::string_view key);

struct PlaceConflict {
    SourcePlace place;
    std::string base, mine, theirs;  // "" not there
    std::size_t line = 0;            // where theirs' is in the running text, 0 where it is not
};
struct PlaceMerge {
    std::string text;
    // Where both changed one place otherwise: `running`'s kept there, or mine's (`over`).
    std::vector<PlaceConflict> conflicts;
};
// What `mine` changed from `base`, put into `running`: the rest of `running` as it is. A place with
// an id is one place wherever it stands, so what one moved and another changed are both kept. None:
// one of the three does not read, or what came of them would not.
[[nodiscard]] std::optional<PlaceMerge> merge_places(std::string_view base, std::string_view mine,
                                                     std::string_view running, bool over = false);

}  // namespace omui::lang::ts
