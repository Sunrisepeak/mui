// mlibs.text:shaper — the slot a text engine is provided at (D-238; terminal design §9).
//
// A FontCollection keeps its faces, their fonts, the fallback chain and what it could not cover; what a face is —
// its tables, its glyphs and their outlines, how a run of text becomes glyphs — is a shaper's. A program's root
// installs one at `shaper_slot`: HarfBuzz (package mlibs.text.harfbuzz) where pixels are drawn, the cell measure
// (`cells`, below) where text is a terminal's characters. The shaper not installed is not in the program: a
// terminal links no HarfBuzz. A collection made where none is installed has no faces, and says how to install one.
// A shaper is called per face, per font and per paragraph — never per pixel.
export module mlibs.text.api:shaper;

import std;
import mlibs.compose;
import :font;
import :paragraph;
import :shaped;

export namespace mlibs::text {

// ── A face's mathematics: the OpenType MATH table, what a formula's layout reads (design 2026-12-20 §25.2) ──
//
// Values are in the face's design units (FaceInfo::units_per_em); a layout scales them to its size. The constants
// are the table's, in its order (OpenType MATH, MathConstants; HarfBuzz's hb_ot_math_constant_t the same).
enum class MathConstant : std::uint8_t {
    script_percent_scale_down, script_script_percent_scale_down, delimited_sub_formula_min_height,
    display_operator_min_height, math_leading, axis_height, accent_base_height, flattened_accent_base_height,
    subscript_shift_down, subscript_top_max, subscript_baseline_drop_min, superscript_shift_up,
    superscript_shift_up_cramped, superscript_bottom_min, superscript_baseline_drop_max, sub_superscript_gap_min,
    superscript_bottom_max_with_subscript, space_after_script, upper_limit_gap_min, upper_limit_baseline_rise_min,
    lower_limit_gap_min, lower_limit_baseline_drop_min, stack_top_shift_up, stack_top_display_style_shift_up,
    stack_bottom_shift_down, stack_bottom_display_style_shift_down, stack_gap_min, stack_display_style_gap_min,
    stretch_stack_top_shift_up, stretch_stack_bottom_shift_down, stretch_stack_gap_above_min,
    stretch_stack_gap_below_min, fraction_numerator_shift_up, fraction_numerator_display_style_shift_up,
    fraction_denominator_shift_down, fraction_denominator_display_style_shift_down, fraction_numerator_gap_min,
    fraction_num_display_style_gap_min, fraction_rule_thickness, fraction_denominator_gap_min,
    fraction_denom_display_style_gap_min, skewed_fraction_horizontal_gap, skewed_fraction_vertical_gap,
    overbar_vertical_gap, overbar_rule_thickness, overbar_extra_ascender, underbar_vertical_gap,
    underbar_rule_thickness, underbar_extra_descender, radical_vertical_gap, radical_display_style_vertical_gap,
    radical_rule_thickness, radical_extra_ascender, radical_kern_before_degree, radical_kern_after_degree,
    radical_degree_bottom_raise_percent,
};
inline constexpr std::size_t math_constant_count = 56;
// Which corner of a glyph a math kern is at (a script's: top right a superscript's, bottom right a subscript's).
enum class MathCorner : std::uint8_t { top_right, top_left, bottom_right, bottom_left };
// A larger form of a glyph along a direction, and how far it reaches that way.
struct GlyphVariant {
    std::uint32_t glyph = 0;
    std::int32_t  advance = 0;
};
// A piece of a glyph built from parts (a tall brace): its glyph, how much of each end may overlap the next part,
// its full length, and whether it repeats (an extender).
struct GlyphPart {
    std::uint32_t glyph = 0;
    std::int32_t  start_connector = 0, end_connector = 0, full_advance = 0;
    bool          extender = false;
};
struct GlyphAssembly {
    std::int32_t           italic_correction = 0;
    std::vector<GlyphPart> parts;  // bottom to top, or left to right
};

// A glyph's advance and ink in design units, y up: from its origin `left` … `right` across, `bottom` … `top` up.
struct GlyphBox {
    std::int32_t advance = 0;
    std::int32_t left = 0, right = 0, bottom = 0, top = 0;
};

// A face's MATH table as its shaper reads it.
class ShaperMath {
public:
    virtual ~ShaperMath() = default;
    [[nodiscard]] virtual std::int32_t constant(MathConstant which) const = 0;
    [[nodiscard]] virtual std::int32_t italic_correction(std::uint32_t glyph) const = 0;  // 0: none
    // Where an accent over the glyph is centred, from its origin; none: the table says nothing (half its advance).
    [[nodiscard]] virtual std::optional<std::int32_t> top_accent_attachment(std::uint32_t glyph) const = 0;
    [[nodiscard]] virtual bool extended_shape(std::uint32_t glyph) const = 0;
    // The kern at `corner` at `height` (the table's steps of heights and kerns).
    [[nodiscard]] virtual std::int32_t kern(std::uint32_t glyph, MathCorner corner, std::int32_t height) const = 0;
    // The glyph's larger forms (the glyph itself first when the table lists it), vertical or horizontal.
    [[nodiscard]] virtual std::vector<GlyphVariant> variants(std::uint32_t glyph, bool vertical) const = 0;
    // The glyph built from parts; none where it has no assembly that way.
    [[nodiscard]] virtual std::optional<GlyphAssembly> assembly(std::uint32_t glyph, bool vertical) const = 0;
    [[nodiscard]] virtual std::int32_t min_connector_overlap() const = 0;
};

// A face as its shaper holds it: the characters it has, and its file's bytes (read when first needed).
class ShaperFace {
public:
    virtual ~ShaperFace() = default;
    // Its MATH table; none for a face without one, or a shaper that reads none (the cell measure).
    [[nodiscard]] virtual const ShaperMath* math() const { return nullptr; }
    // The glyph it maps a character to (0: none), and a glyph's box at the face's default instance in design units
    // (what a formula's layout stacks); a shaper without glyphs answers none.
    [[nodiscard]] virtual std::uint32_t glyph(char32_t) const { return 0; }
    // The glyph for a character in a script (level 1) or a script's script (2): the face's script-style form (its
    // `ssty` substitution, the optical size TeX's 7 pt and 5 pt fonts give), else the plain one.
    [[nodiscard]] virtual std::uint32_t script_glyph(char32_t code_point, std::uint8_t level) const {
        (void)level;
        return glyph(code_point);
    }
    [[nodiscard]] virtual GlyphBox box(std::uint32_t) const { return {}; }
    [[nodiscard]] virtual bool covers(char32_t code_point) const = 0;
    [[nodiscard]] virtual std::span<const std::uint8_t> bytes() const = 0;
    [[nodiscard]] virtual std::size_t held() const = 0;  // its bytes in memory now: 0 until read
};

// A face at a weight and slant as its shaper holds it: its metrics at a size, and its glyphs as geometry.
class ShaperFont {
public:
    virtual ~ShaperFont() = default;
    [[nodiscard]] virtual Metrics metrics(float size) const = 0;
    [[nodiscard]] virtual GlyphOutline outline(std::uint32_t glyph) const = 0;
    [[nodiscard]] virtual std::vector<ColorLayer> color_layers(std::uint32_t glyph) const = 0;
};

// A face a shaper read: what it is (its names, em, axes, colour) and its object.
struct ShaperFaceMade {
    FaceInfo                    info;
    std::unique_ptr<ShaperFace> face;
};

// The slot's service: a table made when its provider is installed (never at program start).
struct Shaper {
    std::string_view name;
    // A face from a file — described from the few tables that say what it is, its bytes read when first needed —
    // or from bytes; a failure says what is wrong with it.
    std::expected<ShaperFaceMade, std::string> (*file)(const std::filesystem::path& file) = nullptr;
    std::expected<ShaperFaceMade, std::string> (*data)(std::vector<std::uint8_t> data) = nullptr;
    // A font of one of its faces at a weight (within the face's axis) and slant.
    std::unique_ptr<ShaperFont> (*font)(const ShaperFace& face, const FaceInfo& info, float weight, Slant slant) = nullptr;
    // A paragraph's runs (the shaped contract, :shaped), given each byte's bidi level and `shaped.base_level`: its
    // runs in logical order with their glyphs in visual order and metrics, the graphemes with their advances (their
    // words and line breaks are shape()'s), the ellipsis.
    void (*shape)(Paragraph::Shaped& shaped, std::span<const std::uint8_t> level_at) = nullptr;
    // What `add_defaults` adds; null: the default font files in their fallback order (`default_fonts`).
    std::expected<void, std::string> (*defaults)(FontCollection& fonts, const std::filesystem::path& directory) = nullptr;
};

inline constexpr compose::Slot<Shaper> shaper_slot{{
    .id = "mlibs.text.shaper",
    .summary = "how text becomes glyphs: fonts read, measured and shaped (HarfBuzz), or a terminal's character cells",
    .absent = "install a shaper at the program's root: mlibs::text::harfbuzz::install() (package mlibs.text.harfbuzz) where "
              "pixels are drawn, mlibs::text::cells::install() in a terminal (omui::run and the headless host install HarfBuzz)"}};

// The cell measure (terminal design §3 ①): text as a terminal shows it. A grapheme takes the cells it takes in a
// terminal (mlibs::unicode::columns: one, or two for a wide one), a line is a row, whatever the size, font,
// letter spacing or line height asked for; a glyph's id is its code point, a grapheme's code points its glyphs, all
// standing where the grapheme starts, so a cell renderer reads the characters back from the glyphs.
// Nothing has an outline. It depends on nothing beyond this package, so it is in it; a terminal host installs it.
namespace cells {

// The grid in the layout's units (logical pixels): a column's width, a row's height and the baseline's depth in a
// row. The host gives the ratio (D-249); the same numbers go to the cell renderer.
struct Grid {
    float column = 8;
    float row = 16;
    float baseline = 12;
};

// The cell measure: a face it makes measures by the grid of the time it was made (`grid`).
[[nodiscard]] const Shaper& shaper();
// Measures by `grid` from now on, and installs the cell measure at the process's `shaper_slot` (installed already:
// only the grid changes).
std::expected<void, compose::Error> install(Grid grid = {});
// The grid faces made now measure by.
[[nodiscard]] Grid grid() noexcept;

}  // namespace cells

}  // namespace mlibs::text
