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

// The kinds of node. A group carries what it changes for its body (a style, a size, a colour, a class, a link);
// an enclosure draws around its body (a box, a background, strikes); an adjustment changes the box its body
// takes (a phantom, smashed, lapped, raised, centred, mirrored); a stack sets a body with marks stretched
// over or under it and labels beyond them (\overbrace, \overset, \xrightarrow); a rule is a filled box; a
// choice is one body a style.
enum class Kind : std::uint8_t {
    row, atom, fraction, scripts, radical, fenced, operator_, accent, matrix, space, group, enclose, adjust, stack, rule, choice
};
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
    float                baseline = 0;    // rows this far apart baseline to baseline at least, or `skip` between
                                          // their ink (smallmatrix's \baselineskip and \lineskip); 0: by struts
    float                skip = 0;
};

// What an enclosure draws (KaTeX's \boxed \fbox \colorbox \fcolorbox \cancel \bcancel \xcancel \sout \angl
// \phase), bits of `Node::notation`.
enum Notation : std::uint8_t {
    frame = 1, background = 2, up_diagonal = 4, down_diagonal = 8, strike = 16, top_line = 32, right_line = 64, phasor = 128
};
// What an adjustment does (`Node::notation` of an adjust node).
enum Adjustment : std::uint8_t {
    hidden = 1,       // drawn not (\phantom)
    no_width = 2,     // \vphantom; a lap's
    no_height = 4,    // \smash, \smash[t]
    no_depth = 8,     // \smash, \smash[b]
    lap_left = 16,    // \llap: its ink left of its place
    lap_centre = 32,  // \clap (with no_width: \rlap is no_width alone)
    centred = 64,     // \vcenter: its middle on the axis
    mirrored = 128,   // \reflectbox
};

// One node. Its children by role: a row's items in order; a fraction's numerator, denominator; scripts' base,
// subscript, superscript (no_node where absent); a radical's radicand, index; a fence's bodies, one before each
// \middle and after the last; an operator's lower and upper limit (or scripts), and its name where it is one made
// of other nodes (\operatorname{arg\,max}); an accent's base; a matrix's cells, a row after a row, then each
// row's tag where the table is tagged; a group's, an enclosure's or an adjustment's body; a stack's body (no_node
// for an arrow alone, \xrightarrow), label over and label under; a choice's display, text, script and
// scriptscript bodies.
struct Node {
    Kind                       kind = Kind::row;
    AtomClass                  atom = AtomClass::ord;
    std::u32string             text;       // an atom's characters, an operator's, an accent's mark; a fence's delimiters (0: none); a
                                           // fraction's two (\binom); a stack's marks: the body's own, over, under (0: none)
    std::vector<std::uint32_t> children;
    std::uint32_t              parent = no_node;
    std::string                address;    // "" the root; "2", "2.sup", "0.num.1", "0.cell.1.0"
    NodeId                     id = 0;
    std::uint32_t              source_begin = 0, source_end = 0;  // the bytes of the LaTeX it was read from
    bool                       limits = false;  // an operator's scripts above and below it (in display style)
    bool                       grows = false;   // an operator that takes its display size (∑, ∫)
    bool                       upright = false; // letters set upright (\mathrm, \operatorname, a function's name)
    bool                       in_text = false; // text (\text …): no script-style forms; a space the face's word space
    float                      space = 0;       // a space's width, in ems
    std::uint16_t              columns = 0;     // a matrix's
    std::optional<Style>       style;           // a fraction's own (\dfrac display, \tfrac text); a group's (\displaystyle)
    Table                      table;           // a matrix's
    float                      height = 0;      // a rule's height, in ems; a sized delimiter's multiple of amsmath's \big size
                                                // (\big 1, \Big 1.5, \bigg 2, \Bigg 2.5 of 1.2 times a parenthesis' height and depth)
    float                      raise = 0;       // a rule's and an adjustment's shift up, in ems
    std::optional<float>       thickness;       // a fraction's rule (none: the face's), an enclosure's lines, in ems
    float                      scale = 1;       // a group's size (\large 1.2, \tiny 0.5)
    std::uint32_t              color = 0;       // a group's text colour, an enclosure's background: RGBA (0: the formula's own)
    std::uint32_t              border = 0;      // an enclosure's lines' colour (0: the text's)
    std::uint8_t               notation = 0;    // an enclosure's Notation bits, an adjustment's Adjustment bits; 1 for an accent
                                                // below its base (\underbrace, \underrightarrow)
    bool                       classed = false; // a group set as one atom of class `atom` (\mathrel{…}, \mathop{…})
    std::string                link;            // a group's link (\href, \url)
    std::vector<std::pair<std::string, std::string>> attributes;  // a group's (\htmlClass, \htmlId, \htmlStyle, \htmlData)
};

