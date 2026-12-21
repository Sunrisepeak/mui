// mstudio join | relay, and `open --share` (cli.cppm; the plan 2026-12-21's CO1): the workbench shared with other
// machines. `open --share` makes the window the workspace's authority (mstudio.editors' `authority_for`); `join` is a
// participant without a window — an invitation and its code, then requests a line each, answered as the authority's
// subjects answer them, the head of its book checked against the one kept from before; `relay` carries the channel
// for a participant that cannot reach the authority, ciphertext alone.
module mstudio.cli;

import std;
import mcpplibs.os;
import mlibs.crypto;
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

}  // namespace

std::expected<std::unique_ptr<remote::Authority>, std::string> share_workbench(editors::Studio& studio, std::string_view listen, std::string_view address, std::ostream& err) {
    auto at = os::net::endpoint::parse(listen);
    if (!at) return std::unexpected(std::format("`--share {}` is where it listens, HOST:PORT (0.0.0.0:7700 for other machines)", listen));
    auto identity = identity_of(std::nullopt, "workbench", err);
    if (!identity) return std::unexpected(identity.error());
    return editors::authority_for(studio, {.identity = std::move(*identity), .owner = {}, .at = *at, .target = "/agent", .address = std::string(address)});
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
    auto session = remote::RemoteSession::join(*invitation, *identity, arguments.value("code").value_or(""));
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
