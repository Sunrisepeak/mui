// mlibs.devtools.docs — the user documents' generated pages (release plan §6.3, RC3.5): the maturity page from every
// package's label (`[package.metadata.openmui] maturity`, D-189) and the experimental page from the experimental
// packages' README sections (target, now, gap, limits, graduation; D-199), in English and Chinese.
export module mlibs.devtools.docs;

import std;

export namespace mlibs::devtools::docs {

struct Package {
    std::string path;   // as the workspace lists it
    std::string name;   // namespace.name
    std::string label;  // stable, preview or experimental
};

// A README's Experimental section: what it says, item by item, and the experimental packages it speaks for.
struct Section {
    std::string readme;                                     // its path from the root
    std::string title;                                      // the README's first heading
    std::vector<std::pair<std::string, std::string>> items;  // "Target", "Now", "Gap", "Limits", "Graduation to preview" … → its text
    std::vector<std::string> packages;
};

struct Inventory {
    std::vector<Package> packages;     // in the workspace's order
    std::vector<Section> experimental;  // in the order of their first package
};

// The project a member belongs to: the directory under modules/projects/, mlibs for modules/{base,gfx,content}, or its
// top directory (examples, showcase, site, tools, mcpp, tests).
std::string project_of(std::string_view path);

// A README's Experimental section (a heading naming Experimental, to the next heading as high), or none.
std::optional<Section> section_of(std::string_view readme);

// Every member's label and every experimental package's section, read from the tree under `root`.
std::expected<Inventory, std::string> read(const std::filesystem::path& root);

// The API reference (D-145: the framework describes itself): every operation catalog and every component contract,
// evaluated from their declarations (mlibs.xdef), never written by hand.
struct Catalog {
    std::string file;       // its declaration, from the root
    std::string product;    // `product` as it says
    std::string doc;
    std::size_t operations = 0;
    std::string reference;  // its generated `<product>.ops.md`, from the root (empty: none found)
};
struct Component {
    std::string file;  // its contract, from the root
    std::string name, role, doc;
    std::vector<std::string> props, actions, events;
};
struct Reference {
    std::vector<Catalog> catalogs;      // by file
    std::vector<Component> components;  // by file, then as the contract lists them
};
std::expected<Reference, std::string> reference_of(const std::filesystem::path& root);

// The pages in a language ("en", "zh").
std::string maturity_page(const Inventory& inventory, std::string_view language);
std::string experimental_page(const Inventory& inventory, std::string_view language);
std::string reference_page(const Reference& reference, std::string_view language);

}  // namespace mlibs::devtools::docs