struct Formula {
    std::vector<Node> nodes;
    std::uint32_t     root = 0;
    std::string       source;  // the LaTeX read (a MathML's TeX annotation where it has one); the nodes' spans index it
    [[nodiscard]] const Node* find(std::string_view address) const noexcept;
    [[nodiscard]] const Node* by_id(NodeId id) const noexcept;
    // After the tree is built or edited by hand (children set, nodes added): the nodes in the tree's order (the root
    // first, each node before its children, a node no longer in the tree dropped), each one's address, id and parent.
    void renumber();
};

// Where reading the LaTeX stopped and why: the byte, what was wrong, the way out.
struct ParseError {
    std::size_t at = 0;
    std::string what;
    std::string way;
};
// What KaTeX reads (its support table: harfbuzz/tests/coverage_test.cpp counts it): letters, digits, operators and
// Unicode as KaTeX sets them; ^ _ ' { }; its symbols by name (relations, arrows, negations, binary operators, Greek,
// letters, delimiters, dots); \frac \binom \genfrac \cfrac and the infix \over \atop \choose \above; \sqrt[n]{};
// \left \middle \right and \big's four sizes; large operators and named ones (\operatorname*, \limits); accents
// (wide ones too) and \not; the math alphabets (\mathbb \mathcal \mathfrak \boldsymbol …) and text (\text \textbf
// \emph with $…$ inside, escapes, accents, ligatures, \verb); styles, sizes, colours, classes (\mathrel …); stacks
// (\overbrace \overset \xrightarrow …), enclosures (\boxed \colorbox \cancel …), adjustments (\phantom \smash
// \llap \raisebox \vcenter \reflectbox), \rule, spaces (\, \quad \kern \hspace \mskip), \mathchoice, \href and
// \html…; macros (\def \gdef \edef \xdef \newcommand \renewcommand \providecommand \let \futurelet \expandafter)
// and the commands KaTeX defines as macros (\iff \pmod \bra \TeX …); the environments (the matrices, array, cases,
// aligned, gathered, the numbered align gather equation with \tag, CD); \\ for a new line.
[[nodiscard]] std::expected<Formula, ParseError> parse(std::string_view latex);

// MathML Core (W3C, 2023) written from a formula and read into one. Every node is one element (an operator's scripts
// and a stack's marks the elements around it), as MathML Core sets it: <mi> <mn> <mo> <mtext> <mspace> <mrow> <mfrac>
// <msqrt> <mroot> <msub> <msup> <msubsup> <munder> <mover> <munderover> <mstyle> <mpadded> <mphantom> <mtable>; an
// enclosure MathML 3's <menclose>. What MathML Core has no attribute for (a table's columns and rules, a fence, an
// atom's class where its element's default differs, a stack's marks) is in `data-` attributes, which every MathML
// reader keeps and ignores, so the formula read back from what was written is the same tree, node for node, and
// writes the same bytes. A formula from LaTeX carries its source as the TeX annotation (<semantics>).
struct MathmlOptions {
    bool block = true;   // <math display="block">
    bool source = true;  // the formula's LaTeX as <annotation encoding="application/x-tex">
};
[[nodiscard]] std::string to_mathml(const Formula& formula, MathmlOptions options = {});
// MathML (Core, and MathML 3's <menclose>, <mfenced>, <semantics>, <maction>, <merror> as Core reads them) read
// into a formula: letters in <mi> set as TeX sets them (a single one italic unless mathvariant says otherwise), an
// atom's class by its operator's character, a refusal at the byte with the way out. Nodes read from MathML have
// no source span (0, 0).
[[nodiscard]] std::expected<Formula, ParseError> from_mathml(std::string_view mathml);

