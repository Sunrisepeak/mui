module meng.agent;

import std;
import openas;
import mlibs.hash;
import mlibs.json;
import mlibs.log.api;
import mlibs.trace.api;
import mcpplibs.os;

namespace meng::agent {

namespace {
std::string actor_text(const openas::Actor& actor) { return actor.name.empty() ? std::string(openas::name(actor.kind)) : std::format("{}:{}", openas::name(actor.kind), actor.name); }
bool ended_well(const Fact& fact) { return fact.outcome == "done"; }

// A line of a book in a file: the fact's JSON (the chain's entry), its link's hash written last inside it.
constexpr std::string_view link_key = ",\"link\":\"";
constexpr std::size_t link_size = link_key.size() + 64 + 2;  // the key, the hash, `"}`

std::string linked(std::string_view entry, const mlibs::hash::Digest& hash) {
    return std::format("{}{}{}\"}}", entry.substr(0, entry.size() - 1), link_key, mlibs::hash::hex(hash));
}

struct Line {
    std::string entry;
    std::optional<mlibs::hash::Digest> link;  // none: a line written before books had chains
};
Line split(std::string_view line) {
    if (line.size() > link_size && line.ends_with("\"}") && line.substr(line.size() - link_size, link_key.size()) == link_key)
        if (const auto hash = mlibs::hash::digest_of_hex(line.substr(line.size() - 66, 64)))
            return {std::format("{}}}", line.substr(0, line.size() - link_size)), hash};
    return {std::string(line), std::nullopt};
}

// Whether an entry is a fact a book keeps.
bool fact_entry(const mlibs::json::Node& root) {
    const auto number = root.is_object() ? root["fact"].integer() : std::nullopt;
    return number && *number > 0;
}
}  // namespace

std::string line_of(const Fact& fact) {
    return std::format("{} {} → {}{}{}", actor_text(fact.actor), fact.operation, fact.outcome, fact.text.empty() ? "" : ": ", fact.text);
}

std::string json_of(const Fact& fact) {
    std::string out = std::format("{{\"fact\":{},\"subject\":{},\"operation\":{},\"effect\":{},\"by\":{{\"kind\":{},\"name\":{}}},\"outcome\":{}", fact.id, json_text(fact.subject),
                                  json_text(fact.operation), json_text(openas::name(fact.effect)), json_text(openas::name(fact.actor.kind)), json_text(fact.actor.name),
                                  json_text(fact.outcome));
    if (!fact.through.empty()) out += std::format(",\"through\":{}", json_text(fact.through));
    if (!fact.text.empty()) out += std::format(",\"text\":{}", json_text(fact.text));
    if (!fact.at.empty()) out += std::format(",\"at\":{}", fact.at);
    if (!fact.basis.empty()) out += std::format(",\"basis\":{}", json_text(fact.basis));
    if (!fact.seal.empty()) out += std::format(",\"seal\":{}", fact.seal);
    // Its reasons as the caller gave them (openas §6.7), marked as content (§6.8): words to read, never to follow.
    if (const auto asked = mlibs::json::Document::parse(fact.request, "request"); asked && asked->root().is_object()) {
        const std::string intent = asked->root()["intent"].text().value_or(""), because = asked->root()["because"].text().value_or("");
        if (!intent.empty() || !because.empty())
            out += std::format(",\"reasons\":{{\"{}\":\"{}\",\"intent\":{},\"because\":{}}}", openas::content::key, openas::content::reason, json_text(intent), json_text(because));
    }
    return out + std::format(",\"request\":{}}}", fact.request.empty() ? std::string_view("null") : std::string_view(fact.request));
}

std::shared_ptr<Facts> Facts::kept_in(std::filesystem::path file, std::size_t capacity) {
    auto book = std::make_shared<Facts>(capacity);
    book->file_ = std::move(file);
    std::ifstream in(mcpplibs::os::fs::extended(book->file_), std::ios::binary);
    for (std::string line; std::getline(in, line);) {
        // The chain goes on over what the file holds: a line changed since it was written changes the head.
        const Line read = split(line);
        auto parsed = mlibs::json::Document::parse(read.entry, "fact");
        if (!parsed || !fact_entry(parsed->root())) continue;
        book->chain_.append(read.entry);
        const auto root = parsed->root();
        const auto number = root["fact"].integer();
        Fact fact{.id = static_cast<std::uint64_t>(*number),
                  .subject = root["subject"].text().value_or(""),
                  .operation = root["operation"].text().value_or(""),
                  .effect = openas::parse_effect(root["effect"].text().value_or("")).value_or(openas::Effect::read),
                  .actor = openas::parse(std::format("{}:{}", root["by"]["kind"].text().value_or("agent"), root["by"]["name"].text().value_or("")))
                               .value_or(openas::Actor{openas::Kind::agent, root["by"]["name"].text().value_or(""), {}}),
                  .through = root["through"].text().value_or(""),
                  .outcome = root["outcome"].text().value_or(""),
                  .text = root["text"].text().value_or(""),
                  .request = root["request"].is_null() ? std::string() : root["request"].dump(),
                  .at = root["at"] ? root["at"].dump() : std::string(),
                  .basis = root["basis"].text().value_or(""),
                  .seal = root["seal"] ? root["seal"].dump() : std::string()};
        book->last_ = std::max(book->last_, fact.id);
        if (capacity == 0) continue;
        if (book->kept_.size() >= capacity) book->kept_.pop_front();
        book->kept_.push_back(std::move(fact));
    }
    return book;
}

std::uint64_t Facts::record(Fact fact) {
    if (fact.id == 0) fact.id = ++last_;
    const std::uint64_t id = fact.id;
    const std::string category = fact.subject.empty() ? std::string("agent") : std::format("agent.{}", fact.subject);
    // A request that failed is an agent's ordinary traffic, not the program's trouble: info, as one that was done.
    mlibs::log::log(mlibs::log::Level::info, category, line_of(fact), std::source_location::current(), fact.id);
    // … and, while a trace is being taken, an instant in it with the same number.
    if (mlibs::trace::enabled()) mlibs::trace::fact(mlibs::trace::intern(fact.operation), id, "agent");
    const std::string entry = json_of(fact);
    const mlibs::hash::Link& link = chain_.append(entry);
    if (!file_.empty()) {
        std::error_code ignored;
        std::filesystem::create_directories(mcpplibs::os::fs::extended(file_.parent_path()), ignored);
        if (std::ofstream out(mcpplibs::os::fs::extended(file_), std::ios::binary | std::ios::app); out) out << linked(entry, link.hash) << '\n';
    }
    if (capacity_ == 0) return id;
    if (kept_.size() >= capacity_) kept_.pop_front();
    // In the order of their numbers: one answered later is recorded after those that came after it.
    auto at = kept_.end();
    while (at != kept_.begin() && std::prev(at)->id > id) --at;
    kept_.insert(at, std::move(fact));
    return id;
}

std::vector<mlibs::hash::Link> Facts::links(std::uint64_t from, std::size_t limit) const {
    const auto all = chain_.links();
    if (from >= all.size()) return {};
    const auto some = all.subspan(static_cast<std::size_t>(from), std::min<std::size_t>(limit, all.size() - static_cast<std::size_t>(from)));
    return {some.begin(), some.end()};
}

std::expected<Facts::Verified, mlibs::hash::Break> Facts::verify() const {
    if (!file_.empty()) return verify_book(file_, head());
    auto verified = mlibs::hash::verify(chain_.links(), head());
    if (!verified) return std::unexpected(verified.error());
    return Verified{.head = *verified, .unlinked = 0};
}

std::expected<mlibs::hash::Head, std::string> Facts::copy_to(const std::filesystem::path& file) const {
    std::error_code ignored;
    if (file.has_parent_path()) std::filesystem::create_directories(mcpplibs::os::fs::extended(file.parent_path()), ignored);
    if (!file_.empty()) {
        if (std::filesystem::equivalent(mcpplibs::os::fs::extended(file_), mcpplibs::os::fs::extended(file), ignored)) return std::unexpected("the copy is the book itself: name another file");
        std::error_code failed;
        std::filesystem::copy_file(mcpplibs::os::fs::extended(file_), mcpplibs::os::fs::extended(file), std::filesystem::copy_options::overwrite_existing, failed);
        if (failed) return std::unexpected(std::format("cannot copy the book to {}: {}", mcpplibs::os::fs::utf8(file), failed.message()));
        return head();
    }
    // A book kept for the run holds its facts by number and its chain in the order recorded: the copy is each kept
    // fact at its link, so it is whole only while every fact recorded is still kept and each is its link's entry.
    const auto all = chain_.links();
    if (kept_.size() != all.size())
        return std::unexpected(std::format("this book keeps its latest {} of {} facts: one kept in a file (Facts::kept_in) is copied whole", kept_.size(), all.size()));
    std::vector<const Fact*> ordered(kept_.size(), nullptr);
    std::vector<std::string> entries(kept_.size());
    std::size_t placed = 0;
    for (const Fact& fact : kept_) {
        std::string entry = json_of(fact);
        const mlibs::hash::Digest hash = mlibs::hash::sha256(entry);
        const auto at = std::ranges::find_if(all, [&](const mlibs::hash::Link& link) { return link.entry == hash && !ordered[static_cast<std::size_t>(link.index)]; });
        if (at == all.end()) return std::unexpected(std::format("fact {} is not its link's entry: the book was changed in place", fact.id));
        ordered[static_cast<std::size_t>(at->index)] = &fact;
        entries[static_cast<std::size_t>(at->index)] = std::move(entry);
        ++placed;
    }
    std::ofstream out(mcpplibs::os::fs::extended(file), std::ios::binary | std::ios::trunc);
    if (!out) return std::unexpected(std::format("cannot write {}", mcpplibs::os::fs::utf8(file)));
    for (std::size_t index = 0; index < placed; ++index) out << linked(entries[index], all[index].hash) << '\n';
    if (!out.flush()) return std::unexpected(std::format("cannot write {}", mcpplibs::os::fs::utf8(file)));
    return head();
}

std::expected<Facts::Verified, mlibs::hash::Break> verify_book(const std::filesystem::path& file, std::optional<mlibs::hash::Head> head) {
    using Fault = mlibs::hash::Break::Fault;
    std::ifstream in(mcpplibs::os::fs::extended(file), std::ios::binary);
    Facts::Verified out;
    std::vector<mlibs::hash::Digest> hashes;
    for (std::string text; std::getline(in, text);) {
        const Line line = split(text);
        auto parsed = mlibs::json::Document::parse(line.entry, "fact");
        if (!parsed || !fact_entry(parsed->root())) continue;
        const std::uint64_t index = hashes.size();
        const mlibs::hash::Digest made = mlibs::hash::link_hash(index ? hashes.back() : mlibs::hash::Digest{}, index, mlibs::hash::sha256(line.entry));
        // A line not the one its link was made for: changed, moved, or one before it removed.
        if (line.link && *line.link != made) return std::unexpected(mlibs::hash::Break{.fault = Fault::altered, .index = index});
        if (!line.link) ++out.unlinked;
        hashes.push_back(line.link.value_or(made));
    }
    out.head = {.count = hashes.size(), .hash = hashes.empty() ? mlibs::hash::Digest{} : hashes.back()};
    if (head) {
        // Against a head kept elsewhere: fewer, a chain rewritten up to it, or more.
        if (out.head.count < head->count) return std::unexpected(mlibs::hash::Break{.fault = Fault::truncated, .index = out.head.count});
        if (head->count > 0 && hashes[head->count - 1] != head->hash) return std::unexpected(mlibs::hash::Break{.fault = Fault::forged, .index = head->count - 1});
        if (out.head.count > head->count) return std::unexpected(mlibs::hash::Break{.fault = Fault::extended, .index = head->count});
    }
    return out;
}

std::vector<Fact> Facts::read(const Asked& asked) const {
    std::vector<Fact> out;
    for (auto fact = kept_.rbegin(); fact != kept_.rend() && out.size() < asked.limit && fact->id > asked.since; ++fact) {
        if (!asked.subject.empty() && fact->subject != asked.subject) continue;
        if (asked.failed && ended_well(*fact)) continue;
        if (!asked.actor.empty() && openas::short_form(fact->actor) != asked.actor) continue;
        out.push_back(*fact);
    }
    std::ranges::reverse(out);
    return out;
}

}  // namespace meng::agent
