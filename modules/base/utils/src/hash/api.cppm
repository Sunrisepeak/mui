// mlibs.hash.api — FNV-1a, once for the whole repository.
//
//     mlibs::hash::Fnv1a h;
//     h.text("frame").u64(17).f32(0.5f);
//     std::println("{}", h.hex());                    // what a test pins
//     const auto key = mlibs::hash::fnv1a(path);         // a stable key from a name
//
// FNV-1a over bytes (offset basis 0xcbf29ce484222325, prime 0x100000001b3) is
// what every pinned hash in openmui is: the same value on every platform and
// compiler. Numbers go in as their little-endian bytes, so a hash does not
// depend on the machine's byte order. Two other ways are kept apart by name:
// word() folds a whole value in with one multiply (quicker, for in-memory
// keys: not FNV-1a of its bytes), object() hashes an object's own bytes (its
// padding too: for types without any).
export module mlibs.hash.api;

import std;

export namespace mlibs::hash {

class Fnv1a {
public:
    static constexpr std::uint64_t offset = 0xcbf29ce484222325ull;
    static constexpr std::uint64_t prime = 0x100000001b3ull;

    constexpr Fnv1a() noexcept = default;
    // Going on from a value (another hash, a seed).
    constexpr explicit Fnv1a(std::uint64_t start) noexcept : h_(start) {}

    constexpr Fnv1a& byte(std::uint8_t b) noexcept {
        h_ = (h_ ^ b) * prime;
        return *this;
    }
    constexpr Fnv1a& bytes(std::span<const std::uint8_t> b) noexcept {
        for (const std::uint8_t x : b) byte(x);
        return *this;
    }
    Fnv1a& bytes(std::span<const std::byte> b) noexcept {
        for (const std::byte x : b) byte(static_cast<std::uint8_t>(x));
        return *this;
    }
    // A string's bytes (no length, no end: add byte() or str() to keep "ab", "c" apart from "a", "bc").
    constexpr Fnv1a& text(std::string_view s) noexcept {
        for (const char c : s) byte(static_cast<std::uint8_t>(c));
        return *this;
    }
    // A string's bytes and its length: one string of a sequence of them.
    constexpr Fnv1a& str(std::string_view s) noexcept { return text(s).u64(s.size()); }
    // A value's low `count` bytes, least significant first.
    constexpr Fnv1a& le(std::uint64_t v, int count = 8) noexcept {
        for (int i = 0; i < count; ++i) byte(static_cast<std::uint8_t>((v >> (8 * i)) & 0xffu));
        return *this;
    }
    constexpr Fnv1a& u64(std::uint64_t v) noexcept { return le(v, 8); }
    constexpr Fnv1a& i64(std::int64_t v) noexcept { return le(static_cast<std::uint64_t>(v), 8); }
    constexpr Fnv1a& f64(double v) noexcept { return u64(std::bit_cast<std::uint64_t>(v)); }
    // A float's bits, widened to eight bytes.
    constexpr Fnv1a& f32(float v) noexcept { return u64(std::bit_cast<std::uint32_t>(v)); }
    // A whole value folded in at once, one multiply: quicker, and not the
    // FNV-1a of its bytes (a key kept in memory, a running checksum).
    constexpr Fnv1a& word(std::uint64_t v) noexcept {
        h_ = (h_ ^ v) * prime;
        return *this;
    }
    // An object's own bytes, padding and all: for types that have none.
    template <class T>
        requires std::is_trivially_copyable_v<T>
    Fnv1a& object(const T& v) noexcept {
        return bytes(std::as_bytes(std::span(&v, 1)));
    }

