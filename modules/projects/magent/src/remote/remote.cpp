// meng.agent.remote (remote.cppm): the authority's server, its subject, and a participant's session over a Noise
// channel whose keys are the parties' identities.
module meng.agent.remote;

import std;
import meng.agent;
import meng.agent.control;
import mlibs.http;
import mlibs.crypto;
import mlibs.crypto.noise;
import mlibs.base64;
import mlibs.hash;
import mlibs.json;
import mlibs.log;
import mcpplibs.os;

namespace meng::agent::remote {

namespace crypto = mlibs::crypto;
namespace noise = mlibs::crypto::noise;
using namespace std::chrono_literals;

namespace {

constexpr mlibs::log::Log remote_log{"agent.remote"};

// What of one participant waits for the owner at most, and how long one turn of serving lasts.
constexpr std::size_t most_requests = 256, most_waiting = 8u << 20;
constexpr std::chrono::milliseconds longest_turn{8};
// The operations that change who may do what: the owner's, the host's, and a participant's whose grant names them.
constexpr std::array<std::string_view, 4> owners_operations{"authority.invite", "authority.revoke", "authority.policy.set", "authority.handoff"};

std::span<const std::uint8_t> bytes_of(std::string_view text) { return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()}; }
std::string_view text_of(std::span<const std::uint8_t> bytes) { return {reinterpret_cast<const char*>(bytes.data()), bytes.size()}; }

// A message of any length over a channel whose own hold 64 KiB: sent in pieces, each beginning with whether more follow
// (`+`) or it is the last (`.`), sealed and authentic one by one and in order; put together again by who opens them.
constexpr std::size_t piece_bytes = noise::max_message - 16 - 1, longest_message = std::size_t{64} << 20;
template <class Channel>
bool send_sealed(noise::Transport& transport, Channel& channel, std::string_view message) {
    std::string piece;
    do {
        const std::string_view part = message.substr(0, piece_bytes);
        message.remove_prefix(part.size());
        piece = message.empty() ? '.' : '+';
        piece += part;
        const auto sealed = transport.seal(bytes_of(piece));
        if (!sealed || !channel.send(text_of(*sealed), true)) return false;
    } while (!message.empty());
    return true;
}
class Pieces {
public:
    // What arrived, opened: the message it ends, or nothing while more follow. Error: not authentic, or too long.
    std::expected<std::optional<std::string>, std::string> take(noise::Transport& transport, std::string_view arrived) {
        const auto opened = transport.open(bytes_of(arrived));
        if (!opened || opened->empty()) return std::unexpected(std::string("a message was not authentic"));
        const std::string_view piece = text_of(*opened);
        held_ += piece.substr(1);
        if (held_.size() > longest_message) return std::unexpected(std::format("a message is longer than {} MiB", longest_message >> 20));
        if (piece.front() == '+') return std::nullopt;
        return std::exchange(held_, {});
    }

private:
    std::string held_;
};

// One handshake message received, binary, within `patience`.
std::expected<std::string, std::string> receive_binary(mlibs::http::Socket& socket, std::chrono::milliseconds patience) {
    auto got = socket.receive(patience);
    if (!got) return std::unexpected(got.error());
    if (!*got) {
        if (const auto closed = socket.closed()) return std::unexpected(closed->reason.empty() ? std::format("closed ({})", closed->code) : closed->reason);
        return std::unexpected(std::string("no answer in time"));
    }
    return std::move((*got)->data);
}

// A record that ends an answer: its `result`.
bool ends_answer(std::string_view record) { return record.starts_with(R"({"kind":"result")") || record.contains(R"("kind":"result")"); }

// What a request's signature covers: the handshake's hash, the request's number (8 bytes, big-endian) and the
// SHA-256 of its line.
std::vector<std::uint8_t> signed_bytes(std::span<const std::uint8_t> binding, std::uint64_t seq, std::span<const std::uint8_t> digest) {
    std::vector<std::uint8_t> out(binding.begin(), binding.end());
    for (int shift = 56; shift >= 0; shift -= 8) out.push_back(static_cast<std::uint8_t>(seq >> shift));
    out.insert(out.end(), digest.begin(), digest.end());
    return out;
}

// A line as JSON writes it — what is signed and what the book keeps — or as it is when it is no JSON.
std::string canonical(std::string_view line) {
    auto parsed = mlibs::json::Document::parse(line, "request");
    return parsed ? parsed->root().dump() : std::string(line);
}

// An invitation's number: 16 random bytes. A one-time code: 8, as four groups of four hex digits.
std::string new_number() { return crypto::to_hex(crypto::random(16)); }
std::string new_code() {
    const std::string digits = crypto::to_hex(crypto::random(8));
    return std::format("{}-{}-{}-{}", digits.substr(0, 4), digits.substr(4, 4), digits.substr(8, 4), digits.substr(12, 4));
}

std::string short_key(const crypto::PublicKey& key) { return key.hex().substr(0, 16); }

// A text member of a JSON object, or what is wrong.
std::expected<std::string, std::string> text_member(mlibs::json::Node object, std::string_view name) {
    const auto value = object[name].text();
    if (!value) return std::unexpected(std::format("{}/{}: a string", object.pointer(), name));
    return *value;
}

// Whether `inner` grants no more than `outer` (openas §5): no higher effect, operations its patterns cover — the owner's
// by their names, as they are granted —, places its places hold, an end no later.
bool within(const openas::Grant& inner, const openas::Grant& outer) {
    if (static_cast<int>(inner.effect) > static_cast<int>(outer.effect)) return false;
    if (inner.scope.empty()) return false;
    for (const std::string& pattern : inner.scope) {
        if (pattern.starts_with('!')) continue;
        const bool owners = std::ranges::contains(owners_operations, pattern);
        if (!std::ranges::any_of(outer.scope, [&](const std::string& held) { return owners ? held == pattern : control::covers(held, pattern); })) return false;
    }
    if (!outer.places.empty()) {
        if (inner.places.empty()) return false;
        for (const std::string& place : inner.places)
            if (!control::holds(outer.places, place)) return false;
    }
    if (outer.until && (!inner.until || *inner.until > *outer.until)) return false;
    return !inner.answers || (outer.answers && (*outer.answers == "*" || *outer.answers == *inner.answers));
}

// A participant's layer with the owner's operations left out, but those it names: changing who may do what is
// granted by name, never by a wildcard. A list that lets in nothing stays so.
control::Restrictions narrowed(control::Restrictions restrictions) {
    if (restrictions.operations && restrictions.operations->empty()) return restrictions;
    std::vector<std::string> operations = restrictions.operations.value_or(std::vector<std::string>{"*"});
    for (const std::string_view operation : owners_operations)
        if (std::ranges::find(operations, operation) == operations.end()) operations.push_back(std::format("!{}", operation));
    restrictions.operations = std::move(operations);
    return restrictions;
}

}  // namespace

// --- invitations and trust ---

std::string Invitation::signed_text() const {
    return std::format("invitation@1\n{}\n{}\n{}\n{}\n{}\n{}\n{}\n{}", number, authority.hex(), workspace, at, target, openas::format(grant), to ? to->hex() : std::string(), code);
}

std::string Invitation::json() const {
    std::string out = std::format(R"({{"$format":"invitation@1","invitation":{{"number":{},"authority":{},"workspace":{},"at":{},"target":{},"grant":{})", json_text(number),
                                  json_text(authority.hex()), json_text(workspace), json_text(at), json_text(target), json_text(openas::format(grant)));
    if (to) out += std::format(R"(,"to":{})", json_text(to->hex()));
    if (!code.empty()) out += std::format(R"(,"code":{})", json_text(code));
    return out + std::format(R"(,"signature":{}}}}})", json_text(signature.hex()));
}

std::string Invitation::copy_name() const { return std::format("{}-{}", authority.hex().substr(0, 16), workspace.substr(0, 16)); }

std::expected<Invitation, std::string> read_invitation(std::string_view json) {
    auto parsed = mlibs::json::Document::parse(json, "invitation");
    if (!parsed) return std::unexpected(parsed.error().text());
    const auto root = parsed->root();
    if (root["$format"].text().value_or("") != "invitation@1") return std::unexpected(std::string("/$format: an invitation is `invitation@1`"));
    const auto body = root["invitation"];
    if (!body.is_object()) return std::unexpected(std::string("/invitation: an object"));
    Invitation invitation;
    auto number = text_member(body, "number");
    auto authority = text_member(body, "authority");
    auto workspace = text_member(body, "workspace");
    auto at = text_member(body, "at");
    auto grant = text_member(body, "grant");
    auto signature = text_member(body, "signature");
    for (const auto* field : {&number, &authority, &workspace, &at, &grant, &signature})
        if (!*field) return std::unexpected(field->error());
    invitation.number = *number;
    // A number, as a number is written: it names a directory (`copy_name`).
    if (workspace->size() != 32 || workspace->find_first_not_of("0123456789abcdef") != std::string::npos)
        return std::unexpected(std::format("/invitation/workspace: `{}` is not 16 bytes in hex", *workspace));
    invitation.workspace = *workspace;
    invitation.at = *at;
    invitation.target = body["target"].text().value_or("/agent");
    invitation.code = body["code"].text().value_or("");
    auto key = crypto::PublicKey::from_hex(*authority);
    if (!key) return std::unexpected(std::format("/invitation/authority: {}", key.error().text()));
    invitation.authority = *key;
    auto read_grant = openas::parse_grant(*grant);
    if (!read_grant) return std::unexpected(std::format("/invitation/grant: `{}` is no grant as openas writes one", *grant));
    invitation.grant = std::move(*read_grant);
    if (const auto to = body["to"].text()) {
        auto for_key = crypto::PublicKey::from_hex(*to);
        if (!for_key) return std::unexpected(std::format("/invitation/to: {}", for_key.error().text()));
        invitation.to = *for_key;
    }
    if (!invitation.to && invitation.code.empty()) return std::unexpected(std::string("/invitation: one for a key (`to`) or for whoever holds its code (`code`)"));
    auto signed_with = crypto::Signature::from_hex(*signature);
    if (!signed_with) return std::unexpected(std::format("/invitation/signature: {}", signed_with.error().text()));
    invitation.signature = *signed_with;
    return invitation;
}

std::string Trust::json() const {
    std::string out = std::format(R"({{"$format":"trust@1","trust":{{"workspace":{},"bound":{{)", json_text(workspace));
    bool first = true;
    for (const auto& [number, key] : bound) {
        out += std::format("{}{}:{}", first ? "" : ",", json_text(number), json_text(key.hex()));
        first = false;
    }
    out += R"(},"revoked":[)";
    for (std::size_t index = 0; index < revoked.size(); ++index) out += std::format("{}{}", index ? "," : "", json_text(revoked[index].hex()));
    out += R"(],"withdrawn":[)";
    for (std::size_t index = 0; index < withdrawn.size(); ++index) out += std::format("{}{}", index ? "," : "", json_text(withdrawn[index]));
    out += R"(],"invited_by":{)";
    first = true;
    for (const auto& [number, inviter] : invited_by) {
        out += std::format(R"({}{}:{{"by":{},"invitation":{},"key":{}}})", first ? "" : ",", json_text(number), json_text(inviter.by), json_text(inviter.invitation), json_text(inviter.key.hex()));
        first = false;
    }
    return out + "}}}";
}

