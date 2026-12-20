// A project's assets (the design 2026-12-20 §15, §20 item 8; the plan's R1–R2): an image imported twice with the same
// settings, here and in another project, gives the same block and the same description byte for byte; its origin and
// licence are read back; a font's names and licence are read from it; a change of what a person says of an asset is
// taken back by the kernel's `undo`; a review is a person's; a removal is taken back with the block still in the
// store; where it is named is found; and the assets pass the design service's suite as any designed domain does.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import meng.agent.cts;
import mlibs.image;
import mlibs.json;
import mlibs.text;
import mstudio.assets;
import openas;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace assets = mstudio::assets;
namespace contract = meng::agent::cts;

namespace {

// Inter as a program has it: installed beside the test by mlibs.text (this repository alone too).
std::filesystem::path inter() {
    const auto file = mlibs::text::FontCollection::default_file("Inter.ttf");
    expect(fatal(file.has_value())) << "Inter.ttf in the program's fonts/ (mlibs.text installs it)";
    return *file;
}

// A project of its own with a 12 × 8 picture in art/logo.png (a red half, a blue half).
std::filesystem::path project() {
    static int made = 0;
    const auto directory = std::filesystem::temp_directory_path() / std::format("mstudio-assets-{}", ++made);
    std::error_code ignored;
    std::filesystem::remove_all(directory, ignored);
    std::filesystem::create_directories(directory / "art");
    std::vector<std::uint8_t> rgba(12 * 8 * 4);
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 12; ++x) {
            std::uint8_t* at = rgba.data() + (y * 12 + x) * 4;
            at[0] = x < 6 ? 220 : 30, at[1] = 40, at[2] = x < 6 ? 30 : 220, at[3] = 255;
        }
    const auto png = mlibs::image::encode_png({.rgba = rgba.data(), .width = 12, .height = 8, .stride = 48, .alpha = mlibs::image::Alpha::straight});
    expect(fatal(png.has_value()));
    (void)mcpplibs::os::fs::write_atomic(directory / "art" / "logo.png", std::string_view(reinterpret_cast<const char*>(png->data()), png->size()));
    return directory;
}

struct Said {
    std::string records, data, code;
    bool done = false;
};
Said say(agent::Session& session, std::string_view line) {
    Said out;
    session.request(line, [&](std::string_view record) {
        out.records += record;
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const auto kind = parsed->root()["kind"].text().value_or("");
        if (kind == "data") out.data = parsed->root()["data"].dump();
        if (kind == "error") out.code = parsed->root()["code"].text().value_or("");
        if (kind == "result") out.done = parsed->root()["exitCode"].integer().value_or(1) == 0;
    });
    return out;
}

std::string read(const std::filesystem::path& file) { return mcpplibs::os::fs::read(file).value_or(""); }

constexpr std::string_view logo = R"({"op":"asset.import","file":"art/logo.png","license":"CC0-1.0","author":"the studio"})";

}  // namespace

