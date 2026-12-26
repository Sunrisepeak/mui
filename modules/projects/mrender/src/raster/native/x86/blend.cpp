// The compositing loops on x86-64: AVX2 where the processor has it (chosen
// once, at the first call), the scalar reference otherwise.
module;
#include <cpuid.h>
#include <immintrin.h>
module mrender.raster.api;

import std;

namespace mrender::raster {

namespace {

// The pixels [0, count) of eight of a run (count 1…8), through a mask: nothing past them is read or written.
[[gnu::target("avx2")]] inline __m256i first_of_eight(std::int32_t count) noexcept {
    return _mm256_cmpgt_epi32(_mm256_set1_epi32(count), _mm256_setr_epi32(0, 1, 2, 3, 4, 5, 6, 7));
}

// x·y/255 rounded, sixteen 16-bit lanes at once (mul255's integers).
[[gnu::target("avx2")]] inline __m256i mul255_lanes(__m256i x, __m256i y, __m256i bias) noexcept {
    const auto t = _mm256_add_epi16(_mm256_mullo_epi16(x, y), bias);
    return _mm256_srli_epi16(_mm256_add_epi16(t, _mm256_srli_epi16(t, 8)), 8);
}

// Eight pixels over one source: each channel a 16-bit lane, t = d·inv + 128,
// (t + (t >> 8)) >> 8 — mul255 exactly (t stays below 2^16) — plus the
// source, wrapping as the scalar's uint8_t does.
[[gnu::target("avx2")]] inline __m256i over_eight(__m256i pixels, __m256i src, __m256i inv, __m256i bias) noexcept {
    const auto zero = _mm256_setzero_si256();
    const auto low = mul255_lanes(_mm256_unpacklo_epi8(pixels, zero), inv, bias);
    const auto high = mul255_lanes(_mm256_unpackhi_epi8(pixels, zero), inv, bias);
    return _mm256_add_epi8(_mm256_packus_epi16(low, high), src);
}

// A run, eight pixels at a time; the last one to seven through a mask.
[[gnu::target("avx2")]] void over_run_avx2(Rgba8* out, std::int32_t count, Rgba8 source) noexcept {
    const auto inv = _mm256_set1_epi16(static_cast<short>(255 - source.a));
    const auto bias = _mm256_set1_epi16(128);
    const auto src = _mm256_set1_epi32(std::bit_cast<std::int32_t>(source));
    std::int32_t index = 0;
    for (; index + 8 <= count; index += 8) {
        auto* place = reinterpret_cast<__m256i*>(out + index);
        _mm256_storeu_si256(place, over_eight(_mm256_loadu_si256(place), src, inv, bias));
    }
    if (index == count) return;
    auto* place = reinterpret_cast<int*>(out + index);
    const auto mask = first_of_eight(count - index);
    _mm256_maskstore_epi32(place, mask, over_eight(_mm256_maskload_epi32(place, mask), src, inv, bias));
}

// Eight pixels, each channel a 16-bit lane (unpack's order: pixels 0, 1, 4,
// 5 from the low bytes of each 128-bit half, 2, 3, 6, 7 from the high): the
// source scaled by each pixel's coverage (mul255), then over (mul255 of the
// destination by 255 minus the scaled alpha, plus the scaled source) — the
// scalar's integers. `eight`: the coverages, the first in the low byte.
[[gnu::target("avx2")]] inline __m256i over_eight_covered(__m256i pixels, std::uint64_t eight, __m256i source16, __m256i bias) noexcept {
    const auto zero = _mm256_setzero_si256();
    const auto full = _mm256_set1_epi16(255);
    // Each of eight coverages over its pixel's four bytes: 0–3 in the low half, 4–7 in the high.
    const auto spread = _mm256_setr_epi8(0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 6, 6, 6, 6, 7, 7, 7, 7);
    const auto k = _mm256_shuffle_epi8(_mm256_set1_epi64x(static_cast<long long>(eight)), spread);
    const auto scaled_low = mul255_lanes(source16, _mm256_unpacklo_epi8(k, zero), bias);
    const auto scaled_high = mul255_lanes(source16, _mm256_unpackhi_epi8(k, zero), bias);
    // Each pixel's scaled alpha in its four lanes.
    const auto inverse_low = _mm256_sub_epi16(full, _mm256_shufflehi_epi16(_mm256_shufflelo_epi16(scaled_low, 0xFF), 0xFF));
    const auto inverse_high = _mm256_sub_epi16(full, _mm256_shufflehi_epi16(_mm256_shufflelo_epi16(scaled_high, 0xFF), 0xFF));
    const auto low = _mm256_add_epi16(scaled_low, mul255_lanes(_mm256_unpacklo_epi8(pixels, zero), inverse_low, bias));
    const auto high = _mm256_add_epi16(scaled_high, mul255_lanes(_mm256_unpackhi_epi8(pixels, zero), inverse_high, bias));
    return _mm256_packus_epi16(low, high);
}

// A run of varying coverage, eight pixels at a time; the last one to seven
// through a mask (the missing ones covered 0, and neither read nor written).
// `padded`: the coverage readable eight bytes past its last, so the last few
// are read in one load (what lies past them is masked out).
template <bool padded>
[[gnu::target("avx2")]] void over_coverage_avx2(Rgba8* out, std::int32_t count, Rgba8 source, const std::uint8_t* coverage) noexcept {
    const auto bias = _mm256_set1_epi16(128);
    // The source's four channels as 16-bit lanes, a pixel's worth repeated.
    const auto source16 = _mm256_unpacklo_epi8(_mm256_set1_epi32(std::bit_cast<std::int32_t>(source)), _mm256_setzero_si256());
    // A shape's inside, gathered with its edges, is covered whole: there over_run's arithmetic, the
    // same bytes (a coverage of 255 leaves the source as it is) for half the work.
    const auto inv = _mm256_set1_epi16(static_cast<short>(255 - source.a));
    const auto src = _mm256_set1_epi32(std::bit_cast<std::int32_t>(source));
    std::int32_t index = 0;
    for (; index + 8 <= count; index += 8) {
        std::uint64_t eight = 0;
        std::memcpy(&eight, coverage + index, 8);
        auto* place = reinterpret_cast<__m256i*>(out + index);
        const auto pixels = _mm256_loadu_si256(place);
        _mm256_storeu_si256(place, eight == ~std::uint64_t{0} ? over_eight(pixels, src, inv, bias)
                                                              : over_eight_covered(pixels, eight, source16, bias));
    }
    if (index == count) return;
    const std::int32_t left = count - index;
    std::uint64_t eight = 0;
    if constexpr (padded) {
        std::memcpy(&eight, coverage + index, 8);
    } else {
        for (std::int32_t at = 0; at < left; ++at) eight |= static_cast<std::uint64_t>(coverage[index + at]) << (8 * at);
    }
    auto* place = reinterpret_cast<int*>(out + index);
    const auto mask = first_of_eight(left);
    _mm256_maskstore_epi32(place, mask, over_eight_covered(_mm256_maskload_epi32(place, mask), eight, source16, bias));
}

// A row's coverage from its cells (dense_coverage), eight columns at a time:
// the covers' running sum within the eight (two shifts and the low half's last
// carried into the high half), the winding before them added, then the
// reference's integers lane by lane — |sum·512 − area| >> 9, the even-odd fold
// as min(c, 512 − c), at most 255 — packed to eight bytes. Past `count` the
// pairs are zero (the row's slack), so the last eight's sums are the same.
[[gnu::target("avx2")]] std::int32_t dense_coverage_avx2(std::int32_t* cells, std::int32_t count, bool even_odd,
                                                         std::uint8_t* coverage) noexcept {
    const auto zero = _mm256_setzero_si256();
    const auto apart = _mm256_setr_epi32(0, 2, 4, 6, 1, 3, 5, 7);  // a pair's cover to the low half, its area to the high
    const auto last_low = _mm256_set1_epi32(3), last = _mm256_set1_epi32(7);
    const auto most = _mm256_set1_epi32(255), fold = _mm256_set1_epi32(512), wrap = _mm256_set1_epi32(511);
    const auto bytes = _mm256_setr_epi32(0, 4, 0, 4, 0, 4, 0, 4);
    auto winding = zero;
    for (std::int32_t index = 0; index < count; index += 8) {
        auto* place = reinterpret_cast<__m256i*>(cells + 2 * index);
        const auto first = _mm256_permutevar8x32_epi32(_mm256_loadu_si256(place), apart);
        const auto second = _mm256_permutevar8x32_epi32(_mm256_loadu_si256(place + 1), apart);
        _mm256_storeu_si256(place, zero);
        _mm256_storeu_si256(place + 1, zero);
        auto covers = _mm256_permute2x128_si256(first, second, 0x20);
        const auto areas = _mm256_permute2x128_si256(first, second, 0x31);
        covers = _mm256_add_epi32(covers, _mm256_slli_si256(covers, 4));
        covers = _mm256_add_epi32(covers, _mm256_slli_si256(covers, 8));
        covers = _mm256_add_epi32(covers, _mm256_blend_epi32(zero, _mm256_permutevar8x32_epi32(covers, last_low), 0xF0));
        covers = _mm256_add_epi32(covers, winding);
        winding = _mm256_permutevar8x32_epi32(covers, last);
        auto value = _mm256_srli_epi32(_mm256_abs_epi32(_mm256_sub_epi32(_mm256_slli_epi32(covers, 9), areas)), 9);
        if (even_odd) {
            value = _mm256_and_si256(value, wrap);
            value = _mm256_min_epi32(value, _mm256_sub_epi32(fold, value));
        }
        value = _mm256_min_epi32(value, most);
        // Eight 32-bit lanes to eight bytes: each lane's low byte, then the two halves' four together.
        const auto packed = _mm256_packus_epi16(_mm256_packus_epi32(value, value), zero);
        const auto together = _mm256_permutevar8x32_epi32(packed, bytes);
        _mm_storel_epi64(reinterpret_cast<__m128i*>(coverage + index), _mm256_castsi256_si128(together));
    }
    return _mm256_cvtsi256_si32(winding);
}

// The OS saves the AVX registers (XCR0's SSE and AVX state bits).
[[gnu::target("xsave")]] bool avx_state_saved() noexcept { return (_xgetbv(0) & 0x6) == 0x6; }

// AVX2 here: the processor has it (CPUID leaf 7, EBX bit 5) and the OS keeps its
// registers (leaf 1, ECX bit 27: OSXSAVE; then XCR0) — CPUID itself, so no
// runtime library is needed for the question.
bool wide() noexcept {
    static const bool avx2 = [] {
        unsigned eax = 0, ebx = 0, ecx = 0, edx = 0;
        if (!__get_cpuid(1, &eax, &ebx, &ecx, &edx) || (ecx & (1u << 27)) == 0 || !avx_state_saved()) return false;
        if (!__get_cpuid_count(7, 0, &eax, &ebx, &ecx, &edx)) return false;
        return (ebx & (1u << 5)) != 0;
    }();
    return avx2;
}

}  // namespace

void over_run_reference(Rgba8* out, std::int32_t count, Rgba8 source) noexcept {
    for (std::int32_t index = 0; index < count; ++index) out[index] = over_scalar(out[index], source);
}

void over_run(Rgba8* out, std::int32_t count, Rgba8 source) noexcept {
    if (source.a == 255) {
        std::fill_n(out, count, source);
        return;
    }
    if (count > 0 && wide()) over_run_avx2(out, count, source);
    else over_run_reference(out, count, source);
}

void over_coverage_reference(Rgba8* out, std::int32_t count, Rgba8 source, const std::uint8_t* coverage) noexcept {
    for (std::int32_t index = 0; index < count; ++index) out[index] = over_scalar(out[index], scaled_scalar(source, coverage[index]));
}

void over_coverage(Rgba8* out, std::int32_t count, Rgba8 source, const std::uint8_t* coverage) noexcept {
    if (count > 0 && wide()) over_coverage_avx2<false>(out, count, source, coverage);
    else over_coverage_reference(out, count, source, coverage);
}

void over_coverage_padded(Rgba8* out, std::int32_t count, Rgba8 source, const std::uint8_t* coverage) noexcept {
    if (count > 0 && wide()) over_coverage_avx2<true>(out, count, source, coverage);
    else over_coverage_reference(out, count, source, coverage);
}

std::int32_t dense_coverage(std::int32_t* cells, std::int32_t count, bool even_odd, std::uint8_t* coverage) noexcept {
    if (count > 0 && wide()) return dense_coverage_avx2(cells, count, even_odd, coverage);
    return dense_coverage_reference(cells, count, even_odd, coverage);
}

std::string_view blend_path() noexcept { return wide() ? "avx2" : "scalar"; }

}  // namespace mrender::raster