std::expected<Trust, std::string> read_trust(std::string_view json) {
    auto parsed = mlibs::json::Document::parse(json, "trust");
    if (!parsed) return std::unexpected(parsed.error().text());
    const auto root = parsed->root();
    if (root["$format"].text().value_or("") != "trust@1") return std::unexpected(std::string("/$format: an authority's trust is `trust@1`"));
    const auto body = root["trust"];
    Trust trust;
    trust.workspace = body["workspace"].text().value_or("");
    for (const auto& [number, key] : body["bound"].members()) {
        auto read = crypto::PublicKey::from_hex(key.text().value_or(""));
        if (!read) return std::unexpected(std::format("{}: {}", key.pointer(), read.error().text()));
        trust.bound.emplace(number, *read);
    }
    for (const auto& key : body["revoked"].items()) {
        auto read = crypto::PublicKey::from_hex(key.text().value_or(""));
        if (!read) return std::unexpected(std::format("{}: {}", key.pointer(), read.error().text()));
        trust.revoked.push_back(*read);
    }
    for (const auto& number : body["withdrawn"].items()) trust.withdrawn.push_back(number.text().value_or(""));
    for (const auto& [number, inviter] : body["invited_by"].members()) {
        auto read = crypto::PublicKey::from_hex(inviter["key"].text().value_or(""));
        if (!read) return std::unexpected(std::format("{}/key: {}", inviter.pointer(), read.error().text()));
        trust.invited_by.emplace(number, Trust::Inviter{.by = inviter["by"].text().value_or(""), .invitation = inviter["invitation"].text().value_or(""), .key = *read});
    }
    return trust;
}

std::string SignedHead::signed_text() const { return std::format("facts-head@1\n{}\n{}", head.count, mlibs::hash::hex(head.hash)); }

std::string SignedHead::json() const {
    return std::format(R"({{"count":{},"hash":{},"authority":{},"signature":{}}})", head.count, json_text(mlibs::hash::hex(head.hash)), json_text(authority.hex()),
                       json_text(signature.hex()));
}

std::expected<SignedHead, std::string> read_head(std::string_view json) {
    auto parsed = mlibs::json::Document::parse(json, "head");
    if (!parsed || !parsed->root().is_object()) return std::unexpected(std::string("a signed head is a JSON object {count, hash, authority, signature}"));
    const auto root = parsed->root();
    const auto count = root["count"].integer();
    const auto hash = mlibs::hash::digest_of_hex(root["hash"].text().value_or(""));
    auto authority = crypto::PublicKey::from_hex(root["authority"].text().value_or(""));
    auto signature = crypto::Signature::from_hex(root["signature"].text().value_or(""));
    if (!count || *count < 0 || !hash || !authority || !signature) return std::unexpected(std::string("a signed head has `count`, `hash`, `authority` and `signature`"));
    return SignedHead{.head = {.count = static_cast<std::uint64_t>(*count), .hash = *hash}, .authority = *authority, .signature = *signature};
}

std::string Handoff::owner_text() const {
    return std::format("handoff-owner@1\n{}\n{}\n{}\n{}\n{}", from.hex(), to.hex(), at, target, owner.hex());
}

std::string Handoff::signed_text() const {
    return std::format("handoff@1\n{}\n{}\n{}\n{}\n{}\n{}\n{}", from.hex(), to.hex(), at, target, owner.hex(), head.count, mlibs::hash::hex(head.hash));
}

std::string Handoff::json() const {
    return std::format(R"({{"$format":"handoff@1","handoff":{{"from":{},"to":{},"at":{},"target":{},"owner":{},"count":{},"hash":{},"by_owner":{},"by_from":{}}}}})",
                       json_text(from.hex()), json_text(to.hex()), json_text(at), json_text(target), json_text(owner.hex()), head.count,
                       json_text(mlibs::hash::hex(head.hash)), json_text(by_owner.hex()), json_text(by_from.hex()));
}

std::expected<Handoff, std::string> read_handoff(std::string_view json) {
    auto parsed = mlibs::json::Document::parse(json, "handoff");
    if (!parsed) return std::unexpected(parsed.error().text());
    const auto root = parsed->root();
    if (root["$format"].text().value_or("") != "handoff@1") return std::unexpected(std::string("/$format: a handoff is `handoff@1`"));
    const auto body = root["handoff"];
    auto from = crypto::PublicKey::from_hex(body["from"].text().value_or(""));
    auto to = crypto::PublicKey::from_hex(body["to"].text().value_or(""));
    auto owner = crypto::PublicKey::from_hex(body["owner"].text().value_or(""));
    auto by_owner = crypto::Signature::from_hex(body["by_owner"].text().value_or(""));
    auto by_from = crypto::Signature::from_hex(body["by_from"].text().value_or(""));
    const auto hash = mlibs::hash::digest_of_hex(body["hash"].text().value_or(""));
    const auto count = body["count"].integer();
    const auto at = body["at"].text();
    if (!from || !to || !owner || !by_owner || !by_from || !hash || !count || *count < 0 || !at)
        return std::unexpected(std::string("/handoff: from, to, at, owner, count, hash, by_owner and by_from"));
    return Handoff{.from = *from, .to = *to, .at = *at, .target = body["target"].text().value_or("/agent"), .owner = *owner,
                   .head = {.count = static_cast<std::uint64_t>(*count), .hash = *hash}, .by_owner = *by_owner, .by_from = *by_from};
}

std::expected<void, std::string> verify(const Handoff& handoff) {
    if (!crypto::verify(handoff.owner, handoff.owner_text(), handoff.by_owner))
        return std::unexpected(std::format("the handoff is not signed by the workspace's owner {}…", short_key(handoff.owner)));
    if (!crypto::verify(handoff.from, handoff.signed_text(), handoff.by_from))
        return std::unexpected(std::format("the handoff is not signed by the authority it leaves {}…", short_key(handoff.from)));
    return {};
}

std::expected<crypto::PublicKey, std::string> verify(const Fact& fact) {
    if (fact.seal.empty()) return std::unexpected(std::string("the fact keeps no seal: it was asked in a local session, which signs nothing"));
    auto parsed = mlibs::json::Document::parse(fact.seal, "seal");
    if (!parsed || !parsed->root().is_object()) return std::unexpected(std::string("the fact's seal is no JSON object"));
    const auto seal = parsed->root();
    auto by = crypto::PublicKey::from_hex(seal["by"].text().value_or(""));
    auto binding = crypto::from_hex(seal["binding"].text().value_or(""));
    auto digest = crypto::from_hex(seal["digest"].text().value_or(""));
    auto signature = crypto::Signature::from_hex(seal["signature"].text().value_or(""));
    const auto seq = seal["seq"].integer();
    if (!by || !binding || !digest || digest->size() != 32 || !signature || !seq || *seq <= 0)
        return std::unexpected(std::string("the fact's seal lacks `by`, `seq`, `binding`, `digest` or `signature`"));
    if (!crypto::verify(*by, signed_bytes(*binding, static_cast<std::uint64_t>(*seq), *digest), *signature))
        return std::unexpected(std::format("the seal's signature is not {}…'s over its binding, number and digest", short_key(*by)));
    const auto kept = mlibs::hash::sha256(fact.request);
    if (!crypto::equal(kept, *digest))
        return std::unexpected(std::format("the signature is {}…'s, over a request other than the one kept (one rewritten after it was signed, from `$last`)", short_key(*by)));
    return *by;
}

// --- the authority ---

// One participant's connection: what it asked, waiting for the owner, and what the owner answered, waiting to be sealed
// and sent by the connection's thread (the channel's cipher states are that thread's alone).
struct Connection {
    Participant participant;
    crypto::PublicKey identity;
    std::string invitation;                // the invitation that admitted it, by number ("": a key the authority knows)
    std::optional<openas::Grant> grant;    // its grant, given while it is connected
    std::uint64_t given = 0;               // that grant's number in the access
    std::vector<std::uint8_t> binding;
    std::mutex mutex;
    std::deque<std::string> asked, answered;
    std::size_t asked_bytes = 0;           // of `asked`: past `most_waiting` no more is read until some is served
    std::size_t pushing = 0;               // changes pushed and not yet acknowledged by the participant
    std::optional<double> round_trip;      // milliseconds, as the last ping measured it
    bool closed = false;
    std::string revoked;                   // why it was revoked: its thread closes it, saying so
    // On the owner's thread: the last request number taken, the session and its layer.
    std::uint64_t last = 0;
    std::unique_ptr<SubjectSession> session;
    std::shared_ptr<const control::Session> layer;
    // The owner's own operations, answered as the host's are: by ownership, not by the policy they set.
    std::unique_ptr<SubjectSession> owned;
    // What it subscribed to: the changes after `cursor`, of a subject and under an address if it said.
    bool subscribed = false;
    std::uint64_t cursor = 0;
    std::string of, under;
    // The subject whose texts go with each push ("" none), and the hashes of those the participant was told; how many
    // pushes may be on their way.
    std::string texts_of;
    std::map<std::string, std::string> known;
    std::size_t ahead = 1;
    bool owed = false;  // subscribed with texts and not told yet what differs from those it has
};

class AuthoritySubject final : public Subject {
public:
    explicit AuthoritySubject(Authority::State& state) : state_(state) {}
    std::string_view name() const noexcept override { return "authority"; }
    std::string_view interface_name() const noexcept override { return "meng.agent.authority@1"; }
    Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override { return catalog::catalog; }
    std::string_view listing() const noexcept override { return catalog::listing; }
    control::Guide guide() const noexcept override { return catalog::guide; }
    void operate(std::string_view operation, const Request& request, Answer& answer) override;
private:
    Authority::State& state_;
};

struct Authority::State {
    std::vector<Subject*> subjects;
    AuthorityOptions options;
    crypto::PublicKey owner;
    std::optional<noise::StaticKey> channel;
    std::unique_ptr<mlibs::http::Server> server;
    std::unique_ptr<AuthoritySubject> subject;
    mutable std::mutex mutex;  // the connections, the trust and the facts noted on connections' threads
    std::vector<std::shared_ptr<Connection>> connections;
    Trust trust;
    std::map<std::string, std::uint64_t, std::less<>> given;  // an invitation's grant as the access numbers it
    // An invitation's layer, whoever joins on it and however often: what was spent of its budget stays spent.
    std::map<std::string, std::shared_ptr<const control::Session>, std::less<>> layers;
    std::chrono::steady_clock::time_point refusal_noted{};  // the last refused joining put on record …
    std::size_t refusals_left_out = 0;                      // … and how many since then were not
    std::optional<Handoff> moved;      // the workspace handed on from here (under the lock)
    std::optional<Handoff> took_over;  // the handoff this authority holds the workspace by
    std::deque<Fact> noted;
    Connection* serving = nullptr;  // the connection whose request the owner serves now

    [[nodiscard]] std::chrono::sys_seconds now() const {
        return options.access ? options.access->now() : std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    }
    [[nodiscard]] std::string address() const {
        std::string at = options.address.empty() ? server->local().to_string() : options.address;
        return options.secure && !at.contains("://") ? std::format("wss://{}{}", at, options.target) : at;
    }
    [[nodiscard]] SignedHead signed_head(const mlibs::hash::Head& head) const {
        SignedHead out{.head = head, .authority = options.identity.public_key(), .signature = {}};
        out.signature = options.identity.sign(out.signed_text());
        return out;
    }

    // A fact of a connection's thread, recorded at the owner's next safe point.
    void note(std::string_view operation, openas::Effect effect, const openas::Actor& actor, std::string_view outcome, std::string text, std::string request) {
        std::scoped_lock lock(mutex);
        noted.push_back({.id = 0, .subject = "authority", .operation = std::string(operation), .effect = effect, .actor = actor, .outcome = std::string(outcome),
                         .text = std::move(text), .request = std::move(request), .at = {}, .basis = {}, .seal = {}});
    }

    // A joining refused, on record: anyone may try, so one a second is, bounded, and how many were left out since the last.
    void note_refusal(std::string_view why) {
        std::size_t left_out = 0;
        {
            std::scoped_lock lock(mutex);
            const auto at = std::chrono::steady_clock::now();
            if (at - refusal_noted < 1s) return void(++refusals_left_out);
            refusal_noted = at, left_out = std::exchange(refusals_left_out, 0);
        }
        std::string text(why.substr(0, 400));
        while (!text.empty() && text.size() < why.size() && (static_cast<unsigned char>(why[text.size()]) & 0xC0) == 0x80) text.pop_back();  // (whole characters)
        if (left_out) text += std::format(" (and {} more since the last on record)", left_out);
        note("join", openas::Effect::read, {openas::Kind::agent, "unadmitted", {}}, "refused", std::move(text), R"({"op":"join"})");
    }

