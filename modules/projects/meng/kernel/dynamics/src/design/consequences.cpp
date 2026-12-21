// meng.dynamics.design:consequences — a world's events, two designs compared, expectations checked, why (see
// consequences.cppm).
module meng.dynamics.design;

import std;
import mlibs.json;
import meng.dynamics.rigid3;

namespace meng::dynamics::design {

namespace {

std::array<double, 3> triple(rigid3::Vec value) { return {value.x, value.y, value.z}; }

// Who each body and character is, by id.
struct Names {
    std::map<std::uint32_t, std::string> bodies;
    std::vector<std::pair<std::string, rigid3::CharacterId>> characters;
    std::vector<std::pair<std::string, rigid3::BodyId>> body_ids;
};

void sample(Run& out, const rigid3::World& world, const Names& names) {
    for (auto& [id, path] : out.places) {
        std::array<double, 3> at{0, 0, 0};
        const auto body = std::ranges::find(names.body_ids, id, &std::pair<std::string, rigid3::BodyId>::first);
        if (body != names.body_ids.end()) {
            if (const auto pose = world.pose(body->second)) at = triple(pose->at);
        } else if (const auto character = std::ranges::find(names.characters, id, &std::pair<std::string, rigid3::CharacterId>::first);
                   character != names.characters.end()) {
            if (const auto state = world.character(character->second)) at = triple(state->at);
        }
        path.push_back(at);
    }
}

// sqrt is correctly rounded everywhere; hypot is not.
double distance_between(const std::array<double, 3>& one, const std::array<double, 3>& two) {
    const double along_x = one[0] - two[0], along_y = one[1] - two[1], along_z = one[2] - two[2];
    return std::sqrt(along_x * along_x + along_y * along_y + along_z * along_z);
}

std::string pair_key(const Mark& mark) { return std::format("{} {} {}", mark.kind, mark.one, mark.other); }

}  // namespace

std::expected<std::vector<Input>, std::vector<std::string>> read_inputs(const mlibs::json::Node& inputs) {
    std::vector<Input> out;
    std::vector<std::string> problems;
    if (inputs && !inputs.is_array()) return std::unexpected(std::vector<std::string>{std::format("{}: `inputs` is a list of {{step, entity, walk, jump, push}}", inputs.pointer())});
    const auto triple_of = [&](const mlibs::json::Node& node) -> std::optional<std::array<double, 3>> {
        if (!node) return std::nullopt;
        const auto items = node.items();
        if (items.size() != 3 || !std::ranges::all_of(items, [](const mlibs::json::Node& one) { return one.number().has_value(); })) {
            problems.push_back(std::format("{}: three numbers (x, y, z)", node.pointer()));
            return std::nullopt;
        }
        return std::array<double, 3>{*items[0].number(), *items[1].number(), *items[2].number()};
    };
    for (const auto& node : inputs.items()) {
        Input one;
        const auto step = node["step"].integer();
        if (!step || *step < 0) problems.push_back(std::format("{}/step: the step it is done before, 0 or more", node.pointer()));
        else one.step = static_cast<std::uint64_t>(*step);
        one.entity = node["entity"].text().value_or("");
        if (one.entity.empty()) problems.push_back(std::format("{}/entity: the entity's id", node.pointer()));
        one.walk = triple_of(node["walk"]);
        one.push = triple_of(node["push"]);
        if (const auto jump = node["jump"]) {
            if (!jump.number() || *jump.number() <= 0) problems.push_back(std::format("{}/jump: a speed above 0 (m/s)", node.pointer()));
            else one.jump = *jump.number();
        }
        out.push_back(std::move(one));
    }
    if (!problems.empty()) return std::unexpected(std::move(problems));
    std::ranges::stable_sort(out, std::less{}, &Input::step);
    return out;
}

std::expected<Run, std::string> run(const WorldSpec& world, std::uint64_t steps, std::size_t every, std::optional<std::chrono::milliseconds> budget,
                                    const Run* before, std::span<const Input> inputs) {
    auto built = build(world);
    if (!built) return std::unexpected(built.error());
    Names names;
    for (const auto& [id, body] : built->bodies) names.bodies[body.value] = id, names.body_ids.emplace_back(id, body);
    names.characters = built->characters;
    Run out;
    out.hz = world.settings.hz;
    out.every = std::max<std::size_t>(every, 1);
    rigid3::World* stepping = &built->world;
    std::optional<rigid3::World> resumed;
    if (before && !before->complete && !before->saved.empty() && before->every == out.every) {
        auto restored = rigid3::World::from(before->saved, built->world.options());
        if (!restored) return std::unexpected(restored.error().text);
        resumed.emplace(std::move(*restored));
        stepping = &*resumed;
        out = *before;
        out.saved.clear();
    } else {
        for (const Entity& entity : world.entities) out.places.emplace_back(entity.id, std::vector<std::array<double, 3>>{});
        sample(out, *stepping, names);
    }
    // A touch and a part are changes of which shapes touch (rigid3's `touching`), not of its contact events: a stack
    // that goes to sleep ends its contacts and still touches. A contact that began gives a touch its speed and point.
    const auto name_of = [&](rigid3::BodyId body) { return names.bodies.contains(body.value) ? names.bodies.at(body.value) : std::string("?"); };
    std::vector<rigid3::Touch> now, was;
    stepping->touching(was);
    const auto key = [](const rigid3::Touch& touch) { return std::pair{touch.one.value, touch.other.value}; };
    const auto started = std::chrono::steady_clock::now();
    out.complete = true;
    for (const Input& input : inputs) {
        const bool body = std::ranges::contains(names.body_ids, input.entity, &std::pair<std::string, rigid3::BodyId>::first);
        const bool character = std::ranges::contains(names.characters, input.entity, &std::pair<std::string, rigid3::CharacterId>::first);
        if (!body && !character) return std::unexpected(std::format("an input names no entity of the world: `{}`", input.entity));
    }
    auto next_input = std::ranges::lower_bound(inputs, out.steps, std::less{}, &Input::step);
    while (out.steps < steps) {
        // What is done before this step: a character's walk and jump, a body's push.
        for (; next_input != inputs.end() && next_input->step == out.steps; ++next_input) {
            const auto character = std::ranges::find(names.characters, next_input->entity, &std::pair<std::string, rigid3::CharacterId>::first);
            const auto body = std::ranges::find(names.body_ids, next_input->entity, &std::pair<std::string, rigid3::BodyId>::first);
            const auto vec = [](const std::array<double, 3>& value) { return rigid3::Vec{static_cast<float>(value[0]), static_cast<float>(value[1]), static_cast<float>(value[2])}; };
            if (character != names.characters.end()) {
                if (next_input->walk) stepping->walk(character->second, vec(*next_input->walk));
                if (next_input->jump) stepping->jump(character->second, static_cast<float>(*next_input->jump));
            } else if (body != names.body_ids.end() && next_input->push) {
                stepping->push(body->second, vec(*next_input->push));
            }
        }
        stepping->step();
        ++out.steps;
        out.hashes.push_back(stepping->state_hash());
        stepping->touching(now);
        const double time = static_cast<double>(out.steps) / out.hz;
        for (const rigid3::Touch& touch : now) {
            if (std::ranges::contains(was, key(touch), key)) continue;
            Mark mark{.step = out.steps, .time = time, .kind = "touch", .one = name_of(touch.one), .other = name_of(touch.other), .point = triple(touch.point)};
            for (const rigid3::Contact& contact : stepping->contacts())
                if (contact.began && !contact.sensor && std::minmax(contact.one.value, contact.other.value) == key(touch))
                    mark.speed = contact.approach, mark.point = triple(contact.point);
            out.marks.push_back(std::move(mark));
        }
        for (const rigid3::Touch& touch : was)
            if (!std::ranges::contains(now, key(touch), key))
                out.marks.push_back({.step = out.steps, .time = time, .kind = "part", .one = name_of(touch.one), .other = name_of(touch.other), .point = triple(touch.point)});
        std::swap(now, was);
        if (out.steps % out.every == 0) sample(out, *stepping, names);
        if (budget && out.steps % 16 == 0 && std::chrono::steady_clock::now() - started > *budget && out.steps < steps) {
            out.complete = false;
            out.saved = stepping->save();
            break;
        }
    }
    return out;
}

Difference compare(const Run& before, const Run& after, double tolerance) {
    Difference out;
    const std::size_t common = std::min(before.hashes.size(), after.hashes.size());
    for (std::size_t index = 0; index < common; ++index)
        if (before.hashes[index] != after.hashes[index]) {
            out.parted = index + 1;
            break;
        }
    for (const auto& [id, path] : after.places) {
        const auto other = std::ranges::find(before.places, id, &std::pair<std::string, std::vector<std::array<double, 3>>>::first);
        if (other == before.places.end() || other->second.empty() || path.empty()) continue;
        const auto& one = other->second.back();
        const auto& two = path.back();
        const double distance = distance_between(one, two);
        if (distance > tolerance) out.moved.emplace_back(id, distance);
    }
    std::multiset<std::string> had, has;
    for (const Mark& mark : before.marks) had.insert(pair_key(mark));
    for (const Mark& mark : after.marks) has.insert(pair_key(mark));
    for (const Mark& mark : before.marks)
        if (const auto found = has.find(pair_key(mark)); found != has.end()) has.erase(found);
        else out.only_before.push_back(mark);
    std::multiset<std::string> left;
    for (const Mark& mark : before.marks) left.insert(pair_key(mark));
    for (const Mark& mark : after.marks)
        if (const auto found = left.find(pair_key(mark)); found != left.end()) left.erase(found);
        else out.only_after.push_back(mark);
    return out;
}

std::expected<std::vector<Expectation>, std::vector<std::string>> read_expectations(const mlibs::json::Node& world) {
    std::vector<Expectation> out;
    std::vector<std::string> problems;
    for (const auto& node : world["expectations"].items()) {
        Expectation one;
        one.id = node["id"].text().value_or("");
        one.at = node["at"].number().value_or(-1);
        one.of = node["of"].text().value_or("");
        one.value = node["value"].text().value_or("");
        one.is = node["is"].text().value_or("");
        const auto than = node["than"];
        one.than = than.is_string() ? than.text().value_or("") : than.dump();
        if (one.id.empty() || one.of.empty()) problems.push_back(std::format("{}: an expectation names its `id` and the entity it is `of`", node.pointer()));
        if (one.at < 0) problems.push_back(std::format("{}/at: the moment, 0 seconds or later", node.pointer()));
        const bool touching = one.value == "touching";
        if (!touching && one.value != "x" && one.value != "y" && one.value != "z" && one.value != "speed")
            problems.push_back(std::format("{}/value: `x`, `y`, `z`, `speed` or `touching`", node.pointer()));
        if (touching ? one.is != "touching" && one.is != "apart" : one.is != "above" && one.is != "below" && one.is != "near")
            problems.push_back(std::format("{}/is: {}", node.pointer(), touching ? "`touching` or `apart`" : "`above`, `below` or `near`"));
        out.push_back(std::move(one));
    }
    if (!problems.empty()) return std::unexpected(std::move(problems));
    return out;
}

std::vector<Verdict> check(const Run& run, const WorldSpec& world, std::span<const Expectation> expectations) {
    std::vector<Verdict> out;
    for (const Expectation& expectation : expectations) {
        Verdict verdict{.id = expectation.id};
        const auto step = std::min<std::uint64_t>(static_cast<std::uint64_t>(std::llround(expectation.at * run.hz)), run.steps);
        if (std::ranges::find(world.entities, expectation.of, &Entity::id) == world.entities.end()) {
            verdict.why = std::format("no entity `{}`", expectation.of);
            out.push_back(std::move(verdict));
            continue;
        }
        if (expectation.value == "touching") {
            std::set<std::pair<std::string, std::string>> touching;
            for (const Mark& mark : run.marks) {
                if (mark.step > step) break;
                const auto key = std::minmax(mark.one, mark.other);
                if (mark.kind == "touch") touching.insert(key);
                else touching.erase(key);
            }
            const bool now = touching.contains(std::minmax(expectation.of, expectation.than));
            verdict.held = (expectation.is == "touching") == now;
            verdict.actual = now ? "touching" : "apart";
            verdict.why = std::format("at {} s `{}` and `{}` are {}", expectation.at, expectation.of, expectation.than, verdict.actual);
            out.push_back(std::move(verdict));
            continue;
        }
        const auto path = std::ranges::find(run.places, expectation.of, &std::pair<std::string, std::vector<std::array<double, 3>>>::first);
        const std::size_t sample = std::min<std::size_t>(static_cast<std::size_t>(step / run.every), path->second.size() - 1);
        double actual = 0;
        if (expectation.value == "speed") {
            const std::size_t earlier = sample == 0 ? 0 : sample - 1;
            const auto& one = path->second[earlier];
            const auto& two = path->second[sample];
            const double seconds = sample == earlier ? 1 : static_cast<double>(run.every) / run.hz;
            actual = distance_between(one, two) / seconds;
        } else {
            actual = path->second[sample][static_cast<std::size_t>(expectation.value[0] - 'x')];
        }
        double than = 0;
        std::from_chars(expectation.than.data(), expectation.than.data() + expectation.than.size(), than);
        if (expectation.is == "above") verdict.held = actual > than;
        else if (expectation.is == "below") verdict.held = actual < than;
        else verdict.held = std::abs(actual - than) <= 0.05;
        verdict.actual = std::format("{}", static_cast<float>(actual));
        verdict.why = std::format("at {} s `{}`'s {} is {} ({} {})", expectation.at, expectation.of, expectation.value, verdict.actual, expectation.is, expectation.than);
        out.push_back(std::move(verdict));
    }
    return out;
}

std::vector<Mark> why(const Run& run, std::size_t mark, std::size_t depth) {
    std::vector<Mark> out;
    if (mark >= run.marks.size()) return out;
    std::set<std::string> involved{run.marks[mark].one, run.marks[mark].other};
    for (std::size_t index = mark; index-- > 0 && out.size() < depth;) {
        const Mark& earlier = run.marks[index];
        if (!involved.contains(earlier.one) && !involved.contains(earlier.other)) continue;
        out.push_back(earlier);
        involved.insert(earlier.one), involved.insert(earlier.other);
    }
    return out;
}

}  // namespace meng::dynamics::design
