// meng.runtime.world — a world as one subject: its documents designed and played from them (see world.cppm).
module meng.runtime.world;

import std;
import openas;
import meng.agent;
import meng.agent.control;
import meng.runtime;
import meng.input;
import meng.dynamics.design;
import meng.dynamics.rigid3;
import mlibs.simulation;
import mlibs.json;
import mlibs.apart;
import mlibs.hash;
import mlibs.geom;
import mlibs.math;
import meng.particles;
import meng.matter.json;
import hanim.core;
import mlibs.delivery;

namespace meng::runtime {

namespace {

namespace design = meng::dynamics::design;
namespace rigid3 = meng::dynamics::rigid3;

constexpr std::size_t most_seats = 16;
constexpr float walk_speed = 3.0f;   // m/s, an axis pushed all the way
constexpr float jump_speed = 5.0f;   // m/s, button 0 held while it stands
constexpr float push_impulse = 0.5f; // N·s a step, an axis pushed all the way (a body's seat)
constexpr double sense_radius = 10;  // m: what the one a seat drives perceives

// Who each entity is in the built world, which entity each seat drives, and the behaviours that drive the others:
// shared by every copy of a state.
struct Cast {
    struct One {
        std::string id;
        std::optional<rigid3::BodyId> body;
        std::optional<rigid3::CharacterId> character;
        std::optional<std::size_t> seat;  // its seat's index, when it has one
    };
    // A behaviour and the entities that run it (indices into `entities`), each with its place in the state's outputs.
    struct Driven {
        std::shared_ptr<const design::Behavior> behavior;
        std::vector<std::size_t> entities, outputs;
    };
    std::vector<One> entities;       // the document's order
    std::vector<std::size_t> seats;  // a seat's index → its entity's
    std::vector<Driven> driven;
    std::size_t outputs = 0;         // how many entities a behaviour drives
    // The emitters, each as hanim's rule of births (its seed its place among them) and the material it pours; the
    // fixed boxes their particles meet, and the surfaces that are views of them.
    struct Pouring {
        hanim::Emitter births;
        meng::matter::MaterialId material = 0;
        std::optional<float> kelvin;
        float size = 0.02f;
    };
    std::vector<Pouring> emitters;
    struct Solid {
        mlibs::geom::Mesh mesh;
        mlibs::geom::Bvh tree;
        mlibs::math::Mat4 place;
    };
    std::vector<Solid> solids;
    std::vector<meng::particles::Surface> surfaces;
};

std::string triple(rigid3::Vec value) { return std::format("[{:.3f},{:.3f},{:.3f}]", value.x, value.y, value.z); }

std::optional<rigid3::Vec> where(const rigid3::World& world, const Cast::One& one) {
    if (one.character) {
        if (const auto state = world.character(*one.character)) return state->at;
    } else if (one.body) {
        if (const auto pose = world.pose(*one.body)) return pose->at;
    }
    return std::nullopt;
}

// Where an entity is and how it is turned (a character stands upright), as hanim's placement.
hanim::Placement placement_of(const rigid3::World& world, const Cast::One& one) {
    hanim::Placement out;
    if (one.character) {
        if (const auto state = world.character(*one.character)) out.translation = state->at;
    } else if (one.body) {
        if (const auto pose = world.pose(*one.body)) out.translation = pose->at, out.rotation = pose->turn;
    }
    return out;
}

// What an entity does in a step, as a seat's actions or a behaviour's outputs say: a character walks (x, z) and
// jumps, a body is pushed.
void drive(rigid3::World& world, const Cast::One& one, float along_x, float along_z, bool button) {
    if (one.character) {
        world.walk(*one.character, {along_x * walk_speed, 0, along_z * walk_speed});
        if (button) world.jump(*one.character, jump_speed);
    } else if (one.body && (along_x != 0 || along_z != 0 || button)) {
        world.push(*one.body, {along_x * push_impulse, button ? push_impulse : 0.0f, along_z * push_impulse});
    }
}

std::optional<rigid3::Vec> velocity_of(const rigid3::World& world, const Cast::One& one) {
    if (one.character) {
        if (const auto state = world.character(*one.character)) return state->velocity;
    } else if (one.body) {
        if (const auto pose = world.pose(*one.body)) return pose->velocity;
    }
    return std::nullopt;
}

// The nearest other entity, from `one`: what a behaviour reads as `near_*` (asked only by one that reads it).
void nearest(const rigid3::World& world, const Cast& cast, const Cast::One& one, design::Brain& brain) {
    const auto here = where(world, one);
    if (!here) return;
    for (const Cast::One& other : cast.entities) {
        if (&other == &one) continue;
        const auto there = where(world, other);
        if (!there) continue;
        const double along_x = there->x - here->x, along_y = there->y - here->y, along_z = there->z - here->z;
        const double distance = std::sqrt(along_x * along_x + along_y * along_y + along_z * along_z);
        if (distance < brain.near_distance) brain.near_x = along_x, brain.near_y = along_y, brain.near_z = along_z, brain.near_distance = distance;
    }
}

// A world document played at `Hz` steps a second: its bodies and characters as meng.dynamics.design builds them; a
// seat's actions drive its entity — a character walks by axes 0 and 1 (x, z) and jumps by button 0, a body is pushed —
// and an entity whose seat is empty, or that has none, is driven by its behaviour, every entity of a behaviour in one
// batch.
template <int Hz>
struct Played {
    struct State {
        mlibs::simulation::Branching<rigid3::World> world;
        std::shared_ptr<const Cast> cast;
        std::int64_t frame = 0;
        std::vector<std::array<double, 3>> outputs;  // each driven entity's move_x, move_z, jump, as its behaviour left them
        std::vector<hanim::Placement> before;        // each entity where it was a step ago: a picture between the two
        std::optional<meng::particles::Cloud> cloud; // the emitters' particles, when the world has emitters
    };
    struct Input {
        std::array<meng::Actions, most_seats> seats{};
        std::array<std::uint8_t, most_seats> occupied{};
    };
    static constexpr std::int32_t steps_per_second = Hz;

