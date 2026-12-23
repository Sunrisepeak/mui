// A document opened: its shapes made objects of an Engine, its steps made a
// hanim Program, operated through hanim.control — prepared, played, paused
// and sought, each call admitted by meng.agent.control and recorded — and drawn
// by hanim.render.vector into mrender's CPU raster.
module hanim.studio;

import std;
import mlibs.text;
import mlibs.text.math;
import mlibs.text.harfbuzz;
import hanim.math;
import hanim.scene;
import mlibs.geom;
import mlibs.image;
import mcpplibs.os;
import mrender.asset;
import mrender.frame;
import mrender.mesh.gpu;
import :character;
import :cloud;
import :filming;
import :lettering;
import :placing;
import mrender.particle;
import mlibs.rhi;

namespace hanim::studio {

namespace {

// The collection formulas are set in: Latin Modern Math beside the program (mlibs.text.fonts.math deploys it into
// fonts/), read once.
std::expected<math::FormulaFont, std::string> formula_font() {
    static mlibs::text::FontCollection fonts{mlibs::text::harfbuzz::shaper()};
    static const std::expected<mlibs::text::FaceId, std::string> face = []() -> std::expected<mlibs::text::FaceId, std::string> {
        const auto file = mlibs::text::FontCollection::default_file("latinmodern-math.otf");
        if (!file) return std::unexpected(std::string("no latinmodern-math.otf in the program's fonts/ (a program that sets formulas depends on mlibs.text.fonts.math)"));
        return fonts.add_file(*file);
    }();
    if (!face) return std::unexpected(face.error());
    return math::FormulaFont{&fonts, *face};
}

// A formula object's typesetting: its root `shape`, its terms `shape.<address>`, from the origin.
std::expected<math::Typeset, std::string> typeset_of(const ObjectSpec& spec) {
    const auto font = formula_font();
    if (!font) return std::unexpected(font.error());
    auto made = math::typeset(spec.shape.data, *font,
                              {.size = spec.shape.font_size, .origin = {0, 0}, .ink = spec.fill.value_or(Rgba{0, 0, 0, 0}), .outline = 0, .root = "shape"});  // none: an outline to be `inside`
    if (!made) return std::unexpected(std::format("{}: {}", math::describe(made.error().code).text, made.error().where));
    return std::move(*made);
}

// A graph object: its root `shape`, under it the axes (or a number plane) and each function's graph, the plane's
// box from the object's origin.
std::expected<ObjectDescription, std::string> graph_of(const ObjectSpec& spec) {
    const GraphSpec& graph = spec.shape.graph;
    const math::Plane plane{.x = {graph.x.from, graph.x.to, graph.x.step}, .y = {graph.y.from, graph.y.to, graph.y.step}, .corner = {0, 0}, .size = graph.size};
    math::AxesOptions axes_options;
    if (spec.stroke) axes_options.line = {spec.stroke->color, spec.stroke->width};
    auto base = graph.grid ? math::number_plane(plane, {.axes = axes_options}) : math::axes(plane, axes_options);
    if (!base) return std::unexpected(std::string(math::describe(base.error().code).text));
    ObjectDescription out{{PartDescription{.id = "shape"}}};
    const auto adopt = [&](ObjectDescription made, const std::string& prefix) {
        const std::string root = made.parts.empty() ? std::string() : made.parts.front().id;
        for (auto& part : made.parts) {
            const bool is_root = part.id == root;
            part.id = is_root ? std::format("shape.{}", prefix) : std::format("shape.{}.{}", prefix, part.id);
            part.parent = is_root ? std::string("shape") : part.parent == root ? std::format("shape.{}", prefix) : std::format("shape.{}.{}", prefix, part.parent);
            out.parts.push_back(std::move(part));
        }
    };
    adopt(std::move(*base), graph.grid ? "plane" : "axes");
    for (std::size_t index = 0; index < graph.functions.size(); ++index) {
        auto function = math::function_of(graph.functions[index].y);
        if (!function) return std::unexpected(function.error().where);
        math::CurveOptions options;
        options.curve.colour = graph.functions[index].color;
        auto drawn = math::function_graph(plane, *function, options);
        if (!drawn) return std::unexpected(std::format("functions/{}: {}", index, math::describe(drawn.error().code).text));
        adopt(std::move(*drawn), std::format("function.{}", index));
    }
    return out;
}

// Two formulas a morph pairs, made as their match: the same parts at both ends.
std::expected<std::pair<ObjectDescription, ObjectDescription>, Problem> formulas_of(const ObjectSpec& from, const ObjectSpec& into) {
    auto start = typeset_of(from), end = typeset_of(into);
    if (!start) return std::unexpected(Problem{"from", start.error()});
    if (!end) return std::unexpected(Problem{"into", end.error()});
    auto pair = math::match(*start, *end);
    if (!pair) return std::unexpected(Problem{"", std::string(math::describe(pair.error().code).text)});
    return std::pair{std::move(pair->from), std::move(pair->to)};
}

// A document's colour (sRGB) as the light a material's base is (linear): hanim's conversion.
Vec3 linear_of(const Rgba& colour) { return {srgb_to_linear(colour.r), srgb_to_linear(colour.g), srgb_to_linear(colour.b)}; }
mlibs::math::Vec3 point_of(const Vec3& point) { return {static_cast<float>(point.x), static_cast<float>(point.y), static_cast<float>(point.z)}; }

// The world's nodes made a scene: a mesh (or a glTF file's meshes) and a material each, an instance each, the sun.
struct WorldScene {
    std::vector<mlibs::geom::ClusteredMesh> meshes;
    std::vector<const mlibs::geom::ClusteredMesh*> mesh_list;
    std::vector<mrender::mesh::Material> materials;
    std::vector<mrender::mesh::Texture> textures;
    std::vector<const mrender::mesh::Texture*> texture_list;
    mrender::scene::Scene scene;
    std::vector<scene::NodeBinding> bindings;
    std::map<mrender::scene::Id, std::string> node_of;  // an instance's node
    // The nodes that are shapes (a box, a ball, a post), cut for each view they are seen by; `size` is the node's own,
    // before its scale.
    struct Shaped {
        mrender::scene::Id                        id = 0;
        std::shared_ptr<const mlibs::geom::Shape> shape;
        mlibs::math::Vec3d                        size;
    };
    std::vector<Shaped> shapes;
    // The nodes that are points of light, each about its anchor.
    struct Points {
        std::string node;
        mrender::scene::Id anchor = 0;
        std::uint32_t material = 0;
        Cloud cloud;
    };
    std::vector<Points> clouds;
    // The nodes whose glow falls on what is near them: each a light of the scene, by its node's id, and a lamp of the clouds.
    struct Lit {
        mrender::scene::Id node = 0;
        std::uint32_t      material = 0;
        float              glow = 0, reach = 0;
        float              radius = 0;  // of its ball, where its mesh is a sphere (before its node's scale): the lamp's size
        // Lights are numbered apart from nodes, the sun 1.
        [[nodiscard]] mrender::scene::Id light() const noexcept { return node + 1; }
    };
    std::vector<Lit>  lit;
    std::vector<Lamp> lamps;  // as they are now
    std::vector<std::pair<std::uint32_t, float>> glowing;  // the materials that give off light, and how strong: in the colour they have now
    // The nodes with a character: its file's meshes are its own, bent at each moment.
    struct Placed {
        std::string            node;
        mrender::scene::Id     anchor = 0;
        mlibs::math::Mat4      placed;  // where the node is written to stand
        std::uint32_t          mesh_base = 0;
        Character              character;
    };
    std::vector<Placed> characters;
};
// Where a node is written to stand: what one that goes goes from.
mlibs::math::Mat4 placed_of(const NodeSpec& node) {
    const auto three = [](const Vec3& one) { return mlibs::math::Vec3{static_cast<float>(one.x), static_cast<float>(one.y), static_cast<float>(one.z)}; };
    return mlibs::math::translation(three(node.at)) * mlibs::math::rotation(node.rotation) * mlibs::math::scaling(three(node.scale));
}
// A node that is a shape, and how large; no shape: it is a mesh (`mesh_of`) or draws none.
struct Sized {
    std::shared_ptr<const mlibs::geom::Shape> shape;
    mlibs::math::Vec3d                        size{1, 1, 1};
};
// An outline as SVG draws it, y down, as a region of the world's plane, y up.
std::expected<mlibs::geom::Region, std::string> region_of(const MeshSpec& spec) {
    const auto path = mlibs::geom::parse_path_data(spec.data);
    if (!path) return std::unexpected(path.error().message);
    auto region = mlibs::geom::region_of(path->view());
    if (!region) return std::unexpected(region.error());
    const auto place = [&](mlibs::geom::Vec2d at) { return mlibs::geom::Vec2d{(at.x - spec.origin.x) * spec.unit, (spec.origin.y - at.y) * spec.unit}; };
    for (mlibs::geom::Contour& contour : region->contours) {
        contour.from = place(contour.from);
        for (mlibs::geom::Edge& edge : contour.edges) edge.to = place(edge.to), edge.first = place(edge.first), edge.second = place(edge.second), edge.clockwise = !edge.clockwise;
    }
    return region;
}
std::expected<Sized, std::string> shape_of(const MeshSpec& spec) {
    using mlibs::geom::Form, mlibs::geom::shape_of;
    switch (spec.kind) {
    case MeshKind::box: return Sized{shape_of(Form::box), {spec.size.x, spec.size.y, spec.size.z}};
    case MeshKind::sphere: return Sized{shape_of(Form::sphere), {spec.radius * 2, spec.radius * 2, spec.radius * 2}};
    case MeshKind::cylinder: return Sized{shape_of(Form::cylinder), {spec.radius * 2, spec.height, spec.radius * 2}};
    case MeshKind::plate: return region_of(spec).transform([&](const mlibs::geom::Region& region) { return Sized{shape_of(region, spec.thickness)}; });
    case MeshKind::axes: return Sized{math::axes_shape(spec.length, std::max(0.005, spec.length / 100))};
    default: return Sized{};
    }
}
std::expected<mlibs::geom::Mesh, std::string> mesh_of(const MeshSpec& spec) {
    switch (spec.kind) {
    case MeshKind::surface: {
        const auto height = math::Field::of(spec.data);
        if (!height) return std::unexpected(height.error().where);
        return mlibs::geom::surface([&](float x, float z) { return static_cast<float>((*height)(x, z)); }, {static_cast<float>(spec.x.from), static_cast<float>(spec.x.to)},
                                    {static_cast<float>(spec.z.from), static_cast<float>(spec.z.to)}, static_cast<std::uint32_t>(spec.cells),
                                    static_cast<std::uint32_t>(spec.cells));
    }
    default: break;
    }
    return std::unexpected(std::string("a glTF is read as its file's meshes"));
}
// Every point that follows a node, by the node that is held there or goes there.
using Holds = std::map<std::string, std::vector<const hanim::document::WorldPoint*>>;
Holds holds_of(const Document& document) {
    Holds out;
    const auto add = [&](const std::string& node, const hanim::document::WorldPoint& point) {
        if (!point.node.empty()) out[node].push_back(&point);
    };
    for (const NodeSpec& node : document.world->nodes)
        if (node.held) add(node.id, *node.held);
    const auto steps = [&](this const auto& self, const StepSpec& step) -> void {
        if ((step.kind == StepKind::place_to || step.kind == StepKind::place_through) && step.moves)
            for (const hanim::document::MoveKey& key : step.moves->keys)
                if (key.at) add(step.node, *key.at);
        for (const StepSpec& item : step.items) self(item);
    };
    steps(document.program);
    return out;
}
// The joints of `figure` that ever hold `node`, through whatever it is held by.
std::vector<std::string> held_by(const Holds& holds, const std::string& figure, const std::string& node) {
    std::vector<std::string> joints;
    std::set<std::string> seen;
    const auto walk = [&](this const auto& self, const std::string& at) -> void {
        const auto found = holds.find(at);
        if (!seen.insert(at).second || found == holds.end()) return;
        for (const hanim::document::WorldPoint* point : found->second)
            if (point->node != figure) self(point->node);
            else if (!point->joint.empty() && !std::ranges::contains(joints, point->joint)) joints.push_back(point->joint);
    };
    walk(node);
    return joints;
}
// A node held by what it holds, at whatever moments.
Problems held_round(const Holds& holds) {
    Problems out;
    std::map<std::string, int> state;  // 1: on the way walked, 2: done
    const auto walk = [&](this const auto& self, const std::string& node) -> void {
        state[node] = 1;
        if (const auto found = holds.find(node); found != holds.end())
            for (const hanim::document::WorldPoint* point : found->second) {
                if (state[point->node] == 1) out.push_back({point->where + "/node", std::format("`{}` is held by what it holds: hold it at a node that stands", node)});
                else if (state[point->node] == 0) self(point->node);
            }
        state[node] = 2;
    };
    for (const auto& [node, points] : holds)
        if (state[node] == 0) walk(node);
    return out;
}
// Each node an instance (its id its place + 1; a glTF file's instances under a node of their own, ids from 65,536
// a node on), bound to the world object's part of the node's id; problems where they are.
std::expected<WorldScene, Problems> world_scene(const WorldSpec& world, const std::filesystem::path& directory, const Holds& holds) {
    WorldScene out;
    Problems problems;
    for (std::size_t index = 0; index < world.nodes.size(); ++index) {
        const NodeSpec& node = world.nodes[index];
        const std::string where = std::format("/world/nodes/{}/mesh", index);
        const auto id = static_cast<mrender::scene::Id>(index + 1);
        mrender::mesh::Material material{.base = point_of(linear_of(node.color)), .roughness = static_cast<float>(node.roughness), .metallic = static_cast<float>(node.metallic)};
        if (node.glow > 0) material.emissive = point_of(linear_of(node.color)) * static_cast<float>(node.glow);
        const auto material_at = static_cast<std::uint32_t>(out.materials.size());
        if (node.glow > 0) out.glowing.emplace_back(material_at, static_cast<float>(node.glow));
        out.materials.push_back(material);
        if (node.glow > 0 && node.reach > 0) {
            out.lit.push_back({.node = id, .material = material_at, .glow = static_cast<float>(node.glow), .reach = static_cast<float>(node.reach),
                               .radius = node.mesh.kind == MeshKind::sphere ? static_cast<float>(node.mesh.radius) : 0.0f});
            static_cast<void>(out.scene.add(mrender::scene::Light{.id = out.lit.back().light(), .kind = mrender::scene::LightKind::point, .range = static_cast<float>(node.reach), .highlight = !node.hidden}));
        }
        // What draws no mesh of its own stands as an anchor: a place its steps move, nothing seen.
        const auto anchored = [&]() -> bool {
            auto anchor = mlibs::geom::clustered(mlibs::geom::box({0.001f, 0.001f, 0.001f}));
            out.meshes.push_back(std::move(*anchor));
            return out.scene.add({.id = id, .mesh = static_cast<std::uint32_t>(out.meshes.size() - 1), .material = material_at, .bounds = mlibs::geom::bounds(out.meshes.back().mesh), .hidden = true}).has_value();
        };
        if (node.mesh.kind == MeshKind::cloud) {
            auto cloud = Cloud::make(node.mesh.cloud);
            if (!cloud) {
                problems.push_back({where + "/cloud", cloud.error()});
                continue;
            }
            if (!anchored()) {
                problems.push_back({where, "its instance was not added"});
                continue;
            }
            out.clouds.push_back({.node = node.id, .anchor = id, .material = material_at, .cloud = std::move(*cloud)});
            out.bindings.push_back({.part = node.id, .node = id, .material = material_at});
            out.node_of[id] = node.id;
            continue;
        }
        if (node.mesh.kind == MeshKind::gltf) {
            // The file's instances placed within the node: an anchor that draws nothing, the node's own instance.
            auto imported = mrender::asset::gltf_file(directory / node.mesh.data, {.optimise = false, .base = static_cast<mrender::scene::Id>(index + 1) << 40});
            if (!imported) {
                problems.push_back({where, std::format("{}: {}", node.mesh.data, imported.error())});
                continue;
            }
            const auto mesh_base = static_cast<std::uint32_t>(out.meshes.size()), material_base = static_cast<std::uint32_t>(out.materials.size()),
                       texture_base = static_cast<std::uint32_t>(out.textures.size());
            for (auto made : imported->materials) {
                for (std::uint32_t* picture : {&made.texture, &made.surface, &made.normal, &made.glow, &made.shade})
                    if (*picture != 0xffffffffu) *picture += texture_base;
                out.materials.push_back(made);
            }
            for (auto& made : imported->textures) out.textures.push_back(std::move(made));
            // A character keeps its file's meshes, which the scene draws bent; any other file gives them.
            const std::vector<mrender::scene::Instance> instances = imported->instances;
            const std::size_t file_meshes = imported->meshes.size();
            if (node.character) {
                std::vector<std::pair<std::string, mrender::asset::Imported>> more;
                for (std::size_t each = 0; each < node.character->clips.size(); ++each) {
                    const std::string& file = node.character->clips[each];
                    if (auto other = mrender::asset::gltf_file(directory / file, {.optimise = false})) more.emplace_back(file, std::move(*other));
                    else problems.push_back({std::format("/world/nodes/{}/character/clips/{}", index, each), std::format("{}: {}", file, other.error())});
                }
                std::vector<std::pair<std::string, std::vector<std::string>>> own;
                const auto goal = [&](const CharacterSpec::Goal& of) {
                    if (of.node.empty()) return;
                    if (auto joints = held_by(holds, node.id, of.node); !joints.empty()) own.emplace_back(of.node, std::move(joints));
                };
                for (const CharacterSpec::Look& look : node.character->looks) goal(look.at);
                for (const CharacterSpec::Reach& reach : node.character->reaches) goal(reach.to);
                auto made = Character::make(*node.character, std::move(*imported), more, placed_of(node), own, std::format("/world/nodes/{}", index));
                if (!made) {
                    std::ranges::move(made.error(), std::back_inserter(problems));
                    continue;
                }
                out.characters.push_back({.node = node.id, .anchor = id, .placed = placed_of(node), .mesh_base = mesh_base, .character = std::move(*made)});
                out.meshes.resize(out.meshes.size() + file_meshes);
            } else {
                for (auto& made : imported->meshes) out.meshes.push_back(std::move(made));
            }
            if (!anchored()) {
                problems.push_back({where, "its instance was not added"});
                continue;
            }
            out.bindings.push_back({.part = node.id, .node = id});
            out.node_of[id] = node.id;
            for (std::size_t inner = 0; inner < instances.size(); ++inner) {
                auto instance = instances[inner];
                const auto rest = mlibs::math::decompose(instance.world).value_or(mlibs::math::Transform{});
                instance.mesh += mesh_base, instance.material += material_base;
                instance.hidden = instance.hidden || node.hidden;
                if (auto added = out.scene.add(instance); !added) {
                    problems.push_back({where, "an instance of the file was not added"});
                    break;
                }
                const std::string part = std::format("{}.{}", node.id, inner);
                out.bindings.push_back({.part = part, .node = instance.id, .rest = rest});
                out.node_of[instance.id] = node.id;
            }
            continue;
        }
        const auto solid = shape_of(node.mesh);
        if (!solid) {
            problems.push_back({where, solid.error()});
            continue;
        }
        if (const auto& shape = solid->shape) {
            const auto size = mlibs::math::narrowed(solid->size);
            mlibs::geom::Box3 box;
            for (const mlibs::math::Vec3 corner : {shape->bounds().low, shape->bounds().high}) box.grow({corner.x * size.x, corner.y * size.y, corner.z * size.z});
            // Its mesh is each view's own (`Studio::Data::cut`).
            if (auto added = out.scene.add({.id = id, .mesh = 0xffffffffu, .material = material_at, .bounds = box, .hidden = node.hidden}); !added) {
                problems.push_back({where, "its instance was not added"});
                continue;
            }
            out.shapes.push_back({.id = id, .shape = shape, .size = solid->size});
            out.bindings.push_back({.part = node.id, .node = id, .material = material_at});
            out.node_of[id] = node.id;
            continue;
        }
        auto made = mesh_of(node.mesh);
        if (!made) {
            problems.push_back({where, made.error()});
            continue;
        }
        auto clustered = mlibs::geom::clustered(std::move(*made));
        if (!clustered) {
            problems.push_back({where, clustered.error()});
            continue;
        }
        out.meshes.push_back(std::move(*clustered));
        const auto mesh_at = static_cast<std::uint32_t>(out.meshes.size() - 1);
        if (auto added = out.scene.add({.id = id, .mesh = mesh_at, .material = material_at, .bounds = mlibs::geom::bounds(out.meshes.back().mesh), .hidden = node.hidden}); !added) {
            problems.push_back({where, "its instance was not added"});
            continue;
        }
        out.bindings.push_back({.part = node.id, .node = id, .material = material_at});
        out.node_of[id] = node.id;
    }
    const auto toward = point_of(world.light);
    if (auto added = out.scene.add(mrender::scene::Light{.id = 1, .colour = point_of(linear_of(world.light_color)), .intensity = static_cast<float>(world.light_strength), .toward = toward}); !added) problems.push_back({"/world/light", "the sun was not added"});
    if (!problems.empty()) return std::unexpected(std::move(problems));
    for (const auto& mesh : out.meshes) out.mesh_list.push_back(&mesh);
    // A device loads a character's meshes at rest, and is given its joints a frame.
    for (WorldScene::Placed& one : out.characters) std::ranges::copy(one.character.bent().rests(), out.mesh_list.begin() + one.mesh_base);
    for (const auto& texture : out.textures) out.texture_list.push_back(&texture);
    return out;
}

// The steps the studio carries out by itself: the camera's, a node's way, a cloud's flows.
void camera_steps(const StepSpec& step, std::vector<const StepSpec*>& out) {
    constexpr std::array ours{StepKind::camera_to, StepKind::camera_orbit, StepKind::camera_dolly, StepKind::camera_through, StepKind::camera_hand,
                              StepKind::focus_to,  StepKind::place_through, StepKind::flow_to,     StepKind::burst};
    if (std::ranges::find(ours, step.kind) != ours.end()) out.push_back(&step);
    for (const auto& item : step.items) camera_steps(item, out);
}
void world_steps(const StepSpec& step, std::map<std::string, std::string>& out) {
    if (!step.node.empty()) out[step.where] = step.node;
    for (const auto& item : step.items) world_steps(item, out);
}
// The box an object's geometry covers on the stage: each part's contours placed by its transform and its parents'.
std::pair<Vec2, Vec2> bounds_of(const FrameView& frame, std::size_t) {
    using Matrix = std::array<double, 6>;
    const auto compose = [](const Matrix& outer, const Matrix& inner) {
        return Matrix{outer[0] * inner[0] + outer[2] * inner[1], outer[1] * inner[0] + outer[3] * inner[1],
                      outer[0] * inner[2] + outer[2] * inner[3], outer[1] * inner[2] + outer[3] * inner[3],
                      outer[0] * inner[4] + outer[2] * inner[5] + outer[4], outer[1] * inner[4] + outer[3] * inner[5] + outer[5]};
    };
    std::vector<Matrix> world(frame.parts.size());
    Vec2 low{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
    Vec2 high{-low.x, -low.y};
    for (std::size_t part = 0; part < frame.parts.size(); ++part) {
        const auto& info = frame.parts[part].info;
        const Matrix local = frame.parts[part].local.matrix();
        world[part] = info.parent < part ? compose(world[info.parent], local) : local;
        const Matrix& m = world[part];
        for (std::size_t contour = info.first_contour; contour < info.first_contour + info.contour_count && contour < frame.contours.size(); ++contour) {
            const auto& range = frame.contours[contour];
            for (std::size_t at = range.first_cubic; at < range.first_cubic + range.cubic_count && at < frame.cubics.size(); ++at)
                for (const double parameter : {0.0, 0.25, 0.5, 0.75, 1.0}) {
                    const Vec2 point = frame.cubics[at].point(parameter);
                    const Vec2 placed{m[0] * point.x + m[2] * point.y + m[4], m[1] * point.x + m[3] * point.y + m[5]};
                    low = {std::min(low.x, placed.x), std::min(low.y, placed.y)};
                    high = {std::max(high.x, placed.x), std::max(high.y, placed.y)};
                }
        }
    }
    if (low.x > high.x) return {{}, {}};
    return {low, high};
}

}  // namespace

struct Studio::Data {
    Document document;
    Engine engine;
    std::vector<ObjectRef> refs;          // the document's objects, in its order
    std::shared_ptr<meng::agent::control::Access> access;
    meng::agent::control::Invocation call;
    meng::agent::control::InvocationContext context;
    std::optional<control::Controller> controller;
    PreparedProgram plan;
    PlaybackRef playback;
    std::vector<Operation> operations;
    // What is of the stage: each object's track and from when it is on it, the view, the emitters, time turned back.
    hanim::document::Stage on;
    Recorder recorder;
    mrender::CpuRenderer renderer;
    mrender::DisplayList list;

