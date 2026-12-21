// mlibs.text.math — formulas (feature `math`; design 2026-12-20 §25.2, D-352): a structure tree whose nodes have
// stable addresses, a LaTeX subset read into it, and its layout by the TeXbook's appendix G with the parameters,
// glyph variants and assemblies of the face's OpenType MATH table (read through the shaper's slot).
//
//     auto formula = *mlibs::text::math::parse(R"(\frac{a+b}{\sqrt{x^2+1}})");
//     auto placed  = *mlibs::text::math::layout(formula, *fonts.shaper_face(face), fonts.face(face).units_per_em,
//                                                 {.size = 32});
//     // placed.glyphs, placed.rules: each with the node it draws; placed.nodes: every node's box
//
// A node's address is its place in the tree by role (`1.sup`, `0.num.2`), the same for the same structure
// whatever the text: what a structural morph matches (x^2 → x^3: the exponent's address is `0.sup` in both) and
// what an agent edits. The layout is plain arithmetic in a fixed order: the same formula and face, the same bytes.
export module mlibs.text.math;

import std;
export import mlibs.text;

export namespace mlibs::text::math {

enum class Kind : std::uint8_t { row, atom, fraction, scripts, radical, fenced, operator_, accent, matrix, space };
// TeX's classes of an atom, for the spaces between them (TeXbook ch. 18).
enum class AtomClass : std::uint8_t { ord, op, bin, rel, open, close, punct, inner };
// TeX's styles.
enum class Style : std::uint8_t { display, text, script, script_script };
inline constexpr std::uint32_t no_node = 0xffffffffu;
using NodeId = std::uint32_t;  // FNV-1a of the address

// A table's rule: none, a line, a dashed one (`\hdashline`, `:`), two lines (`\hline\hline`, `||`).
enum class Line : std::uint8_t { none, solid, dashed, double_ };

// How a matrix node is set — every environment is one: a matrix, an array, cases, aligned, gathered, an
// equation. Lengths are in ems of the cells' style.
struct Table {
    std::string          align;        // each column's: 'l', 'c' or 'r'
    std::vector<float>   gaps;         // before each column and after the last (columns + 1)
    std::vector<Line>    verticals;    // the rules at those places (columns + 1)
    std::vector<Line>    horizontals;  // above each row and below the last (rows + 1)
    std::vector<float>   leading;      // the space added below each row (`\\[4pt]`, amsmath's \jot)
    float                stretch = 1;  // \arraystretch: a row is at least 1.2 em by it, 0.7 of it above the baseline
    std::optional<Style> cells;        // the cells' style (none: the table's own)
    bool                 pairs = false;   // aligned's: a right column, then a left one set as if after an ordinary atom
    bool                 tagged = false;  // a tag a row after all the cells (no_node: the row has none)
    bool                 centred = true;  // on the math axis; else on its first row's baseline (a tagged formula)
};

// One node. Its children by role: a row's items in order; a fraction's numerator, denominator; scripts' base,
// subscript, superscript (no_node where absent); a radical's radicand, index; a fence's body; an operator's
// lower and upper limit (or scripts); an accent's base; a matrix's cells, a row after a row, then each row's tag
// where the table is tagged.
struct Node {
    Kind                       kind = Kind::row;
    AtomClass                  atom = AtomClass::ord;
    std::u32string             text;       // an atom's characters, an operator's, an accent's mark; a fence's two delimiters (0: none)
    std::vector<std::uint32_t> children;
    std::uint32_t              parent = no_node;
    std::string                address;    // "" the root; "2", "2.sup", "0.num.1", "0.cell.1.0"
    NodeId                     id = 0;
    std::uint32_t              source_begin = 0, source_end = 0;  // the bytes of the LaTeX it was read from
    bool                       limits = false;  // an operator's scripts above and below it (in display style)
    bool                       grows = false;   // an operator that takes its display size (∑, ∫)
    bool                       upright = false; // letters set upright (\mathrm, \operatorname, a function's name)
    float                      space = 0;       // a space's width, in ems
    std::uint16_t              columns = 0;     // a matrix's
    std::optional<Style>       style;           // a fraction's own (\dfrac display, \tfrac text)
    Table                      table;           // a matrix's
};

struct Formula {
    std::vector<Node> nodes;
    std::uint32_t     root = 0;
    std::string       source;
    [[nodiscard]] const Node* find(std::string_view address) const noexcept;
    [[nodiscard]] const Node* by_id(NodeId id) const noexcept;
};

// Where reading the LaTeX stopped and why: the byte, what was wrong, the way out.
struct ParseError {
    std::size_t at = 0;
    std::string what;
    std::string way;
};
// The subset: letters (math italic), digits, operators and punctuation; ^ _ { }; \frac \dfrac \tfrac, \sqrt[n]{},
// \left \right (and \big…), Greek letters, \sum \prod \int \oint \lim and named functions (\sin \log …), relations
// and binary operators by name (\leq \cdot \times \to \in …), accents (\hat \bar \vec \dot \ddot \tilde \check
// \breve \acute \grave), \mathrm{} \text{} \operatorname{}, spaces (\, \: \; \! \quad \qquad ~), and the
// environments as KaTeX has them: the matrices (matrix pmatrix bmatrix Bmatrix vmatrix Vmatrix, starred with
// [l] [c] [r], smallmatrix), array darray subarray (columns l c r, rules | : ), cases dcases rcases drcases,
// aligned alignedat gathered split, align alignat gather equation (numbered unless starred; \tag{} \tag*{}
// \nonumber \notag), with & \\ \\[length] \cr \hline \hdashline.
[[nodiscard]] std::expected<Formula, ParseError> parse(std::string_view latex);

struct Options {
    float size = 32;              // pixels an em
    Style style = Style::display;
};

// What the layout places, x right and y down from the formula's origin on its baseline, in pixels.
struct GlyphItem {
    NodeId        node = 0;
    std::uint32_t glyph = 0;
    float         x = 0, y = 0;  // the glyph's origin on its baseline
    float         size = 0;      // pixels an em it is drawn at (a script's is smaller)
};
struct RuleItem {
    NodeId node = 0;
    float  x = 0, y = 0, width = 0, height = 0;  // its top left
};
// A node's box: from x across `width`, `ascent` above its baseline at y and `descent` below.
struct NodeBox {
    NodeId node = 0;
    float  x = 0, y = 0, width = 0, ascent = 0, descent = 0;
};
struct Layout {
    std::vector<GlyphItem> glyphs;
    std::vector<RuleItem>  rules;
    std::vector<NodeBox>   nodes;  // in the formula's node order
    float width = 0, ascent = 0, descent = 0;
};
struct LayoutError {
    std::string what;
    std::string way;
    std::string address;  // the node, where one is at fault
};
// `face` from a FontCollection (shaper_face) and its units per em; a face without a MATH table is refused.
[[nodiscard]] std::expected<Layout, LayoutError> layout(const Formula& formula, const ShaperFace& face, std::uint32_t units_per_em,
                                                        Options options = {});

}  // namespace mlibs::text::math