    struct Admitted {
        Participant participant;
        crypto::PublicKey identity;
        std::string invitation;
        std::optional<openas::Grant> grant;
    };

    // Who the peer is, from what it showed at the end of the handshake (its identity, an invitation, a code) and the
    // channel key it holds. On a connection's thread: the trust under the lock, the host's `admit` outside it.
    std::expected<Admitted, std::string> admit(std::string_view shown, const noise::Key& channel_key) {
        auto payload = mlibs::json::Document::parse(shown, "joining");
        if (!payload || !payload->root().is_object()) return std::unexpected(std::string("the handshake carried no identity: join with RemoteSession::connect or join"));
        const auto root = payload->root();
        auto identity = crypto::PublicKey::from_hex(root["identity"].text().value_or(""));
        if (!identity) return std::unexpected(std::format("the identity shown is no key: {}", identity.error().text()));
        const auto converted = noise::channel_key(*identity);
        if (!converted || *converted != channel_key) return std::unexpected(std::string("the identity shown is not the key that holds the channel"));
        const std::string way = "ask the workspace's owner for a new invitation";
        {
            std::scoped_lock lock(mutex);
            if (moved) return std::unexpected(std::format("the workspace's authority moved to {} (key {}…): connect there", moved->at, short_key(moved->to)));
            if (std::ranges::contains(trust.revoked, *identity)) return std::unexpected(std::format("the key {}… was revoked: {}", short_key(*identity), way));
        }
        if (root["invitation"]) {
            auto invitation = read_invitation(root["invitation"].dump());
            if (!invitation) return std::unexpected(std::format("the invitation is not readable ({}): {}", invitation.error(), way));
            // This authority's, or the one it took the workspace over from.
            const bool ours = invitation->authority == options.identity.public_key() || (took_over && invitation->authority == took_over->from);
            if (!ours || !crypto::verify(invitation->authority, invitation->signed_text(), invitation->signature))
                return std::unexpected(std::format("the invitation is not this authority's: another key signed it, or it was altered after it was signed; {}", way));
            if (invitation->workspace != trust.workspace) return std::unexpected(std::format("the invitation is to another workspace this key shares, not this one: {}", way));
            if (invitation->grant.until && now() >= *invitation->grant.until)
                return std::unexpected(std::format("the invitation ended at {}: {}", openas::format_time(*invitation->grant.until), way));
            if (invitation->to && *invitation->to != *identity)
                return std::unexpected(std::format("the invitation is for the key {}…: join with that key, or ask for an invitation for this one", short_key(*invitation->to)));
            {
                std::scoped_lock lock(mutex);
                if (std::ranges::contains(trust.withdrawn, invitation->number)) return std::unexpected(std::format("the invitation {} was revoked: {}", invitation->number, way));
                if (!invitation->to) {
                    const auto bound = trust.bound.find(invitation->number);
                    if (bound != trust.bound.end() && bound->second != *identity)
                        return std::unexpected(std::format("the invitation's code was used by another key: it admits that key alone; {}", way));
                    if (bound == trust.bound.end()) {
                        const std::string code = root["code"].text().value_or("");
                        if (code.empty()) return std::unexpected(std::string("the invitation is for whoever holds its code: join with the code that came with it"));
                        const auto digest = mlibs::hash::sha256_hex(code);
                        if (!crypto::equal(bytes_of(digest), bytes_of(invitation->code)))
                            return std::unexpected(std::string("the code is not the invitation's: check it, or ask the workspace's owner for a new invitation"));
                        trust.bound.emplace(invitation->number, *identity);
                    }
                }
            }
            Participant participant{.actor = invitation->grant.actor, .restrictions = control::restrictions_of(invitation->grant)};
            if (*identity != owner) participant.restrictions = narrowed(std::move(participant.restrictions));
            return Admitted{std::move(participant), *identity, invitation->number, invitation->grant};
        }
        // A key the authority knows: the owner always; another as the host's `admit` says.
        std::expected<Participant, std::string> known = std::unexpected(std::format("this authority admits keys it knows and its invitations: {}", way));
        if (options.admit) known = options.admit(*identity);
        if (*identity == owner) {
            if (!known) known = Participant{.actor = {openas::Kind::person, "owner", {}}, .restrictions = {}};
            return Admitted{std::move(*known), *identity, {}, std::nullopt};
        }
        if (!known) return std::unexpected(known.error());
        known->restrictions = narrowed(std::move(known->restrictions));
        return Admitted{std::move(*known), *identity, {}, std::nullopt};
    }