    // The pictures its objects show: a file's frames, or its animation opened, and what each shows now.
    struct Picture {
        std::size_t object = 0;
        std::vector<mlibs::image::Image> frames;  // of a file: premultiplied
        std::vector<double> ends;                 // … and the second each ends
        std::optional<Studio> animation;
        bool stands = false;                      // … in which nothing moves
        double duration = 0;                      // of its own (infinite: it never ends)
        std::optional<std::tuple<double, int, int, bool>> shown;  // which frame or moment, how large, and drawn sharp
        mrender::ImageRef image;
    };
    std::vector<Picture> pictures;
    mrender::ImageStore images;
    // What a document's files decode to together, and what the animations in it keep drawn at once, at most (pixels, 4
    // bytes each): beyond the second each is drawn smaller alike.
    static constexpr double most_decoded = 64e6, most_drawn = 32e6;
    [[nodiscard]] static std::expected<std::vector<Picture>, Problems> pictures_of(const Document& document);
    [[nodiscard]] static bool stands(const Document& document);
    [[nodiscard]] static std::expected<void, std::string> decoded(const std::filesystem::path& file, double room, Picture& picture);
    // Each picture seen at `time`, a unit of the stage `scale` pixels, drawn at the size it is seen and given to the recorder.
    [[nodiscard]] std::expected<void, Problems> show_pictures(seconds time, float scale, bool sharp);

    // The world: its scene, the object whose parts are its nodes, the camera's courses by their start.
    std::optional<WorldScene> stage;
    std::optional<scene::Binding> binding;
    ObjectRef world_object;
    std::optional<std::size_t> world_track;
    // The world's pass on a device (draw_world), made on the first device asked and kept with its meshes loaded.
    std::optional<mrender::mesh::gpu::Pass> device_pass;
    mlibs::rhi::Device* pass_device = nullptr;
    std::map<std::string, std::string> world_steps;  // a step's pointer → the node it moves
    Filming filming;
    double first_reach = 1;  // how far the first camera is from what it looks at
    // The nodes that do not only stand where their tracks have them, every point any of them follows, and the order they
    // and the figures are placed in.
    std::vector<Mover> movers;
    Holds holds;
    std::vector<std::pair<bool, std::size_t>> order;  // {is a figure, which}
    std::map<std::tuple<std::string, std::string, double>, mlibs::math::Mat4> followed;  // nodes' poses the camera has asked for
    // The last render with the world: its targets, what the frame placed, the frame composed.
    mrender::mesh::Targets targets;
    mrender::scene::Scene cut_scene;  // the stage's, its shapes given the meshes of the view it is seen by
    mrender::mesh::Shapes shapes;
    std::vector<mrender::mesh::Standing> standing;
    scene::Applied applied;
    std::vector<std::uint32_t> world_objects;
    // The world's layer of that frame: the frame reads it again whenever a pixel is asked about, so it lives here.
    mrender::PictureLayer world_picture;
    mrender::CpuFrame composed;
    bool composed_last = false;