    static void step(State& state, const Input& input) {
        rigid3::World& world = *state.world;
        const Cast& cast = *state.cast;
        state.before.resize(cast.entities.size());
        for (std::size_t index = 0; index < cast.entities.size(); ++index) state.before[index] = placement_of(world, cast.entities[index]);
        const auto occupied = [&](const Cast::One& one) { return one.seat && *one.seat < most_seats && input.occupied[*one.seat] != 0; };
        // The behaviours first, each over its entities in one batch: what is not sat in plays itself.
        thread_local std::vector<design::Brain> brains;
        thread_local std::vector<std::size_t> which;
        for (const Cast::Driven& driven : cast.driven) {
            brains.clear(), which.clear();
            for (std::size_t index = 0; index < driven.entities.size(); ++index) {
                const Cast::One& one = cast.entities[driven.entities[index]];
                if (occupied(one)) continue;
                design::Brain brain;
                brain.time = static_cast<double>(state.frame) / Hz;
                if (const auto at = where(world, one)) brain.at_x = at->x, brain.at_y = at->y, brain.at_z = at->z;
                if (const auto velocity = velocity_of(world, one)) brain.velocity_x = velocity->x, brain.velocity_y = velocity->y, brain.velocity_z = velocity->z;
                if (driven.behavior->reads_near) nearest(world, cast, one, brain);
                const auto& kept = state.outputs[driven.outputs[index]];
                brain.move_x = kept[0], brain.move_z = kept[1], brain.jump = kept[2] != 0 ? 1 : 0;
                brains.push_back(brain);
                which.push_back(index);
            }
            driven.behavior->program.run(std::as_writable_bytes(std::span(brains)), sizeof(design::Brain));
            for (std::size_t at = 0; at < brains.size(); ++at) {
                const design::Brain& brain = brains[at];
                const double along_x = std::clamp(brain.move_x, -1.0, 1.0), along_z = std::clamp(brain.move_z, -1.0, 1.0);
                state.outputs[driven.outputs[which[at]]] = {along_x, along_z, brain.jump ? 1.0 : 0.0};
                drive(world, cast.entities[driven.entities[which[at]]], static_cast<float>(along_x), static_cast<float>(along_z), brain.jump != 0);
            }
        }
        // Then the seats: a seat with a behaviour is its sitter's only while someone sits in it.
        for (std::size_t seat = 0; seat < cast.seats.size() && seat < most_seats; ++seat) {
            const Cast::One& one = cast.entities[cast.seats[seat]];
            if (!occupied(one) && std::ranges::any_of(cast.driven, [&](const Cast::Driven& driven) { return std::ranges::contains(driven.entities, cast.seats[seat]); })) continue;
            const meng::Actions& actions = input.seats[seat];
            drive(world, one, static_cast<float>(actions.axis(0)), static_cast<float>(actions.axis(1)), (actions.held & 1u) != 0);
        }
        world.step();
        // The emitters' births this step, by hanim's rule, then the particles' flight against the fixed boxes and a
        // tick of matter.
        if (state.cloud) {
            thread_local std::vector<meng::particles::Spawn> spawns;
            spawns.clear();
            for (const Cast::Pouring& pouring : cast.emitters) {
                const auto [first, last] = hanim::born_within(pouring.births, static_cast<double>(state.frame) / Hz, static_cast<double>(state.frame + 1) / Hz);
                for (std::uint64_t index = first; index < last; ++index) {
                    const hanim::Birth born = hanim::birth(pouring.births, index);
                    spawns.push_back({.at = {static_cast<float>(born.at.x), static_cast<float>(born.at.y), static_cast<float>(born.at.z)},
                                      .velocity = {static_cast<float>(born.velocity.x), static_cast<float>(born.velocity.y), static_cast<float>(born.velocity.z)},
                                      .size = pouring.size,
                                      .life = static_cast<float>(born.life),
                                      .material = pouring.material,
                                      .kelvin = pouring.kelvin});
                }
            }
            state.cloud->emit(spawns);
            (void)state.cloud->step(cast.surfaces);
        }
        ++state.frame;
    }
    static void occupied(Input& input, std::size_t seat, bool sitting) {
        if (seat < most_seats) input.occupied[seat] = sitting ? 1 : 0;
    }
    static std::uint64_t checksum(const State& state) noexcept {
        const std::array<std::uint64_t, 3> parts{state.world ? state.world->state_hash() : 0, static_cast<std::uint64_t>(state.frame),
                                                 state.cloud ? state.cloud->fingerprint() : 0};
        return mlibs::hash::fnv1a(std::as_bytes(std::span(parts)));
    }
    // What a person is shown: where each entity is.
    static std::string observe(const State& state, bool) {
        std::string out = "{\"entities\":[";
        for (std::size_t index = 0; index < state.cast->entities.size(); ++index) {
            const Cast::One& one = state.cast->entities[index];
            const auto at = where(*state.world, one);
            out += std::format("{}{{\"id\":{},\"at\":{}}}", index ? "," : "", meng::agent::json_text(one.id), at ? triple(*at) : std::string("null"));
        }
        out += "]";
        // The emitters' particles, counted by material.
        if (state.cloud) {
            std::map<std::string, std::size_t> by;
            for (std::size_t index = 0; index < state.cloud->size(); ++index) {
                const auto materials = state.cloud->program().materials();
                const auto material = state.cloud->material(index);
                ++by[material < materials.size() ? materials[material].name : std::string("?")];
            }
            out += std::format(",\"particles\":{{\"count\":{},\"by\":{{", state.cloud->size());
            bool first = true;
            for (const auto& [name, count] : by) out += std::format("{}{}:{}", std::exchange(first, false) ? "" : ",", meng::agent::json_text(name), count);
            out += "}}";
        }
        return out + "}";
    }
    // What the entity a seat drives perceives: where it is, and the others within reach, nearest first.
    static std::string sense(const State& state, std::size_t seat) {
        if (seat >= state.cast->seats.size()) return "null";
        const Cast::One& self = state.cast->entities[state.cast->seats[seat]];
        const auto here = where(*state.world, self);
        if (!here) return "null";
        struct Seen {
            double distance;
            std::string id;
            rigid3::Vec offset;
        };
        std::vector<Seen> seen;
        for (const Cast::One& other : state.cast->entities) {
            if (other.id == self.id) continue;
            const auto there = where(*state.world, other);
            if (!there) continue;
            const rigid3::Vec offset{there->x - here->x, there->y - here->y, there->z - here->z};
            const double distance = std::sqrt(static_cast<double>(offset.x) * offset.x + static_cast<double>(offset.y) * offset.y + static_cast<double>(offset.z) * offset.z);
            if (distance <= sense_radius) seen.push_back({distance, other.id, offset});
        }
        std::ranges::sort(seen, [](const Seen& one, const Seen& other) { return std::tie(one.distance, one.id) < std::tie(other.distance, other.id); });
        std::string out = std::format("{{\"id\":{},\"at\":{},\"near\":[", meng::agent::json_text(self.id), triple(*here));
        for (std::size_t index = 0; index < seen.size(); ++index)
            out += std::format("{}{{\"id\":{},\"offset\":{},\"distance\":{:.3f}}}", index ? "," : "", meng::agent::json_text(seen[index].id), triple(seen[index].offset),
                               seen[index].distance);
        return out + "]}";
    }
    static void play(Input& input, const meng::Actions& actions) { input.seats[0] = actions; }
    static void play(Input& input, std::size_t seat, const meng::Actions& actions) {
        if (seat < most_seats) input.seats[seat] = actions;
    }
    static bool over(const State&) noexcept { return false; }
};

// A tier by the name a document gives it, at `hz` steps a second: `human` reacts in a tenth of a second and acts ten
// times a second at most; `assist` at once, without a limit, shown everything.
meng::PlayTier tier_named(std::string_view name, int hz) {
    if (name == "assist") return {.name = "assist", .reaction_steps = 0, .actions_per_second = 0, .full_view = true};
    return {.name = "human", .reaction_steps = std::max(1, hz / 10), .actions_per_second = 10, .full_view = false};
}

// A seat's words, kept where the runtime's views of them stay valid while it plays.
struct SeatWords {
    std::string at, view;
    std::vector<std::string> who;
};

std::string way(std::string_view why, std::string request) { return std::format("[{}]", meng::agent::way_out(why, request)); }

}  // namespace

struct World::Impl {
    explicit Impl(std::filesystem::path directory) : worlds(std::move(directory)) {
        // One catalog: the design's, the runtime's, and play and stop.
        operations.append_range(worlds.operations());
        operations.append_range(meng::runtime::catalog);
        operations.append_range(play::catalog);
        for (const auto& entry : meng::runtime::catalog) runtime_operations.insert(std::string(entry.operation.name));
        about = std::format("{} — {} {}", worlds.guide().about, play::guide.about, meng::runtime::guide.about);
        tasks.append_range(worlds.guide().tasks);
        tasks.append_range(play::guide.tasks);
        tasks.append_range(meng::runtime::guide.tasks);
        listing = merged({mlibs::apart::present(worlds.listing()), mlibs::apart::present(play::listing), mlibs::apart::present(meng::runtime::listing)});
    }