    // On a connection's thread: the handshake as the responder, the peer admitted by what it showed, the admission
    // sent on the channel, then its requests passed to the owner and its answers sent back, until either side ends.
    void serve(mlibs::http::Socket& socket) {
        auto handshake = noise::Handshake::responder(*channel);
        if (!handshake) return (void)socket.close(1011, "the authority could not begin a handshake");
        std::string shown;
        while (handshake->next() == noise::Handshake::Next::read || handshake->next() == noise::Handshake::Next::write) {
            if (handshake->next() == noise::Handshake::Next::read) {
                auto message = receive_binary(socket, options.wait);
                if (!message) return (void)socket.close(1008, "the handshake failed");
                auto payload = handshake->read(bytes_of(*message));
                if (!payload) return (void)socket.close(1008, "the handshake failed");
                shown = std::string(text_of(*payload));
            } else {
                auto message = handshake->write();
                if (!message || !socket.send(text_of(*message), true)) return;
            }
        }
        const auto peer = handshake->remote_key();
        if (handshake->next() != noise::Handshake::Next::split || !peer) return (void)socket.close(1008, "the handshake failed");
        auto binding = handshake->hash();
        auto transport = handshake->split();
        if (!transport) return (void)socket.close(1011, "the channel could not be made");
        auto admitted = admit(shown, *peer);
        if (!admitted) {
            remote_log.info("a peer was refused: {}", admitted.error());
            note_refusal(admitted.error());
            std::string went;
            {
                std::scoped_lock lock(mutex);
                if (moved) went = std::format(R"(,"moved":{})", moved->json());
            }
            (void)send_sealed(*transport, socket, std::format(R"({{"kind":"refused","text":{}{}}})", json_text(admitted.error()), went));
            return (void)socket.close(1008, "not admitted");
        }
        auto connection = std::make_shared<Connection>();
        connection->participant = std::move(admitted->participant);
        connection->invitation = std::move(admitted->invitation);
        connection->grant = std::move(admitted->grant);
        connection->identity = admitted->identity;
        connection->binding = std::move(binding);
        // Listed as it is given its grant, both under the lock a revocation takes: one either finds it here, or is found by it.
        // An invitation's grant is given once, whenever its participant joins again: its budget is not renewed.
        std::string ended;
        {
            std::scoped_lock lock(mutex);
            if (moved) ended = std::format("the workspace's authority moved to {} (key {}…): connect there", moved->at, short_key(moved->to));
            else if (std::ranges::contains(trust.revoked, connection->identity) || std::ranges::contains(trust.withdrawn, connection->invitation))
                ended = "this was revoked as it joined: ask the workspace's owner for a new invitation";
            else {
                if (connection->grant && options.access) {
                    const auto found = given.find(connection->invitation);
                    connection->given = found != given.end() ? found->second : given.emplace(connection->invitation, options.access->give(*connection->grant)).first->second;
                }
                connections.push_back(connection);
            }
        }
        if (!ended.empty()) {
            (void)send_sealed(*transport, socket, std::format(R"({{"kind":"refused","text":{}}})", json_text(ended)));
            return (void)socket.close(1008, "not admitted");
        }
        const std::string actor = openas::format(connection->participant.actor);
        note("join", openas::Effect::read, connection->participant.actor, "done",
             connection->invitation.empty() ? std::format("{} joined with the key {}…", actor, short_key(connection->identity))
                                            : std::format("{} joined with the key {}… on the invitation {}", actor, short_key(connection->identity), connection->invitation),
             std::format(R"({{"op":"join","key":{}{}}})", json_text(connection->identity.hex()),
                         connection->invitation.empty() ? std::string() : std::format(R"(,"invitation":{})", json_text(connection->invitation))));
        const std::string welcome = std::format(R"({{"kind":"admitted","actor":{}}})", json_text(actor));
        if (!send_sealed(*transport, socket, welcome)) {
            std::scoped_lock lock(connection->mutex);
            connection->closed = true;
            return;
        }
        Pieces pieces;
        remote_log.info("{} joined", actor);
        // A ping a second: the link's round trip, measured here and told to the participant with the next ping.
        std::uint64_t pings = 0;
        // How long it waits for a message before it looks whether there is one to send: a moment while the link is in use.
        auto used = std::chrono::steady_clock::now();
        auto pinged = std::chrono::steady_clock::now() - 1s;
        while (true) {
            if (const auto now = std::chrono::steady_clock::now(); now - pinged >= 1s) {
                std::optional<double> trip;
                {
                    std::scoped_lock lock(connection->mutex);
                    trip = connection->round_trip;
                }
                const std::string ping = std::format(R"({{"kind":"ping","n":{},"rtt":{}}})", ++pings, trip ? std::format("{:.3f}", *trip) : std::string("null"));
                if (!send_sealed(*transport, socket, ping)) break;
                pinged = now;
            }
            // What the owner answered and the changes pushed, sealed and sent in order; a revocation said and the
            // connection closed.
            {
                std::unique_lock lock(connection->mutex);
                if (!connection->answered.empty()) used = std::chrono::steady_clock::now();
                while (!connection->answered.empty()) {
                    const std::string record = std::move(connection->answered.front());
                    connection->answered.pop_front();
                    lock.unlock();
                    const bool sent = send_sealed(*transport, socket, record);
                    lock.lock();
                    if (!sent) {
                        connection->closed = true;
                        break;
                    }
                }
                if (!connection->revoked.empty()) {
                    const std::string why = connection->revoked;
                    connection->closed = true;
                    lock.unlock();
                    (void)send_sealed(*transport, socket, std::format(R"({{"kind":"closed","code":"refused","text":{}}})", json_text(why)));
                    (void)socket.close(1008, "ended");
                    break;
                }
                if (connection->closed) break;
                // As much as is let wait is waiting: the rest stays on the net, until the owner has served some.
                if (connection->asked.size() >= most_requests || connection->asked_bytes >= most_waiting) {
                    lock.unlock();
                    std::this_thread::sleep_for(2ms);
                    continue;
                }
            }
            auto got = socket.receive(std::chrono::steady_clock::now() - used < 1s ? 1ms : 10ms);
            if (!got) break;
            if (!*got) {
                if (socket.closed()) break;
                continue;
            }
            used = std::chrono::steady_clock::now();
            const auto whole = pieces.take(*transport, (*got)->data);
            if (!whole) {
                (void)socket.close(1008, whole.error());
                break;
            }
            if (!*whole) continue;
            const std::string& message = **whole;
            std::scoped_lock lock(connection->mutex);
            // A push taken: the next may go (one in flight a link: a slow one gets fewer, later pushes).
            if (message.starts_with(R"({"ack":)")) {
                if (connection->pushing > 0) --connection->pushing;
                continue;
            }
            // The answer to the last ping: its round trip, here and now.
            if (message.starts_with(R"({"pong":)")) {
                if (auto pong = mlibs::json::Document::parse(message, "pong"); pong && pong->root()["pong"].integer() == static_cast<std::int64_t>(pings))
                    connection->round_trip = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - pinged).count();
                continue;
            }
            connection->asked_bytes += message.size();
            connection->asked.emplace_back(message);
        }
        {
            std::scoped_lock lock(connection->mutex);
            connection->closed = true;
        }
        remote_log.info("{} left", actor);
    }

    // One participant's signed request, at the owner's safe point: its number and signature checked, then served
    // through its session with the seal kept in its facts. A request refused here is answered and on record.
    void serve_request(Connection& connection, std::string_view message, const Reply& reply) {
        auto parsed = mlibs::json::Document::parse(message, "request");
        const auto root = parsed ? parsed->root() : mlibs::json::Node{};
        const std::string line = root ? root["line"].text().value_or("") : std::string();
        const auto seq = root ? root["seq"].integer() : std::nullopt;
        auto signature = crypto::Signature::from_hex(root ? root["signature"].text().value_or("") : std::string());
        const std::string who = openas::format(connection.participant.actor);
        const std::string ways = std::format("[{}]", way_out("who this session is and what it may do", R"({"op":"authority.who"})"));
        const auto refuse = [&](std::string_view code, const std::string& text) {
            Answer answer(reply, mlibs::json::Document::parse(line, "request").transform([](const mlibs::json::Document& asked) { return asked.root()["re"].dump(); }).value_or(""));
            const std::uint64_t number = options.facts->reserve();
            answer.fact(number);
            answer.fail(code, text, openas::exit_code::failed, ways);
            const auto asked = mlibs::json::Document::parse(line, "request");
            options.facts->record({.id = number, .subject = {}, .operation = asked ? asked->root()["op"].text().value_or("") : std::string(), .effect = openas::Effect::read,
                                   .actor = connection.participant.actor, .outcome = std::string(code), .text = text,
                                   .request = asked ? line : line.empty() ? std::string("null") : json_text(line),
                                   .at = {}, .basis = {}, .seal = {}});
        };
        if (!root || !seq || *seq <= 0 || !signature || line.empty())
            return refuse(openas::error_code::invalid_argument, "a participant's request is {\"seq\",\"line\",\"signature\"}: send it through RemoteSession::request");
        if (static_cast<std::uint64_t>(*seq) <= connection.last)
            return refuse(openas::error_code::refused,
                          std::format("request {} of this session was answered already (the last was {}): a request is answered once; sign it again under a later number",
                                      *seq, connection.last));
        const auto digest = mlibs::hash::sha256(line);
        if (!crypto::verify(connection.identity, signed_bytes(connection.binding, static_cast<std::uint64_t>(*seq), digest), *signature))
            return refuse(openas::error_code::refused,
                          std::format("the request's signature is not {}'s over this session's binding, its number and its line: sign it with the key you joined with", who));
        connection.last = static_cast<std::uint64_t>(*seq);
        const std::string seal = std::format(R"({{"by":{},"seq":{},"binding":{},"digest":{},"signature":{}}})", json_text(connection.identity.hex()), *seq,
                                             json_text(crypto::to_hex(connection.binding)), json_text(crypto::to_hex(digest)), json_text(signature->hex()));
        const auto op = mlibs::json::Document::parse(line, "request").transform([](const mlibs::json::Document& asked) { return asked.root()["op"].text().value_or(""); });
        // `subscribe`: the changes after a cursor pushed as they are published (none: from now on), of a subject and
        // under an address if it says; `unsubscribe` ends that. Answered here: the authority's, not a subject's.
        if (op && (*op == "subscribe" || *op == "unsubscribe")) {
            const auto asked = mlibs::json::Document::parse(line, "request");
            Answer answer(reply, asked->root()["re"].dump());
            connection.subscribed = *op == "subscribe";
            if (connection.subscribed) {
                const auto since = asked->root()["since"].integer();
                connection.cursor = since && *since >= 0 ? static_cast<std::uint64_t>(*since) : options.changes->last();
                connection.of = asked->root()["subject"].text().value_or("");
                connection.under = asked->root()["at"].text().value_or("");
                connection.texts_of = asked->root()["sources"].text().value_or("");
                connection.ahead = static_cast<std::size_t>(std::clamp<std::int64_t>(asked->root()["ahead"].integer().value_or(1), 1, 16));
                connection.known.clear();
                for (const auto& [path, hash] : asked->root()["known"].members()) connection.known.emplace(path, hash.text().value_or(""));
                connection.owed = !connection.texts_of.empty();
            }
            answer.data(std::format(R"({{"subscribed":{},"cursor":{},"last":{}}})", connection.subscribed, connection.cursor, options.changes->last()));
            return answer.result();
        }
        SubjectSession* through = &session_of(connection);
        if (connection.identity == owner && op && std::ranges::contains(owners_operations, *op)) {
            if (!connection.owned)
                connection.owned = std::make_unique<SubjectSession>(std::vector<Subject*>{subject.get()},
                                                                    SessionOptions{.actor = connection.participant.actor, .facts = options.facts, .changes = options.changes, .clock = options.clock, .proven = true});
            through = connection.owned.get();
        }
        serving = &connection;
        through->request(line, seal, reply);
        serving = nullptr;
    }

    // A participant's session, made when it first asks.
    SubjectSession& session_of(Connection& connection) {
        if (!connection.session) {
            if (options.access && !connection.layer) {
                std::scoped_lock lock(mutex);
                auto& kept = layers[connection.invitation];
                if (connection.invitation.empty() || !kept) kept = options.access->open_session(connection.participant.restrictions);
                connection.layer = kept;
            }
            connection.session = std::make_unique<SubjectSession>(subjects, SessionOptions{.carried = {},
                                                                                           .access = options.access,
                                                                                           .session = connection.layer,
                                                                                           .actor = connection.participant.actor,
                                                                                           .facts = options.facts,
                                                                                           .changes = options.changes,
                                                                                           .claims = options.claims,
                                                                                           .clock = options.clock,
                                                                                           .presence = options.presence,
                                                                                           .acts = options.acts,
                                                                                           .wake = {},
                                                                                           .approvals = options.approvals,
                                                                                           .levels = options.levels,
                                                                                           .last = {},
                                                                                           .command_line = false,
                                                                                           .sign_head = [this](const mlibs::hash::Head& head) {
                                                                                               std::string out = signed_head(head).json();
                                                                                               if (took_over) out.insert(out.size() - 1, std::format(R"(,"handoff":{})", took_over->json()));
                                                                                               return out;
                                                                                           },
                                                                                           .proven = true,
                                                                                           .joined = connection.identity != owner});
        }
        return *connection.session;
    }

    // The texts of the subject it subscribed to that are not those it was told, as a `sources` answer read through its own
    // session; from now on it was told these. "": none differ, or it may not read them.
    std::string differing(Connection& connection) {
        std::string known;
        for (const auto& [path, hash] : connection.known) known += std::format("{}{}:{}", known.empty() ? "" : ",", json_text(path), json_text(hash));
        std::string answered;
        session_of(connection).request(std::format(R"({{"op":"sources","subject":{},"known":{{{}}}}})", json_text(connection.texts_of), known), [&](std::string_view record) {
            const auto read = mlibs::json::Document::parse(record, "record");
            if (read && read->root()["kind"].text() == "data") answered = read->root()["data"].dump();
        });
        const auto read = mlibs::json::Document::parse(answered.empty() ? std::string("{}") : answered, "sources");
        if (!read) return {};
        const auto changed = read_source_changes(read->root()["texts"]);
        const auto gone = read->root()["gone"].items();
        if (!changed || (changed->empty() && gone.empty())) return {};
        for (const auto& [path, text] : *changed) connection.known.insert_or_assign(path, source_hash(text.value_or("")));
        for (const auto& path : gone) connection.known.erase(path.text().value_or(""));
        return answered;
    }

    // The changes a subscribed participant has not had, read through its own session (so its places bound them as
    // its `changes` would) and pushed. Only when the participant took the last push: a slow link, or a participant
    // that does not read, gets fewer, later pushes, each property set more than once in one of them as its last value
    // (`coalesced` says how many were folded). Answers are never held back or folded.
    void push(Connection& connection) {
        {
            std::scoped_lock lock(connection.mutex);
            if (connection.pushing >= connection.ahead || connection.closed || !connection.revoked.empty()) return;
        }
        if (options.changes->last() <= connection.cursor && !connection.owed) return;
        std::string line = std::format(R"({{"op":"changes","since":{},"limit":500)", connection.cursor);
        if (!connection.of.empty()) line += std::format(R"(,"subject":{})", json_text(connection.of));
        if (!connection.under.empty()) line += std::format(R"(,"at":{})", json_text(connection.under));
        std::vector<std::string> records;
        session_of(connection).request(line + "}", [&](std::string_view record) { records.emplace_back(record); });
        std::optional<mlibs::json::Document> data;
        for (const std::string& record : records)
            if (auto parsed = mlibs::json::Document::parse(record, "record"); parsed && parsed->root()["kind"].text() == "data") {
                data = mlibs::json::Document::parse(parsed->root()["data"].dump(), "changes").value_or(mlibs::json::Document::parse("{}", "changes").value());
                break;
            }
        if (!data) return;
        const auto root = data->root();
        const bool lost = root["lost"].boolean().value_or(false);
        const auto cursor = static_cast<std::uint64_t>(root["cursor"].integer().value_or(static_cast<std::int64_t>(connection.cursor)));
        const auto changes = root["changes"].items();
        connection.cursor = lost ? options.changes->last() : cursor;
        // Its own changes alone: it has what they made. Another's: the texts that differ from those it was told.
        const std::string self = openas::short_form(connection.participant.actor);
        std::string texts;
        if (!connection.texts_of.empty() && (connection.owed || lost || std::ranges::any_of(changes, [&](const auto& change) { return change["by"].text() != self; }))) texts = differing(connection);
        connection.owed = false;
        if (changes.empty() && !lost && texts.empty()) return;
        // A property set again later in this push: its last value alone.
        std::map<std::string, std::size_t, std::less<>> last_set;
        for (std::size_t index = 0; index < changes.size(); ++index)
            if (changes[index]["kind"].text() == "set")
                last_set[std::format("{}\x1f{}\x1f{}", changes[index]["subject"].text().value_or(""), changes[index]["address"].text().value_or(""),
                                     changes[index]["property"].text().value_or(""))] = index;
        std::string out = R"({"kind":"changes","changes":[)";
        std::size_t kept = 0, folded = 0;
        for (std::size_t index = 0; index < changes.size(); ++index) {
            if (changes[index]["kind"].text() == "set") {
                const auto found = last_set.find(std::format("{}\x1f{}\x1f{}", changes[index]["subject"].text().value_or(""), changes[index]["address"].text().value_or(""),
                                                             changes[index]["property"].text().value_or("")));
                if (found->second != index) {
                    ++folded;
                    continue;
                }
            }
            out += (kept++ ? "," : "") + changes[index].dump();
        }
        out += std::format(R"(],"cursor":{},"lost":{},"coalesced":{}{}}})", connection.cursor, lost, folded, texts.empty() ? std::string() : std::format(R"(,"sources":{})", texts));
        std::scoped_lock lock(connection.mutex);
        connection.answered.push_back(std::move(out));
        ++connection.pushing;
    }

    // The keys or the invitation revoked: refused from now on, the sessions they admitted closed, their grants taken back.
    std::size_t revoke(std::optional<crypto::PublicKey> key, std::string_view invitation, std::string_view why) {
        std::vector<std::shared_ptr<Connection>> closing;
        std::vector<std::uint64_t> withdrawn;
        {
            std::scoped_lock lock(mutex);
            if (key && !std::ranges::contains(trust.revoked, *key)) trust.revoked.push_back(*key);
            // The invitations taken back: the one named, those its participant made, and those of these again.
            std::vector<std::string> back;
            if (!invitation.empty()) back.emplace_back(invitation);
            for (const auto& [number, inviter] : trust.invited_by)
                if (key && inviter.key == *key) back.push_back(number);
            for (std::size_t index = 0; index < back.size(); ++index)
                for (const auto& [number, inviter] : trust.invited_by)
                    if (inviter.invitation == back[index] && !std::ranges::contains(back, number)) back.push_back(number);
            for (const std::string& number : back) {
                if (!std::ranges::contains(trust.withdrawn, number)) trust.withdrawn.push_back(number);
                if (const auto found = given.find(number); found != given.end()) withdrawn.push_back(found->second), given.erase(found);
                layers.erase(number);
            }
            for (const auto& connection : connections)
                if ((key && connection->identity == *key) || (!connection->invitation.empty() && std::ranges::contains(back, connection->invitation))) closing.push_back(connection);
        }
        if (options.access)
            for (const std::uint64_t number : withdrawn) options.access->revoke(number);
        for (const auto& connection : closing) {
            {
                std::scoped_lock lock(connection->mutex);
                connection->revoked = std::string(why);
                connection->asked.clear(), connection->asked_bytes = 0;
            }
            if (options.access) {
                if (connection->given) options.access->revoke(connection->given);
                if (connection->layer) options.access->revoke_session(*connection->layer);
            }
        }
        return closing.size();
    }

    // The workspace handed on: signed by the owner (given, or this identity when it is the owner) and by this authority
    // with the book's head; every session closed saying where, every later join refused the same.
    std::expected<Handoff, std::string> hand_off(const crypto::PublicKey& to, std::string at, std::optional<crypto::Signature> by_owner) {
        if (to == options.identity.public_key()) return std::unexpected(std::string("an authority hands the workspace to another key"));
        if (!mcpplibs::os::net::endpoint::parse(at)) return std::unexpected(std::format("`{}` is no `host:port`", at));
        Handoff handoff{.from = options.identity.public_key(), .to = to, .at = std::move(at), .target = options.target, .owner = owner, .head = options.facts->head(),
                        .by_owner = {}, .by_from = {}};
        if (by_owner) handoff.by_owner = *by_owner;
        else if (owner == options.identity.public_key()) handoff.by_owner = options.identity.sign(handoff.owner_text());
        else return std::unexpected(std::format("the owner {}… signs a handoff (Handoff::owner_text): send its signature", short_key(owner)));
        handoff.by_from = options.identity.sign(handoff.signed_text());
        if (auto checked = remote::verify(handoff); !checked) return std::unexpected(checked.error());
        std::vector<std::shared_ptr<Connection>> open;
        {
            std::scoped_lock lock(mutex);
            if (moved) return std::unexpected(std::format("the workspace was handed to {} already", moved->at));
            moved = handoff;
            open = connections;
        }
        for (const auto& connection : open) {
            std::scoped_lock lock(connection->mutex);
            connection->revoked = std::format("the workspace's authority moved to {} (key {}…): connect there", handoff.at, short_key(handoff.to));
        }
        return handoff;
    }

    // `by`: the participant who invites (none: the owner).
    std::expected<Invited, std::string> invite(openas::Grant grant, std::optional<crypto::PublicKey> to, const Connection* by = nullptr) {
        if (grant.actor.name.empty()) return std::unexpected(std::format("the grant `{}` names no actor: an invitation admits one (`agent:ada=…`)", openas::format(grant)));
        Invited invited;
        Invitation& invitation = invited.invitation;
        invitation.number = new_number();
        invitation.authority = options.identity.public_key();
        invitation.workspace = trust.workspace;
        invitation.at = address();
        invitation.target = options.target;
        invitation.grant = std::move(grant);
        invitation.to = to;
        if (!to) {
            invited.code = new_code();
            invitation.code = mlibs::hash::sha256_hex(invited.code);
        } else {
            // An invitation for a revoked key is the owner's decision to admit it again, and nobody else's.
            std::scoped_lock lock(mutex);
            if (by && std::ranges::contains(trust.revoked, *to))
                return std::unexpected(std::format("the key {}… was revoked: the workspace's owner alone admits it again", short_key(*to)));
            std::erase(trust.revoked, *to);
        }
        if (by) {
            std::scoped_lock lock(mutex);
            trust.invited_by.emplace(invitation.number, Trust::Inviter{.by = openas::format(by->participant.actor), .invitation = by->invitation, .key = by->identity});
        }
        invitation.signature = options.identity.sign(invitation.signed_text());
        return invited;
    }
};