    // An object's frame at `time`, a combination's outline found (Stage::frame); `at`: where the playback is.
    std::expected<EngineFrame, Problems> frame_of(std::size_t object, seconds time, std::optional<double>& at) {
        const auto seek_to = [this](seconds moment) -> std::expected<void, std::string> {
            return seek(moment).transform_error([](const Problems& problems) { return to_text(problems); });
        };
        auto frame = on.frame(engine, playback, object, time.count(), seek_to, at);
        if (!frame) return std::unexpected(Problems{{"", frame.error()}});
        return *frame;
    }
    // The stage at `time` into `list`.
    std::expected<void, Problems> record(seconds time) {
        const auto seek_to = [this](seconds moment) -> std::expected<void, std::string> {
            return seek(moment).transform_error([](const Problems& problems) { return to_text(problems); });
        };
        if (auto recorded = recorder.record(engine, playback, on, time, seek_to, list); !recorded) return std::unexpected(Problems{{"", recorded.error()}});
        return {};
    }
    [[nodiscard]] bool on_stage(std::size_t index, seconds time) const noexcept { return on.cast.on_stage(index, time); }
    // The moment of the program an object is at: `time`, or where time was turned back to.
    [[nodiscard]] seconds moment_of(std::size_t object, seconds time) const noexcept { return on.goes_on(object) ? time : seconds(on.turned_back(time.count())); }
    // … and all that is not the plane's.
    [[nodiscard]] seconds moment(seconds time) const noexcept { return seconds(on.turned_back(time.count())); }
    // Seen through its look, or lit by points: drawn in light, and developed (`render`).
    [[nodiscard]] bool developed() const noexcept {
        const LookSpec& look = document.look;
        return look.bloom_radius > 0 || look.shutter || look.vignette > 0 || look.exposure != 1 || look.contrast != 1 || look.saturation != 1 || look.grain > 0 || look.shadows != Rgba{1, 1, 1, 1} || look.lights != Rgba{1, 1, 1, 1} || document.edges || (stage && !stage->clouds.empty()) ||
               std::ranges::any_of(document.objects, [](const ObjectSpec& object) { return object.glow > 0; });
    }
    std::expected<void, Problems> expose(seconds time, int width, int height, float scale, std::vector<mlibs::math::Vec3>& light, std::optional<mlibs::math::Vec2> aside);
    // The stage as it is at `time`: its nodes placed, its characters bent, those that points lie on standing; and the shot
    // the camera has of it.
    std::expected<Shot, Problems> stand(seconds time) {
        if (auto placed = place_world(time); !placed) return std::unexpected(std::move(placed.error()));
        std::set<std::string> under;
        for (const WorldScene::Points& points : stage->clouds) under.insert(points.cloud.bodies().begin(), points.cloud.bodies().end());
        for (WorldScene::Placed& one : stage->characters) {
            one.character.bend();
            if (under.contains(one.node)) stand_body(one);
        }
        return filmed(moment(time).count());
    }
    [[nodiscard]] static mrender::scene::View seen_by(const Shot& shot, int width, int height) {
        return scene::view_of(shot.pose, static_cast<float>(width) / static_cast<float>(height), nearest, farthest);
    }
    // The eye the points are seen by: clear as far as what the camera first looks at, sharp where the lens is set.
    [[nodiscard]] Eye eye_of(const Shot& shot, const mrender::scene::View& view) const {
        Eye eye{.at = point_of(shot.pose.eye), .seen = view.view, .lamps = stage->lamps, .clear = first_reach, .fade = document.look.fade, .aperture = shot.aperture};
        if (shot.sharp) eye.sharp = *shot.sharp;
        return eye;
    }
    // Each cloud's points at `time`, the stage standing for it; one that gives no light has none.
    void each_cloud(seconds time, const Eye& eye, const std::function<void(std::size_t which, std::span<const mrender::particle::Particle> points)>& take) {
        const auto body = [this](std::string_view node) -> const Body* {
            const auto found = bodies.find(std::string(node));
            return found == bodies.end() ? nullptr : &found->second;
        };
        const auto place = [this](std::string_view node) -> std::optional<mlibs::math::Vec3> {
            const auto* placed = placed_node(node);
            return placed ? std::optional(mlibs::math::Vec3{placed->world.at(3, 0), placed->world.at(3, 1), placed->world.at(3, 2)}) : std::nullopt;
        };
        for (std::size_t which = 0; which < stage->clouds.size(); ++which) {
            WorldScene::Points& points = stage->clouds[which];
            const auto* anchor = stage->scene.find(points.anchor);
            const auto& light = stage->materials[points.material].base;
            const bool seen = anchor && (light.x > 0 || light.y > 0 || light.z > 0);
            take(which, seen ? points.cloud.points(moment(time).count(), anchor->world, light, {.body = body, .place = place}, eye) : std::span<const mrender::particle::Particle>{});
        }
    }
    // A shutter's instant has each point along its way since the instant before: one that goes further than a pixel is as
    // many points as that takes, each as much less bright. What is fast is a line of light, however few the instants are.
    // `before`: where the instant before had them, a cloud after a cloud, as the camera saw them then (its own way is in it);
    // empty: no shutter.
    std::vector<std::vector<mlibs::math::Vec3>> before;
    std::vector<std::vector<mrender::particle::Particle>> streaks;
    std::span<const mrender::particle::Particle> along(std::size_t cloud, std::span<const mrender::particle::Particle> points, const mrender::scene::View& view, int width, int height) {
        const float cut = static_cast<float>(width) / 8;  // so far off in one instant, a point was put there: it did not go
        const auto world = mlibs::math::inverse(view.view);
        const float tall = view.projection.at(1, 1) * static_cast<float>(height) / 2;  // pixels, of a unit seen from a unit off
        std::vector<mlibs::math::Vec3>& was = before[cloud];
        const bool known = world && was.size() == points.size();
        was.resize(points.size());
        std::vector<mrender::particle::Particle>& out = streaks[cloud];
        out.clear(), out.reserve(points.size());
        for (std::size_t index = 0; index < points.size(); ++index) {
            const mrender::particle::Particle& one = points[index];
            const mlibs::math::Vec3 now = mlibs::math::point(view.view, one.at), then = std::exchange(was[index], now);
            float parts = 1;
            if (known && now.z < -nearest && then.z < -nearest) {
                const float gone = tall * std::hypot(now.x / -now.z - then.x / -then.z, now.y / -now.z - then.y / -then.z);
                if (gone < cut) parts = std::ceil(gone / std::max(1.0f, 0.4f * one.size * tall / -now.z));  // a wide one is still whole farther apart
            }
            if (parts <= 1) {
                out.push_back(one);
                continue;
            }
            const mlibs::math::Vec3 way = mlibs::math::direction(*world, now - then);
            mrender::particle::Particle part = one;
            part.colour = {one.colour.x / parts, one.colour.y / parts, one.colour.z / parts, one.colour.w};
            for (float place = 0.5f; place < parts; ++place) part.at = one.at + way * (place / parts - 0.5f), out.push_back(part);
        }
        return out;
    }
    // Where the points are an instant before a shutter's first: they are on their way in it too.
    std::expected<void, Problems> set_out(seconds time, int width, int height) {
        if (!stage || stage->clouds.empty()) return {};
        time = std::max(time, seconds{0});
        const auto shot = stand(time);
        if (!shot) return std::unexpected(shot.error());
        const auto view = seen_by(*shot, width, height);
        before.resize(stage->clouds.size()), streaks.resize(stage->clouds.size());
        each_cloud(time, eye_of(*shot, view), [&](std::size_t which, std::span<const mrender::particle::Particle> points) { static_cast<void>(along(which, points, view, width, height)); });
        return {};
    }
    // The stage as `view` has it, `height` pixels high: `cut_scene`, each shape near enough to itself that a tenth of a pixel
    // does not show the difference. The shapes' meshes come after the stage's own (`WorldScene::mesh_list`).
    void cut(const mrender::scene::View& view, int height) {
        cut_scene = stage->scene;
        standing.clear();
        for (const WorldScene::Shaped& one : stage->shapes) {
            const auto* node = cut_scene.find(one.id);
            const auto placed = node && !node->hidden ? mlibs::math::decompose(node->world) : std::nullopt;
            if (!placed) continue;  // hidden, or scaled to nothing
            const mlibs::math::Vec3d scale = mlibs::math::widened(placed->scale);
            standing.push_back({.id = one.id, .shape = one.shape, .at = mlibs::math::widened(placed->translation), .turn = placed->rotation, .size = {one.size.x * scale.x, one.size.y * scale.y, one.size.z * scale.z}});
        }
        shapes.cut(standing, cut_scene, view, height, static_cast<std::uint32_t>(stage->mesh_list.size()));
    }
    static constexpr float nearest = 0.05f, farthest = 200.0f;  // what the camera sees between
    // What keeps a light from a surface (`WorldSpec::shadows`): a tree of each mesh's triangles, a mesh each as they are
    // drawn. A lamp's own mesh keeps no light in. A shape's is kept while its mesh is; a character's is made as it stands.
    struct Shade {
        std::map<const mlibs::geom::ClusteredMesh*, mlibs::geom::Bvh> still;
        std::map<std::uint32_t, std::pair<std::shared_ptr<const mlibs::geom::Drawn>, mlibs::geom::Bvh>> cut;  // by the node's id
        std::vector<mlibs::geom::Bvh> bent;
        std::vector<const mlibs::geom::Bvh*> trees;
    } shade;
    std::span<const mlibs::geom::Bvh* const> shaded(std::span<const mlibs::geom::ClusteredMesh* const> meshes);
    std::vector<std::shared_ptr<const mlibs::geom::Drawn>> loaded;  // the shapes' meshes the device holds, place by place
    // How the world is drawn, by whichever way a frame is made: its background, the light from everywhere, four looks a
    // pixel — or one, `aside` of its middle, where the instants of a shutter are the looks.
    // `time`: the moment drawn, which the rays of a reflection are drawn from: grain that goes on, as a film's does. The
    // points of a lamp's ball are drawn from the frame's moment (`shown_at`), which a shutter's instants share.
    double shown_at = 0;
    [[nodiscard]] mrender::mesh::Options drawn_with(mlibs::math::Vec3 background, double time, std::optional<mlibs::math::Vec2> aside = {}) const noexcept {
        return {.background = background, .ambient = from_everywhere(), .shadows = document.world->shadows, .jitter = aside.value_or(mlibs::math::Vec2{}), .samples = aside ? 1u : 4u,
                .occlusion_seed = std::bit_cast<std::uint64_t>(time), .lamp_seed = std::bit_cast<std::uint64_t>(shown_at),
                .reflection_rays = document.world->reflections ? (aside ? 2u : 6u) : 0u};
    }
    [[nodiscard]] mlibs::math::Vec3 from_everywhere() const noexcept { return document.world->ambient ? point_of(linear_of(*document.world->ambient)) : mrender::mesh::Options{}.ambient; }
    // The background's two colours in light, converted once when the document is taken: every pixel of every instant
    // asks for them.
    mlibs::math::Vec3 middle_light{}, edge_light{};
    void colours_in_light() {
        middle_light = point_of(linear_of(document.background));
        edge_light = document.edges ? point_of(linear_of(*document.edges)) : middle_light;
    }
    // The background at a pixel, in light: one colour, or from the middle's to the edges'.
    [[nodiscard]] mlibs::math::Vec3 backdrop(std::size_t x, std::size_t y, int width, int height) const {
        if (!document.edges) return middle_light;
        const float across = 2 * (static_cast<float>(x) + 0.5f) / static_cast<float>(width) - 1, down = 2 * (static_cast<float>(y) + 0.5f) / static_cast<float>(height) - 1;
        const float far = std::min(1.0f, (across * across + down * down) / 1.5f);
        return middle_light + (edge_light - middle_light) * (far * (2 - far));
    }
    // A lamp's light in the air about it, `reach` pixels out.
    void hazy(std::vector<mlibs::math::Vec3>& light, int width, int height, Vec2 at, float reach, mlibs::math::Vec3 colour) const {
        const int left = std::max(0, static_cast<int>(at.x - reach)), right = std::min(width, static_cast<int>(at.x + reach) + 1);
        const int top = std::max(0, static_cast<int>(at.y - reach)), bottom = std::min(height, static_cast<int>(at.y + reach) + 1);
        const auto shows = static_cast<float>(document.look.haze);
        // Light that has gone through air is paler than its lamp.
        const float pale = 0.2126f * colour.x + 0.7152f * colour.y + 0.0722f * colour.z;
        colour = colour * 0.75f + mlibs::math::Vec3{pale, pale, pale} * 0.25f;
        for (int y = top; y < bottom; ++y)
            for (int x = left; x < right; ++x) {
                const auto  dx = static_cast<float>(x + 0.5 - at.x), dy = static_cast<float>(y + 0.5 - at.y);
                const float near = 1 - std::sqrt(dx * dx + dy * dy) / reach;
                if (near <= 0) continue;
                // Through a ball of lit air, much more of it toward its middle.
                mlibs::math::Vec3& pixel = light[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)];
                pixel = pixel + colour * (shows * near * near * near * near);
            }
    }
    mrender::mesh::Glow glow;
    std::map<std::string, Body> bodies;  // the characters the clouds are on, as they stand now
    // One of them, its meshes bent: its skin's corners and triangles in the world.
    void stand_body(WorldScene::Placed& one) {
        Body& body = bodies[one.node];
        body.corners.clear(), body.indices.clear();
        const auto& instances = one.character.file().instances;
        for (const std::uint32_t instance : one.character.skinned()) {
            const auto* placed = stage->scene.find(instances[instance].id);
            if (!placed) continue;
            const mlibs::geom::Mesh& mesh = one.character.bent().meshes()[instances[instance].mesh]->mesh;
            const auto base = static_cast<std::uint32_t>(body.corners.size());
            for (const mlibs::math::Vec3& corner : mesh.positions) body.corners.push_back(mlibs::math::point(placed->world, corner));
            for (const std::uint32_t index : mesh.indices) body.indices.push_back(base + index);
        }
    }

    // The world at `time` as the frame has it: the nodes placed on the scene, then each character posed where its node
    // is — toward the nodes it looks at and reaches for, where they are now —, what hangs on its joints carried.
    std::expected<void, Problems> place_world(seconds shown) {
        const seconds time = moment(shown);
        if (auto sought = seek(time); !sought) return sought;
        return arrange(time);
    }
    // The nodes, lamps and characters as they are at `time`, the playback being there.
    std::optional<double> arranged;  // the moment the scene is arranged for
    std::expected<void, Problems> arrange(seconds time) {
        arranged.reset();
        const auto frame = engine.frame(playback, *world_track);
        if (!frame) return std::unexpected(Problems{{"/world", frame.error().text()}});
        auto placed = binding->apply(frame->geometry, stage->scene, stage->materials);
        if (!placed) return std::unexpected(Problems{{"/world", placed.error().text()}});
        applied = std::move(*placed);
        for (const auto& [material, glow] : stage->glowing) stage->materials[material].emissive = stage->materials[material].base * glow;
        // Each that goes stands where it has come to, its file's parts with it, before any looks at where another is.
        for (const WorldScene::Placed& one : stage->characters) {
            if (!one.character.goes()) continue;
            const mlibs::math::Mat4 now = one.placed * one.character.moved(time.count());
            static_cast<void>(stage->scene.move(one.anchor, now));
            for (const mrender::scene::Instance& instance : one.character.file().instances) static_cast<void>(stage->scene.move(instance.id, now * instance.world));
        }
        for (const auto [is_character, which] : order) {
            if (!is_character) {
                set_down(movers[which], time.count());
                continue;
            }
            WorldScene::Placed& one = stage->characters[which];
            const auto* anchor = stage->scene.find(one.anchor);
            const auto into = anchor ? mlibs::math::inverse(anchor->world) : std::nullopt;
            if (!into) continue;  // scaled to nothing: nothing of it is seen
            std::vector<mlibs::math::Vec3> places;
            for (std::size_t index = 0; const CharacterSpec::Goal& goal : one.character.goals()) {
                mlibs::math::Vec3 at = point_of(goal.at);
                const bool own = one.character.own(index++);
                if (!goal.node.empty() && !own)
                    if (const auto* target = placed_node(goal.node)) at = {target->world.at(3, 0), target->world.at(3, 1), target->world.at(3, 2)};
                places.push_back(mlibs::math::point(*into, at));
            }
            // What it holds itself is found on its pose: the joint as the pose has it, and what hangs from that.
            FrameOf own_frame;
            std::span<const mlibs::math::Mat4> model;
            own_frame = [&](const std::string& node, const std::string& joint) -> mlibs::math::Mat4 {
                if (node == one.node && !joint.empty()) {
                    const auto names = one.character.performer().rig().skeleton.names();
                    return anchor->world * model[static_cast<std::size_t>(std::ranges::find(names, joint) - names.begin())];
                }
                mlibs::math::Mat4 world = world_of(node, joint);
                const auto held = std::ranges::find(movers, node, &Mover::node);
                if (held != movers.end() && !held_by(holds, one.node, node).empty()) {
                    const Vec3 at = held->at(time.count(), own_frame);
                    world.at(3, 0) = static_cast<float>(at.x), world.at(3, 1) = static_cast<float>(at.y), world.at(3, 2) = static_cast<float>(at.z);
                }
                return world;
            };
            one.character.pose(time.count(), places, [&](std::uint32_t place, std::span<const mlibs::math::Mat4> posed) {
                model = posed;
                const mlibs::math::Mat4 of = own_frame(one.character.goals()[place].node, {});
                return mlibs::math::point(*into, mlibs::math::Vec3{of.at(3, 0), of.at(3, 1), of.at(3, 2)});
            });
            const auto box = one.character.bounds();
            const mrender::asset::Imported& file = one.character.file();
            for (const std::uint32_t instance : one.character.skinned())
                if (const auto* drawn = stage->scene.find(file.instances[instance].id)) {
                    auto now = *drawn;
                    now.bounds = box;
                    static_cast<void>(stage->scene.set(now));
                }
            for (const Character::Carried& held : one.character.carried())
                static_cast<void>(stage->scene.move(file.instances[held.instance].id, anchor->world * one.character.performer().model()[held.joint] * held.from_joint));
        }
        // Each lamp where its node is now, in the colour it has now; one scaled down gives as much less as it shows.
        stage->lamps.clear();
        for (const WorldScene::Lit& one : stage->lit) {
            const auto* node = stage->scene.find(one.node);
            auto lamp = *stage->scene.find_light(one.light());
            const mlibs::math::Vec3 side = node ? mlibs::math::Vec3{node->world.at(0, 0), node->world.at(0, 1), node->world.at(0, 2)} : mlibs::math::Vec3{};
            lamp.at = node ? mlibs::math::Vec3{node->world.at(3, 0), node->world.at(3, 1), node->world.at(3, 2)} : lamp.at;
            lamp.colour = stage->materials[one.material].base;
            lamp.intensity = one.glow * std::min(1.0f, mlibs::math::dot(side, side));
            lamp.radius = one.radius * mlibs::math::length(side);
            lamp.radiance = stage->materials[one.material].emissive;  // what a surface mirrors is the ball as it is seen
            static_cast<void>(stage->scene.set(lamp));
            // For points and the air, which only add light, a lamp's strength levels off: ten times the glow is not ten times
            // the light in the picture.
            stage->lamps.push_back({.at = lamp.at, .colour = lamp.colour * (lamp.intensity / (1 + 0.5f * lamp.intensity)), .reach = one.reach});
        }
        arranged = time.count();
        return {};
    }

