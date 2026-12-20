// A face's MATH table read from its bytes (OpenType 1.9, the MATH table): what mlibs.text's slot asks of it —
// constants, italic corrections, accent attachments, extended shapes, math kerns, glyph variants and assemblies.
//
// Read here from the table's bytes (hb_face_reference_table) in every build: `Face::math()` is always linked, and
// through hb_ot_math_* it would bring HarfBuzz's MATH code into every program that shapes text, formulas or not (a
// feature adds sources, it does not replace one). With `math`, HarfBuzz keeps its MATH API (the collection's
// `harfbuzz-math`), and tests/math_test.cpp holds every answer here to it, glyph by glyph (design 2026-12-20 §25.2,
// W1). Every offset and count is checked against the table's length: a table that lies answers nothing.
module mlibs.text.harfbuzz;

import std;
import mlibs.text;
import mcpplibs.mwrap.harfbuzz;
import :native;
using namespace mcpplibs::mwrap::harfbuzz::macros;

namespace mlibs::text::harfbuzz {

namespace {

// Big-endian reads within the table; out of it, nothing.
struct Bytes {
    std::span<const std::uint8_t> data;
    [[nodiscard]] bool has(std::size_t at, std::size_t count) const noexcept { return at <= data.size() && count <= data.size() - at; }
    [[nodiscard]] std::optional<std::uint16_t> u16(std::size_t at) const noexcept {
        if (!has(at, 2)) return std::nullopt;
        return static_cast<std::uint16_t>(data[at] << 8 | data[at + 1]);
    }
    [[nodiscard]] std::optional<std::int16_t> i16(std::size_t at) const noexcept {
        const auto value = u16(at);
        if (!value) return std::nullopt;
        return static_cast<std::int16_t>(*value);
    }
    // An Offset16 from `base`, read at `at`; 0 (none) or out of the table: nothing.
    [[nodiscard]] std::optional<std::size_t> offset(std::size_t base, std::size_t at) const noexcept {
        const auto value = u16(at);
        if (!value || *value == 0 || base + *value >= data.size()) return std::nullopt;
        return base + *value;
    }
};

// A coverage table's index of a glyph (format 1: a sorted list; format 2: ranges).
std::optional<std::size_t> coverage_index(const Bytes& table, std::size_t at, std::uint32_t glyph) {
    const auto format = table.u16(at), count = table.u16(at + 2);
    if (!format || !count) return std::nullopt;
    if (*format == 1) {
        std::size_t low = 0, high = *count;
        while (low < high) {
            const std::size_t middle = (low + high) / 2;
            const auto here = table.u16(at + 4 + middle * 2);
            if (!here) return std::nullopt;
            if (*here == glyph) return middle;
            if (*here < glyph) low = middle + 1;
            else high = middle;
        }
        return std::nullopt;
    }
    if (*format == 2) {
        std::size_t low = 0, high = *count;
        while (low < high) {
            const std::size_t middle = (low + high) / 2;
            const std::size_t record = at + 4 + middle * 6;
            const auto start = table.u16(record), end = table.u16(record + 2), first = table.u16(record + 4);
            if (!start || !end || !first) return std::nullopt;
            if (glyph < *start) high = middle;
            else if (glyph > *end) low = middle + 1;
            else return static_cast<std::size_t>(*first) + (glyph - *start);
        }
    }
    return std::nullopt;
}

class Math final : public ShaperMath {
public:
    explicit Math(std::vector<std::uint8_t> table) : table_(std::move(table)) {
        const Bytes bytes{table_};
        constants_ = bytes.offset(0, 4).value_or(0);
        glyph_info_ = bytes.offset(0, 6).value_or(0);
        variants_ = bytes.offset(0, 8).value_or(0);
    }

    [[nodiscard]] std::int32_t constant(MathConstant which) const override {
        if (!constants_) return 0;
        const auto index = static_cast<std::size_t>(which);
        const Bytes bytes{table_};
        // Two percentages, two heights, 51 value records (a value and its device table), a percentage.
        const std::size_t at = index < 4 ? constants_ + index * 2 : index < 55 ? constants_ + 8 + (index - 4) * 4 : constants_ + 8 + 51 * 4;
        if (index == 2 || index == 3) return bytes.u16(at).value_or(0);
        return bytes.i16(at).value_or(0);
    }

