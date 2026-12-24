// A .glb made of a body and others' clips (asset.cppm's `packed`): the body's JSON kept, every accessor it and the clips
// use copied, tightly, into one buffer; the clips' channels aimed at the body's nodes of their names.
module mrender.asset;

import std;
import mlibs.hash;
import nlohmann.json;

namespace mrender::asset {

namespace {

using Json = nlohmann::json;

struct Glb {
    Json        json;
    std::string bytes;  // the whole file
    std::string_view bin;
};

// A file's name as UTF-8, on every platform.
std::string named(const std::filesystem::path& file) {
    const std::u8string name = file.filename().u8string();
    return {name.begin(), name.end()};
}
std::uint32_t word(std::string_view bytes, std::size_t at) {
    std::uint32_t out = 0;
    for (std::size_t each = 0; each < 4; ++each) out |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + each])) << (8 * each);
    return out;
}
// A whole number a JSON object has, or `otherwise`; an array of it, or none.
std::int64_t whole(const Json& at, std::string_view key, std::int64_t otherwise) {
    const auto found = at.find(key);
    return found != at.end() && found->is_number_integer() ? found->get<std::int64_t>() : otherwise;
}
// An amount of a file (a count, an offset, a length): `otherwise` where it is not said, nothing where what is said is
// no whole number from 0 up.
std::optional<std::uint64_t> amount(const Json& at, std::string_view key, std::uint64_t otherwise) {
    const auto found = at.find(key);
    if (found == at.end()) return otherwise;
    if (found->is_number_unsigned()) return found->get<std::uint64_t>();
    if (found->is_number_integer() && found->get<std::int64_t>() >= 0) return static_cast<std::uint64_t>(found->get<std::int64_t>());
    return std::nullopt;
}
std::string text(const Json& at, std::string_view key) {
    const auto found = at.find(key);
    return found != at.end() && found->is_string() ? found->get<std::string>() : std::string();
}
const Json& list(const Json& at, std::string_view key) {
    static const Json none = Json::array();
    const auto found = at.find(key);
    return found != at.end() && found->is_array() ? *found : none;
}

// How deeply a JSON text's brackets nest (those in its strings aside). Copying and walking a document recurse, so a
// document is read only this deep.
inline constexpr std::size_t deepest = 256;
bool too_deep(std::string_view json) {
    std::size_t depth = 0;
    bool        quoted = false;
    for (std::size_t at = 0; at < json.size(); ++at) {
        const char each = json[at];
        if (quoted) {
            if (each == '\\') ++at;
            else if (each == '"') quoted = false;
        } else if (each == '"') quoted = true;
        else if (each == '[' || each == '{') {
            if (++depth > deepest) return true;
        } else if ((each == ']' || each == '}') && depth) --depth;
    }
    return false;
}

// What is walked here is of the kind glTF says, or the document is refused: `key` of `at`, where it is there, an array
// of objects, each then looked at by `each`.
using Looking = std::expected<void, std::string>;
template <typename Each>
Looking objects(const Json& at, std::string_view key, Each&& each) {
    const auto found = at.find(key);
    if (found == at.end()) return {};
    const auto wrong = [&] { return std::unexpected(std::format("`{}` is no list of objects", key)); };
    if (!found->is_array()) return wrong();
    for (const Json& one : *found) {
        if (!one.is_object()) return wrong();
        if (Looking inside = each(one); !inside) return inside;
    }
    return {};
}
Looking object(const Json& at, std::string_view key) {
    if (const auto found = at.find(key); found != at.end() && !found->is_object()) return std::unexpected(std::format("`{}` is no object", key));
    return {};
}
Looking shaped(const Json& json) {
    const auto     nothing = [](const Json&) -> Looking { return {}; };
    constexpr std::array plain{"accessors", "bufferViews", "buffers", "nodes", "skins", "images", "materials"};
    for (const char* key : plain)
        if (Looking found = objects(json, key, nothing); !found) return found;
    const auto primitive = [&](const Json& at) -> Looking {
        if (Looking found = object(at, "attributes"); !found) return found;
        return objects(at, "targets", nothing);
    };
    if (Looking found = objects(json, "meshes", [&](const Json& mesh) { return objects(mesh, "primitives", primitive); }); !found) return found;
    return objects(json, "animations", [&](const Json& animation) -> Looking {
        if (Looking found = objects(animation, "samplers", nothing); !found) return found;
        return objects(animation, "channels", [](const Json& channel) { return object(channel, "target"); });
    });
}