    // The world matrix of a node, or of a joint of its figure, as the scene has it.
    mlibs::math::Mat4 world_of(const std::string& node, const std::string& joint) const {
        if (!joint.empty())
            for (const WorldScene::Placed& one : stage->characters) {
                if (one.node != node) continue;
                const auto names = one.character.performer().rig().skeleton.names();
                const auto found = std::ranges::find(names, joint);
                const auto* anchor = stage->scene.find(one.anchor);
                if (found != names.end() && anchor) return anchor->world * one.character.performer().model()[static_cast<std::size_t>(found - names.begin())];
            }
        const auto* placed = placed_node(node);
        return placed ? placed->world : mlibs::math::Mat4{};
    }

    // A node that is held, or on its way to a point, stands where that has it at `time`: all of it moved alike, turned and
    // sized as its track has it.
    void set_down(const Mover& mover, double time) {
        const auto* main = placed_node(mover.node);
        if (!main) return;
        const Vec3 at = mover.at(time, [this](const std::string& node, const std::string& joint) { return world_of(node, joint); });
        const mlibs::math::Vec3 by = point_of(at) - mlibs::math::Vec3{main->world.at(3, 0), main->world.at(3, 1), main->world.at(3, 2)};
        const auto of_it = [&](std::string_view part) { return part == mover.node || (part.starts_with(mover.node) && part.substr(mover.node.size()).starts_with('.')); };
        const auto shift = [&](mrender::scene::Id id) {
            const auto* placed = stage->scene.find(id);
            if (!placed) return;
            mlibs::math::Mat4 world = placed->world;
            world.at(3, 0) += by.x, world.at(3, 1) += by.y, world.at(3, 2) += by.z;
            static_cast<void>(stage->scene.move(id, world));
        };
        for (const auto& [id, node] : stage->node_of)
            if (node == mover.node) shift(id);
        for (scene::NodeState& state : applied.nodes)
            if (of_it(state.part)) state.world.translation = state.world.translation + by;
    }

    // The scene arranged as it is at a moment, unless it is already. Looked through, not played, as the stage's own looking is.
    std::expected<void, std::string> bring(double when) {
        if (arranged == when) return {};
        const seconds end = plan.duration();
        const seconds sought = std::isfinite(end.count()) ? std::clamp(seconds(when), seconds(0), end) : std::max(seconds(when), seconds(0));
        if (auto went = engine.seek(playback, sought); !went) return std::unexpected(went.error().text());
        if (auto done = arrange(seconds(when)); !done) return std::unexpected(to_text(done.error()));
        return {};
    }
    // The scene's instance of a node.
    const mrender::scene::Instance* placed_node(std::string_view node) const {
        const auto found = std::ranges::find(stage->node_of, node, &std::pair<const mrender::scene::Id, std::string>::second);
        return found == stage->node_of.end() ? nullptr : stage->scene.find(found->first);
    }
    // Where a node is in the world at a moment, for what is found from it (hanim.document's Sights).
    std::expected<Vec3, std::string> node_place(std::string_view node, double when) {
        if (!stage || !world_track) return std::unexpected(std::string("the document has no world"));
        if (auto brought = bring(when); !brought) return std::unexpected(brought.error());
        const auto* placed = placed_node(node);
        if (!placed) return std::unexpected(std::format("no node `{}` in the world", node));
        return Vec3{placed->world.at(3, 0), placed->world.at(3, 1), placed->world.at(3, 2)};
    }
    // A node's pose — a joint's of its character — in the world at a moment (nothing there: the world's middle).
    mlibs::math::Mat4 pose_of(const std::string& node, const std::string& joint, double when) {
        const auto [known, made] = followed.try_emplace({node, joint, when});
        if (!made) return known->second;
        if (!stage || !world_track || !bring(when)) return known->second = {};
        return known->second = world_of(node, joint);
    }
    // The camera at a moment of the program's, the scene left as it was.
    Shot filmed(double when) {
        const std::optional<double> was = arranged;
        const Shot shot = filming.at(when, [this](const std::string& node, const std::string& joint, double then) { return pose_of(node, joint, then); });
        if (was && arranged != was) static_cast<void>(bring(*was));
        return shot;
    }
    // A joint a point names that its node's figure has not: a camera's (`all`), or one a node is held at.
    Problems unknown_joints(std::span<const std::shared_ptr<const hanim::document::MoveWords>> all) const {
        Problems out;
        const auto check = [&](const hanim::document::WorldPoint& point) {
            if (point.joint.empty()) return;
            const auto one = std::ranges::find(stage->characters, point.node, &WorldScene::Placed::node);
            if (one == stage->characters.end()) {
                out.push_back({point.where + "/joint", std::format("`{}` has no character: only a figure has joints", point.node)});
                return;
            }
            const auto names = one->character.performer().rig().skeleton.names();
            if (std::ranges::find(names, point.joint) != names.end()) return;
            std::string listed;
            for (const auto& name : names) listed += std::format("{}{}", listed.empty() ? "" : ", ", name);
            out.push_back({point.where + "/joint", std::format("`{}` has no joint `{}`: its joints are {}", point.node, point.joint, listed)});
        };
        for (const auto& words : all) {
            if (!words) continue;
            for (const hanim::document::MoveKey& key : words->keys) {
                if (key.at) check(*key.at);
                if (key.look) check(*key.look);
            }
            if (words->focus) check(*words->focus);
            check(words->subject);
        }
        for (const auto& [node, points] : holds)
            for (const hanim::document::WorldPoint* point : points) check(*point);
        return out;
    }
    // … and where a place of the world is seen from the camera of a moment.
    std::optional<std::pair<double, mrender::scene::View>> looked;  // the view last seen through, and its moment
    std::expected<Sight, std::string> see(const Vec3& point, double when) {
        if (!stage) return std::unexpected(std::string("the document has no world"));
        if (!looked || looked->first != when)
            looked = {when, scene::view_of(filmed(when).pose, static_cast<float>(document.width / document.height), nearest, farthest)};
        const mrender::scene::View& view = looked->second;
        const mlibs::math::Vec3 in = mlibs::math::point(view.view, point_of(point));
        Sight out{.at = {}, .depth = -in.z, .first = first_reach, .seen = -in.z > nearest};
        if (out.seen) {
            const double across = view.projection.at(0, 0) * in.x / -in.z, down = view.projection.at(1, 1) * in.y / -in.z;
            out.at = {(across * 0.5 + 0.5) * document.width, (0.5 - down * 0.5) * document.height};
        }
        return out;
    }

    // The order everything that moves with another is placed in: a holder before what it holds, a figure after what it
    // reaches for. Refused: figures that reach for what each other holds.
    Problems order_of() {
        order.clear();
        std::vector<std::uint8_t> state(stage->characters.size() + movers.size(), 0);  // 1: being placed, 2: placed
        bool circle = false;
        const auto mover_of = [&](std::string_view node) -> std::optional<std::size_t> {
            const auto found = std::ranges::find(movers, node, &Mover::node);
            return found == movers.end() ? std::nullopt : std::optional<std::size_t>(static_cast<std::size_t>(found - movers.begin()));
        };
        const auto figure_of = [&](std::string_view node) -> std::optional<std::size_t> {
            const auto found = std::ranges::find(stage->characters, node, &WorldScene::Placed::node);
            return found == stage->characters.end() ? std::nullopt : std::optional<std::size_t>(static_cast<std::size_t>(found - stage->characters.begin()));
        };
        const auto place = [&](this const auto& self, bool character, std::size_t which) -> void {
            std::uint8_t& mine = state[character ? which : stage->characters.size() + which];
            if (mine == 2) return;
            if (mine == 1) {
                circle = true;
                return;
            }
            mine = 1;
            // What a point follows is where it is first.
            const auto after = [&](const hanim::document::WorldPoint& point) {
                if (const auto held = mover_of(point.node)) self(false, *held);
                if (!point.joint.empty())
                    if (const auto figure = figure_of(point.node)) self(true, *figure);
            };
            if (character) {
                const WorldScene::Placed& one = stage->characters[which];
                if (const auto moved = mover_of(one.node)) self(false, *moved);
                // What it holds itself it finds as it is posed: only what holds that for it comes first.
                const auto found_on_it = [&](this const auto& walk, const std::string& node) -> void {
                    const auto found = holds.find(node);
                    if (found == holds.end()) return;
                    for (const hanim::document::WorldPoint* point : found->second) {
                        if (point->node == one.node) continue;
                        if (!held_by(holds, one.node, point->node).empty()) walk(point->node);
                        else if (const auto held = mover_of(point->node)) self(false, *held);
                        if (!point->joint.empty())
                            if (const auto figure = figure_of(point->node)) self(true, *figure);
                    }
                };
                for (std::size_t index = 0; const CharacterSpec::Goal& goal : one.character.goals()) {
                    const bool own = one.character.own(index++);
                    if (own) found_on_it(goal.node);
                    else if (const auto moved = mover_of(goal.node)) self(false, *moved);
                }
            } else {
                movers[which].points([&](const hanim::document::WorldPoint& point) {
                    if (!point.node.empty()) after(point);
                });
            }
            mine = 2;
            order.emplace_back(character, which);
        };
        for (std::size_t which = 0; which < stage->characters.size(); ++which) place(true, which);
        for (std::size_t which = 0; which < movers.size(); ++which) place(false, which);
        if (circle) return {{"/world/nodes", "characters reach for what each other holds, round in a circle: let one of them reach for a node that stands, or hold its own"}};
        return {};
    }

    // Each node that is held, or goes to points, or on a way through them, with its steps in the order they begin.
    Problems movers_of() {
        Problems out;
        std::vector<const StepSpec*> steps;
        const auto walk = [&](this const auto& self, const StepSpec& step) -> void {
            if ((step.kind == StepKind::place_to || step.kind == StepKind::place_through) && !step.node.empty()) steps.push_back(&step);
            for (const StepSpec& item : step.items) self(item);
        };
        walk(document.program);
        for (std::size_t index = 0; index < document.world->nodes.size(); ++index) {
            const NodeSpec& node = document.world->nodes[index];
            const bool goes = std::ranges::any_of(steps, [&](const StepSpec* step) { return step->node == node.id && step->moves; });
            if (!node.held && !goes) continue;
            Mover mover{.node = node.id, .index = index, .first = node.held ? *node.held : hanim::document::WorldPoint{.plus = node.at}};
            for (const StepSpec* step : steps) {
                if (step->node != node.id) continue;
                if (step->spring) out.push_back({step->where + "/spring", std::format("`{}` is held or goes to a point: it goes by `duration` and `ease`, not a spring", node.id)});
                const bool through = step->kind == StepKind::place_through;
                for (const ProgramNodeInfo& info : plan.nodes()) {
                    if (info.label != step->where) continue;
                    Mover::Step taken{.start = info.start.count(), .duration = info.duration.count(), .ease = step->ease.value_or(ease::in_out_cubic), .through = through};
                    if (step->moves)
                        for (const hanim::document::MoveKey& key : step->moves->keys) taken.keys.emplace_back(key.time, *key.at);
                    else taken.keys.emplace_back(taken.duration, hanim::document::WorldPoint{.plus = step->point});
                    mover.steps.push_back(std::move(taken));
                }
            }
            std::ranges::stable_sort(mover.steps, {}, &Mover::Step::start);
            movers.push_back(std::move(mover));
        }
        return out;
    }

    // Where each step that lets a node go lets it go: found once, in the order they begin, as the scene is then.
    std::expected<void, std::string> let_go() {
        std::vector<std::tuple<double, std::size_t, std::size_t>> pending;
        for (std::size_t mover = 0; mover < movers.size(); ++mover)
            for (std::size_t step = 0; step < movers[mover].steps.size(); ++step)
                if (movers[mover].steps[step].let_go()) pending.emplace_back(movers[mover].steps[step].start, mover, step);
        std::ranges::stable_sort(pending, {}, [](const auto& one) { return std::get<0>(one); });
        for (const auto& [start, mover, step] : pending) {
            arranged.reset();
            if (auto brought = bring(start); !brought) return std::unexpected(brought.error());
            movers[mover].steps[step].left = movers[mover].at(start, [this](const std::string& node, const std::string& joint) { return world_of(node, joint); });
        }
        arranged.reset();
        followed.clear();
        return {};
    }

    explicit Data(Engine made) : engine(std::move(made)) {}