struct Options {
    float size = 32;              // pixels an em
    Style style = Style::display;
};

// What the layout places, x right and y down from the formula's origin on its baseline, in pixels.
// A colour is RGBA; 0 is the formula's own (no \color around it).
struct GlyphItem {
    NodeId        node = 0;
    std::uint32_t glyph = 0;
    float         x = 0, y = 0;  // the glyph's origin on its baseline
    float         size = 0;      // pixels an em it is drawn at (a script's is smaller)
    std::uint32_t color = 0;
    std::uint32_t mirrored = 0;  // 1: drawn mirrored left to right about its origin (\reflectbox), its ink left of x
};
struct RuleItem {
    NodeId        node = 0;
    float         x = 0, y = 0, width = 0, height = 0;  // a box: its top left and size; a line: its start, `height` thick
    std::uint32_t color = 0;
    std::uint32_t shape = 0;  // 0: a box; 1: a box under the glyphs (a background); 2: a line to (x + width, y + run)
    float         run = 0;    // a line's drop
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

// The reader's tables (tables.cpp), not exported.
namespace mlibs::text::math::tables {

struct Symbol {
    std::string_view    name;
    std::u32string_view text;
    AtomClass           atom;
};
struct Operator {
    std::string_view name;
    char32_t         code;
    bool             limits;  // above and below in display style
    bool             grows;   // to its display size
};
struct Function {
    std::string_view name;
    std::string_view word;    // two words: a thin space between
    bool             limits;
};
struct Accent {
    std::string_view name;
    char32_t         mark;
    bool             wide;
    bool             below = false;   // under its base (\underrightarrow)
    bool             limits = false;  // an operator with limits over it (\overbrace: unicode-math's \mathop{…}\limits)
};
// The math alphabets: normal (math italic letters), upright (\mathrm), italic, bold, bold italic (\boldsymbol),
// double-struck, script (\mathcal, \mathscr), fraktur, sans-serif, monospace.
enum class Font : std::uint8_t { normal, upright, italic, bold, bold_italic, double_struck, script, fraktur, sans, monospace };

const Symbol*   symbol(std::string_view name) noexcept;
std::optional<AtomClass> class_of_code(char32_t code) noexcept;
const Operator* large_operator(std::string_view name) noexcept;
const Operator* large_operator_of(char32_t code) noexcept;  // the first by its character (∫: \int)
const Function* function(std::string_view name) noexcept;
const Accent*   accent(std::string_view name) noexcept;
std::optional<char32_t> text_accent(std::string_view name) noexcept;
std::optional<std::uint32_t> colour(std::string_view name) noexcept;  // RGBA
char32_t        in_font(char32_t code, Font font) noexcept;
char32_t        italic(char32_t letter) noexcept;  // a letter as TeX sets it in math: its math italic form (h: ℎ)
AtomClass       class_of(char32_t code) noexcept;  // a character's class as TeX's math codes give it

}  // namespace mlibs::text::math::tables

// MathML as elements (mathml.cpp): what the writer makes and the reader (native/mathml.cpp, pugixml) reads into
// before either turns it into nodes, so both go through one mapping.
namespace mlibs::text::math::mathml {

struct Element {
    std::string name;
    std::vector<std::pair<std::string, std::string>> attributes;  // in order
    std::string          text;      // a token's content, UTF-8
    std::vector<Element> children;
    std::size_t          offset = 0;  // its `<` in the MathML read
    [[nodiscard]] const std::string* attribute(std::string_view key) const noexcept;
};
// `math` (the root element, its children the formula's) into a formula.
[[nodiscard]] std::expected<Formula, ParseError> formula_of(const Element& math);

}  // namespace mlibs::text::math::mathml