    [[nodiscard]] constexpr std::uint64_t value() const noexcept { return h_; }
    // Sixteen hex digits, as tests print and pin it.
    [[nodiscard]] std::string hex() const;

private:
    std::uint64_t h_ = offset;
};

// FNV-1a 64 of bytes or a string.
[[nodiscard]] constexpr std::uint64_t fnv1a(std::string_view s) noexcept { return Fnv1a().text(s).value(); }
[[nodiscard]] inline std::uint64_t fnv1a(std::span<const std::byte> b) noexcept { return Fnv1a().bytes(b).value(); }

// FNV-1a 32 (offset basis 2166136261, prime 16777619): short generated ids.
class Fnv1a32 {
public:
    static constexpr std::uint32_t offset = 2166136261u;
    static constexpr std::uint32_t prime = 16777619u;
    constexpr Fnv1a32& byte(std::uint8_t b) noexcept {
        h_ = (h_ ^ b) * prime;
        return *this;
    }
    constexpr Fnv1a32& text(std::string_view s) noexcept {
        for (const char c : s) byte(static_cast<std::uint8_t>(c));
        return *this;
    }
    [[nodiscard]] constexpr std::uint32_t value() const noexcept { return h_; }

private:
    std::uint32_t h_ = offset;
};
[[nodiscard]] constexpr std::uint32_t fnv1a32(std::string_view s) noexcept { return Fnv1a32().text(s).value(); }

// The reference vectors (FNV's own test suite): checked at compile time.
static_assert(fnv1a("") == 0xcbf29ce484222325ull && fnv1a("a") == 0xaf63dc4c8601ec8cull && fnv1a("foobar") == 0x85944171f73967e8ull);
static_assert(fnv1a32("") == 2166136261u && fnv1a32("a") == 0xe40c292cu && fnv1a32("foobar") == 0xbf9cf968u);

// SHA-256 (FIPS 180-4) and SHA-1 (FIPS 180-1, RFC 3174), for digests other tools compare with: a file's
// `sha256sum`, a release's checksums, a probe's record of the sources it compiled, a picture's digest in a
// report, a WebSocket handshake's accept key (RFC 6455 names SHA-1). Integrity and identity only, nothing here
// is for secrets; not the determinism hash (FNV-1a above is that). Sha256 takes its input in pieces.
class Sha256 {
public:
    Sha256() noexcept;
    Sha256& bytes(std::span<const std::uint8_t> data) noexcept;
    Sha256& text(std::string_view data) noexcept;
    // The digest; the object is then spent (start a new one for more).
    [[nodiscard]] std::array<std::uint8_t, 32> digest() noexcept;
    // The digest in lower-case hexadecimal, as sha256sum prints it.
    [[nodiscard]] std::string hex() noexcept;

private:
    void block(const std::uint8_t* chunk) noexcept;
    std::array<std::uint32_t, 8> state_;
    std::array<std::uint8_t, 64> pending_{};
    std::size_t pending_size_ = 0;
    std::uint64_t length_ = 0;  // bytes taken
};

[[nodiscard]] std::array<std::uint8_t, 32> sha256(std::string_view bytes);
[[nodiscard]] std::array<std::uint8_t, 20> sha1(std::string_view bytes);
// Lower-case hex, as sha256sum prints it.
[[nodiscard]] std::string sha256_hex(std::string_view bytes);

// An append-only chain: each entry's link holds the SHA-256 of the link before it, its own place
// and the entry's digest, so a record that only grows can show it only grew. Domain-free: bytes in,
// links out (a fact book, an asset manifest, a train's record keep their entries as they like).
//
//     mlibs::hash::Chain chain;
//     chain.append(first), chain.append(second);
//     const auto head = chain.head();                     // count and hash: what a party keeps, signed
//     auto checked = mlibs::hash::verify(entries, chain.links(), head);
//     if (!checked) report(checked.error().text());       // "entry 1 is not the one its link was made for …"
//
// A link's hash is SHA-256 over the previous link's hash (32 zero bytes before the first), the
// index as eight little-endian bytes and the entry's SHA-256: link_hash.
using Digest = std::array<std::uint8_t, 32>;

struct Link {
    std::uint64_t index = 0;
    Digest entry{};     // the entry's SHA-256
    Digest previous{};  // the link before's hash (zero before the first)
    Digest hash{};      // link_hash(previous, index, entry)
    // Written out (GCC 16's modules fail on a defaulted friend comparison here).
    friend bool operator==(const Link& left, const Link& right) noexcept {
        return left.index == right.index && left.entry == right.entry && left.previous == right.previous && left.hash == right.hash;
    }
};

// What a chain has come to: its length and its last link's hash (zero for none). What a reader
// keeps (signed by whoever wrote it) to find later that nothing was taken off the end.
struct Head {
    std::uint64_t count = 0;
    Digest hash{};
    friend bool operator==(const Head& left, const Head& right) noexcept {
        return left.count == right.count && left.hash == right.hash;
    }
};

[[nodiscard]] Digest link_hash(const Digest& previous, std::uint64_t index, const Digest& entry) noexcept;
// A digest as 64 lower-case hex digits, and back (another length or character: none) — how a record
// that is text keeps a link or a head.
[[nodiscard]] std::string hex(const Digest& digest);
[[nodiscard]] std::optional<Digest> digest_of_hex(std::string_view text) noexcept;

// What verification found, at the first place it went wrong.
struct Break {
    enum class Fault : std::uint8_t {
        altered,    // an entry is not the one its link was made for
        reordered,  // an entry or a link is in another's place
        forged,     // a link does not follow from the one before it (its previous or hash is wrong)
        truncated,  // fewer links than the head counts, or the last one not the head's
        extended,   // more links than the head counts
        unmatched,  // the entries and the links differ in number
    };
    Fault fault = Fault::altered;
    std::uint64_t index = 0;
    [[nodiscard]] std::string text() const;
};
// A fault's word, as a record writes it: "altered", "reordered", "forged", "truncated", "extended", "unmatched".
[[nodiscard]] std::string_view fault_name(Break::Fault fault) noexcept;

class Chain {
public:
    // Adds an entry: its link, made from the last one's hash.
    const Link& append(std::string_view entry);
    const Link& append(std::span<const std::uint8_t> entry);
    [[nodiscard]] Head head() const noexcept;
    [[nodiscard]] std::span<const Link> links() const noexcept { return links_; }
    // A chain carried on from links kept elsewhere: refused unless they follow one from another.
    [[nodiscard]] static std::expected<Chain, Break> resume(std::span<const Link> links);

private:
    std::vector<Link> links_;
};

// The links alone: each follows from the one before, in order; and, with `head`, they come to it.
[[nodiscard]] std::expected<Head, Break> verify(std::span<const Link> links, std::optional<Head> head = std::nullopt);
// The entries against their links as well: each entry the one its link was made for.
[[nodiscard]] std::expected<Head, Break> verify(std::span<const std::string_view> entries, std::span<const Link> links,
                                                std::optional<Head> head = std::nullopt);

}  // namespace mlibs::hash