    [[nodiscard]] std::int32_t italic_correction(std::uint32_t glyph) const override {
        return value_record(glyph_part(0), glyph).value_or(0);
    }

    [[nodiscard]] std::optional<std::int32_t> top_accent_attachment(std::uint32_t glyph) const override {
        return value_record(glyph_part(2), glyph);
    }

    [[nodiscard]] bool extended_shape(std::uint32_t glyph) const override {
        const std::size_t coverage = glyph_part(4);
        return coverage && coverage_index(Bytes{table_}, coverage, glyph).has_value();
    }

    [[nodiscard]] std::int32_t kern(std::uint32_t glyph, MathCorner corner, std::int32_t height) const override {
        const std::size_t info = glyph_part(6);
        if (!info) return 0;
        const Bytes bytes{table_};
        const auto coverage = bytes.offset(info, info);
        const auto count = bytes.u16(info + 2);
        if (!coverage || !count) return 0;
        const auto index = coverage_index(bytes, *coverage, glyph);
        if (!index || *index >= *count) return 0;
        const auto kern = bytes.offset(info, info + 4 + *index * 8 + static_cast<std::size_t>(corner) * 2);
        if (!kern) return 0;
        const auto heights = bytes.u16(*kern);
        if (!heights) return 0;
        // The first step above `height` (a height equal to a step is above it), else the last.
        std::size_t step = 0;
        while (step < *heights) {
            const auto limit = bytes.i16(*kern + 2 + step * 4);
            if (!limit || height < *limit) break;
            ++step;
        }
        return bytes.i16(*kern + 2 + static_cast<std::size_t>(*heights) * 4 + step * 4).value_or(0);
    }

    [[nodiscard]] std::vector<GlyphVariant> variants(std::uint32_t glyph, bool vertical) const override {
        std::vector<GlyphVariant> out;
        const auto construction = construction_of(glyph, vertical);
        if (!construction) return out;
        const Bytes bytes{table_};
        const auto count = bytes.u16(*construction + 2).value_or(0);
        for (std::size_t index = 0; index < count; ++index) {
            const auto variant = bytes.u16(*construction + 4 + index * 4), advance = bytes.u16(*construction + 6 + index * 4);
            if (!variant || !advance) break;
            out.push_back({*variant, *advance});
        }
        return out;
    }

    [[nodiscard]] std::optional<GlyphAssembly> assembly(std::uint32_t glyph, bool vertical) const override {
        const auto construction = construction_of(glyph, vertical);
        if (!construction) return std::nullopt;
        const Bytes bytes{table_};
        const auto at = bytes.offset(*construction, *construction);
        if (!at) return std::nullopt;
        GlyphAssembly out;
        out.italic_correction = bytes.i16(*at).value_or(0);
        const auto count = bytes.u16(*at + 4).value_or(0);
        for (std::size_t index = 0; index < count; ++index) {
            const std::size_t part = *at + 6 + index * 10;
            const auto id = bytes.u16(part), start = bytes.u16(part + 2), end = bytes.u16(part + 4), full = bytes.u16(part + 6), flags = bytes.u16(part + 8);
            if (!id || !start || !end || !full || !flags) return std::nullopt;
            out.parts.push_back({*id, *start, *end, *full, (*flags & 1) != 0});
        }
        return out;
    }

