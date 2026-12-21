// mlibs.hash's append-only chain and its verification.
module mlibs.hash.api;

import std;

namespace mlibs::hash {

namespace {

Digest digest_of(std::span<const std::uint8_t> bytes) {
    return Sha256().bytes(bytes).digest();
}

std::span<const std::uint8_t> bytes_of(std::string_view text) {
    return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()};
}

}  // namespace

Digest link_hash(const Digest& previous, std::uint64_t index, const Digest& entry) noexcept {
    Sha256 sha;
    sha.bytes(previous);
    std::array<std::uint8_t, 8> place{};
    for (std::size_t at = 0; at < place.size(); ++at)
        place[at] = static_cast<std::uint8_t>(index >> (8 * at) & 0xffu);
    sha.bytes(place).bytes(entry);
    return sha.digest();
}

std::string hex(const Digest& digest) {
    constexpr std::string_view digits = "0123456789abcdef";
    std::string out;
    out.reserve(digest.size() * 2);
    for (const std::uint8_t byte : digest) {
        out += digits[byte >> 4];
        out += digits[byte & 0x0fu];
    }
    return out;
}

std::optional<Digest> digest_of_hex(std::string_view text) noexcept {
    if (text.size() != 64) return std::nullopt;
    const auto value = [](char digit) -> int {
        if (digit >= '0' && digit <= '9') return digit - '0';
        if (digit >= 'a' && digit <= 'f') return digit - 'a' + 10;
        if (digit >= 'A' && digit <= 'F') return digit - 'A' + 10;
        return -1;
    };
    Digest out{};
    for (std::size_t at = 0; at < out.size(); ++at) {
        const int high = value(text[2 * at]), low = value(text[2 * at + 1]);
        if (high < 0 || low < 0) return std::nullopt;
        out[at] = static_cast<std::uint8_t>(high << 4 | low);
    }
    return out;
}

std::string_view fault_name(Break::Fault fault) noexcept {
    switch (fault) {
        case Break::Fault::altered: return "altered";
        case Break::Fault::reordered: return "reordered";
        case Break::Fault::forged: return "forged";
        case Break::Fault::truncated: return "truncated";
        case Break::Fault::extended: return "extended";
        case Break::Fault::unmatched: return "unmatched";
    }
    return "altered";
}

std::string Break::text() const {
    switch (fault) {
        case Fault::altered:
            return std::format("entry {} is not the one its link was made for: it was changed after it was added "
                               "(take the entries from where they were written, or ask their writer again)",
                               index);
        case Fault::reordered:
            return std::format("the entry or link at {} is in another's place: the record was reordered (keep the "
                               "entries and links in the order they were added)",
                               index);
        case Fault::forged:
            return std::format("link {} does not follow from the one before it: the chain was rewritten from there "
                               "(the links after it cannot be trusted; compare the head with its writer's)",
                               index);
        case Fault::truncated:
            return std::format("the chain ends at {} links where its head counts more, or its last link is not the "
                               "head's: links were taken off the end (fetch the rest from its writer)",
                               index);
        case Fault::extended:
            return std::format("the chain has more links than its head counts ({}): what follows was not in the "
                               "record the head was taken of (verify against a newer head)",
                               index);
        case Fault::unmatched:
            return std::format("{} entries for a different number of links: an entry or a link is missing",
                               index);
    }
    return "the chain does not verify";
}

const Link& Chain::append(std::span<const std::uint8_t> entry) {
    Link link;
    link.index = links_.size();
    link.entry = digest_of(entry);
    link.previous = links_.empty() ? Digest{} : links_.back().hash;
    link.hash = link_hash(link.previous, link.index, link.entry);
    links_.push_back(link);
    return links_.back();
}

const Link& Chain::append(std::string_view entry) {
    return append(bytes_of(entry));
}

Head Chain::head() const noexcept {
    return links_.empty() ? Head{} : Head{links_.size(), links_.back().hash};
}

std::expected<Chain, Break> Chain::resume(std::span<const Link> links) {
    if (auto checked = verify(links); !checked)
        return std::unexpected(checked.error());
    Chain out;
    out.links_.assign(links.begin(), links.end());
    return out;
}

std::expected<Head, Break> verify(std::span<const Link> links, std::optional<Head> head) {
    Digest previous{};
    for (std::size_t at = 0; at < links.size(); ++at) {
        const Link& link = links[at];
        if (link.index != at)
            return std::unexpected(Break{link.index < links.size() ? Break::Fault::reordered : Break::Fault::forged, at});
        if (link.previous != previous || link.hash != link_hash(link.previous, link.index, link.entry))
            return std::unexpected(Break{Break::Fault::forged, at});
        previous = link.hash;
    }
    const Head found = links.empty() ? Head{} : Head{links.size(), links.back().hash};
    if (head) {
        if (found.count < head->count)
            return std::unexpected(Break{Break::Fault::truncated, found.count});
        if (found.count > head->count) {
            // Longer: the head must be one of its links, else the record before it was not this one.
            if (head->count > 0 && links[head->count - 1].hash != head->hash)
                return std::unexpected(Break{Break::Fault::forged, head->count - 1});
            return std::unexpected(Break{Break::Fault::extended, head->count});
        }
        if (found.hash != head->hash)
            return std::unexpected(Break{Break::Fault::truncated, found.count});
    }
    return found;
}

std::expected<Head, Break> verify(std::span<const std::string_view> entries, std::span<const Link> links, std::optional<Head> head) {
    auto checked = verify(links, head);
    if (!checked)
        return checked;
    if (entries.size() != links.size())
        return std::unexpected(Break{Break::Fault::unmatched, entries.size()});
    for (std::size_t at = 0; at < entries.size(); ++at) {
        const Digest entry = digest_of(bytes_of(entries[at]));
        if (entry == links[at].entry)
            continue;
        // Another link's entry: the entries were reordered; no link's: this one was changed.
        const bool elsewhere = std::ranges::any_of(links, [&](const Link& link) { return link.entry == entry; });
        return std::unexpected(Break{elsewhere ? Break::Fault::reordered : Break::Fault::altered, at});
    }
    return checked;
}

}  // namespace mlibs::hash
