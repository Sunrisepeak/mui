// omui.viewdoc.design:outline — a document as the tree of its nodes, read from its JSON value: each with its address
// word, its kind, the JSON pointer of its value and the list or object that takes what goes inside it.
export module omui.viewdoc.design:outline;

import std;
import meng.agent;
import meng.agent.documents;
import mlibs.json;

namespace omui::viewdoc::design {

struct Item {
    std::string word;  // the last part of its address
    std::string kind;
    std::string label;
    std::string pointer;                // of its value
    std::optional<std::string> inside;  // where what goes inside it goes (none: nothing does)
    std::vector<Item> items;
};

// The document `root` ({"omui", "view" | "component"}) named `stem`.
[[nodiscard]] Item outline(const mlibs::json::Node& root, std::string_view stem);
// The node `inside` a document (its address's words below the stem); none: not there.
[[nodiscard]] const Item* find(const Item& document, std::span<const std::string> inside);
// The same, with what holds it (none: the document itself).
[[nodiscard]] std::pair<const Item*, const Item*> find_held(const Item& document, std::span<const std::string> inside);

// The kinds that are not element types.
[[nodiscard]] bool structural(std::string_view kind) noexcept;
// Whether a kind is an element of a component.
[[nodiscard]] bool is_element(std::string_view kind) noexcept;

// What a change of a designed node is made of (changes.cpp): requests by `file` and `pointer`; none: as it was asked.
[[nodiscard]] std::expected<std::vector<std::string>, std::string> steps(std::string_view verb, const mlibs::json::Node& asked, const mlibs::json::Node& root,
                                                                        std::string_view suffix);

// The kinds of node and the requests that change the structure with them (nodes.cpp); `containers`: the element types
// that hold others.
[[nodiscard]] std::vector<meng::agent::NodeKind> node_kinds(const std::set<std::string, std::less<>>& containers);
// A node's properties, each with the request that sets it (nodes.cpp). `item` is a node of `document`, `root` its value.
[[nodiscard]] std::vector<meng::agent::DesignProperty> node_properties(const meng::agent::documents::Files& files, std::string_view address, const Item& document,
                                                                       const Item& item, const mlibs::json::Node& root);

}  // namespace omui::viewdoc::design