std::expected<std::unique_ptr<Glb>, std::string> read_glb(const std::filesystem::path& file) {
    const std::string name = named(file);
    std::error_code   error;
    std::ifstream     in(file, std::ios::binary);
    if (!in || !std::filesystem::is_regular_file(file, error)) return std::unexpected(std::format("`{}`: there is no such file", name));
    auto out = std::make_unique<Glb>();
    out->bytes.assign(std::istreambuf_iterator<char>(in), {});
    const std::string_view bytes = out->bytes;
    if (bytes.size() < 20 || word(bytes, 0) != 0x46546c67 || word(bytes, 4) != 2 || word(bytes, 16) != 0x4e4f534a) return std::unexpected(std::format("`{}` is no .glb of glTF 2.0", name));
    const std::size_t json_size = word(bytes, 12);
    if (json_size > bytes.size() - 20) return std::unexpected(std::format("`{}` is cut short", name));
    const std::string_view document = bytes.substr(20, json_size);
    if (too_deep(document)) return std::unexpected(std::format("`{}`: its JSON nests deeper than {}", name, deepest));
    out->json = Json::parse(document, nullptr, false);
    if (!out->json.is_object()) return std::unexpected(std::format("`{}`: its JSON does not read", name));
    if (const std::size_t at = 20 + json_size; bytes.size() - at >= 8 && word(bytes, at + 4) == 0x004e4942) {
        const std::size_t size = word(bytes, at);
        if (size > bytes.size() - at - 8) return std::unexpected(std::format("`{}` is cut short", name));
        out->bin = bytes.substr(at + 8, size);
    }
    if (const Looking found = shaped(out->json); !found) return std::unexpected(std::format("`{}`: {}", name, found.error()));
    const Json& buffers = list(out->json, "buffers");
    if (buffers.size() > 1 || (buffers.size() == 1 && buffers[0].contains("uri"))) return std::unexpected(std::format("`{}` keeps data beside itself: give a .glb that holds it all", name));
    return out;
}

// The bytes a view of a file names, which are all within its data.
std::expected<std::string_view, std::string> viewed(const Glb& from, std::int64_t which) {
    const Json& views = list(from.json, "bufferViews");
    if (which < 0 || static_cast<std::uint64_t>(which) >= views.size()) return std::unexpected(std::string("a buffer view that is not there"));
    const Json& view = views[static_cast<std::size_t>(which)];
    const std::optional<std::uint64_t> start = amount(view, "byteOffset", 0), size = amount(view, "byteLength", 0);
    if (!start || !size || *start > from.bin.size() || *size > from.bin.size() - *start) return std::unexpected(std::string("a buffer view past the end of the data"));
    return from.bin.substr(static_cast<std::size_t>(*start), static_cast<std::size_t>(*size));
}

// The one buffer being made, and the accessors and views into it.
struct Made {
    std::string bytes;
    Json        accessors = Json::array(), views = Json::array();

    std::size_t view(std::string_view data, const Json& like) {
        while (bytes.size() % 4) bytes.push_back('\0');
        Json out = {{"buffer", 0}, {"byteOffset", bytes.size()}, {"byteLength", data.size()}};
        if (like.contains("target")) out["target"] = like["target"];
        bytes.append(data);
        views.push_back(std::move(out));
        return views.size() - 1;
    }
    // A file's accessor, copied tight; `known`: those of it copied already.
    std::expected<std::size_t, std::string> take(const Glb& from, std::int64_t index, std::map<std::int64_t, std::size_t>& known) {
        if (const auto found = known.find(index); found != known.end()) return found->second;
        const Json& theirs = list(from.json, "accessors");
        if (index < 0 || static_cast<std::size_t>(index) >= theirs.size()) return std::unexpected(std::string("an accessor that is not there"));
        Json accessor = theirs[static_cast<std::size_t>(index)];
        if (accessor.contains("sparse")) return std::unexpected(std::string("a sparse accessor, which is not packed: export the file without"));
        const std::int64_t kind = whole(accessor, "componentType", 0);
        const std::size_t part = kind == 5120 || kind == 5121 ? 1 : kind == 5122 || kind == 5123 ? 2 : kind == 5125 || kind == 5126 ? 4 : 0;
        const std::string type = text(accessor, "type");
        const std::size_t parts = type == "SCALAR" ? 1 : type == "VEC2" ? 2 : type == "VEC3" ? 3 : type == "VEC4" || type == "MAT2" ? 4 : type == "MAT3" ? 9 : type == "MAT4" ? 16 : 0;
        const std::optional<std::uint64_t> count = amount(accessor, "count", 0), offset = amount(accessor, "byteOffset", 0);
        if (!part || !parts || !count || !offset) return std::unexpected(std::string("an accessor of no kind glTF has"));
        const std::int64_t which = whole(accessor, "bufferView", -1);
        const auto data = viewed(from, which);
        if (!data) return std::unexpected(data.error());
        const Json& view_there = list(from.json, "bufferViews")[static_cast<std::size_t>(which)];
        const std::size_t size = part * parts;
        const std::optional<std::uint64_t> stride = amount(view_there, "byteStride", size);
        if (!stride || *stride < size) return std::unexpected(std::format("a byteStride below its element's {} bytes", size));
        // Said by subtraction and division, so that no number of the file can wrap a sum of them.
        if (*count && (*offset > data->size() || size > data->size() - *offset || *count - 1 > (data->size() - *offset - size) / *stride))
            return std::unexpected(std::string("an accessor past the end of its data"));
        std::string tight;
        tight.reserve(static_cast<std::size_t>(*count) * size);
        for (std::uint64_t each = 0; each < *count; ++each) tight.append(data->substr(static_cast<std::size_t>(*offset + each * *stride), size));
        accessor["bufferView"] = view(tight, view_there);
        accessor.erase("byteOffset");
        accessors.push_back(std::move(accessor));
        known.emplace(index, accessors.size() - 1);
        return accessors.size() - 1;
    }
};