    [[nodiscard]] std::int32_t min_connector_overlap() const override {
        return variants_ ? Bytes{table_}.u16(variants_).value_or(0) : 0;
    }

private:
    // MathGlyphInfo's sub-table at `field` bytes into it (italics, accents, extended shapes, kerns); 0: none.
    [[nodiscard]] std::size_t glyph_part(std::size_t field) const {
        if (!glyph_info_) return 0;
        return Bytes{table_}.offset(glyph_info_, glyph_info_ + field).value_or(0);
    }
    // A value record of a coverage-indexed list (italic corrections, accent attachments).
    [[nodiscard]] std::optional<std::int32_t> value_record(std::size_t list, std::uint32_t glyph) const {
        if (!list) return std::nullopt;
        const Bytes bytes{table_};
        const auto coverage = bytes.offset(list, list);
        const auto count = bytes.u16(list + 2);
        if (!coverage || !count) return std::nullopt;
        const auto index = coverage_index(bytes, *coverage, glyph);
        if (!index || *index >= *count) return std::nullopt;
        const auto value = bytes.i16(list + 4 + *index * 4);
        if (!value) return std::nullopt;
        return *value;
    }
    // The glyph's construction (its variants and assembly) along a direction.
    [[nodiscard]] std::optional<std::size_t> construction_of(std::uint32_t glyph, bool vertical) const {
        if (!variants_) return std::nullopt;
        const Bytes bytes{table_};
        const auto coverage = bytes.offset(variants_, variants_ + (vertical ? 2 : 4));
        const auto vertical_count = bytes.u16(variants_ + 6), horizontal_count = bytes.u16(variants_ + 8);
        if (!coverage || !vertical_count || !horizontal_count) return std::nullopt;
        const auto index = coverage_index(bytes, *coverage, glyph);
        const std::size_t count = vertical ? *vertical_count : *horizontal_count;
        if (!index || *index >= count) return std::nullopt;
        const std::size_t slot = variants_ + 10 + ((vertical ? 0 : *vertical_count) + *index) * 2;
        return bytes.offset(variants_, slot);
    }

    std::vector<std::uint8_t> table_;
    std::size_t constants_ = 0, glyph_info_ = 0, variants_ = 0;
};

}  // namespace

std::unique_ptr<ShaperMath> read_math(hb_face_t* face) {
    hb_blob_t* blob = hb_face_reference_table(face, HB_TAG('M', 'A', 'T', 'H'));
    unsigned length = 0;
    const char* data = hb_blob_get_data(blob, &length);
    std::unique_ptr<ShaperMath> out;
    if (data && length >= 10) {
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(data);
        out = std::make_unique<Math>(std::vector<std::uint8_t>(bytes, bytes + length));
    }
    hb_blob_destroy(blob);
    return out;
}

const ShaperMath* Face::math() const {
    std::call_once(math_once_, [this] { math_ = read_math(hb()); });
    return math_.get();
}

hb_font_t* Face::plain() const {
    std::call_once(plain_once_, [this] {
        plain_ = hb_font_create(hb());
        const auto em = static_cast<int>(hb_face_get_upem(hb()));
        hb_font_set_scale(plain_, em, em);
    });
    return plain_;
}

std::uint32_t Face::glyph(char32_t code_point) const {
    hb_codepoint_t found = 0;
    return hb_font_get_nominal_glyph(plain(), static_cast<hb_codepoint_t>(code_point), &found) ? found : 0;
}

// The character shaped alone with `ssty` at the level: the face's alternate for it (its first, `.st`, at 1; its
// second, `.sts`, at 2), else the nominal glyph.
std::uint32_t Face::script_glyph(char32_t code_point, std::uint8_t level) const {
    if (level == 0) return glyph(code_point);
    hb_buffer_t* buffer = hb_buffer_create();
    hb_buffer_add_codepoints(buffer, reinterpret_cast<const hb_codepoint_t*>(&code_point), 1, 0, 1);
    hb_buffer_set_direction(buffer, HB_DIRECTION_LTR);
    hb_buffer_set_script(buffer, HB_SCRIPT_MATH);  // `math`: where a math face keeps its `ssty`
    const hb_feature_t script_style{HB_TAG('s', 's', 't', 'y'), level, 0, static_cast<unsigned int>(-1)};
    hb_shape(plain(), buffer, &script_style, 1);
    unsigned int count = 0;
    const hb_glyph_info_t* info = hb_buffer_get_glyph_infos(buffer, &count);
    const std::uint32_t found = count == 1 ? info[0].codepoint : glyph(code_point);
    hb_buffer_destroy(buffer);
    return found;
}

GlyphBox Face::box(std::uint32_t glyph) const {
    hb_glyph_extents_t extents{};
    GlyphBox out;
    out.advance = hb_font_get_glyph_h_advance(plain(), glyph);
    if (hb_font_get_glyph_extents(plain(), glyph, &extents)) {
        out.left = extents.x_bearing, out.right = extents.x_bearing + extents.width;
        out.top = extents.y_bearing, out.bottom = extents.y_bearing + extents.height;  // height is negative: y up
    }
    return out;
}

}  // namespace mlibs::text::harfbuzz