void AuthoritySubject::operate(std::string_view operation, const Request& request, Answer& answer) {
    Connection* asker = state_.serving;
    const bool owner = !asker || asker->identity == state_.owner;  // the host's local sessions are the authority's own
    // The owner's operations, for another participant: named by its grant or its layer, never by a wildcard alone.
    if (!owner && std::ranges::contains(owners_operations, operation)) {
        const auto names = [&](const std::vector<std::string>& patterns) { return std::ranges::contains(patterns, operation); };
        if (!(asker->grant && names(asker->grant->scope)) && !(asker->participant.restrictions.operations && names(*asker->participant.restrictions.operations)))
            return answer.fail(openas::error_code::refused,
                               std::format("`{}` is the workspace owner's: it runs for a participant whose grant names it, which {}'s does not",
                                           operation, openas::format(asker->participant.actor)),
                               openas::exit_code::failed, std::format("[{}]", way_out("who you are here and your grant", R"({"op":"authority.who"})")));
    }
    if (operation == "authority.who") {
        std::string participants = "[";
        {
            std::scoped_lock lock(state_.mutex);
            for (const auto& connection : state_.connections) {
                std::scoped_lock inner(connection->mutex);
                if (connection->closed) continue;
                participants += std::format(R"({}{{"actor":{},"key":{}{},"rtt":{}}})", participants.size() > 1 ? "," : "", json_text(openas::format(connection->participant.actor)),
                                            json_text(connection->identity.hex()),
                                            connection->invitation.empty() ? std::string() : std::format(R"(,"invitation":{})", json_text(connection->invitation)),
                                            connection->round_trip ? std::format("{:.3f}", *connection->round_trip) : std::string("null"));
            }
        }
        participants += "]";
        const std::string you = asker ? std::format(R"({{"actor":{},"key":{},"owner":{}}})", json_text(openas::format(asker->participant.actor)), json_text(asker->identity.hex()), owner)
                                      : std::format(R"({{"actor":{},"local":true}})", json_text(openas::format(request.actor)));
        Trust trust;
        {
            std::scoped_lock lock(state_.mutex);
            trust = state_.trust;
        }
        return answer.data(std::format(R"({{"authority":{},"at":{},"target":{},"owner":{},"participants":{},"you":{},"trust":{}}})", json_text(state_.options.identity.public_key().hex()),
                                       json_text(state_.address()), json_text(state_.options.target), json_text(state_.owner.hex()), participants, you, trust.json()));
    }
    if (operation == "authority.invite") {
        const std::string text = request["grant"].text().value_or("");
        auto grant = openas::parse_grant(text);
        const std::string example = std::format("[{}]", way_out("an invitation for an agent to change designs", R"({"op":"authority.invite","grant":"agent:ada=reversible@design.*"})"));
        if (!grant) return answer.fail(openas::error_code::invalid_argument, std::format("`{}` is no grant as openas writes one (`agent:ada=reversible@design.*#poster|until=…|runs=…`)", text),
                                       openas::exit_code::failed, example);
        std::optional<crypto::PublicKey> to;
        if (const auto key = request["to"].text()) {
            auto read = crypto::PublicKey::from_hex(*key);
            if (!read) return answer.fail(openas::error_code::invalid_argument, std::format("`to` is no key: {}", read.error().text()));
            to = *read;
        }
        // A participant's invitation grants no more than its own grant does — delegation never widens — and what it leaves out
        // its own leaves out too. Whom it brings acts for it, and is on record so; who is a person, and how a counted
        // grant is shared out, is the owner's to say.
        if (!owner && (!asker->grant || !within(*grant, *asker->grant)))
            return answer.fail(openas::error_code::refused,
                               asker->grant ? std::format("an invitation grants no more than its inviter's grant (`{}`): narrow `{}` within it", openas::format(*asker->grant), text)
                                            : std::string("a participant admitted without a grant invites no one: the workspace's owner does, or one invited with a grant"),
                               openas::exit_code::failed, std::format("[{}]", way_out("who you are here and your grant", R"({"op":"authority.who"})")));
        if (!owner && (grant->actor.kind == openas::Kind::person || asker->grant->runs))
            return answer.fail(openas::error_code::refused,
                               asker->grant->runs ? std::string("a grant counted in runs is its holder's own: the workspace's owner shares runs out")
                                                  : std::string("the workspace's owner says who a person is: a participant invites an agent, a program or a service, which acts for it"),
                               openas::exit_code::failed, std::format("[{}]", way_out("who you are here and your grant", R"({"op":"authority.who"})")));
        if (!owner) {
            grant->actor = openas::delegate(asker->participant.actor, grant->actor.kind, grant->actor.name);
            for (const std::string& pattern : asker->grant->scope)
                if (pattern.starts_with('!') && !std::ranges::contains(grant->scope, pattern)) grant->scope.push_back(pattern);
        }
        auto invited = state_.invite(std::move(*grant), to, owner ? nullptr : asker);
        if (!invited) return answer.fail(openas::error_code::invalid_argument, invited.error(), openas::exit_code::failed, example);
        const std::string undo = std::format(R"({{"op":"authority.revoke","invitation":{}}})", json_text(invited->invitation.number));
        answer.changed(std::format("invitations/{}", invited->invitation.number), {}, "insert");
        answer.undo(undo);
        return answer.data(std::format(R"({{"invitation":{}{},"route":{},"undo":{}}})", invited->invitation.json(),
                                       invited->code.empty() ? std::string() : std::format(R"(,"code":{})", json_text(invited->code)),
                                       json_text(join_route(invited->invitation, invited->code)), undo));
    }
    if (operation == "authority.revoke") {
        std::optional<crypto::PublicKey> key;
        if (const auto text = request["key"].text()) {
            auto read = crypto::PublicKey::from_hex(*text);
            if (!read) return answer.fail(openas::error_code::invalid_argument, std::format("`key` is no key: {}", read.error().text()));
            key = *read;
        }
        const std::string invitation = request["invitation"].text().value_or("");
        if (!key && invitation.empty())
            return answer.fail(openas::error_code::invalid_argument, "`authority.revoke` names a `key` or an `invitation`", openas::exit_code::failed,
                               std::format("[{}]", way_out("who is here, by key and invitation", R"({"op":"authority.who"})")));
        const std::string by = openas::format(request.actor);
        const std::size_t closed = state_.revoke(key, invitation, std::format("{} revoked {}: ask the workspace's owner for a new invitation", by,
                                                                             key ? std::format("the key {}…", short_key(*key)) : std::format("the invitation {}", invitation)));
        answer.changed(key ? std::format("keys/{}", key->hex()) : std::format("invitations/{}", invitation), {}, "remove");
        return answer.data(std::format(R"({{"revoked":{},"closed":{}}})", json_text(key ? key->hex() : invitation), closed));
    }
    if (operation == "authority.handoff") {
        auto to = crypto::PublicKey::from_hex(request["to"].text().value_or(""));
        if (!to) return answer.fail(openas::error_code::invalid_argument, std::format("`to` is no key: {}", to.error().text()));
        std::optional<crypto::Signature> by_owner;
        if (const auto text = request["signature"].text()) {
            auto read = crypto::Signature::from_hex(*text);
            if (!read) return answer.fail(openas::error_code::invalid_argument, std::format("`signature` is no signature: {}", read.error().text()));
            by_owner = *read;
        }
        auto handed = state_.hand_off(*to, request["at"].text().value_or(""), by_owner);
        if (!handed) return answer.fail(openas::error_code::refused, handed.error(), openas::exit_code::failed,
                                        std::format("[{}]", way_out("the workspace's owner and where this authority is", R"({"op":"authority.who"})")));
        answer.changed("authority", {}, "set", handed->json());
        return answer.data(handed->json());
    }
    if (operation == "authority.policy") {
        const auto& levels = state_.options.levels;
        return answer.data(std::format(R"({{"policy":{},"owner":{}}})", levels ? control::write_levels(*levels) : std::string("null"), json_text(state_.owner.hex())));
    }
    if (operation == "authority.policy.set") {
        auto& levels = state_.options.levels;
        if (!levels) return answer.fail(openas::error_code::not_found, "this authority keeps no policy: its host gives it one (AuthorityOptions::levels)");
        auto read = control::read_levels(request["policy"].dump());
        if (!read)
            return answer.fail(openas::error_code::invalid_argument, read.error(), openas::exit_code::failed,
                               std::format("[{}]", way_out("the policy as it is, to change from", R"({"op":"authority.policy"})")));
        const std::string before = control::write_levels(*levels);
        *levels = std::move(*read);
        // The level for every agent is the access's user layer and mode; the developer's layer and the cap stay.
        if (const auto& access = state_.options.access) {
            control::Policy next = control::policy_of(levels->level, levels->merges);
            const control::Policy current = access->policy();
            next.cap = current.cap;
            next.enabled = current.enabled;
            next.input = current.input;
            next.developer = current.developer;
            access->set_policy(std::move(next));
        }
        const std::string undo = std::format(R"({{"op":"authority.policy.set","policy":{}}})", before);
        answer.changed("policy", {}, "set", control::write_levels(*levels));
        answer.undo(undo);
        return answer.data(std::format(R"({{"policy":{},"undo":{}}})", control::write_levels(*levels), undo));
    }
    answer.fail(openas::error_code::not_found, std::format("the authority has no operation `{}`", operation));
}