    // The listings as one: the first's head, every one's tools, tiers and tasks.
    std::string merged(std::initializer_list<std::string_view> listings) {
        std::string tools, tiers, tasks_listed, head;
        for (const std::string_view text : listings) {
            auto document = mlibs::json::Document::parse(text, "listing");
            if (!document) continue;
            const auto root = document->root();
            if (head.empty())
                head = std::format(R"("kind":{},"version":{},"product":"world","doc":{})", root["kind"].dump(), root["version"].dump(),
                                   meng::agent::json_text(about));
            const auto add = [](std::string& into, const mlibs::json::Node& items) {
                for (const auto& item : items.items()) into += (into.empty() ? "" : ",") + item.dump();
            };
            add(tools, root["tools"]), add(tiers, root["tiers"]), add(tasks_listed, root["tasks"]);
        }
        return std::format(R"({{{},"tools":[{}],"tiers":[{}],"tasks":[{}]}})", head, tools, tiers, tasks_listed);
    }

    void play(const meng::agent::Request& request, meng::agent::Answer& answer) {
        const std::string node(request["node"].text().value_or(""));
        const auto spec = worlds.world(node);
        if (!spec) {
            std::string problems;
            for (const std::string& problem : spec.error()) problems += (problems.empty() ? "" : "; ") + problem;
            return answer.fail(openas::error_code::invalid_argument, std::format("`{}` does not read: {}", node, problems), openas::exit_code::failed,
                               way("what is wrong, each at its pointer", std::format(R"({{"op":"world.check","node":{}}})", meng::agent::json_text(node))));
        }
        const auto pace = meng::agent::pace_named(request["pace"].text().value_or("live"));
        if (!pace) return answer.fail(openas::error_code::invalid_argument, "`pace` is `live`, `lockstep` or `turns`");
        const int hz = spec->settings.hz;
        if (hz != 60 && hz != 120)
            return answer.fail(openas::error_code::invalid_argument, std::format("`{}` steps {} times a second; a world is played at 60 or 120", node, hz),
                               openas::exit_code::failed,
                               way("set its steps a second", std::format(R"({{"op":"world.set","node":"{}/settings","property":"hz","value":120}})", node)));
        auto built = design::build(*spec);
        if (!built) return answer.fail(openas::error_code::invalid_argument, std::format("`{}` does not build: {}", node, built.error()));
        auto cast = std::make_shared<Cast>();
        std::vector<SeatWords> words;
        std::map<std::string, std::shared_ptr<const design::Behavior>, std::less<>> behaviors;
        for (const design::Entity& entity : spec->entities) {
            if (entity.behavior.empty()) continue;
            auto& found = behaviors[entity.behavior];
            if (found) continue;
            auto read = worlds.behavior(entity.behavior);
            if (!read) {
                std::string problems;
                for (const std::string& problem : read.error()) problems += (problems.empty() ? "" : "; ") + problem;
                return answer.fail(openas::error_code::invalid_argument, std::format("`{}`'s behaviour `{}`: {}", entity.id, entity.behavior, problems));
            }
            found = std::make_shared<const design::Behavior>(std::move(*read));
        }
        for (const design::Entity& entity : spec->entities) {
            Cast::One one{.id = entity.id, .body = std::nullopt, .character = std::nullopt, .seat = std::nullopt};
            if (const auto body = std::ranges::find(built->bodies, entity.id, &std::pair<std::string, rigid3::BodyId>::first); body != built->bodies.end()) one.body = body->second;
            if (const auto character = std::ranges::find(built->characters, entity.id, &std::pair<std::string, rigid3::CharacterId>::first);
                character != built->characters.end())
                one.character = character->second;
            if (!entity.behavior.empty()) {
                const auto& behavior = behaviors.at(entity.behavior);
                auto group = std::ranges::find(cast->driven, behavior, &Cast::Driven::behavior);
                if (group == cast->driven.end()) group = cast->driven.insert(cast->driven.end(), Cast::Driven{behavior, {}, {}});
                group->entities.push_back(cast->entities.size());
                group->outputs.push_back(cast->outputs++);
            }
            if (entity.seat && words.size() < most_seats) {
                one.seat = cast->seats.size();
                cast->seats.push_back(cast->entities.size());
                words.push_back({std::format("{}/entities/{}", node, entity.id), entity.seat->view, entity.seat->who});
            }
            cast->entities.push_back(std::move(one));
        }
        // The emitters: each material of meng.matter's table, born by hanim's rule; the fixed boxes their particles meet.
        std::optional<meng::particles::Cloud> cloud;
        if (!spec->emitters.empty()) {
            if (!matter) {
                auto standard = meng::matter::standard();
                if (!standard) return answer.fail(openas::error_code::failed, "meng.matter's standard table does not prepare");
                matter = std::make_shared<const meng::matter::Program>(std::move(*standard));
            }
            for (std::size_t index = 0; index < spec->emitters.size(); ++index) {
                const design::EmitterSpec& emitter = spec->emitters[index];
                const auto material = matter->material(emitter.material);
                if (!material)
                    return answer.fail(openas::error_code::invalid_argument, std::format("emitter `{}`: `{}` is no material of meng.matter's table", emitter.id, emitter.material),
                                       openas::exit_code::failed, way("the materials there are", R"({"op":"describe","subject":"world"})"));
                hanim::Emitter births{.seed = index, .at = {emitter.at[0], emitter.at[1], emitter.at[2]}, .direction = {emitter.direction[0], emitter.direction[1], emitter.direction[2]},
                                      .cone = emitter.cone, .speed = emitter.speed, .rate = emitter.rate, .count = emitter.rate > 0 ? 0u : 1u, .life = emitter.life};
                cast->emitters.push_back({births, *material, emitter.kelvin ? std::optional<float>(static_cast<float>(*emitter.kelvin)) : std::nullopt,
                                          static_cast<float>(emitter.size)});
            }
            for (const design::Entity& entity : spec->entities) {
                if (entity.character || entity.body != design::Body::fixed || entity.shape.form != design::ShapeSpec::Form::box) continue;
                Cast::Solid solid;
                solid.mesh = mlibs::geom::box({static_cast<float>(entity.shape.half[0] * entity.scale[0]), static_cast<float>(entity.shape.half[1] * entity.scale[1]),
                                               static_cast<float>(entity.shape.half[2] * entity.scale[2])});
                solid.tree = mlibs::geom::bvh_of(solid.mesh);
                solid.place = mlibs::math::Transform{.translation = {static_cast<float>(entity.at[0]), static_cast<float>(entity.at[1]), static_cast<float>(entity.at[2])},
                                                     .rotation = {static_cast<float>(entity.turn[0]), static_cast<float>(entity.turn[1]), static_cast<float>(entity.turn[2]),
                                                                  static_cast<float>(entity.turn[3])}}
                                  .matrix();
                cast->solids.push_back(std::move(solid));
            }
            for (const Cast::Solid& solid : cast->solids) cast->surfaces.push_back({&solid.mesh, &solid.tree, solid.place});
            const auto& gravity = spec->settings.gravity;
            auto made = meng::particles::Cloud::make(matter, {.gravity = {static_cast<float>(gravity[0]), static_cast<float>(gravity[1]), static_cast<float>(gravity[2])},
                                                              .step = 1.0f / static_cast<float>(hz),
                                                              .ambient = matter->material("air").value_or(meng::matter::none)});
            if (!made) return answer.fail(openas::error_code::failed, std::format("the emitters' particles do not start: {}", made.error()));
            cloud = std::move(*made);
        }
        // What the entities look like, loaded through the host's resolver before anything plays; one it cannot load
        // refuses the play, with the way to bring it.
        std::map<std::string, std::pair<std::string, std::string>, std::less<>> looks;  // by hash: its kind and bytes
        std::set<std::string, std::less<>> named;
        for (const design::Entity& entity : spec->entities) {
            if (!entity.look || !named.insert(entity.look->hash).second) continue;
            if (!resolver) continue;
            auto bytes = resolver->load(*entity.look, platform);
            if (!bytes) {
                for (const auto& [hash, kept] : looks) resolver->release({kept.first, hash});
                return answer.fail(openas::error_code::not_found, std::format("`{}`'s look ({} {}) does not load: {}", entity.id, entity.look->kind, entity.look->hash, bytes.error()),
                                   openas::exit_code::failed, way("the assets the worlds use, and those it has", R"({"op":"assets","subject":"world"})"));
            }
            looks.emplace(entity.look->hash, std::pair{entity.look->kind, std::move(*bytes)});
        }
        // The seats' words first, where they stay while the runtime plays; then the runtime with views of them.
        stop();
        loaded = std::move(looks);
        seat_words = std::move(words);
        // Ten seconds of history to seek within: a snapshot is a copy of the whole world (rigid3's branch).
        // Every step kept from the first: an episode replays to the same bits (`world.replay`).
        Options options{.stepping = Stepping::agent, .seat = Seat::agent, .keep = 10 * static_cast<std::int64_t>(hz), .pace = *pace, .record = true};
        std::size_t index = 0;
        for (const design::Entity& entity : spec->entities) {
            if (!entity.seat || index >= seat_words.size()) continue;
            SeatSpec seat{.at = seat_words[index].at, .view = seat_words[index].view, .tier = tier_named(entity.seat->tier, hz), .who = {}};
            for (std::size_t pattern = 0; pattern < seat.who.size() && pattern < seat_words[index].who.size(); ++pattern) seat.who[pattern] = seat_words[index].who[pattern];
            options.seats.push_back(seat);
            ++index;
        }
        const auto start = [&]<int Hz>() {
            typename Played<Hz>::State state{mlibs::simulation::Branching<rigid3::World>(std::move(built->world)), cast, 0,
                                             std::vector<std::array<double, 3>>(cast->outputs, std::array<double, 3>{0, 0, 0}), {}, std::move(cloud)};
            for (const Cast::One& one : cast->entities) state.before.push_back(placement_of(*state.world, one));
            auto runtime = std::make_unique<Runtime<Played<Hz>>>(state, std::move(options));
            const Runtime<Played<Hz>>* const held = runtime.get();
            placed_at = [held](double between) {
                const auto& now = held->state();
                std::vector<Placed> out;
                for (std::size_t index = 0; index < now.cast->entities.size(); ++index) {
                    const hanim::Placement mixed = hanim::lerp(now.before[index], placement_of(*now.world, now.cast->entities[index]), between);
                    out.push_back({now.cast->entities[index].id, {mixed.translation.x, mixed.translation.y, mixed.translation.z},
                                   {mixed.rotation.x, mixed.rotation.y, mixed.rotation.z, mixed.rotation.w}});
                }
                return out;
            };
            particles_now = [held] {
                const auto& now = held->state();
                std::vector<Particle> out;
                if (!now.cloud) return out;
                const auto materials = now.cloud->program().materials();
                for (std::size_t index = 0; index < now.cloud->size(); ++index) {
                    const auto at = now.cloud->at()[index];
                    const auto material = now.cloud->material(index);
                    out.push_back({{at.x, at.y, at.z}, now.cloud->sizes()[index], material < materials.size() ? materials[material].name : std::string()});
                }
                return out;
            };
            playing = std::move(runtime);
        };
        if (hz == 60) start.template operator()<60>();
        else start.template operator()<120>();
        played = node;
        // Who sits where is the kernel's book: a seat still held from an earlier play is sat in again.
        for (const SeatWords& seat : seat_words)
            if (const auto sitter = sitters.find(seat.at); sitter != sitters.end()) playing->seated(seat.at, sitter->second, true);
        std::string seats_listed;
        for (const SeatWords& seat : seat_words) seats_listed += (seats_listed.empty() ? "" : ",") + meng::agent::json_text(seat.at);
        answer.data(std::format(R"({{"playing":{},"hz":{},"pace":{},"frame":0,"seats":[{}],"looks":{{"named":{},"loaded":{}}}}})", meng::agent::json_text(node), hz,
                                meng::agent::json_text(meng::agent::name_of(*pace)), seats_listed, named.size(), loaded.size()));
    }
    void stop() {
        if (resolver)
            for (const auto& [hash, kept] : loaded) resolver->release({kept.first, hash});
        loaded.clear();
        placed_at = {};
        particles_now = {};
        playing.reset();
        played.reset();
    }

