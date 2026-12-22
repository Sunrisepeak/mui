// mstudio join | relay, and `open --share` (cli.cppm; the plan 2026-12-21's CO1): the workbench shared with other
// machines. `open --share` makes the window the workspace's authority (mstudio.project's `share`), `open --join` one
// that follows it; `join` is a
// participant without a window — an invitation and its code, then requests a line each, answered as the authority's
// subjects answer them, the head of its book checked against the one kept from before; `relay` carries the channel
// for a participant that cannot reach the authority, ciphertext alone.
module mstudio.cli;

import std;
import mcpplibs.os;
import mlibs.crypto;
import mlibs.http;
import mlibs.http.tls;
import meng.agent.remote;

namespace mstudio::cli {

namespace {

namespace os = mcpplibs::os;
namespace remote = meng::agent::remote;
using meng::agent::json_text;

// An identity: a file holding its seed as hex, or the keyring's under `account` (made there on first use), or — the
// keyring unavailable — one for this run alone (said).
std::expected<mlibs::crypto::SigningKey, std::string> identity_of(const std::optional<std::string>& file, std::string_view account, std::ostream& err) {
    if (file) {
        const auto text = os::fs::read(os::fs::from_utf8(*file));
        if (!text) return std::unexpected(std::format("`--key {}`: {}", *file, text.error().message()));
        std::string hex = *text;
        while (!hex.empty() && (hex.back() == '\n' || hex.back() == '\r' || hex.back() == ' ')) hex.pop_back();
        const auto seed = mlibs::crypto::from_hex(hex);
        if (!seed) return std::unexpected(std::format("`--key {}`: its seed as 64 hexadecimal digits", *file));
        auto key = mlibs::crypto::SigningKey::from_seed(*seed);
        if (!key) return std::unexpected(std::format("`--key {}`: {}", *file, key.error().text()));
        return std::move(*key);
    }
    const mlibs::crypto::KeyName name{.service = "mstudio", .account = account};
    if (auto kept = mlibs::crypto::load(name)) return std::move(*kept);
    auto made = mlibs::crypto::SigningKey::generate();
    if (auto stored = mlibs::crypto::store(made, name); !stored)
        err << std::format("mstudio: the keyring keeps no key ({}): this run's identity is its own; `--key FILE` keeps one\n", stored.error().text());
    return made;
}

// A connection to an authority, under TLS where its address says so. Its certificate is not what tells the authority: its
// key is, checked in the handshake inside (meng.agent.remote).
std::expected<mlibs::http::Link, std::string> opens(std::string_view address) {
    return address.starts_with("wss://") ? mlibs::http::tls::open(address, {.authorities = {}, .verify = false}) : mlibs::http::Link::open(address);
}
// `--tls`: a certificate's chain and its key in one PEM file, or one made for this run.
std::expected<mlibs::http::tls::Secure, std::string> under_tls(std::string_view named, const os::net::endpoint& at, std::string_view address) {
    mlibs::http::tls::Identity identity;
    if (named == "self-signed") {
        const auto host = [](std::string_view text) { return std::string(text.substr(0, text.rfind(':'))); };
        std::vector<std::string> names{"localhost", "127.0.0.1"};
        if (!address.empty()) names.push_back(host(address));
        else if (const std::string own = host(at.to_string()); own != "0.0.0.0" && own != "[::]") names.push_back(own);
        auto made = mlibs::http::tls::self_signed(std::span<const std::string>(names));
        if (!made) return std::unexpected(made.error());
        identity = std::move(*made);
    } else {
        const auto text = os::fs::read(os::fs::from_utf8(named));
        if (!text) return std::unexpected(std::format("`--tls {}`: {}", named, text.error().message()));
        identity = {.certificate = std::string(*text), .key = std::string(*text)};  // each reader takes its own blocks of it
    }
    return mlibs::http::tls::server(identity);
}

}  // namespace

std::expected<remote::AuthorityOptions, std::string> sharing(std::string_view listen, std::string_view address, std::string_view tls, std::ostream& err) {
    auto at = os::net::endpoint::parse(listen);
    if (!at) return std::unexpected(std::format("`--share {}` is where it listens, HOST:PORT (0.0.0.0:7700 for other machines)", listen));
    auto identity = identity_of(std::nullopt, "workbench", err);
    if (!identity) return std::unexpected(identity.error());
    remote::AuthorityOptions options{.identity = std::move(*identity), .owner = {}, .at = *at, .target = "/agent", .address = std::string(address)};
    if (!tls.empty()) {
        auto secure = under_tls(tls, *at, address);
        if (!secure) return std::unexpected(secure.error());
        options.secure = std::move(*secure);
    }
    return options;
}

std::expected<editors::Following::Options, std::string> joining(const meng::agent::Arguments& arguments, std::ostream& err) {
    const std::string named = arguments.value("join").value_or("");
    const auto text = os::fs::read(os::fs::from_utf8(named));
    if (!text) return std::unexpected(std::format("`--join {}`: {}", named, text.error().message()));
    auto invitation = remote::read_invitation(*text);
    if (!invitation) return std::unexpected(std::format("`--join {}`: {}", named, invitation.error()));
    auto identity = identity_of(arguments.value("key"), "participant", err);
    if (!identity) return std::unexpected(identity.error());
    return editors::Following::Options{.invitation = std::move(*invitation), .code = arguments.value("code").value_or(""), .identity = std::move(*identity), .kept = {},
                                       .told = [&err](std::string_view what) { err << std::format("mstudio open: {}\n", what) << std::flush; }, .opens = opens};
}

int join(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err) {
    const std::string named = arguments.value("invitation").value_or("");
    const auto text = os::fs::read(os::fs::from_utf8(named));
    if (!text) {
        err << std::format("mstudio join: `{}`: {}\n", named, text.error().message());
        return 2;
    }
    auto invitation = remote::read_invitation(*text);
    if (!invitation) {
        err << std::format("mstudio join: {}: {}\n", named, invitation.error());
        return 2;
    }
    auto identity = identity_of(arguments.value("key"), "participant", err);
    if (!identity) {
        err << std::format("mstudio join: {}\n", identity.error());
        return 1;
    }
    auto session = remote::RemoteSession::join(*invitation, *identity, arguments.value("code").value_or(""), std::chrono::milliseconds(5000), opens);
    if (!session) {
        err << std::format("mstudio join: {}\n", session.error());
        return 1;
    }
    // The head kept from before: the authority's now must follow from it.
    const std::optional<std::string> head_file = arguments.value("head");
    std::optional<remote::SignedHead> kept;
    if (head_file)
        if (const auto held = os::fs::read(os::fs::from_utf8(*head_file)))
            if (auto read = remote::read_head(*held)) kept = std::move(*read);
    auto checked = (*session)->check(kept);
    if (!checked) {
        err << std::format("mstudio join: the authority's history is not the one kept: {}\n", checked.error());
        return 1;
    }
    out << std::format(R"({{"joined":{{"as":{},"authority":{},"facts":{}}}}})", json_text(openas::format((*session)->actor())), json_text(invitation->authority.hex()),
                       checked->head.count)
        << '\n';
    // The requests: one given, or a line each from the input until it ends.
    int code = 0;
    const auto send = [&](std::string_view line) {
        (*session)->request(line, [&](std::string_view record) {
            out << record << '\n';
            if (record.contains("\"kind\":\"result\"") && !record.contains("\"exitCode\":0")) code = 1;
        });
    };
    if (const auto one = arguments.value("request")) send(*one);
    else
        for (std::string line; std::getline(std::cin, line);)
            if (!line.empty()) send(line);
    // The head now, kept for the next time.
    if (head_file)
        if (auto now = (*session)->check(checked ? std::optional<remote::SignedHead>(*checked) : std::nullopt))
            (void)os::fs::write(os::fs::from_utf8(*head_file), now->json() + "\n");
    return code;
}

int relay(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err) {
    const auto at = os::net::endpoint::parse(arguments.value("listen").value_or("127.0.0.1:0"));
    const auto to = os::net::endpoint::parse(arguments.value("to").value_or(""));
    if (!at || !to) {
        err << "mstudio relay: `--listen HOST:PORT` where it listens, `--to HOST:PORT` the authority it carries to\n";
        return 2;
    }
    auto started = remote::Relay::start({.at = *at, .to = *to, .target = "/agent", .seen = {}, .wait = std::chrono::milliseconds(5000)});
    if (!started) {
        err << std::format("mstudio relay: {}\n", started.error());
        return 1;
    }
    out << std::format(R"({{"relay":{{"at":{},"to":{}}}}})", json_text((*started)->local().to_string()), json_text(to->to_string())) << '\n' << std::flush;
    // Until its time ends, or its input does (a person's Ctrl-D, the end of a pipe).
    double seconds = 0;
    if (const auto given = arguments.value("seconds")) (void)std::from_chars(given->data(), given->data() + given->size(), seconds);
    if (seconds > 0) std::this_thread::sleep_for(std::chrono::duration<double>(seconds));
    else
        for (std::string line; std::getline(std::cin, line);) {}
    (*started)->close();
    out << std::format(R"({{"carried":{}}})", (*started)->carried()) << '\n';
    return 0;
}

}  // namespace mstudio::cli
