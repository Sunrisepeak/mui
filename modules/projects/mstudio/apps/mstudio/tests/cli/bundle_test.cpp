// mstudio pack | install (the plan 2026-12-21's WB4; acceptance 25): a plugin and a project's assets packed as a
// signed bundle; installed into a clean project — the plugin held to the suite before it is placed and enabled, the
// assets' blocks by their hashes — and refused when altered, signed by another publisher, or failing the suite.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import openas;
import omui.core;
import mlibs.delivery;
import mlibs.delivery.bundle;
import mlibs.crypto;
import mstudio;
import mstudio.cli;
import mstudio.assets;

using namespace mcpplibs::mtest;
using omui::Value;

namespace {

namespace fs = std::filesystem;
namespace os = mcpplibs::os;

struct Ran {
    int code;
    std::string out, err;
};

Ran invoke(std::vector<std::string> args) {
    std::ostringstream out, err;
    const auto code = mstudio::cli::run(args, out, err);
    return {code, out.str(), err.str()};
}

// The answer's data record (the first).
Value answer_of(const std::string& text) {
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);)
        if (auto value = omui::parse_json(line); value && value->get("kind") && value->get("kind")->as_string() == "data" && value->get("data"))
            return *value->get("data");
    return {};
}

constexpr std::string_view publisher_seed = "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60";  // RFC 8032's first test key

}  // namespace

