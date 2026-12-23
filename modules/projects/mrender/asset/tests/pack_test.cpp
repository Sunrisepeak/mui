// mrender.asset's `packed`: a body and another file's clips as one .glb — the named clips aimed at the body's joints by
// name, a joint the body has not named, where each came from written in the file, and what reads it reads the same.
import std;
import mcpplibs.mtest;
import mlibs.testing;
import mrender.asset;

using namespace mcpplibs::mtest;
namespace asset = mrender::asset;

namespace {

void word(std::string& out, std::uint32_t value) {
    for (std::size_t each = 0; each < 4; ++each) out.push_back(static_cast<char>(value >> (8 * each)));
}
// A .glb file of a JSON text and its data.
std::filesystem::path wrapped(const std::filesystem::path& file, std::string json, const std::string& bin) {
    while (json.size() % 4) json.push_back(' ');
    std::string out;
    word(out, 0x46546c67), word(out, 2), word(out, static_cast<std::uint32_t>(12 + 8 + json.size() + 8 + bin.size()));
    word(out, static_cast<std::uint32_t>(json.size())), word(out, 0x4e4f534a), out += json;
    word(out, static_cast<std::uint32_t>(bin.size())), word(out, 0x004e4942), out += bin;
    std::ofstream(file, std::ios::binary) << out;
    return file;
}
// A .glb of two joints under one another, a triangle skinned to them, and a clip `clip` that moves `joint` in two keys.
std::string moving_json(const std::string& joint, const std::string& clip) {
    return std::format(R"({{"asset":{{"version":"2.0"}},"scene":0,"scenes":[{{"nodes":[0,2]}}],"nodes":[{{"name":"hips","children":[1]}},{{"name":"{}"}},{{"mesh":0,"name":"body"}}],)"
                       R"("meshes":[{{"primitives":[{{"attributes":{{"POSITION":0}}}}]}}],)"
                       R"("accessors":[{{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]}},{{"bufferView":1,"componentType":5126,"count":2,"type":"SCALAR","min":[0],"max":[1]}},{{"bufferView":2,"componentType":5126,"count":2,"type":"VEC3"}}],)"
                       R"("bufferViews":[{{"buffer":0,"byteOffset":0,"byteLength":36}},{{"buffer":0,"byteOffset":36,"byteLength":8}},{{"buffer":0,"byteOffset":44,"byteLength":24}}],)"
                       R"("buffers":[{{"byteLength":68}}],"animations":[{{"name":"{}","samplers":[{{"input":1,"output":2}}],"channels":[{{"sampler":0,"target":{{"node":1,"path":"translation"}}}}]}}]}})",
                       joint, clip);
}
std::string moving_data() {
    std::string bin;
    const auto floats = [&](std::initializer_list<float> values) {
        for (const float value : values) word(bin, std::bit_cast<std::uint32_t>(value));
    };
    floats({0, 0, 0, 1, 0, 0, 0, 1, 0});       // positions
    floats({0, 1});                             // key times
    floats({0, 0, 0, 0, 2, 0});                 // translations
    return bin;
}
std::filesystem::path glb(const std::filesystem::path& directory, const std::string& name, const std::string& joint, const std::string& clip) {
    return wrapped(directory / name, moving_json(joint, clip), moving_data());
}
// `text` with the first `from` of it made `to` (which it has).
std::string with(std::string text, std::string_view from, std::string_view to) {
    const std::size_t at = text.find(from);
    expect(fatal(at != std::string::npos)) << from;
    return text.replace(at, from.size(), to);
}

}  // namespace