// An object's keys.
std::vector<std::string> names(const Json& object) {
    std::vector<std::string> out;
    for (auto each = object.begin(); each != object.end(); ++each) out.push_back(each.key());
    return out;
}

// The textures a material names, taken out, and what is left of it kept: what its extensions say in numbers
// (transmission, ior, emissive strength …) stays.
void unpaint(Json& value) {
    if (value.is_object()) {
        for (auto each = value.begin(); each != value.end();) {
            if (each.key().ends_with("Texture")) each = value.erase(each);
            else unpaint(*each), ++each;
        }
    } else if (value.is_array()) {
        for (Json& each : value) unpaint(each);
    }
}

}  // namespace

std::expected<Packed, std::string> packed(const Packing& packing) {
    Packed out;
    std::vector<std::unique_ptr<Glb>> files;
    std::vector<const Taken*> taken{&packing.body};
    for (const Taken& each : packing.more) taken.push_back(&each);
    for (const Taken* each : taken) {
        auto read = read_glb(each->file);
        if (!read) return std::unexpected(std::move(read.error()));
        out.sources.push_back({.file = named(each->file), .sha256 = mlibs::hash::sha256_hex((*read)->bytes), .author = each->author, .licence = each->licence, .clips = {}});
        files.push_back(std::move(*read));
    }

    const Glb& body = *files.front();
    Json json = body.json;
    Made made;
    std::map<std::int64_t, std::size_t> known;
    std::string wrong;
    const auto take = [&](const Glb& from, Json& at, std::string_view key, std::map<std::int64_t, std::size_t>& seen) {
        if (!at.is_object() || !at.contains(key) || !wrong.empty()) return;
        if (const auto copied = made.take(from, whole(at, key, -1), seen)) at[std::string(key)] = *copied;
        else wrong = copied.error();
    };
    if (json.contains("meshes"))
        for (Json& mesh : json["meshes"])
            if (mesh.is_object() && mesh.contains("primitives"))
                for (Json& primitive : mesh["primitives"]) {
                    if (primitive.contains("attributes"))
                        for (const std::string& name : names(primitive["attributes"])) take(body, primitive["attributes"], name, known);
                    take(body, primitive, "indices", known);
                    if (primitive.contains("targets"))
                        for (Json& target : primitive["targets"])
                            for (const std::string& name : names(target)) take(body, target, name, known);
                }
    if (json.contains("skins"))
        for (Json& skin : json["skins"]) take(body, skin, "inverseBindMatrices", known);
    if (!wrong.empty()) return std::unexpected(std::format("`{}`: {}", out.sources.front().file, wrong));
    if (packing.textures) {
        if (json.contains("images"))
            for (Json& image : json["images"]) {
                if (!image.contains("bufferView")) continue;
                const std::int64_t which = whole(image, "bufferView", -1);
                const auto data = viewed(body, which);
                if (!data) return std::unexpected(std::format("`{}`: a picture of {}", out.sources.front().file, data.error()));
                image["bufferView"] = made.view(*data, list(body.json, "bufferViews")[static_cast<std::size_t>(which)]);
            }
    } else {
        for (const char* key : {"images", "textures", "samplers"}) json.erase(key);
        if (json.contains("materials"))
            for (Json& material : json["materials"]) unpaint(material);
    }

    // The clips, each aimed at the body's node of its name.
    std::map<std::string, std::vector<std::size_t>> nodes;
    const Json& body_nodes = list(body.json, "nodes");
    for (std::size_t index = 0; index < body_nodes.size(); ++index)
        if (const std::string name = text(body_nodes[index], "name"); !name.empty()) nodes[name].push_back(index);
    Json animations = Json::array();
    std::set<std::string> added;
    for (std::size_t file = 0; file < files.size(); ++file) {
        const Glb& from = *files[file];
        const Taken& wanted = *taken[file];
        std::map<std::int64_t, std::size_t> seen;
        std::set<std::string> there;
        for (const Json& animation : list(from.json, "animations")) {
            const std::string name = text(animation, "name");
            there.insert(name);
            if (!wanted.clips.empty() && !std::ranges::contains(wanted.clips, name)) continue;
            if (!added.insert(name).second) continue;
            const Json& samplers = list(animation, "samplers");
            const Json& theirs = list(from.json, "nodes");
            Json mine = {{"name", name}, {"channels", Json::array()}, {"samplers", Json::array()}};
            for (const Json& channel : list(animation, "channels")) {
                const Json target = channel.contains("target") ? channel["target"] : Json::object();
                const std::int64_t node = whole(target, "node", -1), sampler = whole(channel, "sampler", -1);
                if (node < 0 || static_cast<std::size_t>(node) >= theirs.size() || sampler < 0 || static_cast<std::size_t>(sampler) >= samplers.size()) continue;
                const std::string joint = text(theirs[static_cast<std::size_t>(node)], "name");
                const auto found = nodes.find(joint);
                if (found == nodes.end()) {
                    if (!std::ranges::contains(out.unmatched, joint)) out.unmatched.push_back(joint);
                    continue;
                }
                if (found->second.size() > 1) return std::unexpected(std::format("the body has two nodes named `{}`, and a clip of `{}` moves one: name them apart", joint, out.sources[file].file));
                Json sample = samplers[static_cast<std::size_t>(sampler)];
                take(from, sample, "input", seen), take(from, sample, "output", seen);
                if (!wrong.empty()) return std::unexpected(std::format("`{}`: {}", out.sources[file].file, wrong));
                mine["samplers"].push_back(std::move(sample));
                mine["channels"].push_back({{"sampler", mine["samplers"].size() - 1}, {"target", {{"node", found->second.front()}, {"path", text(target, "path")}}}});
            }
            animations.push_back(std::move(mine));
            out.sources[file].clips.push_back(name);
        }
        for (const std::string& clip : wanted.clips)
            if (!there.contains(clip)) {
                std::string names;
                for (const std::string& each : there) names += (names.empty() ? "" : ", ") + each;
                return std::unexpected(std::format("`{}` has no clip `{}`: it has {}", out.sources[file].file, clip, names.empty() ? std::string("none") : names));
            }
    }
    json["animations"] = std::move(animations);
    json["accessors"] = std::move(made.accessors);
    json["bufferViews"] = std::move(made.views);
    while (made.bytes.size() % 4) made.bytes.push_back('\0');
    json["buffers"] = Json::array({{{"byteLength", made.bytes.size()}}});
    // Where it came from, in the file itself.
    Json sources = Json::array();
    std::vector<std::string> credits;
    for (const Packed::Source& source : out.sources) {
        sources.push_back({{"file", source.file}, {"sha256", source.sha256}, {"author", source.author}, {"licence", source.licence}, {"clips", source.clips}});
        if (const std::string credit = source.author.empty() ? source.licence : source.licence.empty() ? source.author : std::format("{} ({})", source.author, source.licence);
            !credit.empty() && !std::ranges::contains(credits, credit))
            credits.push_back(credit);
    }
    std::string copyright;
    for (const std::string& credit : credits) copyright += (copyright.empty() ? "" : "; ") + credit;
    json["asset"] = {{"version", "2.0"}, {"generator", "mrender.asset"}, {"extras", {{"sources", std::move(sources)}}}};
    if (!copyright.empty()) json["asset"]["copyright"] = copyright;

    // (a file's name, an author or a licence given here may be no UTF-8: what is not is replaced, never thrown about)
    std::string head = json.dump(-1, ' ', false, Json::error_handler_t::replace);
    while (head.size() % 4) head.push_back(' ');
    const auto put = [&](std::uint32_t value) {
        for (std::size_t each = 0; each < 4; ++each) out.glb.push_back(static_cast<std::uint8_t>(value >> (8 * each)));
    };
    put(0x46546c67), put(2), put(static_cast<std::uint32_t>(12 + 8 + head.size() + 8 + made.bytes.size()));
    put(static_cast<std::uint32_t>(head.size())), put(0x4e4f534a);
    out.glb.insert(out.glb.end(), head.begin(), head.end());
    put(static_cast<std::uint32_t>(made.bytes.size())), put(0x004e4942);
    out.glb.insert(out.glb.end(), made.bytes.begin(), made.bytes.end());
    return out;
}

}  // namespace mrender::asset