static UTest cases{"mstudio.bundle", [] {
    "a plugin packed, signed and installed in a clean project: checked, held to the suite, then placed and enabled"_test = [] {
        const fs::path root = fs::temp_directory_path() / std::format("mstudio-bundle-{}", std::random_device{}());
        fs::remove_all(root);
        fs::create_directories(root / "project");
        mstudio::user_agreements_at(root / "user" / "agreed-plugins.json");  // never this machine's user's
        (void)os::fs::write(root / "key.hex", publisher_seed);
        const std::string key = os::fs::utf8(root / "key.hex");
        expect(fatal(eq(invoke({"mstudio", "plugin", "new", "notes", "--role", "view", "--dir", os::fs::utf8(root / "notes")}).code, 0)));
        const Ran packed = invoke({"mstudio", "pack", "--dir", os::fs::utf8(root / "notes"), "--out", os::fs::utf8(root / "notes.bundle"), "--key", key});
        expect(fatal(eq(packed.code, 0))) << packed.out << packed.err;
        const Value made = answer_of(packed.out);
        const std::string publisher(made.get("publisher")->as_string());
        expect(made.get("kind")->as_string() == "plugin" && made.get("name")->as_string() == "notes" && publisher.size() == 64) << made.json();
        // Installed: the signature and every file checked, the suite passed in a directory apart, then placed and recorded.
        const std::string project = os::fs::utf8(root / "project");
        const Ran installed = invoke({"mstudio", "install", os::fs::utf8(root / "notes.bundle"), "--dir", project, "--publisher", publisher});
        expect(fatal(eq(installed.code, 0))) << installed.out << installed.err;
        const Value done = answer_of(installed.out);
        expect(done.get("enabled")->as_bool() && done.get("passed")->as_int() > 0) << done.json();
        // Installed by the person at the command line: theirs to run, kept in their own directory.
        expect(done.get("agreed")->as_bool() && os::fs::read(root / "user" / "agreed-plugins.json").value_or("").contains(R"("name":"notes")")) << done.json();
        expect(fs::exists(root / "project" / ".mstudio" / "plugins" / "notes") && !fs::exists(root / "project" / ".mstudio" / "staging" / "notes-0.1.0"));
        expect(os::fs::read(root / "project" / ".mstudio" / "installed.json").value_or("").contains(R"("name":"notes")"));
        // The same bundle again is refused while it is installed, unless it replaces it.
        expect(invoke({"mstudio", "install", os::fs::utf8(root / "notes.bundle"), "--dir", project}).code != 0);
        expect(eq(invoke({"mstudio", "install", os::fs::utf8(root / "notes.bundle"), "--dir", project, "--replace"}).code, 0));
        // Another publisher asked: refused before anything is unpacked.
        const Ran other = invoke({"mstudio", "install", os::fs::utf8(root / "notes.bundle"), "--dir", project, "--replace", "--publisher", std::string(64, 'a')});
        expect(other.code != 0 && (other.out + other.err).contains("not by the publisher asked")) << other.out << other.err;
        // A byte of a file changed (the bundle made again around it): found against its hash; the manifest changed:
        // the signature does not verify.
        const std::string sealed = *os::fs::read(root / "notes.bundle");
        std::string body = *mlibs::delivery::gunzip(sealed);
        std::string altered = body;
        altered[altered.size() - 2] ^= 1;
        (void)os::fs::write(root / "altered.bundle", mlibs::delivery::gzip(altered));
        const Ran caught = invoke({"mstudio", "install", os::fs::utf8(root / "altered.bundle"), "--dir", project, "--replace"});
        expect(caught.code != 0 && (caught.out + caught.err).contains("altered")) << caught.out << caught.err;
        std::string renamed = body;
        renamed.replace(renamed.find(R"("name":"notes")"), 15, R"("name":"nates")");
        (void)os::fs::write(root / "renamed.bundle", mlibs::delivery::gzip(renamed));
        const Ran forged = invoke({"mstudio", "install", os::fs::utf8(root / "renamed.bundle"), "--dir", project});
        expect(forged.code != 0 && (forged.out + forged.err).contains("signature does not verify")) << forged.out << forged.err;
        // A plugin that fails the suite is not installed: nothing placed, the record as it was.
        expect(eq(invoke({"mstudio", "plugin", "new", "broken", "--role", "view", "--dir", os::fs::utf8(root / "broken")}).code, 0));
        for (const auto& entry : fs::directory_iterator(root / "broken"))
            if (os::fs::utf8(entry.path().filename()).ends_with(".cases.xdef.ts")) (void)os::fs::write(entry.path(), "export default 1;\n");
        expect(eq(invoke({"mstudio", "pack", "--dir", os::fs::utf8(root / "broken"), "--out", os::fs::utf8(root / "broken.bundle"), "--key", key}).code, 0));
        const Ran failed = invoke({"mstudio", "install", os::fs::utf8(root / "broken.bundle"), "--dir", project});
        expect(failed.code != 0 && !fs::exists(root / "project" / ".mstudio" / "plugins" / "broken")) << failed.out << failed.err;
        expect(!os::fs::read(root / "project" / ".mstudio" / "installed.json").value_or("").contains("broken"));
        fs::remove_all(root);
    };

    "a project's assets packed with their blocks, installed into another project's store by hash"_test = [] {
        const fs::path root = fs::temp_directory_path() / std::format("mstudio-bundle-assets-{}", std::random_device{}());
        fs::remove_all(root);
        fs::create_directories(root / "from");
        fs::create_directories(root / "to");
        (void)os::fs::write(root / "key.hex", publisher_seed);
        (void)os::fs::write(root / "dot.svg", R"(<svg xmlns="http://www.w3.org/2000/svg" width="8" height="8"><rect width="8" height="8" fill="#e33"/></svg>)");
        {
            mstudio::assets::Assets assets(root / "from");
            meng::agent::SubjectSession session({&assets}, {.actor = {openas::Kind::person, "you", {}}});
            std::string said;
            session.request(std::format(R"({{"op":"asset.import","file":{},"license":"CC0-1.0"}})", Value(os::fs::utf8(root / "dot.svg")).json()),
                            [&](std::string_view record) { said += record; });
            expect(fatal(said.contains("\"exitCode\":0"))) << said;
        }
        const Ran packed = invoke({"mstudio", "pack", "--dir", os::fs::utf8(root / "from"), "--out", os::fs::utf8(root / "assets.bundle"), "--key",
                                   os::fs::utf8(root / "key.hex")});
        expect(fatal(eq(packed.code, 0))) << packed.err;
        expect(answer_of(packed.out).get("kind")->as_string() == "assets");
        const Ran installed = invoke({"mstudio", "install", os::fs::utf8(root / "assets.bundle"), "--dir", os::fs::utf8(root / "to")});
        expect(fatal(eq(installed.code, 0))) << installed.out << installed.err;
        expect(answer_of(installed.out).get("assets")->as_int() == 1 && answer_of(installed.out).get("blocks")->as_int() == 1) << installed.out;
        // The other project holds the same description and block: the asset is the same there.
        mstudio::assets::Assets there(root / "to");
        meng::agent::SubjectSession session({&there}, {.actor = {openas::Kind::person, "you", {}}});
        std::string listed;
        session.request(R"({"op":"asset.list"})", [&](std::string_view record) { listed += record; });
        expect(listed.contains(R"("id":"dot")")) << listed;
        fs::remove_all(root);
    };
    "a bundle's name and version are claims: one that is a path removes nothing and installs nothing"_test = [] {
        const fs::path root = fs::temp_directory_path() / std::format("mstudio-bundle-path-{}", std::random_device{}());
        fs::remove_all(root);
        fs::create_directories(root / "project" / ".mstudio" / "plugins");
        fs::create_directories(root / "victim");
        mstudio::user_agreements_at(root / "user" / "agreed-plugins.json");
        (void)os::fs::write(root / "project" / "keep.txt", "mine");
        (void)os::fs::write(root / "victim" / "keep.txt", "mine too");
        expect(fatal(eq(invoke({"mstudio", "plugin", "new", "notes", "--role", "view", "--dir", os::fs::utf8(root / "notes")}).code, 0)));
        const auto files = mlibs::delivery::files_of(root / "notes");
        const auto seed = mlibs::crypto::from_hex(publisher_seed);
        expect(fatal(files.has_value() && seed.has_value()));
        const auto key = mlibs::crypto::SigningKey::from_seed(*seed);
        expect(fatal(key.has_value()));
        const std::string absolute = os::fs::generic_utf8(root / "victim");
        for (const auto& [name, version] : std::vector<std::pair<std::string, std::string>>{{"../..", "0.1.0"}, {absolute, "0.1.0"}, {"notes", "/../../.."}, {"other", "0.1.0"}}) {
            (void)os::fs::write(root / "claim.bundle", mlibs::delivery::write_bundle({.kind = "plugin", .name = name, .version = version, .files = *files, .publisher = {}}, *key));
            const Ran ran = invoke({"mstudio", "install", os::fs::utf8(root / "claim.bundle"), "--dir", os::fs::utf8(root / "project"), "--replace"});
            expect(ran.code != 0) << name << version << ran.out;
            expect(os::fs::read(root / "project" / "keep.txt").value_or("") == "mine" && os::fs::read(root / "victim" / "keep.txt").value_or("") == "mine too") << name << version << ran.err;
        }
        expect(!fs::exists(root / "project" / ".mstudio" / "installed.json") && !fs::exists(root / "user" / "agreed-plugins.json"));
        fs::remove_all(root);
    };
}};