static UTest cases{"mstudio.assets", [] {
    // The design service's suite: the assets as any designed domain — structure, properties written by the
    // catalog's requests and taken back byte for byte, an image's picture and what drew a pixel of it.
    contract::declare_design({.make = []() -> std::unique_ptr<agent::DesignSubject> {
                                  auto made = std::make_unique<assets::Assets>(project());
                                  agent::SubjectSession session({made.get()});
                                  expect(say(session, logo).done);
                                  return made;
                              },
                              .address = "logo",
                              .property = "author",
                              .value = R"("another studio")",
                              .picture = "logo",
                              .x = 3,
                              .y = 4,
                              .time = 0,
                              .drawn = "logo"},
                             {.subject = "mstudio.assets"});

    "item 8: the same image with the same settings — the same block and the same description, here and elsewhere"_test = [] {
        const auto first = project(), second = project();
        assets::Assets here(first), there(second);
        agent::SubjectSession at_first({&here}), at_second({&there});
        const Said imported = say(at_first, logo);
        expect(imported.done && imported.data.contains("sha256:")) << imported.records;
        const Said again = say(at_first, logo);
        expect(again.done && again.data.contains(R"("unchanged":true)")) << "imported again: nothing changed";
        expect(say(at_second, logo).done);
        const std::string text = read(first / "assets" / "logo.asset.xdef.json");
        expect(!text.empty() && text == read(second / "assets" / "logo.asset.xdef.json")) << "the description, byte for byte";
        const auto description = assets::read_description(text);
        expect(fatal(description.has_value())) << (description ? std::string() : description.error());
        expect(description->kind == "image" && description->format == "image/png" && description->license == "CC0-1.0" && description->author == "the studio");
        expect(description->origin.by == "import" && description->origin.file == "logo.png" && description->origin.source_hash.starts_with("sha256:") &&
               description->origin.importer == "mstudio.image@1");
        expect(description->facts.contains(R"("width":12)") && !description->reviewed) << description->facts;
        // One block for the content, however often imported.
        std::size_t blocks = 0;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(first / ".studio" / "blocks"))
            blocks += entry.is_regular_file() ? 1 : 0;
        expect(blocks == 1) << blocks << " blocks";
        // Its origin and licence asked for, as an agent asks.
        const Said got = say(at_first, R"({"op":"asset.get","id":"logo"})");
        expect(got.data.contains(R"("license":"CC0-1.0")") && got.data.contains(R"("importer":"mstudio.image@1")")) << got.data;
        // Another file under its id: refused, with the ways on.
        std::filesystem::copy_file(inter(), first / "art" / "logo.ttf");
        const Said clash = say(at_first, R"({"op":"asset.import","file":"art/logo.ttf","license":"OFL-1.1","id":"logo"})");
        expect(!clash.done && clash.code == "refused" && clash.records.contains("\"next\"")) << clash.records;
    };

    "a font: its names and its own licence text read from it, kept as it is"_test = [] {
        const auto where = project();
        std::filesystem::copy_file(inter(), where / "art" / "Inter.ttf");
        assets::Assets kept(where);
        agent::SubjectSession session({&kept});
        const Said imported = say(session, R"({"op":"asset.import","file":"art/Inter.ttf","license":"OFL-1.1","id":"body-font"})");
        expect(imported.done) << imported.records;
        const auto description = kept.find("body-font");
        expect(fatal(description.has_value()));
        expect(description->kind == "font" && description->format == "font/ttf" && description->facts.contains(R"("family":"Inter")")) << description->facts;
        const auto block = kept.store().get(description->hash);
        expect(block.has_value() && *block == read(inter())) << "kept as it is";
        expect(!say(session, R"({"op":"asset.import","file":"art/logo.png","license":"","id":"x"})").done) << "an asset says its licence";
    };

    "what a person says of an asset is taken back by undo; a review is a person's; a removal is taken back, its block kept"_test = [] {
        const auto where = project();
        assets::Assets kept(where);
        auto book = std::make_shared<agent::Changes>();
        agent::SubjectSession helper({&kept}, {.actor = {openas::Kind::agent, "helper", {}}, .changes = book});
        agent::SubjectSession person({&kept}, {.actor = {openas::Kind::person, "you", {}}, .changes = book});
        expect(say(helper, logo).done);
        const std::string before = read(where / "assets" / "logo.asset.xdef.json");
        expect(say(helper, R"({"op":"asset.set","id":"logo","property":"author","value":"an agent"})").done);
        expect(say(helper, R"({"op":"undo"})").done);
        expect(read(where / "assets" / "logo.asset.xdef.json") == before) << "taken back byte for byte";
        const Said reviewing = say(helper, R"({"op":"asset.review","id":"logo"})");
        expect(!reviewing.done) << "an agent does not review: " << reviewing.code;
        expect(say(person, R"({"op":"asset.review","id":"logo"})").done && kept.find("logo")->reviewed);
        const std::string hash = kept.find("logo")->hash;
        expect(say(helper, R"({"op":"asset.remove","id":"logo"})").done && !kept.find("logo") && kept.store().has(hash));
        expect(say(helper, R"({"op":"undo"})").done && kept.find("logo").has_value()) << "put back from the store";
    };

    "where an asset is named: the project's texts that refer to it"_test = [] {
        const auto where = project();
        assets::Assets kept(where);
        agent::SubjectSession session({&kept});
        expect(say(session, logo).done);
        (void)mcpplibs::os::fs::write_atomic(where / "title.animation.xdef.json", std::string_view("{\n  \"objects\": [\n    {\"id\": \"mark\", \"image\": \"logo\"}\n  ]\n}\n"));
        const Said found = say(session, R"({"op":"asset.references","id":"logo"})");
        expect(found.data.contains(R"("file":"title.animation.xdef.json")") && found.data.contains(R"("line":3)")) << found.data;
    };
}};
