// mstudio:layout — the workbench's layout, the kind `workbench@1` (the design 2026-12-20 §8, D-330): its windows, each a
// tree of areas — splits, tab groups, and areas each an editor of some type with its state — and the canvas, the
// workbench's home, with its cards. A layout is data: a project's, and a person's laid over it; its changes are
// the `workbench` catalog's operations.
//
//     // studio.workbench.xdef.ts
//     import { defineWorkbench } from "mstudio/define";
//     export default defineWorkbench({
//       home: "canvas",
//       windows: [{ id: "main", root: { split: "row", sizes: [1, 3, 1], children: [
//         { area: "outline", editor: "outline" },
//         { tabs: [{ area: "preview", editor: "preview" }, { area: "source", editor: "source" }], active: 0 },
//         { area: "properties", editor: "properties" },
//       ] } }],
//       canvas: { cards: [{ id: "bounce", editor: "preview", of: "bounce", x: 0, y: 0, w: 480, h: 320 },
//                         { id: "film", editor: "timeline", of: "film", subject: "timeline", x: 0, y: 360, w: 960, h: 240 }] },
//     });
export module mstudio:layout;

import std;
import mlibs.json;
import :plugin;

export namespace mstudio {

// An area: an editor of a type with its state. Its id is stable: docked, in a tab or detached, it is addressed the same.
struct Area {
    std::string id, editor;
    std::string of;         // what it shows: a node's address, a document ("" its editor's default)
    std::string state;      // its editor's state, as JSON ("" none)
    std::string subject{};  // the designed subject `of` is in ("" none said: the first here that has it)
};

// A node of a window's tree: a split of nodes in a row or a column (`sizes` their shares), a group of areas as tabs,
// or one area.
struct LayoutNode {
    enum class Kind : std::uint8_t { split, tabs, area };
    Kind kind = Kind::area;
    bool row = true;               // split: side by side; false: one above another
    std::vector<double> sizes;     // split: each child's share
    std::vector<LayoutNode> children;
    std::size_t active = 0;        // tabs: the one shown
    Area area;                     // area (and each of tabs' children)
};

struct Window {
    std::string id, title;
    LayoutNode root;
    std::string maximized;  // the area over the whole of it for now, the others kept as they are ("" none)
};

// A card on the canvas: an editor of a type placed in the canvas's space (its units), showing `of`.
struct Card {
    std::string id, editor, of, state;
    double x = 0, y = 0, w = 320, h = 240;
    std::string subject{};  // as an area's
};

struct Canvas {
    std::vector<Card> cards;
    double x = 0, y = 0, zoom = 1;  // the view: the canvas point at the window's top left, and the scale
};

struct Layout {
    std::string home = "canvas";  // what the main window opens on: the canvas, or an area's id
    std::vector<Window> windows;
    Canvas canvas;
};

// Every area of a layout, in order (windows, then depth first).
[[nodiscard]] std::vector<const Area*> areas_of(const Layout& layout);
[[nodiscard]] Area* find_area(Layout& layout, std::string_view id);

// A layout from its snapshot (`{"$format":"workbench@1","workbench":{…}}`) or its declaration.
[[nodiscard]] std::expected<Layout, std::vector<mlibs::json::Problem>> read_layout(std::string_view snapshot, std::string_view file);
[[nodiscard]] std::expected<Layout, std::vector<mlibs::json::Problem>> load_layout(const std::filesystem::path& file);
// A designer's own layout, as an editor's contribution gives it (plugin.cppm): the root of a window.
[[nodiscard]] std::expected<LayoutNode, std::vector<mlibs::json::Problem>> designer_layout(std::string_view node);
// Every area of a node, to change.
void each_area(LayoutNode& node, const std::function<void(Area&)>& tell);
// The layout as its snapshot: what `workbench.layout.get` answers and a file keeps. The same layout, the same bytes.
[[nodiscard]] std::string write_layout(const Layout& layout);

// A person's layout laid over the project's: each member the person's states (`home`, `windows`, `canvas`) replaces
// the project's; `states` (an area's or a card's id → its state) is laid over the areas and cards of the result.
struct Personal {
    std::optional<std::string> home;
    std::optional<std::vector<Window>> windows;
    std::optional<Canvas> canvas;
    std::map<std::string, std::string> states;
    std::map<std::string, std::string> settings;  // `<plugin>.<setting>` → its value as JSON
};
// A `home` the result has no area for is the project's.
[[nodiscard]] Layout overlay(Layout project, const Personal& personal);
// What `layout` has that the project's has not: the members that differ, and of those that do not, the states. So a
// project whose canvas changes shows it to a person who arranged only their windows.
[[nodiscard]] Personal personal_of(const Layout& project, const Layout& layout);
// It as JSON, the members it has alone (none: ""), and read again. Error: what does not read, and where.
[[nodiscard]] std::string write_personal(const Personal& personal);
[[nodiscard]] std::expected<Personal, std::string> read_personal(std::string_view text, std::string_view file);

// What a layout's editors must be: the editor types known (built in, and contributed by enabled plugins). An area or
// card of another type is a problem at its place.
[[nodiscard]] std::vector<mlibs::json::Problem> check_editors(const Layout& layout, std::span<const std::string> editors);

}  // namespace mstudio