    template <class T>
    bool admitted(std::string_view name, const control::Reply<T>& reply) {
        operations.push_back({std::string(name), reply ? openas::Decision::run : reply.error().decision});
        return reply && reply->executed;
    }
    // The playback at `time`, sought through hanim.control.
    std::expected<void, Problems> seek(seconds time) {
        const seconds end = plan.duration();
        const seconds at = std::isfinite(end.count()) ? std::clamp(time, seconds(0), end) : std::max(time, seconds(0));
        if (!admitted("animation.seek", controller->seek(call, playback, at)))
            return std::unexpected(Problems{{"", std::format("seeking to {} s was refused or failed", at.count())}});
        return {};
    }
};

const Extensions& extensions() {
    static const Extensions made{
        .reads_world = world_reader,
        .formula_reads = [](std::string_view latex) -> std::optional<std::string> {
            const auto read = mlibs::text::math::parse(latex);
            if (read) return std::nullopt;
            return std::format("at byte {}: {} ({})", read.error().at, read.error().what, read.error().way);
        },
        .function_reads = [](std::string_view function) -> std::optional<std::string> {
            const auto read = math::function_of(function);
            return read ? std::nullopt : std::optional(read.error().where);
        },
        .surface_reads = [](std::string_view function, bool moves) -> std::optional<std::string> {
            const auto read = math::Field::of(function);
            if (!read) return read.error().where;
            if (read->moves() && !moves) return "a mesh's surface stands still: t, the seconds, is for a cloud's form (`{\"cloud\": {\"form\": {\"surface\": …}}}`)";
            return std::nullopt;
        },
        .text = [](const TextSpec& spec) { return lettering(spec); },
        .formula = [](const ObjectSpec& spec) { return typeset_of(spec).transform([](math::Typeset made) { return std::move(made.object); }); },
        .graph = graph_of,
        .formulas = formulas_of,
        .world = {},
        .links = hanim::document::links(),
        .pictures = true,
    };
    return made;
}

namespace {
std::string picture_name(const std::filesystem::path& file) {
    const auto name = file.filename().u8string();
    return {reinterpret_cast<const char*>(name.data()), name.size()};
}
}  // namespace

Studio::Studio(std::unique_ptr<Data> data) noexcept : data_(std::move(data)) {}
Studio::Studio(Studio&&) noexcept = default;
Studio& Studio::operator=(Studio&&) noexcept = default;
Studio::~Studio() = default;

std::expected<Studio, Problems> Studio::open(std::string_view text, const std::filesystem::path& directory) {
    auto document = read(text, extensions());
    if (!document) return std::unexpected(std::move(document.error()));
    document->directory = directory;
    return open(*document);
}

namespace {
// The step a pointer names, made a wait as long as it: what is left of the program is looked at without it.
bool stilled(StepSpec& step, std::string_view where) {
    if (step.where == where) {
        StepSpec wait;
        wait.kind = StepKind::wait;
        wait.where = step.where;
        wait.duration = step.spring ? seconds(spring_ease(*step.spring).settle()) : step.duration.value_or(seconds(0));
        step = std::move(wait);
        return true;
    }
    return std::ranges::any_of(step.items, [&](StepSpec& item) { return stilled(item, where); });
}
constexpr std::size_t most_told = 24;  // the conflicts one answer names
}  // namespace

std::expected<Studio, Problems> Studio::open(const Document& document) {
    std::optional<std::string> meets;
    auto opened = open_once(document, meets);
    if (opened || !meets) return opened;
    // Steps that meet others: each is taken out and the rest looked at again, so that one answer names them all.
    Problems all = std::move(opened.error());
    Document rest = document;
    while (meets && all.size() < most_told && stilled(rest.program, *meets)) {
        meets.reset();
        if (auto again = open_once(rest, meets); !again && meets) std::ranges::move(again.error(), std::back_inserter(all));
    }
    return std::unexpected(std::move(all));
}

std::expected<Studio, Problems> Studio::open_once(const Document& document, std::optional<std::string>& meets) {
    auto engine = Engine::make();
    if (!engine) return std::unexpected(Problems{{"", "no engine: " + engine.error().text()}});
    auto data = std::make_unique<Data>(std::move(*engine));
    data->document = document;
    data->colours_in_light();
    // The studio's extensions, and its world: the scene, and an object whose parts are its nodes, each node's
    // channels at its rest at once.
    Extensions made_with = extensions();
    made_with.world = [&data](Engine& in, const Document& with) -> std::expected<World, Problems> {
        data->holds = holds_of(data->document);
        if (auto round = held_round(data->holds); !round.empty()) return std::unexpected(std::move(round));
        auto made = world_scene(*with.world, with.directory, data->holds);
        if (!made) return std::unexpected(std::move(made.error()));
        data->stage = std::move(*made);
        auto binding = scene::Binding::make(data->stage->bindings);
        if (!binding) return std::unexpected(Problems{{"/world", binding.error().text()}});
        data->binding = std::move(*binding);
        ObjectDescription description{{PartDescription{.id = "world"}}};
        for (const auto& bound : data->stage->bindings) {
            const auto dot = bound.part.find('.');
            description.parts.push_back({.id = bound.part, .parent = dot == std::string::npos ? std::string("world") : bound.part.substr(0, dot)});
        }
        auto object = in.create_object(description);
        if (!object) return std::unexpected(Problems{{"/world", std::string(describe(object.error()).name)}});
        World world{.object = *object, .start = {}};
        for (const NodeSpec& node : with.world->nodes)
            world.start.push_back(anim::to(part(*object, node.id), ch::node_translation = node.at, ch::node_rotation = node.rotation, ch::node_scale = node.scale,
                                           ch::base_colour = linear_of(node.color))
                                      .duration(seconds(0)));
        return world;
    };
    auto built = hanim::document::build(data->engine, document, made_with);
    if (!built) return std::unexpected(std::move(built.error()));
    data->refs = std::move(built->refs);
    if (built->world) {
        data->world_object = *built->world;
        world_steps(document.program, data->world_steps);
    }
    const Program& program = built->program;

    namespace control_ns = meng::agent::control;
    data->access = std::make_shared<control_ns::Access>(control_ns::policy_for_profile("dev"));
    data->call = {.actor = {openas::Kind::agent, "hanim-studio", {}}, .access = data->access, .session = data->access->open_session()};
    data->controller.emplace(data->engine, data->access, data->context);
    const auto prepared = data->controller->prepare(data->call, program, built->limits);
    if (!data->admitted("animation.prepare", prepared) || !prepared->value) {
        if (prepared || !prepared.error().engine) return std::unexpected(Problems{{"/program", prepared ? "it could not be prepared" : "refused"}});
        // Where the document says it: the steps are labelled with their pointers.
        const EngineFailure& failure = *prepared.error().engine;
        std::string where = "/program", met;
        for (const auto& cause : failure.causes) {
            if (constexpr std::string_view step = "step "; cause.where.starts_with(step)) where = cause.where.substr(step.size(), cause.where.find(',') - step.size());
            if (cause.code == "hanim.program.binding-conflict")
                if (constexpr std::string_view from = ", from "; cause.where.contains(from)) met = cause.where.substr(cause.where.find(from) + from.size());
        }
        // Two steps move one thing at once: which other, and until when — the rest of the chain is the engine's.
        if (!met.empty()) {
            meets = where;
            return std::unexpected(Problems{{where, std::format("it moves what another step still moves: this begins at {}. Begin it then or later, or end the other sooner; what an object's "
                                                                "place, turn, size, fill and opacity do are apart, and may overlap; a morph is all of them",
                                                                met.replace(met.find(", while step "), std::string_view(", while step ").size(), ", while "))}});
        }
        return std::unexpected(Problems{{where, failure.text()}});
    }
    if (auto pictures = Data::pictures_of(document); pictures) data->pictures = std::move(*pictures);
    else return std::unexpected(std::move(pictures.error()));
    data->plan = *prepared->value;
    const auto played = data->controller->play(data->call, data->plan);
    if (!data->admitted("animation.play", played) || !played->value)
        return std::unexpected(Problems{{"/program", played && !played.error().engine ? "refused" : "it could not be played"}});
    data->playback = *played->value;
    if (!data->admitted("animation.pause", data->controller->pause(data->call, data->playback)))
        return std::unexpected(Problems{{"", "pausing was refused"}});
    const auto tracks = data->plan.tracks();
    if (data->stage)
        for (std::size_t track = 0; track < tracks.size(); ++track)
            if (tracks[track].object == data->world_object) data->world_track = track;
    // The camera's steps and the nodes' ways, in the order they begin.
    if (data->stage) {
        std::vector<const StepSpec*> steps;
        camera_steps(document.program, steps);
        std::vector<std::pair<double, const StepSpec*>> timed_steps;
        for (const StepSpec* step : steps)
            for (const ProgramNodeInfo& node : data->plan.nodes())
                if (node.label == step->where) timed_steps.push_back({node.start.count(), step});
        std::ranges::stable_sort(timed_steps, {}, &std::pair<double, const StepSpec*>::first);
        data->filming = Filming(document.world->camera);
        std::vector<std::shared_ptr<const hanim::document::MoveWords>> words{document.world->camera};
        for (const auto& [start, step] : timed_steps) {
            const Ease easing = step->ease.value_or(ease::in_out_cubic);
            if (step->kind == StepKind::flow_to || step->kind == StepKind::burst) {
                Cloud::Flow flow{start, step->duration.value_or(seconds(1.5)).count(), easing, step->form, step->swirl, step->sweep};
                if (step->kind == StepKind::burst) flow.burst = {.node = step->with, .from = point_of(step->point), .speed = step->speed, .spread = step->spread, .gravity = step->gravity, .color = step->color};
                for (WorldScene::Points& points : data->stage->clouds)
                    if (points.node == step->node)
                        if (auto sent = points.cloud.send(flow); !sent)
                            return std::unexpected(Problems{{step->where + "/form", sent.error()}});
                continue;
            }
            if (step->kind == StepKind::place_through) continue;  // a node's way: a mover's
            data->filming.add(start, *step, easing);
            words.push_back(step->moves);
        }
        if (auto unknown = data->unknown_joints(words); !unknown.empty()) return std::unexpected(std::move(unknown));
        if (auto refused = data->movers_of(); !refused.empty()) return std::unexpected(std::move(refused));
        if (auto refused = data->order_of(); !refused.empty()) return std::unexpected(std::move(refused));
        if (auto found = data->let_go(); !found) return std::unexpected(Problems{{"/program", found.error()}});
        const Shot first = data->filmed(0);
        data->first_reach = std::hypot(first.look.x - first.pose.eye.x, first.look.y - first.pose.eye.y, first.look.z - first.pose.eye.z);
    }
    // The clouds' flows, in the order they begin.
    // (Looked through, not played: these are no requests of the playback's, and are not on its record.)
    const hanim::document::Stage::Seek seek = [&data](seconds at) -> std::expected<void, std::string> {
        const seconds end = data->plan.duration();
        const auto sought = data->engine.seek(data->playback, std::isfinite(end.count()) ? std::clamp(at, seconds(0), end) : std::max(at, seconds(0)));
        return sought ? std::expected<void, std::string>{} : std::unexpected(sought.error().text());
    };
    hanim::document::Sights sights;
    if (data->stage)
        sights = {.place = [seen_from = data.get()](std::string_view node, double when) { return seen_from->node_place(node, when); },
                  .see = [seen_from = data.get()](Vec3 point, double when) { return seen_from->see(point, when); }};
    auto on = hanim::document::Stage::of(document, data->refs, data->plan, data->engine, data->playback, seek, sights);
    if (!on) return std::unexpected(std::move(on.error()));
    data->on = std::move(*on);
    return Studio(std::move(data));
}

const Document& Studio::document() const noexcept { return data_->document; }
bool Studio::developed() const noexcept { return data_->developed(); }
std::vector<Governing> Studio::at(seconds time, std::string_view object) const {
    const Data& data = *data_;
    const auto nodes = data.plan.nodes();
    const auto tracks = data.plan.tracks();
    // A track's object, by the document's order (track_of maps the other way).
    std::vector<std::string> track_object(tracks.size());
    for (std::size_t index = 0; index < data.on.cast.track_of.size(); ++index)
        if (data.on.cast.track_of[index] && *data.on.cast.track_of[index] < track_object.size())
            track_object[*data.on.cast.track_of[index]] = data.document.objects[index].id;
    // The object asked about, and what it is found from (objects and nodes): a step that moves one of those changes what it
    // shows.
    std::vector<std::string> wanted{std::string(object)};
    const auto want = [&](const std::string& name) {
        if (std::ranges::find(wanted, name) == wanted.end()) wanted.push_back(name);
    };
    for (std::size_t next = 0; next < wanted.size(); ++next)
        for (const ObjectSpec& spec : data.document.objects)
            if (spec.id == wanted[next]) {
                if (spec.taken && !spec.taken->node.empty()) want(spec.taken->node);
                for (const std::string& name : found_from(spec)) {
                    const auto parts = objects_of(data.document.objects, name);
                    if (parts.empty()) want(name);
                    for (const std::size_t one : parts) want(std::string(data.document.objects[one].id));
                }
            }
    std::vector<Governing> out;
    const double moment = time.count();
    for (std::size_t node = 0; node < nodes.size(); ++node) {
        const ProgramNodeInfo& info = nodes[node];
        if (info.label.empty()) continue;
        const double start = info.start.count(), end = start + info.duration.count();
        if (moment < start || moment > end) continue;
        Governing governing{.where = info.label, .start = start, .end = end, .progress = end > start ? (moment - start) / (end - start) : 1.0};
        for (std::size_t leaf = node; leaf < info.subtree_end; ++leaf) {
            const ProgramNodeInfo& leaf_info = nodes[leaf];
            if (leaf_info.track == invalid_program_index || leaf_info.track >= track_object.size()) continue;
            const double leaf_start = leaf_info.start.count(), leaf_end = leaf_start + leaf_info.duration.count();
            const std::string& moved = track_object[leaf_info.track];
            if (moment < leaf_start || moment > leaf_end || moved.empty()) continue;
            if (std::ranges::find(governing.objects, moved) == governing.objects.end()) governing.objects.push_back(moved);
        }
        // A step of the world's moves its node.
        for (std::size_t leaf = node; leaf < info.subtree_end; ++leaf)
            if (const auto found = data.world_steps.find(nodes[leaf].label); found != data.world_steps.end()) {
                const double leaf_start = nodes[leaf].start.count(), leaf_end = leaf_start + nodes[leaf].duration.count();
                if (moment >= leaf_start && moment <= leaf_end && std::ranges::find(governing.objects, found->second) == governing.objects.end())
                    governing.objects.push_back(found->second);
            }
        if (!object.empty() && std::ranges::none_of(governing.objects, [&](const std::string& moved) { return std::ranges::find(wanted, moved) != wanted.end(); })) continue;
        out.push_back(std::move(governing));
    }
    // Innermost first: a later node in preorder lies within the earlier ones that hold it.
    std::ranges::reverse(out);
    return out;
}

seconds Studio::duration() const noexcept { return data_->plan.duration(); }
const PreparedProgram& Studio::plan() const noexcept { return data_->plan; }
std::span<const ProgramMarker> Studio::markers() const noexcept { return data_->plan.markers(); }
std::span<const Operation> Studio::operations() const noexcept { return data_->operations; }

std::expected<std::vector<ObjectState>, Problems> Studio::state(seconds time) {
    auto& d = *data_;
    std::vector<ObjectState> states;
    std::optional<double> at;
    for (std::size_t index = 0; index < d.document.objects.size(); ++index) {
        ObjectState state{.id = d.document.objects[index].id};
        const seconds moment = d.moment_of(index, time);
        if (d.on.cast.track_of[index] && d.on_stage(index, moment)) {
            const auto frame = d.frame_of(index, time, at);
            if (!frame) return std::unexpected(frame.error());
            const FrameView& view = frame->geometry;
            if (!view.parts.empty()) {
                const auto& local = view.parts[0].local;
                state.drawn = d.on.cast.drawn(index) && d.on.cast.seen_at(index, moment);
                state.outline = !d.on.cast.drawn(index);
                state.position = {local.tx, local.ty};
                state.scale = {local.sx, local.sy};
                state.rotation = local.rotate;
                state.fill = view.parts[0].fill;
                if (!view.contours.empty()) std::tie(state.low, state.high) = bounds_of(view, 0);
                // How much of it is seen: as its steps left it, and the opacity effect's amount, when the segment it is in has one.
                state.opacity = hanim::document::seen_of(view);
                if (frame->segment_index < d.plan.segments().size())
                    for (const auto& effect : d.plan.segments()[frame->segment_index].effects.effects())
                        if (effect.id == "opacity" && effect.offset < frame->effect_values.size()) state.opacity *= frame->effect_values[effect.offset];
            }
        }
        states.push_back(std::move(state));
    }
    return states;
}

std::expected<std::vector<lottie::BakedPart>, Problems> Studio::baked(seconds time) {
    if (!data_->pictures.empty())
        return std::unexpected(Problems{{std::format("/objects/{}/shape/picture", data_->document.objects[data_->pictures.front().object].shape.written),
                                         "Lottie export does not carry a picture: export the document without it (`document.render` makes its pictures)"}});
    for (const ObjectSpec& object : data_->document.objects)
        if (!object.inside.empty())
            return std::unexpected(Problems{{std::format("/objects/{}/inside", object.shape.written),
                                             "Lottie export does not carry `inside`: export the document without it (`document.render` draws it)"}});
    if (auto sought = data_->seek(time); !sought) return std::unexpected(sought.error());
    auto& d = *data_;
    std::vector<lottie::BakedPart> out;
    std::optional<double> at;
    for (std::size_t index = 0; index < d.document.objects.size(); ++index) {
        if (!d.on.cast.track_of[index] || !d.on.cast.drawn(index)) continue;
        const seconds moment = d.moment_of(index, time);
        const auto frame = d.frame_of(index, time, at);
        if (!frame) return std::unexpected(frame.error());
        // How much of it is seen: as its steps left it, and the opacity effect's amount, when the segment it is in has one.
        double opacity = hanim::document::seen_of(frame->geometry);
        if (frame->segment_index < d.plan.segments().size())
            for (const auto& effect : d.plan.segments()[frame->segment_index].effects.effects())
                if (effect.id == "opacity" && effect.offset < frame->effect_values.size()) opacity *= frame->effect_values[effect.offset];
        const FrameView& view = frame->geometry;
        const std::size_t base = out.size();
        for (std::size_t part = 0; part < view.parts.size(); ++part) {
            const FramePart& source = view.parts[part];
            out.push_back({.id = std::format("{}/{}", d.document.objects[index].id, source.info.id),
                           .parent = source.info.parent < part ? std::optional<std::size_t>(base + source.info.parent) : std::nullopt,
                           .local = source.local,
                           .opacity = opacity,
                           .fill = source.fill,
                           .stroke = source.stroke,
                           .fill_rule = source.fill_rule,
                           .contours = {},
                           .drawn = d.on.cast.seen_at(index, moment)});
        }
        for (const MorphContourInfo& contour : view.contours) {
            const auto cubics = view.cubics.subspan(contour.first_cubic, contour.cubic_count);
            if (cubics.empty() || contour.part >= view.parts.size()) continue;
            PathContour made{.start = cubics.front().start, .segments = {}, .closed = contour.closed};
            for (const ShapeCubic& cubic : cubics) made.segments.push_back(ShapeSegment::cubic(cubic.control1, cubic.control2, cubic.end));
            out[base + contour.part].contours.push_back(std::move(made));
        }
    }
    return out;
}

std::expected<std::vector<Studio::Data::Picture>, Problems> Studio::Data::pictures_of(const Document& document) {
    std::vector<Picture> out;
    Problems problems;
    double room = most_decoded;
    for (std::size_t index = 0; index < document.objects.size(); ++index) {
        const ObjectSpec& object = document.objects[index];
        if (object.shape.kind != ShapeKind::picture) continue;
        const std::string where = std::format("/objects/{}/shape/picture", object.shape.written);
        Picture made{.object = index};
        if (const auto& within = object.shape.picture.animation) {
            Document own = *within;
            own.directory = document.directory;
            auto opened = Studio::open(own);
            if (!opened) {
                for (Problem& one : opened.error()) problems.push_back({where + "/animation" + one.where, std::move(one.text)});
                continue;
            }
            made.duration = opened->duration().count();
            made.stands = stands(own);
            made.animation.emplace(std::move(*opened));
        } else if (auto read = decoded(document.directory / mcpplibs::os::fs::from_utf8(object.shape.picture.file), room, made); !read) {
            problems.push_back({where + "/file", read.error()});
            continue;
        } else {
            for (const mlibs::image::Image& frame : made.frames) room -= static_cast<double>(frame.width) * frame.height;
        }
        out.push_back(std::move(made));
    }
    if (!problems.empty()) return std::unexpected(std::move(problems));
    return out;
}

bool Studio::Data::stands(const Document& document) {
    const auto waits = [](this const auto& self, const StepSpec& step) -> bool {
        const StepKind kind = step.kind;
        return (kind == StepKind::sequence || kind == StepKind::parallel || kind == StepKind::stagger || kind == StepKind::loop || kind == StepKind::wait || kind == StepKind::marker) &&
               std::ranges::all_of(step.items, self);
    };
    return !document.world && document.emitters.empty() && document.look.grain == 0 && waits(document.program) &&
           std::ranges::none_of(document.objects, [](const ObjectSpec& object) { return object.shape.kind == ShapeKind::picture && object.shape.picture.speed != 0; });
}

std::expected<void, std::string> Studio::Data::decoded(const std::filesystem::path& file, double room, Picture& picture) {
    const auto bytes = mcpplibs::os::fs::read(file);
    if (!bytes) return std::unexpected(std::format("`{}` cannot be read: a picture's file is beside the document", picture_name(file)));
    const std::string_view head = *bytes;
    const std::span data{reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size()};
    std::expected<mlibs::image::Animation, std::string> read = std::unexpected(std::string("not a PNG, JPEG or WebP picture"));
    if (head.starts_with("\x89PNG")) {
        read = mlibs::image::decode_apng(data);
    } else if (head.size() >= 12 && head.starts_with("RIFF") && head.substr(8, 4) == "WEBP") {
        read = mlibs::image::decode_animated_webp(data);
    } else if (head.starts_with("\xff\xd8\xff")) {
        if (auto still = mlibs::image::decode_jpeg(data)) {
            read = mlibs::image::Animation{.width = still->width, .height = still->height, .frames = {}};
            read->frames.push_back({.image = std::move(*still)});
        } else {
            read = std::unexpected(still.error());
        }
    }
    if (!read) return std::unexpected(std::format("`{}`: {}", picture_name(file), read.error()));
    const double pixels = static_cast<double>(read->width) * read->height * static_cast<double>(read->frames.size());
    if (read->frames.empty() || pixels > room)
        return std::unexpected(std::format("`{}`: its frames are {:.0f} megapixels together, and a document's files are {:.0f} at most: make it smaller or shorter, or show the `animation` it was made from",
                                           picture_name(file), pixels / 1e6, most_decoded / 1e6));
    double end = 0;
    for (mlibs::image::AnimationFrame& frame : read->frames) {
        mlibs::image::premultiply(frame.image);
        end += frame.delay_ms / 1000.0;
        picture.ends.push_back(end);
        picture.frames.push_back(std::move(frame.image));
    }
    picture.duration = picture.frames.size() > 1 ? end : 0;
    return {};
}

std::expected<void, Problems> Studio::Data::show_pictures(seconds time, float scale, bool sharp) {
    if (pictures.empty()) return {};
    // Which of them are seen, what of its own each shows, and how large it is seen.
    struct Seen {
        Picture* picture = nullptr;
        double own = 0;               // a moment of an animation; a file's frame
        double width = 0, height = 0; // pixels of the box as it is seen
    };
    std::vector<Seen> seen;
    std::optional<double> at;
    double whole = 0;
    for (Picture& picture : pictures) {
        const std::size_t index = picture.object;
        const seconds moment = moment_of(index, time);
        if (!on.cast.track_of[index] || !on.cast.drawn(index) || !on.cast.seen_at(index, moment)) continue;
        const auto frame = frame_of(index, time, at);
        if (!frame) return std::unexpected(frame.error());
        if (frame->geometry.parts.empty() || hanim::document::seen_of(frame->geometry) <= 0) continue;
        const ObjectSpec& object = document.objects[index];
        const auto view = object.pinned ? mlibs::geom::Affine{} : on.view(on.turned_back(time.count()));
        const double zoom = std::sqrt(std::abs(static_cast<double>(view.a * view.d - view.b * view.c))) * scale;
        const auto& local = frame->geometry.parts.front().local;
        Seen one{.picture = &picture, .width = object.shape.size.x * std::abs(local.sx) * zoom, .height = object.shape.size.y * std::abs(local.sy) * zoom};
        if (!(one.width > 0 && one.height > 0)) continue;
        one.own = picture.stands ? 0 : picture_moment(object.shape.picture, moment.count(), picture.duration);
        if (!picture.animation) {
            const auto after = std::ranges::upper_bound(picture.ends, one.own);
            one.own = static_cast<double>(std::min<std::ptrdiff_t>(after - picture.ends.begin(), std::ssize(picture.ends) - 1));
        }
        if (picture.animation) whole += std::min(one.width, 4096.0) * std::min(one.height, 4096.0);
        seen.push_back(one);
    }
    const double smaller = whole > most_drawn ? std::sqrt(most_drawn / whole) : 1.0;
    for (const Seen& one : seen) {
        Picture& picture = *one.picture;
        const ObjectSpec& object = document.objects[picture.object];
        const double across = one.width * smaller, down = one.height * smaller;
        std::shared_ptr<mrender::raster::Surface> made;
        std::tuple<double, int, int, bool> key{one.own, 0, 0, false};
        if (picture.animation) {
            // As large as covers the box as it is seen: drawn once a pixel, not scaled after.
            const Document& own = picture.animation->document();
            const double fit = std::min(std::max(across / own.width, down / own.height), 4096.0 / std::max(own.width, own.height));
            const int width = std::max(1, static_cast<int>(std::ceil(own.width * fit - 1e-6))), height = std::max(1, static_cast<int>(std::ceil(own.height * fit - 1e-6)));
            key = {one.own, width, height, sharp};
            if (picture.shown != key) {
                made = std::make_shared<mrender::raster::Surface>(width, height);
                // Sharp when the picture it is in is: one look at its moment.
                if (auto drawn = picture.animation->render(seconds(one.own), *made, {.scale = static_cast<float>(fit), .sharp = sharp}); !drawn) {
                    for (Problem& problem : drawn.error()) problem.where = std::format("/objects/{}/shape/picture/animation{}", object.shape.written, problem.where);
                    return drawn;
                }
            }
        } else {
            // Halved while it is more than twice what is seen, so that sampling it does not alias.
            const mlibs::image::Image& frame = picture.frames[static_cast<std::size_t>(one.own)];
            const double fit = std::max(across / frame.width, down / frame.height);
            const int longest = std::max(1, static_cast<int>(std::ceil(std::max(frame.width, frame.height) * std::min(1.0, 2 * fit))));
            key = {one.own, longest, 0, false};
            if (picture.shown != key) {
                const mlibs::image::Image halved = longest < std::max(frame.width, frame.height) ? mlibs::image::reduced(mlibs::image::view(frame), longest) : mlibs::image::Image{};
                const mlibs::image::Image& from = halved.empty() ? frame : halved;
                made = std::make_shared<mrender::raster::Surface>(from.width, from.height);
                for (int y = 0; y < from.height; ++y) std::memcpy(made->row(y), from.row(y).data(), from.row(y).size());
            }
        }
        if (made) {
            if (!images.update(picture.image, made)) {
                images.remove(picture.image);
                picture.image = images.add(std::move(made));
            }
            picture.shown = key;
        }
        const mrender::raster::Surface* kept = images.get(picture.image);
        recorder.show(picture.object, picture_paint(picture.image, kept->width(), kept->height(), object.shape.size));
    }
    return {};
}

std::expected<const mrender::DisplayList*, Problems> Studio::display(seconds time) {
    if (!data_->pictures.empty())
        return std::unexpected(Problems{{std::format("/objects/{}/shape/picture", data_->document.objects[data_->pictures.front().object].shape.written),
                                         "a picture is drawn as pixels: this document's vectors are not the whole of it (take its picture: `document.render`, without `svg`)"}});
    if (auto recorded = data_->record(time); !recorded) return std::unexpected(std::move(recorded.error()));
    return &data_->list;
}

std::expected<void, Problems> Studio::render(seconds time, mrender::raster::Surface& surface) { return render(time, surface, Drawing{}); }

std::optional<std::size_t> Studio::object_at(int x, int y, int width) const {
    if (x < 0 || y < 0 || x >= width) return std::nullopt;
    std::uint32_t node = 0;
    if (data_->composed_last) {
        // The plane's objects are the frame's second layer.
        const auto source = data_->composed.at(x, y);
        if (source.layer != 1) return std::nullopt;
        node = source.object;
    } else {
        node = data_->renderer.object_at(x, y, width);
    }
    if (node == 0 || node > data_->document.objects.size()) return std::nullopt;
    return node - 1;
}

std::optional<Studio::WorldHit> Studio::world_at(int x, int y) const {
    const Data& d = *data_;
    if (!d.composed_last || !d.stage) return std::nullopt;
    const auto source = d.composed.at(x, y);
    if (source.layer != 0 || source.object == 0 || source.object > d.targets.draws.size()) return std::nullopt;
    const auto instance = d.targets.draws[source.object - 1].id;
    const auto found = d.stage->node_of.find(instance);
    if (found == d.stage->node_of.end()) return std::nullopt;
    WorldHit hit{.node = found->second, .channels = {}};
    // The channels of the node's own part (a glTF file's instance stands within it).
    for (const auto& bound : d.stage->bindings)
        if (bound.part == found->second)
            if (const auto* state = d.applied.source(bound.node)) hit.channels = state->channels;
    return hit;
}

std::expected<std::vector<Studio::CloudBox>, Problems> Studio::cloud_boxes(seconds time, int width, int height) {
    auto& d = *data_;
    if (!d.stage || d.stage->clouds.empty() || !d.world_track) return std::vector<CloudBox>{};
    const auto shot = d.stand(time);
    if (!shot) return std::unexpected(shot.error());
    const auto view = d.seen_by(*shot, width, height);
    std::vector<CloudBox> out;
    d.each_cloud(time, d.eye_of(*shot, view), [&](std::size_t which, std::span<const mrender::particle::Particle> points) {
        CloudBox box{.node = d.stage->clouds[which].node, .left = static_cast<float>(width), .top = static_cast<float>(height), .right = 0, .bottom = 0};
        const float tall = view.projection.at(1, 1) * static_cast<float>(height) / 2;  // pixels, of a unit seen from a unit off
        for (const mrender::particle::Particle& one : points) {
            const mlibs::math::Vec4 clip = view.projection * mlibs::math::Vec4{mlibs::math::point(view.view, one.at), 1.0f};
            if (!(clip.w > Data::nearest)) continue;
            const float x = (clip.x / clip.w + 1) / 2 * static_cast<float>(width), y = (1 - clip.y / clip.w) / 2 * static_cast<float>(height);
            const float reach = one.size / 2 * tall / clip.w;
            if (x + reach <= 0 || y + reach <= 0 || x - reach >= static_cast<float>(width) || y - reach >= static_cast<float>(height)) continue;
            box.left = std::min(box.left, x - reach), box.top = std::min(box.top, y - reach);
            box.right = std::max(box.right, x + reach), box.bottom = std::max(box.bottom, y + reach);
        }
        if (box.right <= box.left) return;
        box.left = std::max(box.left, 0.0f), box.top = std::max(box.top, 0.0f);
        box.right = std::min(box.right, static_cast<float>(width)), box.bottom = std::min(box.bottom, static_cast<float>(height));
        out.push_back(std::move(box));
    });
    return out;
}

CameraPose Studio::camera(seconds time) const { return data_->filmed(data_->moment(time).count()).pose; }

std::expected<std::vector<Studio::NodePlace>, Problems> Studio::world_nodes(seconds time) {
    auto& d = *data_;
    if (!d.stage || !d.world_track) return std::vector<NodePlace>{};
    if (auto placed = d.place_world(time); !placed) return std::unexpected(std::move(placed.error()));
    std::vector<NodePlace> out;
    for (const NodeSpec& node : d.document.world->nodes)
        for (const auto& state : d.applied.nodes)
            if (state.part == node.id) out.push_back({node.id, state.world});
    // One that goes stands where it was put after its track (a mover's track is moved with it).
    const auto moved = [&](const std::string& name) {
        return std::ranges::any_of(d.stage->characters, [&](const WorldScene::Placed& one) { return one.node == name && one.character.goes(); });
    };
    for (NodePlace& each : out) {
        if (!moved(each.node)) continue;
        const auto found = std::ranges::find(d.document.world->nodes, each.node, &NodeSpec::id);
        const auto id = static_cast<mrender::scene::Id>(found - d.document.world->nodes.begin() + 1);
        if (const auto* node = d.stage->scene.find(id))
            if (const auto parts = mlibs::math::decompose(node->world)) each.world = *parts;
    }
    return out;
}

std::expected<std::vector<Studio::CharacterState>, Problems> Studio::characters(seconds time) {
    auto& d = *data_;
    std::vector<CharacterState> out;
    if (!d.stage || !d.world_track) return out;
    if (auto placed = d.place_world(time); !placed) return std::unexpected(std::move(placed.error()));
    for (WorldScene::Placed& one : d.stage->characters) {
        const skeleton::Performer& performer = one.character.performer();
        const skeleton::Skeleton& bones = performer.rig().skeleton;
        const auto* anchor = d.stage->scene.find(one.anchor);
        CharacterState& state = out.emplace_back(CharacterState{.node = one.node});
        for (std::size_t joint = 0; joint < bones.size(); ++joint) {
            const std::int32_t parent = bones.parents()[joint];
            CharacterState::Joint& made = state.joints.emplace_back(CharacterState::Joint{.name = bones.names()[joint], .parent = parent < 0 ? std::string() : bones.names()[static_cast<std::size_t>(parent)]});
            if (const auto placed = mlibs::math::decompose((anchor ? anchor->world : mlibs::math::Mat4{}) * performer.model()[joint])) made.world = *placed;
            for (const skeleton::Performance::Turn& turn : performer.performance().turns)
                if (turn.joint == joint) made.turned = skeleton::turned(turn, d.moment(time).count());
        }
        for (const skeleton::Clip& clip : performer.rig().clips) state.clips.push_back({clip.name, clip.duration});
        if (performer.way()) state.speed = performer.way()->speed(d.moment(time).count());
        state.unfitted.assign(one.character.unfitted().begin(), one.character.unfitted().end());
        const auto spec = std::ranges::find(d.document.world->nodes, one.node, &NodeSpec::id);
        for (std::size_t index = 0; index < spec->character->looks.size(); ++index) state.looks.push_back({spec->character->looks[index].name, performer.unseen()[index]});
        for (std::size_t index = 0; index < spec->character->reaches.size(); ++index) state.reaches.push_back({spec->character->reaches[index].name, performer.apart()[index]});
    }
    return out;
}

std::expected<void, Problems> Studio::draw_world(seconds time, mlibs::rhi::Device& device, mlibs::rhi::Texture colour, mlibs::rhi::Texture depth,
                                                std::uint32_t width, std::uint32_t height) {
    auto& d = *data_;
    if (!d.stage) return std::unexpected(Problems{{"/world", "the document has no world: its plane is `display`'s"}});
    if (width == 0 || height == 0) return std::unexpected(Problems{{"", "a picture of no pixels"}});
    if (!d.world_track) return std::unexpected(Problems{{"/world", "the world has no track"}});
    // The frame's node channels placed on the scene, seen from the camera: as `render` does for the reference.
    if (auto placed = d.place_world(time); !placed) return placed;
    const auto view = scene::view_of(camera(time), static_cast<float>(width) / static_cast<float>(height), Data::nearest, Data::farthest);
    d.cut(view, static_cast<int>(height));
    mrender::scene::Extracted seen;
    mrender::scene::extract(d.cut_scene, view, seen);
    if (!d.device_pass || d.pass_device != &device) {
        d.device_pass.reset(), d.loaded.clear();
        auto made = mrender::mesh::gpu::Pass::make(device, false, false, 4);
        if (!made) return std::unexpected(Problems{{"/world", std::format("the device's mesh pass: {}", made.error().message)}});
        if (auto loaded = made->load(d.stage->mesh_list); !loaded) return std::unexpected(Problems{{"/world", std::format("the meshes on the device: {}", loaded.error().message)}});
        if (!d.stage->texture_list.empty())
            if (auto loaded = made->load_textures(d.stage->texture_list); !loaded)
                return std::unexpected(Problems{{"/world", std::format("the pictures on the device: {}", loaded.error().message)}});
        d.device_pass = std::move(*made);
        d.pass_device = &device;
    }
    mlibs::rhi::CommandList list;
    const auto places = d.shapes.places();
    d.loaded.resize(std::max(d.loaded.size(), places.size()));
    for (std::size_t place = 0; place < d.loaded.size(); ++place) {
        const auto now = place < places.size() ? places[place] : nullptr;
        if (d.loaded[place] == now) continue;
        const auto at = static_cast<std::uint32_t>(d.stage->mesh_list.size() + place);
        if (!now) d.device_pass->unload(at);
        else if (auto put = d.device_pass->load(list, at, now->mesh); !put) return std::unexpected(Problems{{"/world", std::format("a shape on the device: {}", put.error().message)}});
        d.loaded[place] = now;
    }
    // A device moves the characters' corners itself: their joints' matrices are all it is given.
    for (WorldScene::Placed& one : d.stage->characters)
        for (const std::uint32_t mesh : one.character.bent().changed())
            if (auto posed = d.device_pass->pose(list, one.mesh_base + mesh, {}, one.character.bent().matrices(one.character.performer().skin())); !posed)
                return std::unexpected(Problems{{"/world", std::format("a character on the device: {}", posed.error().message)}});
    d.device_pass->record(list, d.cut_scene, seen, view, d.stage->materials, colour, depth, width, height, {.background = point_of(linear_of(d.document.background)), .ambient = d.from_everywhere()});
    if (auto submitted = device.submit(list); !submitted) return std::unexpected(Problems{{"/world", std::format("the device: {}", submitted.error().message)}});
    return {};
}

// (`aside`: the picture is one of several added together, looked at so far beside the pixels' middles; none: it is whole by
// itself, and its edges are looked at four times.)
// One instant of the stage as light (linear, not held to 1), a row after a row from the top: the world's, the points over
// it, the plane's objects over both.
std::span<const mlibs::geom::Bvh* const> Studio::Data::shaded(std::span<const mlibs::geom::ClusteredMesh* const> meshes) {
    if (!document.world->shadows && !document.world->reflections) return {};
    shade.trees.assign(meshes.size(), nullptr), shade.bent.clear(), shade.bent.reserve(meshes.size());
    const auto lamp = [&](mrender::scene::Id id) { return std::ranges::contains(stage->lit, id, &WorldScene::Lit::node); };
    std::set<std::uint32_t> moving;  // a character's meshes: bent anew at each moment
    for (const WorldScene::Placed& one : stage->characters)
        for (const std::uint32_t instance : one.character.skinned()) moving.insert(one.mesh_base + one.character.file().instances[instance].mesh);
    for (const mrender::scene::Instance& thing : cut_scene.instances()) {
        if (thing.hidden || thing.mesh >= meshes.size() || !meshes[thing.mesh] || lamp(thing.id) || shade.trees[thing.mesh]) continue;
        if (moving.contains(thing.mesh)) {
            shade.trees[thing.mesh] = &shade.bent.emplace_back(mlibs::geom::bvh_of(meshes[thing.mesh]->mesh));
        } else if (auto drawn = shapes.drawn(thing.id)) {
            auto& kept = shade.cut[static_cast<std::uint32_t>(thing.id)];
            if (kept.first != drawn) kept = {drawn, mlibs::geom::bvh_of(drawn->mesh.mesh)};
            shade.trees[thing.mesh] = &kept.second;
        } else {
            const auto [kept, fresh] = shade.still.try_emplace(meshes[thing.mesh]);
            if (fresh) kept->second = mlibs::geom::bvh_of(meshes[thing.mesh]->mesh);
            shade.trees[thing.mesh] = &kept->second;
        }
    }
    return shade.trees;
}

std::expected<void, Problems> Studio::Data::expose(seconds time, int width, int height, float scale, std::vector<mlibs::math::Vec3>& light, std::optional<mlibs::math::Vec2> aside) {
    using mlibs::math::Vec3;
    static const std::array<float, 256> linear = [] {
        std::array<float, 256> table{};
        for (std::size_t index = 0; index < table.size(); ++index) table[index] = static_cast<float>(srgb_to_linear(static_cast<double>(index) / 255));
        return table;
    }();
    const std::size_t pixels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (stage) {
        if (!world_track) return std::unexpected(Problems{{"/world", "the world has no track"}});
        const auto shot = stand(time);
        if (!shot) return std::unexpected(shot.error());
        std::vector<const mlibs::geom::ClusteredMesh*> meshes = stage->mesh_list;
        for (WorldScene::Placed& one : stage->characters) std::ranges::copy(one.character.bent().meshes(), meshes.begin() + one.mesh_base);
        const auto view = seen_by(*shot, width, height);
        cut(view, height);
        std::ranges::copy(shapes.meshes(), std::back_inserter(meshes));
        mrender::scene::Extracted seen;
        mrender::scene::extract(cut_scene, view, seen);
        targets.resize(width, height);
        const Eye eye = eye_of(*shot, view);
        mrender::mesh::Pass pass;
        const Vec3 flat = point_of(linear_of(document.background));
        pass.draw(cut_scene, seen, view, {.meshes = meshes, .materials = stage->materials, .trees = shaded(meshes), .textures = stage->texture_list}, targets,
                  drawn_with(flat, time.count(), aside));
        // What is drawn goes into the air as the points do; behind it all, the background, by how much of it a pixel shows.
        if (document.edges || eye.fade > 0) {
            const auto wide = static_cast<std::size_t>(width);
            for (std::size_t pixel = 0; pixel < pixels; ++pixel) {
                const Vec3 behind = backdrop(pixel % wide, pixel / wide, width, height);
                const float covered = 1 - targets.clear[pixel];
                if (covered <= 0) {
                    targets.light[pixel] = behind;
                    continue;
                }
                float left = 1;
                if (eye.fade > 0) {
                    // A pixel covered at its edge alone is as far as what covers it: the nearest of those about it.
                    float depth = targets.depth[pixel];
                    if (depth >= 1)
                        for (std::size_t y = std::max<std::size_t>(pixel / wide, 1) - 1; y < std::min(pixel / wide + 2, static_cast<std::size_t>(height)); ++y)
                            for (std::size_t x = std::max<std::size_t>(pixel % wide, 1) - 1; x < std::min(pixel % wide + 2, wide); ++x) depth = std::min(depth, targets.depth[y * wide + x]);
                    const float off = nearest * farthest / (farthest - depth * (farthest - nearest));
                    if (off > eye.clear) left = static_cast<float>(mlibs::math::det::exp(-(off - eye.clear) / eye.fade));
                }
                targets.light[pixel] = (targets.light[pixel] - flat * targets.clear[pixel]) * left + behind * (1 - covered * left);
            }
        }
        std::vector<mrender::particle::Batch> batches;
        each_cloud(time, eye, [&](std::size_t which, std::span<const mrender::particle::Particle> points) {
            const auto drawn = before.empty() ? points : along(which, points, view, width, height);
            if (!drawn.empty()) batches.push_back({.particles = drawn, .blend = mrender::particle::Blend::add, .soft = 0, .id = stage->clouds[which].anchor});
        });
        if (!batches.empty()) mrender::particle::draw(batches, view, targets);
        light.assign(targets.light.begin(), targets.light.end());
        // A lamp in the world lights the air about where it is seen.
        if (document.look.haze > 0)
            for (const Lamp& lamp : stage->lamps) {
                const Vec3 in = mlibs::math::point(view.view, lamp.at);
                if (in.z > -nearest) continue;
                const float across = view.projection.at(0, 0) * in.x / -in.z, down = view.projection.at(1, 1) * in.y / -in.z;
                const Vec2 middle{(across * 0.5 + 0.5) * width, (0.5 - down * 0.5) * height};
                hazy(light, width, height, middle, view.projection.at(1, 1) * lamp.reach / -in.z * static_cast<float>(height) / 2, lamp.colour);
            }
    } else {
        light.resize(pixels);
        for (std::size_t pixel = 0; pixel < pixels; ++pixel) light[pixel] = backdrop(pixel % static_cast<std::size_t>(width), pixel / static_cast<std::size_t>(width), width, height);
    }
    // The plane's objects, drawn over nothing and laid over the light.
    if (auto recorded = record(time); !recorded) return recorded;
    if (list.empty()) return {};
    mrender::raster::Surface plane(width, height);
    // A line or a trace that glows gives off light of its colour along its length: the pixels it drew, brighter than they
    // are seen, so that they spread as light does.
    const auto glows = [](const ObjectSpec& object) { return object.glow > 0 && (object.shape.kind == ShapeKind::line || object.shape.kind == ShapeKind::trace); };
    const bool glowing = std::ranges::any_of(document.objects, glows);
    const auto report = renderer.render(list, plane, {.images = &images}, {.scale = scale, .object_ids = glowing, .background = mlibs::geom::Color{0, 0, 0, 0}});
    if (report.invalid_paints || report.effects_skipped) return std::unexpected(Problems{{"", "the renderer skipped part of the frame"}});
    // The plane's lamps where they are now, in the colour they have now: one that is not on the stage gives nothing.
    struct Near {
        Vec2  at{};
        float reach = 0;
        Vec3  colour;
    };
    std::vector<Near> near;
    for (const Recorder::Shown& one : recorder.shown()) {
        const ObjectSpec& object = document.objects[one.object];
        if (object.glow <= 0 || object.reach <= 0 || one.color.a <= 0) continue;
        const double strength = object.glow * one.color.a * std::min(1.0, one.scale);  // one gone small gives as much less
        near.push_back({{one.at.x * scale, one.at.y * scale}, static_cast<float>(object.reach * scale), point_of(linear_of(one.color)) * static_cast<float>(strength)});
        if (document.look.haze > 0) hazy(light, width, height, near.back().at, near.back().reach, near.back().colour);
    }
    for (int y = 0; y < height; ++y) {
        const auto* row = plane.row(y);
        for (int x = 0; x < width; ++x) {
            const auto& over = row[x];
            if (over.a == 0 && over.r == 0 && over.g == 0 && over.b == 0) continue;
            Vec3& under = light[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)];
            const float alpha = static_cast<float>(over.a) / 255;
            // Light added (an emitter's) may be more than its cover: the colour is as bright as it is, over what cover it has.
            const auto of = [&](std::uint8_t part) {
                const int straight = over.a == 0 ? part : std::min(255, (part * 255 + over.a / 2) / over.a);
                return linear[static_cast<std::size_t>(straight)] * (over.a == 0 ? 1.0f : std::max(alpha, static_cast<float>(part) / 255));
            };
            Vec3 drawn{of(over.r), of(over.g), of(over.b)};
            if (glowing)
                if (const std::uint32_t node = renderer.object_at(x, y, width); node > 0 && node <= document.objects.size() && glows(document.objects[node - 1]))
                    drawn = drawn * (1 + static_cast<float>(document.objects[node - 1].glow));
            for (const Near& lamp : near) {
                // Seen by an even white light and the lamp's: near it, more in its colour than in white.
                const auto  dx = static_cast<float>(x + 0.5 - lamp.at.x), dy = static_cast<float>(y + 0.5 - lamp.at.y);
                const float left = 1 - (dx * dx + dy * dy) / (lamp.reach * lamp.reach);
                if (left <= 0) continue;
                const Vec3  falls = lamp.colour * (left * left);
                const float whole = 1 + 0.8f * std::max({falls.x, falls.y, falls.z});
                drawn = {drawn.x * (1 + falls.x) / whole, drawn.y * (1 + falls.y) / whole, drawn.z * (1 + falls.z) / whole};
            }
            under = under * (1 - alpha) + drawn;
        }
    }
    return {};
}

