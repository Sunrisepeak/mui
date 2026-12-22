// mstudio join | relay (the plan 2026-12-21's CO1): a participant without a window joins on an invitation and its code,
// asks a request signed by its key, keeps the head of the authority's book and checks it the next time; a relay
// starts where it is told and ends.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import openas;
import meng.agent;
import meng.agent.remote;
import mlibs.http;
import mlibs.http.tls;
import mstudio.cli;

using namespace mcpplibs::mtest;

namespace {

namespace fs = std::filesystem;
namespace agent = meng::agent;
namespace control = meng::agent::control;
namespace remote = meng::agent::remote;

struct Ran {
    int code;
    std::string out, err;
};

// A count: `count.add` adds to it.
class Count final : public agent::Subject {
public:
    std::string_view name() const noexcept override { return "count"; }
    std::string_view interface_name() const noexcept override { return "example.count@1"; }
    agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override {
        static constexpr std::array<control::Parameter, 1> parameters{{{"by", "integer", "how much", true}}};
        static constexpr std::array<control::CatalogEntry, 1> all{{
            {{"count.add", openas::Effect::reversible, false}, "Add to the count", parameters, "json", control::Cost::instant, "count.add of the opposite", false, false, false},
        }};
        return all;
    }
    control::Guide guide() const noexcept override { return {"A count.", {}}; }
    std::uint64_t state_hash() const override { return static_cast<std::uint64_t>(value) + 1; }
    void operate(std::string_view, const agent::Request& request, agent::Answer& answer) override {
        value += request["by"].integer().value_or(1);
        answer.changed("", "value", "set", std::to_string(value));
        answer.data(std::format(R"({{"count":{}}})", value));
    }
    std::int64_t value = 0;
};

// The command run while the authority serves what it is asked, as its owner's frame would.
Ran served(remote::Authority& authority, std::vector<std::string> args) {
    Ran out{0, {}, {}};
    std::atomic<bool> done{false};
    std::jthread running([&] {
        std::ostringstream said, errors;
        out.code = mstudio::cli::run(args, said, errors);
        out.out = said.str();
        out.err = errors.str();
        done = true;
    });
    while (!done) {
        (void)authority.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return out;
}

}  // namespace

static UTest cases{"mstudio.remote", [] {
    "mstudio join: an invitation and its code; a request signed and answered; the head kept and checked the next time"_test = [] {
        const fs::path root = fs::temp_directory_path() / std::format("mstudio-join-{}", std::random_device{}());
        fs::remove_all(root);
        fs::create_directories(root);
        Count count;
        auto authority = remote::Authority::start({&count}, {.access = std::make_shared<control::Access>(control::policy_of(control::Level::edit, std::vector<std::string>{}))});
        expect(fatal(authority.has_value())) << (authority ? "" : authority.error());
        auto invited = (*authority)->invite(*openas::parse_grant("agent:ada=reversible@count.*"));
        expect(fatal(invited.has_value()));
        (void)mcpplibs::os::fs::write(root / "invitation.json", invited->invitation.json());
        (void)mcpplibs::os::fs::write(root / "ada.key", "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60");
        const std::vector<std::string> base{"mstudio", "join", mcpplibs::os::fs::utf8(root / "invitation.json"), "--code", invited->code, "--key",
                                            mcpplibs::os::fs::utf8(root / "ada.key"), "--head", mcpplibs::os::fs::utf8(root / "head.json")};
        auto first = base;
        first.insert(first.end(), {"--request", R"({"op":"count.add","by":2})"});
        const Ran joined = served(**authority, first);
        expect(eq(joined.code, 0)) << joined.out << joined.err;
        expect(joined.out.contains(R"("as":"agent:ada")") && joined.out.contains(R"("count":2)")) << joined.out;
        expect(count.value == 2);
        expect(fs::exists(root / "head.json")) << "the head kept";
        // The next time: the same key, the head kept checked against the authority's now.
        auto second = base;
        second.insert(second.end(), {"--request", R"({"op":"count.add","by":3})"});
        const Ran again = served(**authority, second);
        expect(eq(again.code, 0) && again.out.contains(R"("count":5)")) << again.out << again.err;
        fs::remove_all(root);
    };

    "mstudio join over TLS (`wss://`), as a page served over https has to: the authority's key is checked inside it, whatever its certificate"_test = [] {
        const fs::path root = fs::temp_directory_path() / std::format("mstudio-join-tls-{}", std::random_device{}());
        fs::remove_all(root);
        fs::create_directories(root);
        Count count;
        const auto identity = mlibs::http::tls::self_signed({"localhost", "127.0.0.1"});
        expect(fatal(identity.has_value()));
        auto secure = mlibs::http::tls::server(*identity);
        expect(fatal(secure.has_value()));
        auto authority = remote::Authority::start({&count}, {.secure = *secure, .access = std::make_shared<control::Access>(control::policy_of(control::Level::edit, std::vector<std::string>{}))});
        expect(fatal(authority.has_value())) << (authority ? "" : authority.error());
        auto invited = (*authority)->invite(*openas::parse_grant("agent:ada=reversible@count.*"));
        expect(fatal(invited.has_value()));
        expect(invited->invitation.at.starts_with("wss://127.0.0.1:") && invited->invitation.at.ends_with("/agent")) << invited->invitation.at;
        (void)mcpplibs::os::fs::write(root / "invitation.json", invited->invitation.json());
        (void)mcpplibs::os::fs::write(root / "ada.key", "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60");
        const Ran joined = served(**authority, {"mstudio", "join", mcpplibs::os::fs::utf8(root / "invitation.json"), "--code", invited->code, "--key", mcpplibs::os::fs::utf8(root / "ada.key"),
                                                "--request", R"({"op":"count.add","by":2})"});
        expect(eq(joined.code, 0) && joined.out.contains(R"("count":2)")) << joined.out << joined.err;
        fs::remove_all(root);
    };

    "mstudio relay: it says where it listens and what it carries to, and ends when its time does"_test = [] {
        std::ostringstream out, err;
        const std::vector<std::string> args{"mstudio", "relay", "--to", "127.0.0.1:9", "--seconds", "0.1"};
        const int code = mstudio::cli::run(args, out, err);
        expect(eq(code, 0)) << out.str() << err.str();
        expect(out.str().contains(R"("relay":{"at":"127.0.0.1:)") && out.str().contains(R"("carried":0)")) << out.str();
    };
}};