    // A playtest: the script's actions on one seat translated into the kernel's inputs (as Played drives an entity:
    // a character's walk and jump, a body's push) and the world's consequences asked with them — on a copy.
    void playtest(const meng::agent::Request& request, meng::agent::Answer& answer) {
        const std::string node(request["node"].text().value_or(""));
        std::string seat(request["seat"].text().value_or(""));
        if (const auto at = seat.rfind("/entities/"); at != std::string::npos) seat = seat.substr(at + std::string_view("/entities/").size());
        const auto spec = worlds.world(node);
        if (!spec) return answer.fail(openas::error_code::invalid_argument, std::format("`{}` does not read: {}", node, spec.error().front()));
        const auto entity = std::ranges::find(spec->entities, seat, &design::Entity::id);
        if (entity == spec->entities.end())
            return answer.fail(openas::error_code::not_found, std::format("`{}` has no entity `{}`", node, seat), openas::exit_code::failed,
                               way("its entities", std::format(R"({{"op":"world.get","node":{}}})", meng::agent::json_text(node))));
        const double until = request["until"].number().value_or(spec->settings.duration);
        const auto steps = static_cast<std::int64_t>(std::llround(until * spec->settings.hz));
        struct Held {
            std::int64_t step = 0;
            double along_x = 0, along_z = 0;
            bool button = false;
        };
        std::vector<Held> script;
        for (const auto& one : request["script"].items()) {
            Held held;
            const auto step = one["step"].integer();
            if (!step || *step < 0) return answer.fail(openas::error_code::invalid_argument, "each of `script` has its `step`, 0 or more");
            held.step = *step;
            const auto axes = one["axis"].items();
            if (axes.size() > 0) held.along_x = std::clamp(axes[0].number().value_or(0), -1.0, 1.0);
            if (axes.size() > 1) held.along_z = std::clamp(axes[1].number().value_or(0), -1.0, 1.0);
            for (const auto& button : one["buttons"].items()) held.button = held.button || button.integer() == 0;
            if (!script.empty() && held.step < script.back().step) return answer.fail(openas::error_code::invalid_argument, "`script` is in the order of its steps");
            script.push_back(held);
        }
        // Each action from its step to the next one's (or the end), as the kernel's inputs.
        std::string inputs;
        const auto add = [&](std::string input) { inputs += (inputs.empty() ? "" : ",") + input; };
        const auto id = meng::agent::json_text(seat);
        for (std::size_t index = 0; index < script.size(); ++index) {
            const Held& held = script[index];
            const std::int64_t end = std::min(steps, index + 1 < script.size() ? script[index + 1].step : steps);
            if (entity->character) {
                add(std::format(R"({{"step":{},"entity":{},"walk":[{},0,{}]}})", held.step, id, held.along_x * walk_speed, held.along_z * walk_speed));
                if (held.button)
                    for (std::int64_t step = held.step; step < end; ++step) add(std::format(R"({{"step":{},"entity":{},"jump":{}}})", step, id, jump_speed));
            } else if (held.along_x != 0 || held.along_z != 0 || held.button) {
                for (std::int64_t step = held.step; step < end; ++step)
                    add(std::format(R"({{"step":{},"entity":{},"push":[{},{},{}]}})", step, id, held.along_x * push_impulse, held.button ? push_impulse : 0.0f,
                                    held.along_z * push_impulse));
            }
        }
        auto asked = meng::agent::parse_request(std::format(R"({{"op":"world.consequences","node":{},"until":{},"inputs":[{}]}})", meng::agent::json_text(node), until, inputs));
        if (!asked) return answer.fail(openas::error_code::invalid_argument, asked.error());
        asked->actor = request.actor;
        worlds.operate("world.consequences", *asked, answer);
    }

