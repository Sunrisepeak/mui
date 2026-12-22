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
// A .glb of two joints under one another, a triangle skinned to them, and a clip `clip` that moves `joint` in two keys.
std::filesystem::path glb(const std::filesystem::path& directory, const std::string& name, const std::string& joint, const std::string& clip) {
    std::string bin;
    const auto floats = [&](std::initializer_list<float> values) {
        for (const float value : values) word(bin, std::bit_cast<std::uint32_t>(value));
    };
    floats({0, 0, 0, 1, 0, 0, 0, 1, 0});       // positions
    floats({0, 1});                             // key times
    floats({0, 0, 0, 0, 2, 0});                 // translations
    std::string json = std::format(R"({{"asset":{{"version":"2.0"}},"scene":0,"scenes":[{{"nodes":[0,2]}}],"nodes":[{{"name":"hips","children":[1]}},{{"name":"{}"}},{{"mesh":0,"name":"body"}}],)"
                                   R"("meshes":[{{"primitives":[{{"attributes":{{"POSITION":0}}}}]}}],)"
                                   R"("accessors":[{{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]}},{{"bufferView":1,"componentType":5126,"count":2,"type":"SCALAR","min":[0],"max":[1]}},{{"bufferView":2,"componentType":5126,"count":2,"type":"VEC3"}}],)"
                                   R"("bufferViews":[{{"buffer":0,"byteOffset":0,"byteLength":36}},{{"buffer":0,"byteOffset":36,"byteLength":8}},{{"buffer":0,"byteOffset":44,"byteLength":24}}],)"
                                   R"("buffers":[{{"byteLength":68}}],"animations":[{{"name":"{}","samplers":[{{"input":1,"output":2}}],"channels":[{{"sampler":0,"target":{{"node":1,"path":"translation"}}}}]}}]}})",
                                   joint, clip);
    while (json.size() % 4) json.push_back(' ');
    std::string out;
    word(out, 0x46546c67), word(out, 2), word(out, static_cast<std::uint32_t>(12 + 8 + json.size() + 8 + bin.size()));
    word(out, static_cast<std::uint32_t>(json.size())), word(out, 0x4e4f534a), out += json;
    word(out, static_cast<std::uint32_t>(bin.size())), word(out, 0x004e4942), out += bin;
    const std::filesystem::path file = directory / name;
    std::ofstream(file, std::ios::binary) << out;
    return file;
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
}};