Authority::Authority(std::unique_ptr<State> state) : state_(std::move(state)) {}
Authority::~Authority() { close(); }

std::expected<std::unique_ptr<Authority>, std::string> Authority::start(std::vector<Subject*> subjects, AuthorityOptions options) {
    // A browser lets no page take connections; what it may do is make them (a participant).
    if constexpr (mcpplibs::os::is_emscripten)
        return std::unexpected("a page takes no connections: host the workspace from a window or a command line, and join it from here");
    auto state = std::make_unique<State>();
    state->options = std::move(options);
    state->owner = state->options.owner.value_or(state->options.identity.public_key());
    if (state->options.handoff) {
        const Handoff& handoff = *state->options.handoff;
        if (auto checked = remote::verify(handoff); !checked) return std::unexpected(checked.error());
        if (handoff.to != state->options.identity.public_key()) return std::unexpected(std::format("the handoff is to the key {}…, not this authority's", short_key(handoff.to)));
        state->owner = handoff.owner;
        state->took_over = handoff;
    }
    state->channel = noise::StaticKey::from_identity(state->options.identity);
    state->trust = state->options.trust;
    if (state->trust.workspace.empty()) state->trust.workspace = new_number();
    state->subject = std::make_unique<AuthoritySubject>(*state);
    state->subjects = std::move(subjects);
    state->subjects.push_back(state->subject.get());
    if (!state->options.facts) state->options.facts = std::make_shared<Facts>();
    if (!state->options.changes) state->options.changes = std::make_shared<Changes>();
    State* held = state.get();
    mlibs::http::ServerOptions server{.at = state->options.at, .limits = {}, .socket = {}, .connections = 64, .idle = std::chrono::milliseconds(30000), .secure = state->options.secure};
    const std::string target = state->options.target;
    auto started = mlibs::http::Server::start(
        std::move(server),
        [](const mlibs::http::Request&) { return mlibs::http::Reply{.status = 404, .body = R"({"error":"a workspace's authority speaks WebSocket"})", .type = "application/json", .headers = {}}; },
        [held, target](mlibs::http::Socket& socket, const mlibs::http::Request& request) {
            if (request.path != target) return (void)socket.close(1008, std::format("the authority is at {}", target));
            held->serve(socket);
        });
    if (!started) return std::unexpected(started.error());
    state->server = std::move(*started);
    return std::make_unique<Authority>(std::move(state));
}

mcpplibs::os::net::endpoint Authority::local() const { return state_->server->local(); }
const crypto::PublicKey& Authority::public_key() const noexcept { return state_->options.identity.public_key(); }
Subject& Authority::subject() noexcept { return *state_->subject; }

std::expected<Invited, std::string> Authority::invite(openas::Grant grant, std::optional<crypto::PublicKey> to) { return state_->invite(std::move(grant), to); }

SignedHead Authority::head() const { return state_->signed_head(state_->options.facts->head()); }

std::expected<Handoff, std::string> Authority::hand_off(const crypto::PublicKey& to, std::string at, std::optional<crypto::Signature> by_owner) {
    auto handed = state_->hand_off(to, std::move(at), by_owner);
    if (handed)
        state_->options.facts->record({.id = 0, .subject = "authority", .operation = "authority.handoff", .effect = openas::Effect::irreversible,
                                       .actor = {openas::Kind::person, "host", {}}, .outcome = "done",
                                       .text = std::format("the workspace handed to {} (key {}…) at {} facts", handed->at, short_key(handed->to), handed->head.count),
                                       .request = std::format(R"({{"op":"authority.handoff","to":{},"at":{}}})", json_text(handed->to.hex()), json_text(handed->at)), .at = {},
                                       .basis = {}, .seal = {}});
    return handed;
}

std::optional<Handoff> Authority::moved() const {
    std::scoped_lock lock(state_->mutex);
    return state_->moved;
}

const std::optional<Handoff>& Authority::took_over() const noexcept { return state_->took_over; }

Trust Authority::trust() const {
    std::scoped_lock lock(state_->mutex);
    return state_->trust;
}

void Authority::serve(std::vector<Subject*> subjects) {
    subjects.push_back(state_->subject.get());
    if (subjects == state_->subjects) return;
    state_->subjects = std::move(subjects);
    const std::scoped_lock lock(state_->mutex);
    for (const auto& connection : state_->connections) connection->session.reset();
}

std::size_t Authority::poll() {
    std::vector<std::shared_ptr<Connection>> connections;
    std::deque<Fact> noted;
    {
        std::scoped_lock lock(state_->mutex);
        noted.swap(state_->noted);
        std::erase_if(state_->connections, [](const std::shared_ptr<Connection>& one) {
            std::scoped_lock inner(one->mutex);
            return one->closed && one->asked.empty();
        });
        connections = state_->connections;
    }
    for (Fact& fact : noted) state_->options.facts->record(std::move(fact));
    std::size_t served = 0;
    const auto began = std::chrono::steady_clock::now();
    for (const auto& connection : connections) {
        // Its grant has ended: so has what it admitted.
        if (connection->grant && connection->grant->until && state_->now() >= *connection->grant->until) {
            std::scoped_lock lock(connection->mutex);
            if (connection->revoked.empty())
                connection->revoked = std::format("the grant ended at {}: ask the workspace's owner for a new invitation", openas::format_time(*connection->grant->until));
        }
        std::deque<std::string> asked;
        {
            // In turns: of each at least one, and more while this turn is short. The rest waits for the next.
            std::scoped_lock lock(connection->mutex);
            if (!connection->revoked.empty()) continue;
            while (!connection->asked.empty() && (asked.empty() || (asked.size() < most_requests && std::chrono::steady_clock::now() - began < longest_turn))) {
                connection->asked_bytes -= std::min(connection->asked_bytes, connection->asked.front().size());
                asked.push_back(std::move(connection->asked.front()));
                connection->asked.pop_front();
            }
        }
        for (auto message = asked.begin(); message != asked.end(); ++message) {
            // A turn that has grown long ends here; what is left goes back to the front, in its order.
            if (message != asked.begin() && std::chrono::steady_clock::now() - began >= longest_turn) {
                std::scoped_lock lock(connection->mutex);
                if (connection->revoked.empty())
                    for (auto left = asked.end(); left != message;) connection->asked_bytes += (--left)->size(), connection->asked.push_front(std::move(*left));
                break;
            }
            // An answer may come later (a subject that is a program of its own): the connection's, whenever it does.
            state_->serve_request(*connection, *message, [connection](std::string_view record) {
                std::scoped_lock lock(connection->mutex);
                connection->answered.emplace_back(record);
            });
            ++served;
        }
    }
    // What the requests changed, pushed to those subscribed (after the answers, which go first).
    for (const auto& connection : connections)
        if (connection->subscribed) state_->push(*connection);
    for (Subject* subject : state_->subjects) subject->poll();
    return served;
}

std::size_t Authority::connected() const {
    std::scoped_lock lock(state_->mutex);
    return static_cast<std::size_t>(std::ranges::count_if(state_->connections, [](const std::shared_ptr<Connection>& one) {
        std::scoped_lock inner(one->mutex);
        return !one->closed;
    }));
}

void Authority::close() {
    if (state_ && state_->server) state_->server->close();
}

// --- a participant ---

struct RemoteSession::State {
    std::optional<mlibs::http::Link> socket;
    std::optional<noise::Transport> transport;
    std::optional<crypto::SigningKey> identity;
    std::vector<std::uint8_t> binding;
    openas::Actor actor{openas::Kind::agent, {}, {}};
    crypto::PublicKey authority;
    std::optional<SignedHead> head;  // the last checked
    std::deque<Pushed> pushed;       // pushes read while a request waited, for the next `poll`
    std::uint64_t cursor = 0;
    std::optional<double> round_trip;
    std::uint64_t seq = 0;
    std::string ended;  // why there is no session any more: the authority ended it (`refused`), or the connection was lost
    std::string_view ended_as = openas::error_code::refused;
    std::chrono::milliseconds wait{5000};
    Pieces pieces;
    bool live = false;
    std::uint64_t number = 0;
    std::map<std::uint64_t, Reply> waiting;  // live: what was asked and is not answered, by the `re` it was given

    // The session is over: said once, and to everyone who waits.
    void end(std::string why) {
        if (ended.empty()) ended = why.empty() ? std::string("the connection to the authority ended") : std::move(why), ended_as = "unavailable";
        for (const auto& [re, reply] : std::exchange(waiting, {}))
            if (reply) {
                reply(std::format(R"({{"kind":"error","code":"{}","text":{}}})", ended_as, json_text(ended)));
                reply(R"({"kind":"result","exitCode":1})");
            }
    }
    // An answer's record, to who asked.
    void give(std::string_view record) {
        const auto read = mlibs::json::Document::parse(record, "record");
        const auto re = read ? read->root()["re"].integer() : std::nullopt;
        const auto found = re ? waiting.find(static_cast<std::uint64_t>(*re)) : waiting.end();
        if (found == waiting.end()) return;
        const Reply reply = found->second;
        if (ends_answer(record)) waiting.erase(found);
        if (reply) reply(record);
    }

    // A record the authority sent on its own: a ping answered, a push kept, an end said. False: an answer's record.
    bool took(std::string_view record) {
        if (record.starts_with(R"({"kind":"ping")")) {
            auto ping = mlibs::json::Document::parse(record, "ping");
            if (!ping) return true;
            if (const auto trip = ping->root()["rtt"].number()) round_trip = *trip;
            const std::string pong = std::format(R"({{"pong":{}}})", ping->root()["n"].integer().value_or(0));
            (void)send_sealed(*transport, *socket, pong);
            return true;
        }
        if (record.starts_with(R"({"kind":"changes")")) {
            auto parsed = mlibs::json::Document::parse(record, "changes");
            if (!parsed) return true;
            const auto root = parsed->root();
            Pushed one{.changes = {}, .cursor = static_cast<std::uint64_t>(root["cursor"].integer().value_or(0)), .lost = root["lost"].boolean().value_or(false),
                       .coalesced = static_cast<std::size_t>(root["coalesced"].integer().value_or(0))};
            for (const auto& change : root["changes"].items()) one.changes.push_back(change.dump());
            if (root["sources"]) one.sources = root["sources"].dump();
            const std::string ack = std::format(R"({{"ack":{}}})", one.cursor);
            (void)send_sealed(*transport, *socket, ack);
            pushed.push_back(std::move(one));
            return true;
        }
        if (record.starts_with(R"({"kind":"closed")")) {
            auto said = mlibs::json::Document::parse(record, "closed");
            ended = said ? said->root()["text"].text().value_or("the authority ended the session") : std::string("the authority ended the session");
            return true;
        }
        return false;
    }
    // What arrived and waits, read without waiting.
    void drain() {
        while (socket && transport && ended.empty()) {
            auto got = socket->receive(std::chrono::milliseconds(0));
            if (!got) return end(std::format("the connection to the authority was lost: {}", got.error()));
            if (!*got) {
                if (const auto closed = socket->closed()) end(std::format("the authority closed the session: {}", closed->reason.empty() ? std::format("closed ({})", closed->code) : closed->reason));
                return;
            }
            const auto whole = pieces.take(*transport, (*got)->data);
            if (!whole) return end(whole.error());
            if (!*whole) continue;
            const std::string& record = **whole;
            if (!took(record)) give(record);
            else if (!ended.empty()) end(ended);
        }
    }
};

namespace {

// Where an invitation or a handoff says an authority is: an address as it stands, or `host:port` and the path.
std::string address_of(std::string_view at, std::string_view target) { return at.contains("://") ? std::string(at) : std::format("ws://{}{}", at, target); }
std::string shown_identity(const crypto::SigningKey& identity) { return std::format(R"({{"identity":{}}})", json_text(identity.public_key().hex())); }

}  // namespace

// The channel being made: the WebSocket opened, the handshake (the identity's channel key, the authority's checked as soon
// as it is shown, `shown` carried in the last message), then the authority's admission or refusal; one that handed its
// workspace on followed once, where the handoff verifies and comes from the authority expected.
struct Joining::State {
    std::string address, shown;
    Opens opens;
    std::optional<crypto::SigningKey> identity;
    crypto::PublicKey authority;
    std::optional<noise::Key> channel_key;  // the authority's, as its channel shows it
    std::optional<mlibs::http::Link> link;
    std::optional<noise::Handshake> handshake;
    std::optional<noise::Transport> transport;
    std::vector<std::uint8_t> binding;
    Pieces pieces;
    bool followed = false, over = false;

    std::expected<void, std::string> begin() {
        const auto expected = noise::channel_key(authority);
        if (!expected) return std::unexpected(std::format("the authority's key is no identity: {}", expected.error().text()));
        channel_key.emplace(*expected);
        auto opened = opens ? opens(address) : mlibs::http::Link::open(address);
        if (!opened) return std::unexpected(opened.error());
        link.emplace(std::move(*opened));
        auto begun = noise::Handshake::initiator(noise::StaticKey::from_identity(*identity));
        if (!begun) return std::unexpected(std::string("a handshake could not begin"));
        handshake.emplace(std::move(*begun));
        transport.reset();
        return {};
    }
    // The next message, when one is there.
    std::expected<std::optional<std::string>, std::string> next() {
        auto got = link->receive(std::chrono::milliseconds(0));
        if (!got) return std::unexpected(std::format("no authority at {}: {}", address, got.error()));
        if (*got) return std::optional(std::move((*got)->data));
        if (const auto closed = link->closed()) return std::unexpected(closed->reason.empty() ? std::format("closed ({})", closed->code) : closed->reason);
        return std::optional<std::string>();
    }
    std::expected<std::unique_ptr<RemoteSession::State>, std::string> step() {
        while (!transport) {
            if (handshake->next() == noise::Handshake::Next::write) {
                // What it shows goes in the last message, encrypted to the authority already checked.
                auto message = handshake->remote_key() ? handshake->write(bytes_of(shown)) : handshake->write();
                if (!message || !link->send(text_of(*message), true)) return std::unexpected(std::string("the handshake could not be sent"));
            } else if (handshake->next() == noise::Handshake::Next::read) {
                auto message = next();
                if (!message) return std::unexpected(std::format("the handshake ended: {}", message.error()));
                if (!*message) return nullptr;
                if (!handshake->read(bytes_of(**message))) return std::unexpected(std::string("the authority's handshake was not authentic"));
                // The authority's key, as soon as it is shown: another one is not the authority meant.
                if (const auto key = handshake->remote_key(); key && *key != *channel_key) {
                    (void)link->close(1008, "not the authority expected");
                    return std::unexpected(std::string("the peer's key is not the authority's expected: the connection is ended"));
                }
            } else {
                binding = handshake->hash();
                auto split = handshake->split();
                if (!split) return std::unexpected(std::string("the channel could not be made"));
                transport.emplace(std::move(*split));
            }
        }
        // The authority's decision, the first message on the channel: admitted as an actor, or refused with why.
        auto first = next();
        if (!first) return std::unexpected(std::format("the authority did not admit this identity: {}", first.error()));
        if (!*first) return nullptr;
        auto opened = pieces.take(*transport, **first);
        if (!opened) return std::unexpected(std::format("the authority's admission: {}", opened.error()));
        if (!*opened) return nullptr;
        auto said = mlibs::json::Document::parse(**opened, "admission");
        if (!said) return std::unexpected(std::string("the authority's admission is no JSON"));
        const auto kind = said->root()["kind"].text().value_or("");
        if (kind == "refused") {
            const std::string why = std::format("the authority refused this identity: {}", said->root()["text"].text().value_or(""));
            if (followed || !said->root()["moved"]) return std::unexpected(why);
            const auto moved = read_handoff(said->root()["moved"].dump());
            if (!moved) return std::unexpected(why);
            if (moved->from != authority) return std::unexpected(std::format("{}; its handoff is another authority's", why));
            if (auto checked = verify(*moved); !checked) return std::unexpected(std::format("{}; its handoff does not verify: {}", why, checked.error()));
            followed = true;
            authority = moved->to;
            address = address_of(moved->at, moved->target);
            if (auto begun = begin(); !begun) return std::unexpected(std::format("{}; {}", why, begun.error()));
            return nullptr;
        }
        if (kind != "admitted") return std::unexpected(std::format("the authority said `{}` where it admits or refuses", kind));
        const std::string actor = said->root()["actor"].text().value_or("");
        auto state = std::make_unique<RemoteSession::State>();
        state->binding = std::move(binding);
        state->actor = openas::parse(actor).value_or(openas::Actor{openas::Kind::agent, actor, {}});
        state->authority = authority;
        state->identity = std::move(identity);
        state->transport = std::move(transport);
        state->socket = std::move(link);
        return state;
    }
};

Joining::Joining(std::unique_ptr<State> state) : state_(std::move(state)) {}
Joining::Joining(Joining&&) noexcept = default;
Joining& Joining::operator=(Joining&&) noexcept = default;
Joining::~Joining() = default;

namespace {
std::expected<std::unique_ptr<Joining::State>, std::string> joining(std::string address, std::string shown, const crypto::SigningKey& identity, const crypto::PublicKey& authority, Opens opens) {
    auto kept = crypto::SigningKey::from_seed(identity.seed().view());
    if (!kept) return std::unexpected(kept.error().text());
    auto state = std::make_unique<Joining::State>();
    state->address = std::move(address);
    state->shown = std::move(shown);
    state->opens = std::move(opens);
    state->identity.emplace(std::move(*kept));
    state->authority = authority;
    if (auto begun = state->begin(); !begun) return std::unexpected(begun.error());
    return state;
}
// A joining waited for.
std::expected<std::unique_ptr<RemoteSession>, std::string> waited(std::expected<Joining, std::string> begun, std::chrono::milliseconds patience) {
    if (!begun) return std::unexpected(begun.error());
    for (const auto until = std::chrono::steady_clock::now() + patience;;) {
        auto made = begun->poll();
        if (!made || *made) return made;
        if (std::chrono::steady_clock::now() > until) return std::unexpected(std::format("the authority did not answer within {} ms", patience.count()));
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
}  // namespace

RemoteSession::RemoteSession(std::unique_ptr<State> state) : state_(std::move(state)) {}
RemoteSession::~RemoteSession() {
    if (state_ && state_->socket) {
        (void)state_->socket->close();
        state_->socket->shutdown();
    }
}

namespace {
// Base64 as an address may hold it (RFC 4648's own for URLs), and back.
std::string for_address(std::string_view text) {
    std::string out = mlibs::base64::encode(bytes_of(text));
    while (out.ends_with('=')) out.pop_back();
    std::ranges::replace(out, '+', '-');
    std::ranges::replace(out, '/', '_');
    return out;
}
std::expected<std::string, std::string> from_address(std::string text) {
    std::ranges::replace(text, '-', '+');
    std::ranges::replace(text, '_', '/');
    while (text.size() % 4 != 0) text += '=';
    const auto bytes = mlibs::base64::decode(text);
    if (!bytes) return std::unexpected(bytes.error());
    return std::string(text_of(*bytes));
}
}  // namespace

std::string join_route(const Invitation& invitation, std::string_view code) {
    return std::format("join:{}{}{}", for_address(invitation.json()), code.empty() ? "" : ":", code.empty() ? std::string() : for_address(code));
}
std::expected<std::optional<JoinRoute>, std::string> read_join_route(std::string_view route) {
    constexpr std::string_view begins = "join:";
    if (!route.starts_with(begins)) return std::nullopt;
    route.remove_prefix(begins.size());
    const auto colon = route.find(':');
    const auto json = from_address(std::string(route.substr(0, colon)));
    if (!json) return std::unexpected(std::format("the link's invitation does not read: {}", json.error()));
    auto invitation = read_invitation(*json);
    if (!invitation) return std::unexpected(std::format("the link's invitation does not read: {}", invitation.error()));
    JoinRoute out{.invitation = std::move(*invitation), .code = {}};
    if (colon != std::string_view::npos) {
        auto code = from_address(std::string(route.substr(colon + 1)));
        if (!code) return std::unexpected(std::format("the link's code does not read: {}", code.error()));
        out.code = std::move(*code);
    }
    return out;
}

std::expected<Joining, std::string> Joining::connect(std::string_view address, const crypto::SigningKey& identity, const crypto::PublicKey& authority, Opens opens) {
    auto state = joining(std::string(address), shown_identity(identity), identity, authority, std::move(opens));
    if (!state) return std::unexpected(state.error());
    return Joining(std::move(*state));
}
std::expected<Joining, std::string> Joining::join(const Invitation& invitation, const crypto::SigningKey& identity, std::string_view code, Opens opens) {
    std::string shown = std::format(R"({{"identity":{},"invitation":{})", json_text(identity.public_key().hex()), invitation.json());
    if (!code.empty()) shown += std::format(R"(,"code":{})", json_text(code));
    auto state = joining(address_of(invitation.at, invitation.target), shown + "}", identity, invitation.authority, std::move(opens));
    if (!state) return std::unexpected(std::format("the invitation's address `{}`: {}", invitation.at, state.error()));
    return Joining(std::move(*state));
}
std::expected<std::unique_ptr<RemoteSession>, std::string> Joining::poll() {
    if (state_->over) return std::unexpected(std::string("this joining is over"));
    auto made = state_->step();
    if (!made) {
        state_->over = true;
        return std::unexpected(made.error());
    }
    if (!*made) return nullptr;
    state_->over = true;
    return std::make_unique<RemoteSession>(std::move(*made));
}

std::expected<std::unique_ptr<RemoteSession>, std::string> RemoteSession::connect(mcpplibs::os::net::endpoint at, std::string_view target, const crypto::SigningKey& identity,
                                                                                  const crypto::PublicKey& authority, std::chrono::milliseconds patience) {
    return waited(Joining::connect(address_of(at.to_string(), target), identity, authority), patience);
}

std::expected<std::unique_ptr<RemoteSession>, std::string> RemoteSession::join(const Invitation& invitation, const crypto::SigningKey& identity, std::string_view code,
                                                                               std::chrono::milliseconds patience, Opens opens) {
    return waited(Joining::join(invitation, identity, code, std::move(opens)), patience);
}

Sealed RemoteSession::seal(std::string_view line) {
    Sealed sealed{.seq = ++state_->seq, .line = canonical(line), .signature = {}};
    sealed.signature = state_->identity->sign(signed_bytes(state_->binding, sealed.seq, mlibs::hash::sha256(sealed.line)));
    return sealed;
}

void RemoteSession::request(std::string_view line, const Reply& reply) {
    if (!state_->live) return send(seal(line), reply);
    // Numbered by this session, whatever the line's own `re` (its answers go to `reply` alone).
    const std::uint64_t re = ++state_->number;
    state_->waiting.emplace(re, reply);
    auto read = mlibs::json::Document::parse(line, "request");
    std::string numbered = std::format(R"({{"re":{})", re);
    if (read && read->root().is_object())
        for (const auto& [name, value] : read->root().members())
            if (name != "re") numbered += std::format(",{}:{}", json_text(name), value.dump());
    const Sealed sealed = seal(numbered + "}");
    const std::string message = std::format(R"({{"seq":{},"line":{},"signature":{}}})", sealed.seq, json_text(sealed.line), json_text(sealed.signature.hex()));
    if (!state_->ended.empty()) return state_->end({});
    if (!send_sealed(*state_->transport, *state_->socket, message)) state_->end("a request could not be sent to the authority");
}
void RemoteSession::live() noexcept { state_->live = true; }
void RemoteSession::poll() {
    if (state_->live) state_->drain();
}
const std::string& RemoteSession::lost() const noexcept { return state_->ended; }

void RemoteSession::send(const Sealed& sealed, const Reply& reply) {
    const auto fail = [&](std::string_view code, std::string_view why) {
        if (!reply) return;
        reply(std::format(R"({{"kind":"error","code":{},"text":{}}})", json_text(code), json_text(why)));
        reply(R"({"kind":"result","exitCode":1})");
    };
    if (!state_->socket || !state_->transport) return fail("unavailable", "the session with the authority is closed");
    // What the authority said while nothing was asked: pings answered, pushes kept, a session it ended (a
    // revocation) refused as it said.
    state_->drain();
    if (!state_->ended.empty()) return fail(state_->ended_as, state_->ended);
    const std::string message = std::format(R"({{"seq":{},"line":{},"signature":{}}})", sealed.seq, json_text(sealed.line), json_text(sealed.signature.hex()));
    if (!send_sealed(*state_->transport, *state_->socket, message)) return fail("unavailable", "the request could not be sent to the authority");
    // The answer's records, until its result: the authority answers when its owner polls.
    const auto deadline = std::chrono::steady_clock::now() + std::max(state_->wait, std::chrono::milliseconds(30000));
    while (std::chrono::steady_clock::now() < deadline) {
        auto got = state_->socket->receive(std::chrono::milliseconds(50));
        if (!got) return fail("unavailable", std::format("the connection to the authority was lost: {}", got.error()));
        if (!*got) {
            if (const auto closed = state_->socket->closed()) return fail("unavailable", std::format("the authority closed the session: {}", closed->reason));
            continue;
        }
        const auto whole = state_->pieces.take(*state_->transport, (*got)->data);
        if (!whole) return fail("unavailable", whole.error());
        if (!*whole) continue;
        const std::string& record = **whole;
        // Pings, pushes and an end are the authority's own; an end refuses this request and every one after it.
        if (state_->took(record)) {
            if (!state_->ended.empty()) return fail(state_->ended_as, state_->ended);
            continue;
        }
        if (reply) reply(record);
        if (ends_answer(record)) return;
    }
    fail("unavailable", "the authority did not answer in time");
}

namespace {

// The data of an answer's records, or why there is none.
std::expected<mlibs::json::Document, std::string> data_of(const std::vector<std::string>& records) {
    for (const std::string& record : records) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) continue;
        const auto kind = parsed->root()["kind"].text().value_or("");
        if (kind == "data") {
            auto data = mlibs::json::Document::parse(parsed->root()["data"].dump(), "data");
            if (!data) return std::unexpected(data.error().text());
            return std::move(*data);
        }
        if (kind == "error") return std::unexpected(parsed->root()["text"].text().value_or("the authority answered an error"));
    }
    return std::unexpected(std::string("the authority answered no data"));
}

}  // namespace

std::expected<SignedHead, std::string> RemoteSession::check(const std::optional<SignedHead>& kept) {
    const auto ask = [&](std::string_view line) {
        std::vector<std::string> records;
        request(line, [&](std::string_view record) { records.emplace_back(record); });
        return data_of(records);
    };
    const std::uint64_t from = kept && kept->head.count > 0 ? kept->head.count - 1 : 0;
    auto first = ask(kept && kept->head.count > 0 ? std::format(R"({{"op":"chain","from":{},"limit":4096}})", from) : std::string(R"({"op":"chain"})"));
    if (!first) return std::unexpected(std::format("the authority's head could not be read: {}", first.error()));
    auto now = read_head(first->root()["signed"].dump());
    if (!now) return std::unexpected(std::format("the authority's head is not signed: {}", now.error()));
    if (now->authority != state_->authority || !crypto::verify(now->authority, now->signed_text(), now->signature))
        return std::unexpected(std::string("the authority's head is not signed by the authority this session reached"));
    // A head kept of another authority: this one holds the workspace by a handoff from that one, or it is a fork.
    if (kept && kept->authority != state_->authority) {
        const auto shown = first->root()["signed"]["handoff"];
        std::expected<Handoff, std::string> handoff = std::unexpected(std::string("none shown"));
        if (shown) handoff = read_handoff(shown.dump());
        if (!handoff || handoff->from != kept->authority || handoff->to != state_->authority || !verify(*handoff))
            return std::unexpected(std::format("the head kept is {}…'s, and this authority shows no handoff from it: it is a fork of the workspace, not the workspace",
                                               kept->authority.hex().substr(0, 16)));
        if (handoff->head.count < kept->head.count)
            return std::unexpected(std::string("the handoff's head is shorter than the head kept: the history was cut before it was handed on"));
    }
    if (kept && kept->head.count > 0) {
        const std::uint64_t count = kept->head.count;
        const std::string rewritten = std::format("the authority's book differs from the head kept at {} facts: its history was rewritten since (keep the head and the facts "
                                                  "you saw: they show it, signed)", count);
        if (now->head.count < count) return std::unexpected(std::format("the authority's book holds {} facts, fewer than the {} of the head kept: its history was cut", now->head.count, count));
        // The kept head's link, then each link after it following from the one before, to the head now.
        std::optional<mlibs::hash::Link> before;
        for (auto page = std::move(*first);;) {
            const auto links = page.root()["links"].items();
            if (links.empty()) return std::unexpected(rewritten);
            for (const auto& item : links) {
                const auto index = item["index"].integer();
                const auto entry = mlibs::hash::digest_of_hex(item["entry"].text().value_or(""));
                const auto previous = mlibs::hash::digest_of_hex(item["previous"].text().value_or(""));
                const auto hash = mlibs::hash::digest_of_hex(item["hash"].text().value_or(""));
                if (!index || !entry || !previous || !hash) return std::unexpected(std::string("the authority's links are malformed"));
                const mlibs::hash::Link link{.index = static_cast<std::uint64_t>(*index), .entry = *entry, .previous = *previous, .hash = *hash};
                if (!before) {
                    if (link.index != count - 1 || link.hash != kept->head.hash) return std::unexpected(rewritten);
                } else if (link.index != before->index + 1 || link.previous != before->hash || link.hash != mlibs::hash::link_hash(link.previous, link.index, link.entry)) {
                    return std::unexpected(std::format("the authority's link {} does not follow from the one before it: its history is not one chain", link.index));
                }
                before = link;
                if (link.index + 1 == now->head.count) {
                    if (link.hash != now->head.hash) return std::unexpected(std::string("the authority's links do not come to the head it signed"));
                    state_->head = *now;
                    return *now;
                }
            }
            auto next = ask(std::format(R"({{"op":"chain","from":{},"limit":4096}})", before->index + 1));
            if (!next) return std::unexpected(std::format("the authority's links could not be read: {}", next.error()));
            page = std::move(*next);
        }
    }
    state_->head = *now;
    return *now;
}

const std::optional<SignedHead>& RemoteSession::head() const noexcept { return state_->head; }

std::expected<std::uint64_t, std::string> RemoteSession::subscribe(std::optional<std::uint64_t> since, std::string_view subject, std::string_view at) {
    std::string line = R"({"op":"subscribe")";
    if (since) line += std::format(R"(,"since":{})", *since);
    if (!subject.empty()) line += std::format(R"(,"subject":{})", json_text(subject));
    if (!at.empty()) line += std::format(R"(,"at":{})", json_text(at));
    std::vector<std::string> records;
    request(line + "}", [&](std::string_view record) { records.emplace_back(record); });
    auto data = data_of(records);
    if (!data) return std::unexpected(data.error());
    const auto cursor = static_cast<std::uint64_t>(data->root()["cursor"].integer().value_or(0));
    state_->cursor = cursor;
    return cursor;
}

std::size_t RemoteSession::poll(const std::function<void(const Pushed&)>& pushed) {
    state_->drain();
    std::size_t given = 0;
    while (!state_->pushed.empty()) {
        Pushed one = std::move(state_->pushed.front());
        state_->pushed.pop_front();
        state_->cursor = one.cursor;
        if (pushed) pushed(one);
        ++given;
    }
    return given;
}

std::uint64_t RemoteSession::cursor() const noexcept { return state_->cursor; }
std::optional<double> RemoteSession::round_trip() const noexcept { return state_->round_trip; }

const std::vector<std::uint8_t>& RemoteSession::binding() const noexcept { return state_->binding; }
const openas::Actor& RemoteSession::actor() const noexcept { return state_->actor; }

// --- the relay ---

struct Relay::State {
    RelayOptions options;
    std::unique_ptr<mlibs::http::Server> server;
    std::atomic<std::uint64_t> carried{0};
    std::atomic<std::size_t> connected{0};
    std::atomic<bool> closing{false};

    // One participant carried: the authority reached for it, then each message forwarded both ways until either ends.
    void carry(mlibs::http::Socket& participant) {
        auto connection = mcpplibs::os::net::connect(options.to);
        if (!connection) return (void)participant.close(1011, std::format("the relay reaches no authority at {}", options.to.to_string()));
        auto upstream = mlibs::http::Socket::connect(std::move(*connection), options.target, options.to.to_string(), options.wait);
        if (!upstream) return (void)participant.close(1011, std::format("the authority at {} did not take a WebSocket", options.to.to_string()));
        ++connected;
        std::atomic<bool> ended{false};
        const auto pump = [&](mlibs::http::Socket& from, mlibs::http::Socket& into) {
            while (!ended && !closing) {
                auto message = from.receive(std::chrono::milliseconds(100));
                if (!message || (!*message && from.closed())) break;
                if (!*message) continue;
                if (options.seen) options.seen((*message)->data);
                if (!into.send((*message)->data, (*message)->binary)) break;
                ++carried;
            }
            ended = true;
        };
        std::jthread back([&] { pump(*upstream, participant); });
        pump(participant, *upstream);
        back.join();
        (void)upstream->close();
        (void)participant.close();
        --connected;
    }
};

Relay::Relay(std::unique_ptr<State> state) : state_(std::move(state)) {}
Relay::~Relay() { close(); }

std::expected<std::unique_ptr<Relay>, std::string> Relay::start(RelayOptions options) {
    auto state = std::make_unique<State>();
    state->options = std::move(options);
    State* held = state.get();
    mlibs::http::ServerOptions server{.at = held->options.at, .limits = {}, .socket = {}, .connections = 64, .idle = std::chrono::milliseconds(30000), .secure = {}};
    auto started = mlibs::http::Server::start(
        std::move(server),
        [](const mlibs::http::Request&) { return mlibs::http::Reply{.status = 404, .body = R"({"error":"a relay carries WebSocket"})", .type = "application/json", .headers = {}}; },
        [held](mlibs::http::Socket& socket, const mlibs::http::Request& request) {
            if (request.path != held->options.target) return (void)socket.close(1008, std::format("the relay carries {}", held->options.target));
            held->carry(socket);
        });
    if (!started) return std::unexpected(started.error());
    state->server = std::move(*started);
    return std::make_unique<Relay>(std::move(state));
}

mcpplibs::os::net::endpoint Relay::local() const { return state_->server->local(); }
std::uint64_t Relay::carried() const noexcept { return state_->carried; }
std::size_t Relay::connected() const noexcept { return state_->connected; }
void Relay::close() {
    if (!state_ || !state_->server) return;
    state_->closing = true;
    state_->server->close();
}

}  // namespace meng::agent::remote