    design::Worlds worlds;
    std::vector<meng::agent::control::CatalogEntry> operations;
    std::set<std::string, std::less<>> runtime_operations;
    std::string about, listing;
    std::vector<meng::agent::control::Task> tasks;
    std::unique_ptr<meng::agent::Subject> playing;
    std::optional<std::string> played;
    std::vector<SeatWords> seat_words;
    std::map<std::string, std::string, std::less<>> sitters;  // by seat, as the kernel told them, played or not
    std::shared_ptr<const meng::matter::Program> matter;      // the table emitters pour from (made when first needed)
    mlibs::delivery::Resolver* resolver = nullptr;            // the host's: where looks are loaded from
    std::string platform = "linux";
    std::map<std::string, std::pair<std::string, std::string>, std::less<>> loaded;  // the played world's looks: by hash, kind and bytes
    std::function<std::vector<Placed>(double)> placed_at;     // the played world's, while it plays
    std::function<std::vector<Particle>()> particles_now;
};

World::World(std::filesystem::path directory) : impl_(std::make_unique<Impl>(std::move(directory))) {}
World::~World() = default;

meng::agent::Capabilities World::capabilities() const noexcept {
    const auto designed = impl_->worlds.capabilities();
    return {.observation = true, .budget = designed.budget, .control = true, .time = true, .causes = designed.causes, .provenance = designed.provenance,
            .preview = true, .history = designed.history};
}
std::span<const meng::agent::control::CatalogEntry> World::operations() const noexcept { return impl_->operations; }
std::string_view World::listing() const noexcept { return impl_->listing; }
meng::agent::control::Guide World::guide() const noexcept { return {impl_->about, impl_->tasks}; }
std::vector<meng::agent::Term> World::terms() const {
    auto out = impl_->worlds.terms();
    if (impl_->playing) out.append_range(impl_->playing->terms());
    return out;
}
std::uint64_t World::state_hash() const { return impl_->playing ? impl_->playing->state_hash() : impl_->worlds.state_hash(); }

void World::operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) {
    if (operation == "world.play") return impl_->play(request, answer);
    if (operation == "world.playtest") return impl_->playtest(request, answer);
    if (operation == "world.stop") {
        const auto was = impl_->played;
        impl_->stop();
        return answer.data(std::format(R"({{"stopped":{}}})", was ? meng::agent::json_text(*was) : std::string("null")));
    }
    if (impl_->runtime_operations.contains(operation)) {
        if (!impl_->playing)
            return answer.fail(openas::error_code::not_found, "no world is played: `world.play` one first", openas::exit_code::failed,
                               way("play a world from its document", R"({"op":"world.play","node":"level"})"));
        return impl_->playing->operate(operation, request, answer);
    }
    impl_->worlds.operate(operation, request, answer);
}
void World::poll() {
    impl_->worlds.poll();
    if (impl_->playing) impl_->playing->poll();
}
meng::agent::Design* World::design() noexcept { return impl_->worlds.design(); }
std::vector<meng::agent::SeatInfo> World::seats() const { return impl_->playing ? impl_->playing->seats() : std::vector<meng::agent::SeatInfo>{}; }
void World::seated(std::string_view at, std::string_view actor, bool sitting) {
    if (sitting) impl_->sitters.insert_or_assign(std::string(at), std::string(actor));
    else if (const auto sitter = impl_->sitters.find(at); sitter != impl_->sitters.end() && sitter->second == actor) impl_->sitters.erase(sitter);
    if (impl_->playing) impl_->playing->seated(at, actor, sitting);
}
std::optional<std::string> World::played() const { return impl_->played; }
std::vector<World::Placed> World::placed(double between) const { return impl_->placed_at ? impl_->placed_at(std::clamp(between, 0.0, 1.0)) : std::vector<Placed>{}; }
void World::resolve_with(mlibs::delivery::Resolver* resolver, std::string platform) {
    impl_->resolver = resolver;
    impl_->platform = std::move(platform);
}
std::optional<std::string_view> World::asset(std::string_view hash) const {
    const auto found = impl_->loaded.find(hash);
    return found == impl_->loaded.end() ? std::nullopt : std::optional<std::string_view>(found->second.second);
}
std::vector<World::Particle> World::particles() const { return impl_->particles_now ? impl_->particles_now() : std::vector<Particle>{}; }

}  // namespace meng::runtime