static UTest cases{"mrender.asset packed", [] {
    "a body and another's clips in one file, each said where it is from"_test = [] {
        const std::filesystem::path directory = mlibs::testing::scratch_dir("mrender-asset-packed");
        const std::filesystem::path body = glb(directory, "body.glb", "spine", "rest"), moves = glb(directory, "moves.glb", "spine", "walk"), other = glb(directory, "other.glb", "tail", "wag");
        const auto made = asset::packed({.body = {.file = body, .clips = {}, .author = "Someone", .licence = "CC0-1.0"},
                                         .more = {{.file = moves, .clips = {"walk"}, .author = "Another", .licence = "CC-BY-4.0"}, {.file = other, .clips = {}, .author = "Someone", .licence = "CC0-1.0"}}});
        expect(fatal(made.has_value())) << (made ? "" : made.error());
        expect(made->unmatched == std::vector<std::string>{"tail"}) << made->unmatched.size();
        expect(made->sources.size() == 3u && made->sources[1].clips == std::vector<std::string>{"walk"} && made->sources[0].sha256.size() == 64u);
        const std::string text(made->glb.begin(), made->glb.end());
        expect(text.contains(R"x("copyright":"Someone (CC0-1.0); Another (CC-BY-4.0)")x")) << "the credits";
        expect(text.contains(made->sources[1].sha256));
        const auto read = asset::gltf(made->glb);
        expect(fatal(read.has_value())) << (read ? "" : read.error());
        expect(read->animations.size() == 3u && read->meshes.size() == 1u) << read->animations.size();
        expect(read->animations[1].name == "walk" && read->animations[1].channels.size() == 1u && read->animations[1].channels[0].node == 1u);
        // A clip no file has is refused with those it has.
        const auto refused = asset::packed({.body = {.file = body, .clips = {}}, .more = {{.file = moves, .clips = {"run"}}}});
        expect(fatal(!refused.has_value()));
        expect(refused.error().contains("has no clip `run`: it has walk")) << refused.error();
        expect(asset::packed({.body = {.file = directory / "none.glb"}}).error().contains("no such file"));
    };

    // Each of these ended the process: an exception out of a number or a kind the file gave.
    "a malformed file is an error, never a throw"_test = [] {
        const std::filesystem::path directory = mlibs::testing::scratch_dir("mrender-asset-packed-malformed");
        const std::string good = moving_json("spine", "rest");
        constexpr std::string_view positions = R"("byteOffset":0,"byteLength":36)";
        const std::string_view views_end = R"("byteOffset":44,"byteLength":24})";
        const auto picture = [&](std::string_view view) {
            return with(with(good, views_end, std::format("{},{{\"buffer\":0,{}}}", views_end, view)), R"("scene":0)", R"("scene":0,"images":[{"bufferView":3,"mimeType":"image/png"}])");
        };
        const std::vector<std::pair<std::string_view, std::string>> rows{
            {"a view before the data", with(good, positions, R"("byteOffset":-4,"byteLength":36)")},
            {"offsets whose sum wraps", with(with(good, positions, R"("byteOffset":18446744073709551615,"byteLength":36)"), R"("bufferView":0,)", R"("bufferView":0,"byteOffset":13,)")},
            {"an accessor before its view", with(good, R"("bufferView":0,)", R"("bufferView":0,"byteOffset":-4,)")},
            {"a stride of 0 and a huge count", with(with(good, positions, R"("byteOffset":0,"byteLength":36,"byteStride":0)"), R"("count":3)", R"("count":1000000000000000)")},
            {"a stride below the element", with(good, positions, R"("byteOffset":0,"byteLength":36,"byteStride":4)")},
            {"a count whose span wraps", with(good, R"("count":3)", R"("count":4611686018427387905)")},
            {"a negative count", with(good, R"("count":3)", R"("count":-3)")},
            {"an accessor past its view", with(good, R"("count":3)", R"("count":4)")},
            {"attributes that are a number", with(good, R"({"POSITION":0})", "7")},
            {"primitives that are a number", with(good, R"("primitives":[{"attributes":{"POSITION":0}}])", R"("primitives":5)")},
            {"a primitive that is a number", with(good, R"("primitives":[{"attributes":{"POSITION":0}}])", R"("primitives":[5])")},
            {"targets that are a number", with(good, R"({"POSITION":0})", R"({"POSITION":0},"targets":4)")},
            {"a target that is a number", with(good, R"({"POSITION":0})", R"({"POSITION":0},"targets":[4])")},
            {"a channel that is a number", with(good, R"("channels":[{"sampler":0,"target":{"node":1,"path":"translation"}}])", R"("channels":[7])")},
            {"channels that are a number", with(good, R"("channels":[{"sampler":0,"target":{"node":1,"path":"translation"}}])", R"("channels":7)")},
            {"a sampler that is a number", with(good, R"({"input":1,"output":2})", "9")},
            {"buffers that are a number", with(good, R"([{"byteLength":68}])", "7")},
            {"a buffer that is a number", with(good, R"([{"byteLength":68}])", "[7]")},
            {"meshes that are a number", with(good, R"("meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}])", R"("meshes":3)")},
            {"an accessor that is a number", with(good, R"("accessors":[)", R"("accessors":[7,)")},
            {"nesting beyond reading", with(good, R"("scene":0)", std::format(R"("scene":0,"extras":{}{})", std::string(200000, '['), std::string(200000, ']')))},
            {"a picture before the data", picture(R"("byteOffset":-1,"byteLength":4)")},
            {"a picture of a negative length", picture(R"("byteOffset":4,"byteLength":-4)")},
            {"a picture whose end wraps", picture(R"("byteOffset":18446744073709551615,"byteLength":5)")},
        };
        for (const auto& [what, json] : rows) {
            const std::filesystem::path file = wrapped(directory / "malformed.glb", json, moving_data());
            const auto made = asset::packed({.body = {.file = file, .clips = {}}, .textures = true});
            expect(!made.has_value()) << what;
            if (!made) expect(made.error().contains("malformed.glb")) << what << made.error();
        }
        // A chunk's length past the file's end, and one that wraps a 32-bit sum.
        for (const std::uint32_t length : {0x7fffffffu, 0xfffffff0u}) {
            const std::filesystem::path file = wrapped(directory / "cut.glb", good, moving_data());
            std::fstream out(file, std::ios::binary | std::ios::in | std::ios::out);
            std::string bytes;
            word(bytes, length);
            out.seekp(12);
            out << bytes;
            out.close();
            expect(!asset::packed({.body = {.file = file, .clips = {}}}).has_value()) << length;
        }
        expect(!asset::packed({.body = {.file = directory}}).has_value()) << "a directory";
    };

    "without textures a material keeps what it says in numbers"_test = [] {
        const std::filesystem::path directory = mlibs::testing::scratch_dir("mrender-asset-packed-unpainted");
        const std::string json = with(with(moving_json("spine", "rest"), R"({"POSITION":0})", R"({"POSITION":0},"material":0)"), R"("scene":0)",
                                      R"("scene":0,"materials":[{"normalTexture":{"index":0},"extensions":{)"
                                      R"("KHR_materials_transmission":{"transmissionFactor":0.5,"transmissionTexture":{"index":0}},)"
                                      R"("KHR_materials_ior":{"ior":1.25},"KHR_materials_emissive_strength":{"emissiveStrength":4}}}])");
        const auto made = asset::packed({.body = {.file = wrapped(directory / "glass.glb", json, moving_data()), .clips = {}}});
        expect(fatal(made.has_value())) << (made ? "" : made.error());
        const std::string text(made->glb.begin(), made->glb.end());
        expect(!text.contains("Texture")) << text.substr(20, 600);
        expect(text.contains(R"("transmissionFactor":0.5)") && text.contains(R"("ior":1.25)") && text.contains(R"("emissiveStrength":4)")) << text.substr(20, 600);
        const auto read = asset::gltf(made->glb);
        expect(fatal(read.has_value())) << (read ? "" : read.error());
        expect(!read->materials.empty() && read->materials[0].ior == 1.25f && read->materials[0].transmission == 0.5f);
    };
}};