std::expected<double, Problems> Studio::farthest(seconds from, seconds to, int width, int height) {
    Data& d = *data_;
    // Where everything is in the picture at the start, the middle and the end: the corners of the plane's objects through
    // its view; through the camera, the corners of the world's and the joints of its characters — a limb moves where the
    // box about the whole does not. What is behind the camera is left out, and so are points: each is drawn along its way
    // (`along`).
    std::array<std::vector<std::optional<Vec2>>, 3> seen;
    for (std::size_t step = 0; step < seen.size(); ++step) {
        const seconds at = from + (to - from) * (static_cast<double>(step) / 2);
        const auto objects = state(at);
        if (!objects) return std::unexpected(objects.error());
        const double across = width / d.document.width;
        for (std::size_t index = 0; index < objects->size(); ++index) {
            const ObjectState& object = (*objects)[index];
            const auto view = d.document.objects[index].pinned ? mlibs::geom::Affine{} : d.on.view(at.count());
            for (const Vec2 corner : {object.low, Vec2{object.high.x, object.low.y}, object.high, Vec2{object.low.x, object.high.y}})
                // (What a combination is made of is seen where it cuts it.)
                seen[step].push_back(!object.outline && (!object.drawn || object.opacity <= 0) ? std::nullopt
                                                                          : std::optional(Vec2{(view.a * corner.x + view.c * corner.y + view.e) * across, (view.b * corner.x + view.d * corner.y + view.f) * across}));
        }
        if (!d.stage) continue;
        if (auto placed = d.place_world(at); !placed) return std::unexpected(placed.error());
        const CameraPose pose = camera(at);
        const auto view = scene::view_of(pose, static_cast<float>(width) / static_cast<float>(height), Data::nearest, Data::farthest);
        const auto through = view.projection * view.view;
        const auto pictured = [&](mlibs::math::Vec3 world) -> std::optional<Vec2> {
            const mlibs::math::Vec4 clip = through * mlibs::math::Vec4{world.x, world.y, world.z, 1};
            if (!(clip.w > Data::nearest)) return std::nullopt;
            return Vec2{(clip.x / clip.w + 1) / 2 * width, (1 - clip.y / clip.w) / 2 * height};
        };
        for (const auto& node : d.stage->scene.instances())
            for (int corner = 0; corner < 8; ++corner) {
                const mlibs::math::Vec3 local{(corner & 1) ? node.bounds.high.x : node.bounds.low.x, (corner & 2) ? node.bounds.high.y : node.bounds.low.y,
                                              (corner & 4) ? node.bounds.high.z : node.bounds.low.z};
                seen[step].push_back(node.hidden || node.bounds.high.x < node.bounds.low.x ? std::nullopt : pictured(mlibs::math::point(node.world, local)));
            }
        for (const WorldScene::Placed& one : d.stage->characters) {
            const auto* anchor = d.stage->scene.find(one.anchor);
            for (const mlibs::math::Mat4& joint : one.character.performer().model()) {
                const mlibs::math::Mat4 world = anchor ? anchor->world * joint : joint;
                seen[step].push_back(!anchor || anchor->hidden ? std::nullopt : pictured({world.at(3, 0), world.at(3, 1), world.at(3, 2)}));
            }
        }
    }
    // Of what is in the picture at all: beside it, how fast it goes is not seen.
    const auto inside = [&](const std::optional<Vec2>& at) { return at && at->x > -width && at->x < 2.0 * width && at->y > -height && at->y < 2.0 * height; };
    double most = 0;
    const std::size_t count = std::min({seen[0].size(), seen[1].size(), seen[2].size()});
    for (std::size_t index = 0; index < count; ++index) {
        double gone = 0;
        for (std::size_t step = 1; step < seen.size(); ++step)
            if (inside(seen[step - 1][index]) && inside(seen[step][index])) gone += std::hypot(seen[step][index]->x - seen[step - 1][index]->x, seen[step][index]->y - seen[step - 1][index]->y);
        most = std::max(most, gone);
    }
    return most;
}

