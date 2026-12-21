// mlibs.hash's chain: a link's hash written out by hand from SHA-256; a chain that verifies with
// its entries and its head; and every way a record can be tampered with found at its place —
// an entry changed, two entries swapped, two links swapped, a link rewritten (and every link after
// it rewritten to match), the end cut off, an entry or a link missing, more than the head counted.
import std;
import mcpplibs.mtest;
import mlibs.hash;

using namespace mcpplibs::mtest;
namespace hash = mlibs::hash;
using Fault = hash::Break::Fault;

namespace {

std::vector<std::string> entries_of(std::size_t count) {
    std::vector<std::string> out;
    for (std::size_t at = 0; at < count; ++at)
        out.push_back(std::format("fact {}: the door at ({}, {}) was opened", at, at * 3, at * 7 % 11));
    return out;
}

hash::Chain chain_of(const std::vector<std::string>& entries) {
    hash::Chain chain;
    for (const auto& entry : entries)
        chain.append(entry);
    return chain;
}

std::vector<std::string_view> views(const std::vector<std::string>& entries) {
    return {entries.begin(), entries.end()};
}

// The fault verification reports, or none.
std::optional<hash::Break> fault_of(const std::vector<std::string>& entries, std::span<const hash::Link> links,
                                    std::optional<hash::Head> head) {
    const auto entry_views = views(entries);
    const auto checked = hash::verify(entry_views, links, head);
    if (checked)
        return std::nullopt;
    return checked.error();
}

bool is(const std::optional<hash::Break>& found, Fault fault, std::uint64_t index) {
    return found && found->fault == fault && found->index == index;
}

}  // namespace

static UTest chains{
    "hash.chain", [] {
        "a link's hash is SHA-256 over the previous hash, the index's eight bytes and the entry's digest"_test = [] {
            hash::Chain chain;
            const auto first = chain.append("one");
            const auto second = chain.append("two");
            std::string bytes(32, '\0');
            bytes += std::string("\0\0\0\0\0\0\0\0", 8);
            const auto one = hash::sha256("one");
            bytes.append(one.begin(), one.end());
            expect(first.hash == hash::sha256(bytes) && first.previous == hash::Digest{} && eq(first.index, std::uint64_t{0}));
            std::string next(first.hash.begin(), first.hash.end());
            next += std::string("\x01\0\0\0\0\0\0\0", 8);
            const auto two = hash::sha256("two");
            next.append(two.begin(), two.end());
            expect(second.hash == hash::sha256(next) && second.previous == first.hash);
            expect(chain.head() == hash::Head{2, second.hash});
            expect(hash::Chain{}.head() == hash::Head{});
        };

        "a chain verifies with its entries and its head; resumed, it goes on as the same chain"_test = [] {
            const auto entries = entries_of(50);
            const auto chain = chain_of(entries);
            const auto checked = hash::verify(views(entries), chain.links(), chain.head());
            expect(checked.has_value() && *checked == chain.head());
            auto resumed = hash::Chain::resume(chain.links());
            expect(resumed.has_value());
            if (!resumed)
                return;
            auto more = entries;
            more.push_back("fact 50: the lights went out");
            resumed->append(more.back());
            expect(resumed->head() == chain_of(more).head()) << "a resumed chain's next link is the one a whole chain gives";
            expect(hash::verify(std::span<const hash::Link>{}, hash::Head{}).has_value()) << "an empty chain, and its head";
        };

        "every kind of tampering found, at its place"_test = [] {
            const auto entries = entries_of(20);
            const auto chain = chain_of(entries);
            const std::vector<hash::Link> links(chain.links().begin(), chain.links().end());
            const auto head = chain.head();

            auto changed = entries;
            changed[7] += " ";
            expect(is(fault_of(changed, links, head), Fault::altered, 7)) << "an entry changed";

            auto swapped = entries;
            std::swap(swapped[3], swapped[12]);
            expect(is(fault_of(swapped, links, head), Fault::reordered, 3)) << "two entries swapped";

            auto shuffled = links;
            std::swap(shuffled[5], shuffled[6]);
            expect(is(fault_of(entries, shuffled, head), Fault::reordered, 5)) << "two links swapped";

            // A link rewritten for another entry, and every link after it made again to match: the
            // links follow one from another, but the head kept by a reader is no longer theirs.
            auto rewritten = entries;
            rewritten[9] = "fact 9: nothing happened";
            const auto forged = chain_of(rewritten);
            expect(hash::verify(views(rewritten), forged.links()).has_value()) << "without a head nothing tells";
            expect(is(fault_of(rewritten, forged.links(), head), Fault::truncated, 20)) << "with the reader's head it does";
            auto edited = links;
            edited[9].entry = hash::sha256(rewritten[9]);
            expect(is(fault_of(rewritten, edited, head), Fault::forged, 9)) << "a link changed alone";

            const auto cut = std::span<const hash::Link>(links).first(15);
            const std::vector<std::string> fewer(entries.begin(), entries.begin() + 15);
            expect(hash::verify(views(fewer), cut).has_value()) << "a cut chain is a chain";
            expect(is(fault_of(fewer, cut, head), Fault::truncated, 15)) << "but not the head's";

            auto longer = entries;
            longer.push_back("fact 20: appended later");
            const auto grown = chain_of(longer);
            expect(is(fault_of(longer, grown.links(), head), Fault::extended, 20)) << "more than the head counts";

            const std::vector<std::string> missing_entry(entries.begin(), entries.end() - 1);
            expect(is(fault_of(missing_entry, links, head), Fault::unmatched, 19)) << "an entry missing";

            for (const auto& found : {fault_of(changed, links, head), fault_of(entries, shuffled, head)})
                if (found)
                    std::println("  {}", found->text());
            expect(!hash::Chain::resume(shuffled).has_value()) << "a chain is not resumed from links out of order";
        };

        "a digest as hex and back: 64 lower-case digits; another length or character is none"_test = [] {
            const hash::Digest digest = hash::sha256("abc");
            const std::string text = hash::hex(digest);
            expect(text == hash::sha256_hex("abc")) << text;
            expect(hash::digest_of_hex(text) == std::optional(digest));
            std::string upper = text;
            std::ranges::transform(upper, upper.begin(), [](char digit) { return static_cast<char>(std::toupper(static_cast<unsigned char>(digit))); });
            expect(hash::digest_of_hex(upper) == std::optional(digest)) << "upper case reads too";
            expect(!hash::digest_of_hex(text.substr(1)).has_value() && !hash::digest_of_hex(text.substr(0, 63) + "g").has_value());
            expect(hash::fault_name(Fault::forged) == "forged" && hash::fault_name(Fault::unmatched) == "unmatched");
        };
    }};
