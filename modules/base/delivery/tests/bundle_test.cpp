// Files distributed as one signed file (mlibs.delivery.bundle): written and read back the same; a directory's files
// in order of path, hidden entries left out; a file altered, a manifest altered, another publisher, a path that leaves
// the bundle and bytes left over each refused with what and where.
import std;
import mcpplibs.mtest;
import mlibs.crypto;
import mlibs.delivery;
import mlibs.delivery.bundle;

using namespace mcpplibs::mtest;
namespace delivery = mlibs::delivery;

namespace {
// The bundle's body (the gzip member opened) changed by `change`, sealed again as gzip.
std::string changed(std::string_view sealed, const std::function<void(std::string&)>& change) {
    std::string body = *delivery::gunzip(sealed);
    change(body);
    return delivery::gzip(body);
}
}  // namespace

static UTest cases{"delivery.bundle", [] {
    "a bundle written and read: the same files, its publisher; a directory's files by path, hidden ones left out"_test = [] {
        const auto directory = temp_dir() / "bundle-files";
        std::filesystem::remove_all(directory);
        std::filesystem::create_directories(directory / "views");
        std::filesystem::create_directories(directory / ".history");
        std::ofstream(directory / "notes.plugin.xdef.ts") << "export default {};\n";
        std::ofstream(directory / "views" / "main.view.xdef.json") << "{}";
        std::ofstream(directory / ".history" / "log") << "kept apart";
        auto files = delivery::files_of(directory);
        expect(fatal(files.has_value() && files->size() == 2u));
        expect((*files)[0].path == "notes.plugin.xdef.ts" && (*files)[1].path == "views/main.view.xdef.json");
        const auto key = mlibs::crypto::SigningKey::generate();
        const std::string sealed = delivery::write_bundle({.kind = "plugin", .name = "notes", .version = "0.1.0", .files = *files, .publisher = {}}, key);
        expect(sealed == delivery::write_bundle({.kind = "plugin", .name = "notes", .version = "0.1.0", .files = *files, .publisher = {}}, key)) << "the same bytes";
        const auto read = delivery::read_bundle(sealed, key.public_key().hex());
        expect(fatal(read.has_value())) << (read ? std::string() : read.error());
        expect(read->kind == "plugin" && read->name == "notes" && read->version == "0.1.0" && read->publisher == key.public_key().hex());
        expect(read->files.size() == 2u && read->files[1].bytes == "{}" && read->files[1].hash == delivery::hash_of("{}"));
        const auto out = temp_dir() / "bundle-unpacked";
        std::filesystem::remove_all(out);
        expect(delivery::unpack(*read, out).has_value() && std::filesystem::exists(out / "views" / "main.view.xdef.json"));
    };

    "what is not as it was signed is refused, with what and where"_test = [] {
        const auto key = mlibs::crypto::SigningKey::generate();
        const std::string sealed = delivery::write_bundle(
            {.kind = "plugin", .name = "notes", .version = "1.0.0", .files = {{"a.txt", "alpha", {}}, {"b.txt", "beta", {}}}, .publisher = {}}, key);
        const auto refused = [](const std::string& file, std::string_view said, std::optional<std::string_view> publisher = std::nullopt) {
            const auto read = delivery::read_bundle(file, publisher);
            return !read.has_value() && read.error().contains(said);
        };
        expect(refused(changed(sealed, [](std::string& body) { body.back() ^= 1; }), "b.txt: altered"));
        expect(refused(changed(sealed, [](std::string& body) { body.replace(body.find("1.0.0"), 5, "9.0.0"); }), "signature does not verify"));
        expect(refused(changed(sealed, [](std::string& body) { body += "x"; }), "after the last file"));
        expect(refused(sealed, "not by the publisher asked", std::string(64, 'a')));
        expect(refused("not gzip at all", "not a bundle"));
        // A path that leaves the bundle, signed by its publisher all the same: refused before anything is written.
        const std::string escaping = delivery::write_bundle({.kind = "plugin", .name = "x", .version = "0", .files = {{"../evil", "x", {}}}, .publisher = {}}, key);
        expect(refused(escaping, "no path inside the bundle"));
    };
}};