std::expected<void, Problems> Studio::render(seconds time, mrender::raster::Surface& surface, const Drawing& drawing) {
    data_->shown_at = time.count();
    // Pictures first, once a frame: what moves them is exposed instant by instant, what they show is the frame's moment.
    if (auto shown = data_->show_pictures(time, drawing.scale, drawing.sharp); !shown) return shown;
    // Developed: the instants the film is exposed to, added as light; then what of it spreads, and the display's curve.
    if (data_->developed() && !drawing.objects) {
        Data& d = *data_;
        const LookSpec& look = d.document.look;
        const int width = surface.width(), height = surface.height();
        d.composed_last = false;
        std::vector<Exposure> instants = look.shutter ? exposures(*look.shutter, time, seconds(1 / look.rate)) : std::vector<Exposure>{{time, 1.0}};
        if (drawing.sharp && instants.size() > 1) {  // one look, at the middle of what the shutter sees
            double middle = 0, weights = 0;
            for (const Exposure& one : instants) middle += one.at.count() * one.weight, weights += one.weight;
            instants = {{seconds(middle / weights), 1.0}};
        }
        if (look.shutter && !look.counted && instants.size() > 1) {
            // So many looks that nothing goes further than a pixel or so between two: fewer are seen one by one.
            const auto gone = farthest(instants.front().at, instants.back().at, width, height);
            if (!gone) return std::unexpected(gone.error());
            Shutter shutter = *look.shutter;
            shutter.samples = std::clamp(static_cast<std::uint32_t>(std::ceil(std::min(*gone, 1e6) / 1.25)), shutter.samples, 64u);
            if (shutter.samples > look.shutter->samples) instants = exposures(shutter, time, seconds(1 / look.rate));
        }
        d.before.clear();
        if (instants.size() > 1)
            if (auto stood = d.set_out(instants[0].at - (instants[1].at - instants[0].at), width, height); !stood) return stood;
        std::vector<mlibs::math::Vec3> light, instant;
        for (std::size_t index = 0; index < instants.size(); ++index) {
            const Exposure& one = instants[index];
            // Of four instants and more each looks a little beside the pixels' middles: together they are the edges' looks too.
            const auto aside = instants.size() >= 4 ? std::optional(mrender::mesh::jitter_of(static_cast<std::uint32_t>(index))) : std::nullopt;
            if (auto drawn = d.expose(one.at, width, height, drawing.scale, instant, aside); !drawn) return drawn;
            if (instants.size() == 1) {
                light.swap(instant);
                break;
            }
            light.resize(instant.size());
            const auto weight = static_cast<float>(one.weight);
            for (std::size_t pixel = 0; pixel < light.size(); ++pixel) light[pixel] = light[pixel] + instant[pixel] * weight;
        }
        if (look.vignette > 0)
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x) {
                    const float across = 2 * (static_cast<float>(x) + 0.5f) / static_cast<float>(width) - 1, down = 2 * (static_cast<float>(y) + 0.5f) / static_cast<float>(height) - 1;
                    const float far = (across * across + down * down) / 2;
                    mlibs::math::Vec3& pixel = light[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)];
                    pixel = pixel * (1 - static_cast<float>(look.vignette) * far * far * (3 - 2 * far));
                }
        std::vector<std::uint8_t> shown;
        // What spreads falls away as light in a lens does: near it, about it and far from it, each wider and fainter.
        const mrender::mesh::Tone tone{.exposure = static_cast<float>(look.exposure), .neutral = d.stage.has_value(), .dithered = true};
        if (look.bloom_radius > 0) {
            const std::vector<mlibs::math::Vec3> sharp = light;
            for (const auto& [wide, share] : {std::pair{0.35, 0.5}, std::pair{1.0, 0.32}, std::pair{2.8, 0.18}}) {
                d.glow.gather(sharp, width, height, {.threshold = static_cast<float>(look.bloom_threshold), .radius = static_cast<float>(look.bloom_radius * wide) * drawing.scale, .strength = 1});
                const auto spread = d.glow.spread();
                const auto strength = static_cast<float>(look.bloom_strength * share);
                if (spread.size() == light.size())
                    for (std::size_t pixel = 0; pixel < light.size(); ++pixel) light[pixel] = light[pixel] + spread[pixel] * strength;
            }
        }
        mrender::mesh::graded(light, {.contrast = static_cast<float>(look.contrast), .saturation = static_cast<float>(look.saturation), .shadows = point_of(linear_of(look.shadows)), .lights = point_of(linear_of(look.lights))});
        mrender::mesh::grained(light, width, height, static_cast<float>(look.grain), static_cast<std::uint64_t>(std::max(0.0, std::floor(time.count() * look.rate + 0.5))));
        d.glow.show(light, width, height, {}, shown, tone);
        for (int y = 0; y < height; ++y) std::memcpy(surface.row(y), shown.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(width) * 4, static_cast<std::size_t>(width) * 4);
        return {};
    }
    auto& d = *data_;
    if (auto recorded = d.record(time); !recorded) return recorded;
    const mrender::DisplayList* list = &d.list;
    const auto& background = d.document.background;
    const mlibs::geom::Color behind{background.r, background.g, background.b, background.a};
    if (!d.stage) {
        d.composed_last = false;
        const auto report = d.renderer.render(*list, surface, {.images = &d.images}, {.scale = drawing.scale, .object_ids = drawing.objects, .background = behind});
        if (report.invalid_paints || report.effects_skipped)
            return std::unexpected(Problems{{"", "the renderer skipped part of the frame"}});
        return {};
    }
    // The world at this moment: the frame's node channels placed on the scene, seen from the camera, drawn by the
    // mesh pass; the plane's objects over it, both composed by the frame (a pixel says which drew it).
    if (!d.world_track) return std::unexpected(Problems{{"/world", "the world has no track"}});
    if (auto placed = d.place_world(time); !placed) return placed;
    // The reference draws corners: the characters' bent for it.
    std::vector<const mlibs::geom::ClusteredMesh*> meshes = d.stage->mesh_list;
    for (WorldScene::Placed& one : d.stage->characters) {
        one.character.bend();
        std::ranges::copy(one.character.bent().meshes(), meshes.begin() + one.mesh_base);
    }
    const int width = surface.width(), height = surface.height();
    const auto view = scene::view_of(camera(time), static_cast<float>(width) / static_cast<float>(height), Data::nearest, Data::farthest);
    d.cut(view, height);
    std::ranges::copy(d.shapes.meshes(), std::back_inserter(meshes));
    mrender::scene::Extracted seen;
    mrender::scene::extract(d.cut_scene, view, seen);
    d.targets.resize(width, height);
    mrender::mesh::Pass pass;  // a pass of its own each time: a moment is drawn the same however it was reached
    pass.draw(d.cut_scene, seen, view, {.meshes = meshes, .materials = d.stage->materials, .trees = d.shaded(meshes), .textures = d.stage->texture_list}, d.targets,
              d.drawn_with(point_of(linear_of(background)), time.count()));
    mrender::mesh::objects(d.targets, d.world_objects);
    d.world_picture = {.rgba = d.targets.colour, .width = width, .height = height, .objects = d.world_objects};
    const std::array layers{mrender::FrameLayer{.name = "world", .picture = &d.world_picture},
                            mrender::FrameLayer{.name = "plane", .list = list, .resources = {.images = &d.images}, .scale = drawing.scale, .object_ids = drawing.objects}};
    d.composed.render(layers, surface, {.background = behind});
    d.composed_last = true;
    return {};
}

}  // namespace hanim::studio
