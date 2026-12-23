// The subject `part`: its files and its operations (part.ops.xdef.ts).
module mstudio.part;

import std;
import meng.agent;
import meng.agent.control;
import meng.agent.documents;
import mcpplibs.os;
import mlibs.geom;
import mlibs.hash;
import mlibs.json;
import mlibs.math;
import mlibs.shape;
import nlohmann.json;
import openas;
import :state;

namespace mstudio::part {

namespace {

namespace geom = mlibs::geom;
namespace fs = mcpplibs::os::fs;
using Json = nlohmann::ordered_json;
using meng::agent::Answer;
using meng::agent::Request;
using mlibs::math::Vec2d;

constexpr std::array<std::string_view, 4> kind_names{"point", "line", "arc", "circle"};
// Where a project keeps what it declares and what is made of it (D-422).
constexpr std::string_view data_directory = "data/", made_directory = "out/";

void wrong(Answer& answer, std::string_view text) { answer.fail(openas::error_code::invalid_argument, text); }
void absent(Answer& answer, std::string_view text) { answer.fail(openas::error_code::not_found, text); }
std::string told(const std::vector<mlibs::json::Problem>& problems) {
    std::string out;
    for (const auto& problem : problems) out += problem.text() + "\n";
    return out;
}
void done(Answer& answer, const Json& data) {
    answer.data(data.dump());
    answer.result();
}

bool word(std::string_view name) {
    return !name.empty() && std::ranges::all_of(name, [](char each) { return std::isalnum(static_cast<unsigned char>(each)) || each == '-' || each == '_'; });
}

// A directory a part is not looked for in: the program's own, what a build made, what was written out.
bool passed_over(const std::filesystem::path& directory) {
    const std::string name = fs::utf8(directory.filename());
    return name.starts_with(".") || name == "target" || name == "out" || name == "node_modules";
}

// The project's part files: their paths from it, '/' between.
std::map<std::string, std::string> files_of(const std::filesystem::path& project) {
    std::map<std::string, std::string> out;
    std::error_code error;
    std::filesystem::recursive_directory_iterator entry(project, std::filesystem::directory_options::skip_permission_denied, error), end;
    for (; !error && entry != end; entry.increment(error)) {
        if (entry->is_directory(error)) {
            if (passed_over(entry->path())) entry.disable_recursion_pending();
            continue;
        }
        const std::string file = fs::utf8(entry->path().filename());
        if (!file.ends_with(file_suffix) || file.size() == file_suffix.size()) continue;
        const auto text = fs::read(entry->path());
        if (!text) continue;
        std::string relative = fs::utf8(entry->path().lexically_relative(project));
        std::ranges::replace(relative, '\\', '/');
        out.emplace(std::move(relative), *text);
    }
    return out;
}
std::string part_of_file(std::string_view file) {
    const std::size_t slash = file.rfind('/');
    const std::string_view name = slash == std::string_view::npos ? file : file.substr(slash + 1);
    return std::string(name.substr(0, name.size() - file_suffix.size()));
}
// The parts the files are: of two of one name, the first by path.
std::map<std::string, Loaded> parts_of(const std::map<std::string, std::string>& files, std::map<std::string, Loaded>* before) {
    std::map<std::string, Loaded> out;
    for (const auto& [file, text] : files) {
        const std::string name = part_of_file(file);
        if (out.contains(name)) continue;
        if (before)
            if (const auto known = before->find(name); known != before->end() && known->second.file == file && known->second.text == text) {
                out.emplace(name, std::move(known->second));
                before->erase(known);
                continue;
            }
        out.emplace(name, loaded(name, file, text));
    }
    return out;
}

void refresh(Files& state) {
    if (state.project.empty()) return;
    std::map<std::string, Loaded> before = std::move(state.parts);
    state.parts = parts_of(files_of(state.project), &before);
}

std::expected<void, std::string> write_file(const std::filesystem::path& path, std::string_view text) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return std::unexpected(std::format("{}: {}", fs::utf8(path.parent_path()), error.message()));
    if (const auto written = fs::write_atomic(path, text); !written) return std::unexpected(std::format("{}: {}", fs::utf8(path), written.error().message()));
    return {};
}

// ── what a part is, as answered ──

std::string face_name(const shape::Step& step, const shape::Element& element) {
    std::string name = element.name.empty() ? std::format("{}-{}", kind_names[static_cast<std::size_t>(element.kind)], element.id) : element.name;
    return step.name.empty() ? name : step.name + "." + name;
}

// The dimensions that hold a face: those on the element that draws it, on its two ends together, or on a circle's middle
// and it — each a constraint's address.
std::vector<std::string> held_by(const Loaded& part, std::string_view face) {
    std::vector<std::string> out;
    for (std::size_t at = 0; at < part.steps->steps.size(); ++at) {
        const shape::Step& step = part.steps->steps[at];
        const auto* sketch = std::get_if<shape::Sketch>(&step.drawn);
        if (!sketch) continue;
        for (const shape::Element& element : sketch->elements) {
            if (element.kind == shape::Kind::point || face_name(step, element) != face) continue;
            for (const shape::Constraint& constraint : sketch->constraints) {
                const bool valued = constraint.relation == shape::Relation::distance || constraint.relation == shape::Relation::radius || constraint.relation == shape::Relation::angle;
                if (!valued) continue;
                const auto names = [&](shape::Id id) { return std::ranges::contains(constraint.of, id); };
                const bool ends = element.kind == shape::Kind::line && names(element.of[0]) && names(element.of[1]);
                if (names(element.id) || ends) out.push_back(std::format("{}/steps/{}/{}", part.name, at + 1, constraint.id));
            }
        }
    }
    return out;
}

std::vector<std::string> faces_of(const Loaded& part) {
    std::vector<std::string> out;
    if (!part.made) return out;
    if (!part.made->region.contours.empty()) out = {"top", "bottom"};
    out.insert(out.end(), part.made->region.parts.begin(), part.made->region.parts.end());
    return out;
}
double length_of(const Loaded& part, std::string_view face) {
    double out = 0;
    for (const geom::Contour& contour : part.made->region.contours)
        for (std::size_t edge = 0; edge < contour.edges.size(); ++edge)
            if (part.made->region.parts[contour.edges[edge].part] == face) out += geom::length(contour, edge);
    return out;
}
Json place(Vec2d at) { return Json::array({at.x, at.y}); }

Json face_json(const Loaded& part, const std::string& face) {
    Json out{{"face", face}};
    if (face == "top" || face == "bottom") {
        out["area"] = shape::area(*part.made);
        return out;
    }
    out["length"] = length_of(part, face);
    if (const auto radius = shape::radius(*part.made, face)) out["radius"] = *radius, out["middle"] = place(*shape::middle(*part.made, face));
    out["held_by"] = held_by(part, face);
    return out;
}

// The ways the sketches can still move, and what can.
std::pair<std::size_t, std::vector<std::string>> freedom_of(const Loaded& part) {
    std::size_t freedom = 0;
    std::vector<std::string> movable;
    for (std::size_t at = 0; at < part.sketches.size(); ++at) {
        if (!part.sketches[at]) continue;
        freedom += part.sketches[at]->freedom;
        for (const shape::Id id : part.sketches[at]->movable) movable.push_back(std::format("{}/steps/{}/{}", part.name, at + 1, id));
    }
    return {freedom, std::move(movable)};
}

// What every change and reading says of a part now.
Json summary(const Loaded& part) {
    Json out{{"part", part.name}, {"file", part.file}};
    if (!part.steps) {
        out["problems"] = part.wrong;
        return out;
    }
    const auto [freedom, movable] = freedom_of(part);
    out["freedom"] = freedom;
    out["movable"] = movable;
    if (part.made) {
        out["faces"] = faces_of(part);
        out["thickness"] = part.made->thickness;
        out["area"] = shape::area(*part.made);
        out["volume"] = shape::volume(*part.made);
    } else {
        out["incomplete"] = part.incomplete;
    }
    return out;
}

Json element_json(const shape::Element& element) {
    Json out{{"id", element.id}, {"kind", kind_names[static_cast<std::size_t>(element.kind)]}};
    if (element.kind == shape::Kind::point) out["at"] = place(element.at);
    else {
        const std::size_t ends = element.kind == shape::Kind::line ? 2 : element.kind == shape::Kind::arc ? 3 : 1;
        out["of"] = std::vector<shape::Id>(element.of.begin(), element.of.begin() + static_cast<std::ptrdiff_t>(ends));
    }
    if (element.kind == shape::Kind::circle) out["radius"] = element.radius;
    if (element.kind == shape::Kind::arc) out["clockwise"] = element.clockwise;
    if (!element.name.empty()) out["name"] = element.name;
    return out;
}
Json constraint_json(const shape::Constraint& constraint) {
    Json out{{"id", constraint.id}, {"relation", shape::name_of(constraint.relation)}};
    out["of"] = constraint.of[1] ? Json::array({constraint.of[0], constraint.of[1]}) : Json::array({constraint.of[0]});
    if (!constraint.value.parameter.empty()) out["value"] = constraint.value.parameter;
    else if (constraint.relation == shape::Relation::distance || constraint.relation == shape::Relation::radius || constraint.relation == shape::Relation::angle) out["value"] = constraint.value.number;
    return out;
}

Json read_json(const Loaded& part) {
    Json out = summary(part);
    if (!part.steps) return out;
    Json parameters = Json::object();
    for (const shape::Parameter& parameter : part.steps->parameters) parameters[parameter.name] = parameter.value;
    out["parameters"] = std::move(parameters);
    out["thickness_from"] = part.steps->thickness.parameter.empty() ? Json(part.steps->thickness.number) : Json(part.steps->thickness.parameter);
    Json steps = Json::array();
    for (std::size_t at = 0; at < part.steps->steps.size(); ++at) {
        const shape::Step& step = part.steps->steps[at];
        Json one{{"step", at + 1}, {"how", geom::name_of(at ? step.how : geom::Combine::unite)}};
        if (!step.name.empty()) one["name"] = step.name;
        if (const auto* region = std::get_if<geom::Region>(&step.drawn)) {
            one["region"] = {{"path", geom::text_of(*region)}, {"parts", geom::names_of(*region)}};
        } else {
            // The sketch as solved where it is (the dimensions' places), else as written.
            const shape::Sketch& sketch = part.sketches[at] ? part.sketches[at]->sketch : std::get<shape::Sketch>(step.drawn);
            Json elements = Json::array(), constraints = Json::array();
            for (const shape::Element& element : sketch.elements) elements.push_back(element_json(element));
            for (const shape::Constraint& constraint : std::get<shape::Sketch>(step.drawn).constraints) constraints.push_back(constraint_json(constraint));
            one["elements"] = std::move(elements), one["constraints"] = std::move(constraints);
        }
        steps.push_back(std::move(one));
    }
    out["steps"] = std::move(steps);
    if (part.made) {
        const auto centre = shape::centroid(*part.made);
        out["centroid"] = Json::array({centre.x, centre.y, centre.z});
        out["region"] = {{"path", geom::text_of(part.made->region)}, {"parts", geom::names_of(part.made->region)}};
        Json faces = Json::array();
        for (const std::string& face : faces_of(part)) faces.push_back(face_json(part, face));
        out["details"] = std::move(faces);
    }
    return out;
}

// ── changing ──

// What takes a change back: the part as it was, put in place of what the change left (null: there was, or is, none).
Json put_back(std::string_view name, const Json& before, const Json& after) { return {{"op", "part.put"}, {"part", name}, {"document", before}, {"was", after}}; }

// What `before` differs from `left` in, put into `now`: a change taken back with what others wrote since kept. Error: the
// places both changed.
std::expected<std::string, std::string> taken_back(const std::string& file, std::string_view now, std::string_view left, std::string_view before) {
    const auto ours = mlibs::json::Document::parse(now, file), base = mlibs::json::Document::parse(left, file), theirs = mlibs::json::Document::parse(before, file);
    if (!ours || !base || !theirs) return std::unexpected(std::format("{} does not read as it is, or as it was", file));
    const mlibs::json::ThreeWay merged = mlibs::json::merge(base->root(), ours->root(), theirs->root());
    if (!merged.conflicts.empty()) {
        std::string places;
        for (const mlibs::json::Conflict& each : merged.conflicts) places += std::format("{}{}", places.empty() ? "" : ", ", each.pointer.empty() ? "/" : each.pointer);
        return std::unexpected(std::format("{} changed since at {}", file, places));
    }
    auto text = mlibs::json::apply(now, merged.edits);
    if (!text) return std::unexpected(text.error());
    const auto read = read_part(*text, file);
    if (!read) return std::unexpected(told(read.error()));
    return write_part(*read);
}

// Refuses a change whose constraints cannot all hold, naming them in the part, with the way out.
void unsolved(Answer& answer, const std::string& part, std::size_t step, const shape::Unsolved& why) {
    std::string named;
    Json next = Json::array();
    for (const shape::Id id : why.contradicting) named += std::format("{}{}/steps/{}/{}", named.empty() ? "" : ", ", part, step, id);
    if (!why.contradicting.empty())
        next.push_back({{"why", "remove the newest of them"}, {"request", {{"op", "part.remove"}, {"at", std::format("{}/steps/{}/{}", part, step, why.contradicting.back())}}}});
    next.push_back({{"why", "read the part's constraints"}, {"request", {{"op", "part.read"}, {"part", part}}}});
    answer.fail(openas::error_code::invalid_argument, std::format("step {}: {}{}; nothing changed", step, why.reason, named.empty() ? "" : " (" + named + ")"), openas::exit_code::failed, next.dump());
}

double apart(const shape::Sketch& one, const shape::Sketch& other) {
    double out = 0;
    for (const shape::Element& element : one.elements)
        if (const shape::Element* there = other.element(element.id)) out = std::max({out, std::abs(element.at.x - there->at.x), std::abs(element.at.y - there->at.y), std::abs(element.radius - there->radius)});
    return out;
}
double size_of(const shape::Sketch& sketch) {
    double out = 1;
    for (const shape::Element& element : sketch.elements) out = std::max({out, std::abs(element.at.x), std::abs(element.at.y), element.radius});
    return out;
}
void placed(shape::Sketch& sketch, const shape::Sketch& from) {
    for (shape::Element& element : sketch.elements)
        if (const shape::Element* there = from.element(element.id)) element.at = there->at, element.radius = there->radius;
}

// What a request changes, as the book of changes names it: the node, its property and the value written.
struct Change {
    std::string address, property, value;
    std::string_view verb;           // empty: `set`, or `insert` of a part made
    std::vector<std::string> gone;   // the other nodes taken out with the one at `address`
};

// Solves each sketch of `next` from the last answer, writes the file and answers. A change whose constraints cannot hold
// changes nothing. Where solving from the written places alone would not come to the same answer, the answer's places are
// written too, so that the document is the whole truth.
void commit(Files& state, std::string name, shape::Steps next, Answer& answer, const Change& change, const std::vector<std::string>& added = {}) {
    const auto found = state.parts.find(name);
    const Loaded* before = found == state.parts.end() ? nullptr : &found->second;
    for (std::size_t at = 0; at < next.steps.size(); ++at) {
        auto* sketch = std::get_if<shape::Sketch>(&next.steps[at].drawn);
        if (!sketch) continue;
        const shape::Sketch dimensions = dimensioned(next, *sketch);
        const shape::Sketch* last = before && at < before->sketches.size() && before->sketches[at] ? &before->sketches[at]->sketch : nullptr;
        auto answered = shape::solve(dimensions, last);
        const auto drawn = shape::solve(dimensions);
        if (!answered) answered = drawn;
        if (!answered) return unsolved(answer, name, at + 1, answered.error());
        if (!drawn || apart(drawn->sketch, answered->sketch) > 1e-6 * size_of(answered->sketch)) placed(*sketch, answered->sketch);
    }
    const std::string text = write_part(next), file = before ? before->file : std::format("{}{}{}", data_directory, name, file_suffix);
    // What is written reads again: a name a part cannot have is refused here, before the file.
    if (const auto read = read_part(text, file); !read) return wrong(answer, told(read.error()));
    if (const auto written = write_file(state.project / fs::from_utf8(file), text); !written) return answer.fail(openas::error_code::failed, written.error());
    const Json undo = put_back(name, before ? Json(before->text) : Json(), text);
    refresh(state);
    Json out = summary(state.parts.at(name));
    if (!added.empty()) out["added"] = added;
    out["undo"] = undo;
    answer.changed(change.address.empty() ? std::string_view(name) : std::string_view(change.address), change.property, !change.verb.empty() ? change.verb : before ? "set" : "insert", change.value);
    for (const std::string& each : change.gone) answer.changed(each, {}, "remove");
    answer.undo(undo.dump());
    done(answer, out);
}

// ── drawing ──

struct Drawing {
    shape::Steps&  steps;
    shape::Sketch& sketch;
    std::set<std::string> taken;  // every element's and face's name in the part
    std::vector<shape::Id> made;

    shape::Id point(Vec2d at) {
        made.push_back(sketch.point(at));
        return made.back();
    }
    std::string fresh(const std::string& wanted, bool numbered = false) {
        std::string name = numbered ? wanted + "-1" : wanted;
        for (int count = 2; !taken.insert(name).second; ++count) name = std::format("{}-{}", wanted, count);
        return name;
    }
    std::string parameter(const std::string& wanted, double value) {
        std::string name = wanted;
        for (int count = 2; std::ranges::contains(steps.parameters, name, &shape::Parameter::name); ++count) name = std::format("{}-{}", wanted, count);
        steps.set(name, value);
        return name;
    }
    shape::Id line(shape::Id from, shape::Id to, std::string name) {
        made.push_back(sketch.line(from, to, std::move(name)));
        return made.back();
    }
};

std::optional<Vec2d> place_in(const mlibs::json::Node& node) {
    const auto items = node.items();
    if (items.size() != 2 || !items[0].number() || !items[1].number() || !std::isfinite(*items[0].number()) || !std::isfinite(*items[1].number())) return std::nullopt;
    return Vec2d{*items[0].number(), *items[1].number()};
}
std::expected<std::vector<Vec2d>, std::string> places_in(const mlibs::json::Node& node, std::string_view what) {
    std::vector<Vec2d> out;
    if (const auto one = place_in(node)) return std::vector{*one};
    for (const auto& item : node.items()) {
        const auto at = place_in(item);
        if (!at) return std::unexpected(std::format("`{}` is [x, y], or a list of them", what));
        out.push_back(*at);
    }
    if (out.empty()) return std::unexpected(std::format("`{}` is [x, y], or a list of them", what));
    return out;
}
std::optional<double> positive(const Request& request, std::string_view name) {
    const auto value = request[name].number();
    return value && std::isfinite(*value) && *value > 0 ? value : std::nullopt;
}
std::vector<std::string> names_in(const mlibs::json::Node& node) {
    std::vector<std::string> out;
    for (const auto& item : node.items()) out.push_back(item.text().value_or(""));
    return out;
}

// Every name an element or a region's edge has in the part.
std::set<std::string> names_taken(const shape::Steps& steps) {
    std::set<std::string> out;
    for (const shape::Step& each : steps.steps) {
        if (const auto* sketch = std::get_if<shape::Sketch>(&each.drawn)) {
            for (const shape::Element& element : sketch->elements)
                if (!element.name.empty()) out.insert(element.name);
        } else {
            for (const std::string& name : std::get<geom::Region>(each.drawn).parts) out.insert(name);
        }
    }
    return out;
}

// The outlines draw: elements into the sketch, held and dimensioned. Each answers why it cannot.
std::string rectangle(Drawing& drawing, const Request& request) {
    const auto at = place_in(request["at"]), size = place_in(request["size"]);
    if (!at || !size || !(size->x > 0) || !(size->y > 0)) return "a rectangle has `at`, its lower left [x, y], and `size`, [width, height] above 0";
    const shape::Id lower_left = drawing.point(*at), lower_right = drawing.point({at->x + size->x, at->y});
    const shape::Id upper_right = drawing.point(*at + *size), upper_left = drawing.point({at->x, at->y + size->y});
    const std::string prefix = request["name"].text() ? std::string(*request["name"].text()) + "-" : std::string{};
    const shape::Id lower = drawing.line(lower_left, lower_right, drawing.fresh(prefix + "lower")), right = drawing.line(lower_right, upper_right, drawing.fresh(prefix + "right"));
    const shape::Id upper = drawing.line(upper_right, upper_left, drawing.fresh(prefix + "upper")), left = drawing.line(upper_left, lower_left, drawing.fresh(prefix + "left"));
    shape::Sketch& sketch = drawing.sketch;
    sketch.constrain(shape::Relation::horizontal, lower), sketch.constrain(shape::Relation::horizontal, upper);
    sketch.constrain(shape::Relation::vertical, right), sketch.constrain(shape::Relation::vertical, left);
    sketch.dimension(shape::Relation::distance, drawing.parameter(prefix + "width", size->x), lower_left, lower_right);
    sketch.dimension(shape::Relation::distance, drawing.parameter(prefix + "height", size->y), lower_left, upper_left);
    sketch.constrain(shape::Relation::fixed, lower_left);
    return {};
}
std::string disc(Drawing& drawing, const Request& request, bool hole) {
    const auto at = places_in(request["at"], "at");
    const auto radius = positive(request, "radius");
    if (!at) return at.error();
    if (!radius) return "a disc has a `radius` above 0";
    const std::string base = request["name"].text() ? std::string(*request["name"].text()) : hole ? "hole" : "disc";
    const std::string held = drawing.parameter(base + "-radius", *radius);
    for (const Vec2d middle : *at) {
        const std::string name = drawing.fresh(base, at->size() > 1);
        const shape::Id centre = drawing.point(middle);
        drawing.made.push_back(drawing.sketch.circle(centre, *radius, name));
        drawing.sketch.dimension(shape::Relation::radius, held, drawing.made.back());
        drawing.sketch.constrain(shape::Relation::fixed, centre);
    }
    return {};
}
std::string slot(Drawing& drawing, const Request& request) {
    const auto from = place_in(request["from"]), to = place_in(request["to"]);
    const auto radius = positive(request, "radius");
    if (!from || !to || !radius) return "a slot has two middles, `from` and `to` [x, y], and a `radius` above 0";
    const Vec2d way = *to - *from;
    const double length = std::sqrt(way.x * way.x + way.y * way.y);
    if (!(length > 0)) return "a slot's middles are apart";
    const Vec2d aside = Vec2d{-way.y, way.x} * (*radius / length);
    const std::string base = request["name"].text() ? std::string(*request["name"].text()) : "slot";
    const shape::Id one = drawing.point(*from), two = drawing.point(*to);
    const shape::Id below_from = drawing.point(*from - aside), below_to = drawing.point(*to - aside), above_to = drawing.point(*to + aside), above_from = drawing.point(*from + aside);
    const shape::Id lower = drawing.line(below_from, below_to, drawing.fresh(base + "-lower")), upper = drawing.line(above_to, above_from, drawing.fresh(base + "-upper"));
    shape::Sketch& sketch = drawing.sketch;
    const shape::Id end = sketch.arc(two, below_to, above_to, false, drawing.fresh(base + "-end")), start = sketch.arc(one, above_from, below_from, false, drawing.fresh(base + "-start"));
    drawing.made.insert(drawing.made.end(), {end, start});
    for (const shape::Id line : {lower, upper})
        for (const shape::Id arc : {start, end}) sketch.constrain(shape::Relation::tangent, line, arc);
    sketch.constrain(shape::Relation::equal, start, end);
    sketch.dimension(shape::Relation::radius, drawing.parameter(base + "-radius", *radius), start);
    sketch.constrain(shape::Relation::fixed, one), sketch.constrain(shape::Relation::fixed, two);
    return {};
}
std::string polygon(Drawing& drawing, const Request& request) {
    const auto at = places_in(request["points"], "points");
    if (!at) return at.error();
    if (at->size() < 3) return "a polygon has three corners at least";
    const std::vector<std::string> names = request["parts"] ? names_in(request["parts"]) : std::vector<std::string>{};
    if (!names.empty() && names.size() != at->size()) return std::format("`parts` names each of the {} sides, or is left out", at->size());
    std::vector<shape::Id> corners;
    for (const Vec2d each : *at) corners.push_back(drawing.point(each));
    for (std::size_t side = 0; side < corners.size(); ++side) drawing.line(corners[side], corners[(side + 1) % corners.size()], drawing.fresh(names.empty() ? "side" : names[side], names.empty()));
    for (const shape::Id corner : corners) drawing.sketch.constrain(shape::Relation::fixed, corner);
    return {};
}
std::string elements(Drawing& drawing, const Request& request) {
    const auto given = request["elements"].items();
    if (given.empty()) return "`elements` is a list: [{kind: \"point\", as: \"a\", at: [x, y]}, {kind: \"line\", of: [\"a\", 3]}, …]";
    std::map<std::string, shape::Id> labels;
    for (std::size_t at = 0; at < given.size(); ++at) {
        const auto& each = given[at];
        const std::string kind = each["kind"].text().value_or("");
        const std::string name = each["name"].text().value_or("");
        const auto point_of = [&](const mlibs::json::Node& node) -> std::optional<shape::Id> {
            if (const auto label = node.text()) {
                const auto known = labels.find(std::string(*label));
                return known == labels.end() ? std::nullopt : std::optional{known->second};
            }
            const auto number = node.integer();
            if (!number || *number <= 0) return std::nullopt;
            const shape::Element* there = drawing.sketch.element(static_cast<shape::Id>(*number));
            return there && there->kind == shape::Kind::point ? std::optional{there->id} : std::nullopt;
        };
        const auto of = each["of"].items();
        const std::size_t ends = kind == "line" ? 2 : kind == "arc" ? 3 : kind == "circle" ? 1 : 0;
        std::array<shape::Id, 3> points{};
        if (ends) {
            if (of.size() != ends) return std::format("element {}: a {} names {} point{} in `of`", at, kind, ends, ends > 1 ? "s" : "");
            for (std::size_t which = 0; which < ends; ++which) {
                const auto found = point_of(of[which]);
                if (!found) return std::format("element {}: `of`[{}] names no point (a label given before, or a point's number)", at, which);
                points[which] = *found;
            }
        }
        shape::Id id = 0;
        if (kind == "point") {
            const auto where = place_in(each["at"]);
            if (!where) return std::format("element {}: a point has `at`, [x, y]", at);
            id = drawing.sketch.point(*where, name.empty() ? std::string{} : drawing.fresh(name));
        } else if (kind == "line") {
            id = drawing.sketch.line(points[0], points[1], name.empty() ? std::string{} : drawing.fresh(name));
        } else if (kind == "arc") {
            id = drawing.sketch.arc(points[0], points[1], points[2], each["clockwise"].boolean().value_or(false), name.empty() ? std::string{} : drawing.fresh(name));
        } else if (kind == "circle") {
            const auto radius = each["radius"].number();
            if (!radius || !(*radius > 0)) return std::format("element {}: a circle has a `radius` above 0", at);
            id = drawing.sketch.circle(points[0], *radius, name.empty() ? std::string{} : drawing.fresh(name));
        } else {
            return std::format("element {}: `{}` is no kind: point, line, arc or circle", at, kind);
        }
        drawing.made.push_back(id);
        if (const auto label = each["as"].text()) labels[std::string(*label)] = id;
    }
    return {};
}

// ── the request's part and step ──

const Loaded* part_asked(Files& state, const Request& request, Answer& answer) {
    const std::string name = request["part"].text().value_or("");
    const auto found = state.parts.find(name);
    if (found == state.parts.end()) {
        std::string there;
        for (const auto& [each, part] : state.parts) there += std::format("{}{}", there.empty() ? "" : ", ", each);
        absent(answer, std::format("there is no part `{}`{}: make one with part.make", name, there.empty() ? "" : " (there are " + there + ")"));
        return nullptr;
    }
    if (!found->second.steps) {
        wrong(answer, std::format("`{}` does not read: {}fix the file, or put it whole with part.put", name, found->second.wrong));
        return nullptr;
    }
    return &found->second;
}
// The step asked, from 1.
std::optional<std::size_t> step_asked(const Loaded& part, const Request& request, Answer& answer) {
    const auto step = request["step"].integer();
    if (!step || *step < 1 || static_cast<std::size_t>(*step) > part.steps->steps.size()) {
        wrong(answer, std::format("`step` is a step's number, 1 to {}", part.steps->steps.size()));
        return std::nullopt;
    }
    return static_cast<std::size_t>(*step - 1);
}
shape::Sketch* sketch_of(shape::Steps& steps, std::size_t step, Answer& answer) {
    auto* sketch = std::get_if<shape::Sketch>(&steps.steps[step].drawn);
    if (!sketch) wrong(answer, std::format("step {} is a region, not a sketch: draw a sketch step, or change the region with part.step", step + 1));
    return sketch;
}
// An element a number or a name names.
std::optional<shape::Id> element_named(const shape::Step& step, const shape::Sketch& sketch, const mlibs::json::Node& node) {
    if (const auto number = node.integer()) {
        if (*number > 0 && sketch.element(static_cast<shape::Id>(*number))) return static_cast<shape::Id>(*number);
        return std::nullopt;
    }
    const std::string name = node.text().value_or("");
    for (const shape::Element& element : sketch.elements)
        if (element.name == name || face_name(step, element) == name) return element.id;
    return std::nullopt;
}

std::expected<shape::Value, std::string> value_in(const mlibs::json::Node& node) {
    if (const auto number = node.number(); number && std::isfinite(*number)) return shape::Value(*number);
    if (const auto name = node.text(); name && !name->empty()) return shape::Value(std::string(*name));
    return std::unexpected("`value` is a number, or a parameter's name");
}

// ── operations ──

void make(Files& state, const Request& request, Answer& answer, const Change& change) {
    const std::string name = request["part"].text().value_or("");
    if (!word(name)) return wrong(answer, "`part` is a name of letters, digits, `-` and `_`");
    if (state.parts.contains(name)) return wrong(answer, std::format("there is a part `{}` already: read it with part.read, or take another name", name));
    shape::Steps steps;
    if (const auto node = request["thickness"]) {
        const auto value = value_in(node);
        if (!value || (value->parameter.empty() && value->number < 0)) return wrong(answer, "`thickness` is 0 or more, or a parameter's name");
        steps.thickness = *value;
        if (!value->parameter.empty()) steps.set(value->parameter, 1);
    }
    commit(state, name, std::move(steps), answer, change, {name});
}

void draw(Files& state, const Request& request, Answer& answer, const Change& change) {
    const Loaded* part = part_asked(state, request, answer);
    if (!part) return;
    shape::Steps next = *part->steps;
    const std::string shape_kind = request["shape"].text().value_or("");
    const std::string how_word = request["how"].text().value_or("unite");
    const auto how = geom::combine_named(how_word);
    if (!how) return wrong(answer, "`how` is unite, subtract, intersect or exclude");
    const std::size_t step = next.steps.size();
    if (shape_kind == "path") {
        if (request["step"]) return wrong(answer, "a `path` is a step of its own: leave `step` out");
        const auto path = request["path"].text();
        if (!path) return wrong(answer, "`path` is SVG path data");
        const std::vector<std::string> names = request["parts"] ? names_in(request["parts"]) : std::vector<std::string>{};
        auto region = geom::region_of(*path, names);
        if (!region) return wrong(answer, region.error());
        next.steps.push_back({std::move(*region), *how, {}});
        return commit(state, part->name, std::move(next), answer, change, {std::format("{}/steps/{}", part->name, step + 1)});
    }
    std::size_t at = step;
    if (request["step"]) {
        const auto asked = step_asked(*part, request, answer);
        if (!asked) return;
        if (!std::holds_alternative<shape::Sketch>(next.steps[*asked].drawn)) return wrong(answer, std::format("step {} is a region: draw into a sketch step, or leave `step` out", *asked + 1));
        at = *asked;
    } else {
        next.steps.push_back({shape::Sketch{}, *how, {}});
    }
    std::set<std::string> taken = names_taken(next);
    if (const auto name = request["name"].text(); name && (name->empty() || name->contains('/') || name->contains('.') || *name == "top" || *name == "bottom"))
        return wrong(answer, "`name` is a word with no `/` or `.`, not `top` or `bottom`");
    Drawing drawing{next, std::get<shape::Sketch>(next.steps[at].drawn), std::move(taken), {}};
    std::string why;
    if (shape_kind == "rectangle") why = rectangle(drawing, request);
    else if (shape_kind == "disc") why = disc(drawing, request, (request["step"] ? next.steps[at].how : *how) == geom::Combine::subtract);
    else if (shape_kind == "slot") why = slot(drawing, request);
    else if (shape_kind == "polygon") why = polygon(drawing, request);
    else if (shape_kind == "elements") why = elements(drawing, request);
    else why = "`shape` is rectangle, disc, slot, polygon, path or elements";
    if (!why.empty()) return wrong(answer, why);
    std::vector<std::string> added;
    for (const shape::Id id : drawing.made) added.push_back(std::format("{}/steps/{}/{}", part->name, at + 1, id));
    commit(state, part->name, std::move(next), answer, change, added);
}

void constrain(Files& state, const Request& request, Answer& answer, const Change& change) {
    const Loaded* part = part_asked(state, request, answer);
    if (!part) return;
    const auto step = step_asked(*part, request, answer);
    if (!step) return;
    shape::Steps next = *part->steps;
    shape::Sketch* sketch = sketch_of(next, *step, answer);
    if (!sketch) return;
    if (const auto number = request["constraint"].integer()) {
        const auto found = std::ranges::find(sketch->constraints, static_cast<shape::Id>(*number), &shape::Constraint::id);
        if (found == sketch->constraints.end()) return absent(answer, std::format("step {} has no constraint {}", *step + 1, *number));
        const auto value = value_in(request["value"]);
        if (!value) return wrong(answer, value.error());
        if (found->relation != shape::Relation::distance && found->relation != shape::Relation::radius && found->relation != shape::Relation::angle)
            return wrong(answer, std::format("constraint {} is {}: it has no value", *number, shape::name_of(found->relation)));
        found->value = *value;
        if (!value->parameter.empty() && !std::ranges::contains(next.parameters, value->parameter, &shape::Parameter::name)) return wrong(answer, std::format("there is no parameter `{}`: set it with part.set", value->parameter));
        return commit(state, part->name, std::move(next), answer, change);
    }
    const std::string relation = request["relation"].text().value_or("");
    std::optional<shape::Relation> found;
    for (int each = 0; each <= static_cast<int>(shape::Relation::fixed); ++each)
        if (shape::name_of(static_cast<shape::Relation>(each)) == relation) found = static_cast<shape::Relation>(each);
    if (!found) return wrong(answer, "give a `relation` (coincident, horizontal, vertical, parallel, equal, tangent, distance, radius, angle, fixed) and `of`, or a `constraint` and its new `value`");
    const auto of = request["of"].items();
    if (of.empty() || of.size() > 2) return wrong(answer, "`of` names one or two elements, by number or name");
    std::array<shape::Id, 2> elements_of{};
    for (std::size_t at = 0; at < of.size(); ++at) {
        const auto id = element_named(next.steps[*step], *sketch, of[at]);
        if (!id) return absent(answer, std::format("step {} has no element `{}`: part.read lists them", *step + 1, of[at].dump()));
        elements_of[at] = *id;
    }
    const bool valued = *found == shape::Relation::distance || *found == shape::Relation::radius || *found == shape::Relation::angle;
    shape::Id made = 0;
    if (valued) {
        const auto value = value_in(request["value"]);
        if (!value) return wrong(answer, value.error());
        made = sketch->dimension(*found, *value, elements_of[0], elements_of[1]);
    } else {
        made = sketch->constrain(*found, elements_of[0], elements_of[1]);
    }
    commit(state, part->name, std::move(next), answer, change, {std::format("{}/steps/{}/{}", part->name, *step + 1, made)});
}

void set(Files& state, const Request& request, Answer& answer, const Change& change) {
    const Loaded* part = part_asked(state, request, answer);
    if (!part) return;
    shape::Steps next = *part->steps;
    const std::string name = request["parameter"].text().value_or("");
    if (!word(name)) return wrong(answer, "`parameter` is a name of letters, digits, `-` and `_`");
    const auto node = request["value"];
    if (node && node.is_null()) {
        std::erase_if(next.parameters, [&](const shape::Parameter& each) { return each.name == name; });
        bool named = next.thickness.parameter == name;
        for (const shape::Step& step : next.steps)
            if (const auto* sketch = std::get_if<shape::Sketch>(&step.drawn))
                named = named || std::ranges::any_of(sketch->constraints, [&](const shape::Constraint& each) { return each.value.parameter == name; });
        if (named) return wrong(answer, std::format("`{}` is named by a dimension or the thickness: give those a number first", name));
    } else {
        const auto value = node.number();
        if (!value || !std::isfinite(*value)) return wrong(answer, "`value` is a number, or null to take the parameter away");
        next.set(name, *value);
    }
    commit(state, part->name, std::move(next), answer, change);
}

void thickness(Files& state, const Request& request, Answer& answer, const Change& change) {
    const Loaded* part = part_asked(state, request, answer);
    if (!part) return;
    shape::Steps next = *part->steps;
    const auto value = value_in(request["thickness"]);
    if (!value || (value->parameter.empty() && value->number < 0)) return wrong(answer, "`thickness` is 0 or more, or a parameter's name");
    if (!value->parameter.empty() && !std::ranges::contains(next.parameters, value->parameter, &shape::Parameter::name)) return wrong(answer, std::format("there is no parameter `{}`: set it with part.set", value->parameter));
    next.thickness = *value;
    commit(state, part->name, std::move(next), answer, change);
}

void step_changed(Files& state, const Request& request, Answer& answer, const Change& change) {
    const Loaded* part = part_asked(state, request, answer);
    if (!part) return;
    const auto step = step_asked(*part, request, answer);
    if (!step) return;
    shape::Steps next = *part->steps;
    shape::Step& changed = next.steps[*step];
    if (request["remove"].boolean().value_or(false)) {
        next.steps.erase(next.steps.begin() + static_cast<std::ptrdiff_t>(*step));
    } else {
        if (const auto how = request["how"].text()) {
            const auto found = geom::combine_named(*how);
            if (!found) return wrong(answer, "`how` is unite, subtract, intersect or exclude");
            changed.how = *found;
        }
        if (const auto name = request["name"].text()) {
            if (name->contains('/') || name->contains('.')) return wrong(answer, "a step's `name` has no `/` or `.`");
            changed.name = std::string(*name);
        }
    }
    commit(state, part->name, std::move(next), answer, change);
}

void edit(Files& state, const Request& request, Answer& answer, const Change& change) {
    const Loaded* part = part_asked(state, request, answer);
    if (!part) return;
    const auto step = step_asked(*part, request, answer);
    if (!step) return;
    shape::Steps next = *part->steps;
    shape::Sketch* sketch = sketch_of(next, *step, answer);
    if (!sketch) return;
    const auto number = request["element"].integer();
    shape::Element* element = number && *number > 0 ? sketch->element(static_cast<shape::Id>(*number)) : nullptr;
    if (!element) return absent(answer, std::format("step {} has no element {}: part.read lists them", *step + 1, number.value_or(0)));
    if (const auto name = request["name"].text()) {
        if (name->contains('/') || name->contains('.') || *name == "top" || *name == "bottom") return wrong(answer, "a `name` has no `/` or `.`, and is not `top` or `bottom`");
        if (*name != element->name && names_taken(next).contains(std::string(*name))) return wrong(answer, std::format("`{}` is another face's name: a face is found by its own", *name));
        element->name = std::string(*name);
    }
    if (const auto way = request["clockwise"].boolean()) {
        if (element->kind != shape::Kind::arc) return wrong(answer, "`clockwise` is an arc's");
        element->clockwise = *way;
    }
    if (const auto to = request["to"]) {
        if (element->kind == shape::Kind::circle) {
            const auto radius = to.number();
            if (!radius || !(*radius > 0)) return wrong(answer, "a circle's `to` is its radius, above 0");
            element->radius = *radius;
        } else if (element->kind == shape::Kind::point) {
            const auto where = place_in(to);
            if (!where) return wrong(answer, "a point's `to` is [x, y]");
            // Dragged from where everything is now: the point goes to the place asked where the constraints let it go there
            // (tried with it held), else as near as they let it, and the places it ends at are written.
            if (*step < part->sketches.size() && part->sketches[*step]) placed(*sketch, part->sketches[*step]->sketch);
            element->at = *where;
            shape::Sketch held = dimensioned(next, *sketch);
            held.constrain(shape::Relation::fixed, element->id);
            auto answered = shape::solve(held);
            if (!answered) answered = shape::solve(dimensioned(next, *sketch));
            if (!answered) return unsolved(answer, part->name, *step + 1, answered.error());
            placed(*sketch, answered->sketch);
        } else {
            return wrong(answer, "`to` moves a point or sizes a circle: move a line's or an arc's points");
        }
    }
    commit(state, part->name, std::move(next), answer, change);
}

void remove(Files& state, const Request& request, Answer& answer, const Change& change) {
    const std::string at = request["at"].text().value_or("");
    std::vector<std::string> words;
    for (const auto each : std::views::split(at, '/')) words.emplace_back(each.begin(), each.end());
    if (words.size() == 2 && at.starts_with(made_directory)) {
        const std::filesystem::path file = state.project / fs::from_utf8(at);
        std::error_code error;
        if (!meng::agent::documents::below(at) || !std::filesystem::is_regular_file(file, error)) return absent(answer, std::format("there is no file `{}`", at));
        if (!std::filesystem::remove(file, error)) return answer.fail(openas::error_code::failed, std::format("{}: {}", at, error.message()));
        answer.changed(at, {}, "remove");
        return done(answer, {{"removed", at}});
    }
    const auto found = words.empty() ? state.parts.end() : state.parts.find(words[0]);
    if (found == state.parts.end()) return absent(answer, std::format("`{}` names no part", at));
    const Loaded& part = found->second;
    if (words.size() == 1) {
        const Json undo = put_back(part.name, part.text, nullptr);
        std::error_code error;
        if (!std::filesystem::remove(state.project / fs::from_utf8(part.file), error)) return answer.fail(openas::error_code::failed, std::format("{}: {}", part.file, error.message()));
        answer.changed(part.name, {}, "remove");
        answer.undo(undo.dump());
        refresh(state);
        return done(answer, {{"removed", at}, {"undo", undo}});
    }
    if (!part.steps) return wrong(answer, std::format("`{}` does not read: {}", part.name, part.wrong));
    shape::Steps next = *part.steps;
    Change told = change;
    told.verb = "remove";
    const auto number = [](std::string_view text) {
        std::uint32_t out = 0;
        const auto read = std::from_chars(text.data(), text.data() + text.size(), out);
        return read.ec == std::errc{} && read.ptr == text.data() + text.size() ? out : 0;
    };
    if (words.size() == 3 && words[1] == "parameters") {
        if (std::erase_if(next.parameters, [&](const shape::Parameter& each) { return each.name == words[2]; }) == 0) return absent(answer, std::format("there is no `{}`", at));
    } else if (words.size() >= 3 && words[1] == "steps") {
        const std::uint32_t step = number(words[2]);
        if (step < 1 || step > next.steps.size()) return absent(answer, std::format("there is no `{}`", at));
        if (words.size() == 3) {
            next.steps.erase(next.steps.begin() + (step - 1));
        } else {
            auto* sketch = std::get_if<shape::Sketch>(&next.steps[step - 1].drawn);
            const shape::Id id = number(words[3]);
            if (!sketch || !id) return absent(answer, std::format("there is no `{}`", at));
            if (std::erase_if(sketch->constraints, [&](const shape::Constraint& each) { return each.id == id; }) == 0) {
                if (!sketch->element(id)) return absent(answer, std::format("there is no `{}`", at));
                // The element, what is made of it, and what holds any of those.
                std::set<shape::Id> gone{id};
                for (const shape::Element& element : sketch->elements)
                    if (element.kind != shape::Kind::point && std::ranges::contains(element.of, id)) gone.insert(element.id);
                // Every node that goes is told: the one asked first, then what stood on it.
                const auto went = [&](shape::Id each) { told.gone.push_back(std::format("{}/steps/{}/{}", part.name, step, each)); };
                std::erase_if(sketch->elements, [&](const shape::Element& each) {
                    if (!gone.contains(each.id)) return false;
                    if (each.id != id) went(each.id);
                    return true;
                });
                std::erase_if(sketch->constraints, [&](const shape::Constraint& each) {
                    if (!gone.contains(each.of[0]) && !gone.contains(each.of[1])) return false;
                    went(each.id);
                    return true;
                });
            }
        }
    } else {
        return wrong(answer, std::format("`{}`: a part, `<part>/parameters/<name>`, `<part>/steps/<n>`, `<part>/steps/<n>/<number>` or `out/<file>`", at));
    }
    commit(state, part.name, std::move(next), answer, told);
}

void measure(Files& state, const Request& request, Answer& answer) {
    const Loaded* part = part_asked(state, request, answer);
    if (!part) return;
    if (!part->made) return wrong(answer, std::format("`{}` has no outline yet: {}", part->name, part->incomplete));
    const shape::Evaluated& made = *part->made;
    Json out{{"part", part->name}, {"area", shape::area(made)}, {"volume", shape::volume(made)}, {"thickness", made.thickness}};
    const auto centre = shape::centroid(made);
    out["centroid"] = Json::array({centre.x, centre.y, centre.z});
    const std::vector<std::string> faces = faces_of(*part);
    const auto known = [&](const std::string& face) {
        if (std::ranges::contains(faces, face)) return true;
        std::string there;
        for (const std::string& each : faces) there += std::format("{}{}", there.empty() ? "" : ", ", each);
        absent(answer, std::format("there is no face `{}`: there are {}", face, there));
        return false;
    };
    if (const auto face = request["face"].text()) {
        const std::string one(*face);
        if (!known(one)) return;
        out["face"] = face_json(*part, one);
        if (const auto to = request["to"].text()) {
            const std::string other(*to);
            if (!known(other)) return;
            const auto between = shape::distance(made, one, other);
            if (!between) return wrong(answer, between.error());
            out["distance"] = between->length;
            out["ends"] = Json::array({place(between->one), place(between->other)});
            const auto first = shape::middle(made, one), second = shape::middle(made, other);
            if (first && second) out["between_middles"] = std::hypot(second->x - first->x, second->y - first->y);
        }
    }
    done(answer, out);
}

void exported(Files& state, const Request& request, Answer& answer) {
    const Loaded* part = part_asked(state, request, answer);
    if (!part) return;
    if (!part->made) return wrong(answer, std::format("`{}` has no outline yet: {}", part->name, part->incomplete));
    const std::string format = request["format"].text().value_or("");
    const double within = request["within"].number().value_or(0.01);
    if (!(within > 0)) return wrong(answer, "`within` is above 0, mm");
    std::string bytes;
    if (format == "stl") {
        const auto made = shape::stl(*part->made, within);
        if (!made) return wrong(answer, made.error());
        bytes.assign(reinterpret_cast<const char*>(made->data()), made->size());
    } else if (format == "svg") {
        bytes = shape::svg(part->made->region);
    } else if (format == "dxf") {
        bytes = shape::dxf(part->made->region, within);
    } else {
        return wrong(answer, "`format` is stl, svg or dxf");
    }
    // Never over another file: the same name when it holds these very bytes, else the next number.
    std::string name = std::format("{}.{}", part->name, format);
    for (int count = 2;; ++count) {
        std::error_code error;
        const std::filesystem::path file = state.project / fs::from_utf8(made_directory) / fs::from_utf8(name);
        if (!std::filesystem::exists(file, error)) break;
        if (const auto there = fs::read(file); there && *there == bytes) return done(answer, {{"file", std::string(made_directory) + name}, {"bytes", bytes.size()}, {"unchanged", true}});
        name = std::format("{}-{}.{}", part->name, count, format);
    }
    const std::string file = std::string(made_directory) + name;
    if (const auto written = write_file(state.project / fs::from_utf8(file), bytes); !written) return answer.fail(openas::error_code::failed, written.error());
    const Json undo{{"op", "part.remove"}, {"at", file}};
    answer.changed(file, {}, "insert");
    answer.undo(undo.dump());
    done(answer, {{"file", file}, {"bytes", bytes.size()}, {"undo", undo}});
}

void put(Files& state, const Request& request, Answer& answer) {
    const std::string name = request["part"].text().value_or("");
    if (!word(name)) return wrong(answer, "`part` is a name of letters, digits, `-` and `_`");
    const auto found = state.parts.find(name);
    const bool there = found != state.parts.end();
    const std::string file = there ? found->second.file : std::format("{}{}{}", data_directory, name, file_suffix);
    const Json now = there ? Json(found->second.text) : Json();
    const auto document = request["document"], was = request["was"];
    if (!document || (!document.is_null() && !document.text())) return wrong(answer, "`document` is a part@1 file's text, or null");
    if (was && !was.is_null() && !was.text()) return wrong(answer, "`was` is the text `document` is in place of, or null where there was none");
    std::optional<std::string> text;
    if (!document.is_null()) text = document.text();
    // Taken back after others wrote: what they wrote stays, and where that is the same place nothing is taken back.
    const Json left = was && !was.is_null() ? Json(*was.text()) : Json();
    if (was && left != now) {
        const auto stale = [&](std::string_view why) {
            answer.fail(openas::error_code::stale, std::format("{}; nothing changed", why), openas::exit_code::failed,
                        Json::array({{{"why", "read the part as it is"}, {"request", {{"op", "part.read"}, {"part", name}}}}}).dump());
        };
        if (now.is_null() || left.is_null() || !text) return stale(std::format("`{}` {} since", name, there ? "changed" : "was taken away"));
        auto merged = taken_back(file, now.get_ref<const std::string&>(), left.get_ref<const std::string&>(), *text);
        if (!merged) return stale(merged.error());
        text = std::move(*merged);
    }
    if (!text) {
        if (!there) return done(answer, {{"part", name}});
        std::error_code error;
        if (!std::filesystem::remove(state.project / fs::from_utf8(file), error)) return answer.fail(openas::error_code::failed, std::format("{}: {}", file, error.message()));
    } else {
        const auto read = read_part(*text, file);
        if (!read) return wrong(answer, told(read.error()));
        for (std::size_t at = 0; at < read->steps.size(); ++at)
            if (const auto* sketch = std::get_if<shape::Sketch>(&read->steps[at].drawn))
                if (const auto solved = shape::solve(dimensioned(*read, *sketch)); !solved) return unsolved(answer, name, at + 1, solved.error());
        if (const auto written = write_file(state.project / fs::from_utf8(file), *text); !written) return answer.fail(openas::error_code::failed, written.error());
    }
    const Json undo = put_back(name, now, text ? Json(*text) : Json());
    refresh(state);
    Json out = state.parts.contains(name) ? summary(state.parts.at(name)) : Json{{"part", name}};
    out["undo"] = undo;
    answer.changed(name, {}, "set");
    answer.undo(undo.dump());
    done(answer, out);
}

}  // namespace

Parts::Parts(std::filesystem::path project) : state_(std::make_unique<Files>()) {
    state_->project = std::move(project);
    refresh(*state_);
}
Parts::Parts(std::unique_ptr<Files> state) : state_(std::move(state)) {}
Parts::~Parts() = default;

void Parts::refresh_for_reading() { refresh(*state_); }

std::span<const meng::agent::control::CatalogEntry> Parts::operations() const noexcept { return catalog; }
std::string_view Parts::listing() const noexcept { return part::listing; }
meng::agent::control::Guide Parts::guide() const noexcept { return part::guide; }

std::vector<meng::agent::Term> Parts::terms() const {
    std::vector<meng::agent::Term> out;
    for (const auto& [name, part] : state_->parts) {
        out.push_back({"part", name, part.file, Json{{"op", "part.read"}, {"part", name}}.dump()});
        for (const std::string& face : faces_of(part)) out.push_back({"face", face, std::format("a face of {}", name), Json{{"op", "part.measure"}, {"part", name}, {"face", face}}.dump()});
    }
    return out;
}

std::uint64_t Parts::state_hash() const {
    mlibs::hash::Fnv1a hash;
    for (const auto& [name, part] : state_->parts) hash.str(part.file).str(part.text);
    return hash.value();
}

void Parts::operate(std::string_view operation, const Request& request, Answer& answer) {
    refresh(*state_);
    if (operation == "part.list") {
        Json out = Json::array();
        for (const auto& [name, part] : state_->parts) {
            Json one{{"part", name}, {"file", part.file}};
            if (!part.steps) one["problems"] = part.wrong;
            else if (!part.made) one["incomplete"] = part.incomplete;
            else one["faces"] = faces_of(part), one["thickness"] = part.made->thickness;
            out.push_back(std::move(one));
        }
        return done(answer, {{"parts", std::move(out)}});
    }
    if (operation == "part.read") {
        const auto found = state_->parts.find(std::string(request["part"].text().value_or("")));
        if (found == state_->parts.end()) return absent(answer, "there is no such part: part.list gives them");
        return done(answer, read_json(found->second));
    }
    Change change;
    if (const auto where = place_of(request)) {
        change.address = where->address, change.property = where->property;
        for (const std::string_view value : {"value", "thickness", "to", "how", "name", "clockwise"})
            if (const auto node = request[value]; node && !change.property.empty()) change.value = node.dump();
    }
    if (operation == "part.make") return make(*state_, request, answer, change);
    if (operation == "part.draw") return draw(*state_, request, answer, change);
    if (operation == "part.constrain") return constrain(*state_, request, answer, change);
    if (operation == "part.set") return set(*state_, request, answer, change);
    if (operation == "part.thickness") return thickness(*state_, request, answer, change);
    if (operation == "part.step") return step_changed(*state_, request, answer, change);
    if (operation == "part.edit") return edit(*state_, request, answer, change);
    if (operation == "part.remove") return remove(*state_, request, answer, change);
    if (operation == "part.measure") return measure(*state_, request, answer);
    if (operation == "part.export") return exported(*state_, request, answer);
    if (operation == "part.put") return put(*state_, request, answer);
    absent(answer, std::format("`{}` is not one of the part operations", operation));
}

std::map<std::string, std::string> Parts::texts() {
    refresh(*state_);
    std::map<std::string, std::string> out;
    for (const auto& [name, part] : state_->parts) out.emplace(part.file, part.text);
    return out;
}

std::expected<std::string, std::string> Parts::apply(const std::map<std::string, std::string>& texts, Reason) {
    refresh(*state_);
    for (const auto& [file, text] : texts) {
        if (!file.ends_with(file_suffix) || !meng::agent::documents::below(file)) return std::unexpected(std::format("`{}` is no part's file", file));
        if (const auto read = read_part(text, file); !read) return std::unexpected(told(read.error()));
    }
    const std::map<std::string, std::string> now = this->texts();
    Json changed = Json::array();
    for (const auto& [file, text] : texts) {
        const auto there = now.find(file);
        if (there != now.end() && there->second == text) continue;
        if (const auto written = write_file(state_->project / fs::from_utf8(file), text); !written) return std::unexpected(written.error());
        changed.push_back(file);
    }
    for (const auto& [file, text] : now)
        if (!texts.contains(file)) {
            std::error_code error;
            if (!std::filesystem::remove(state_->project / fs::from_utf8(file), error) && error) return std::unexpected(std::format("{}: {}", file, error.message()));
            changed.push_back(file);
        }
    refresh(*state_);
    return Json{{"changed", std::move(changed)}}.dump();
}

std::string Parts::state() { return std::format("{:016x}", state_hash()); }

std::expected<std::unique_ptr<meng::agent::Design>, std::string> Parts::version(const std::map<std::string, std::string>& given) {
    std::map<std::string, std::string> files = texts();
    for (const auto& [file, text] : given) {
        if (!file.ends_with(file_suffix)) return std::unexpected(std::format("`{}` is no part's file", file));
        if (text.empty()) files.erase(file);
        else files[file] = text;
    }
    auto state = std::make_unique<Files>();
    state->parts = parts_of(files, nullptr);
    for (const auto& [name, part] : state->parts)
        if (!part.steps) return std::unexpected(part.wrong);
    return std::unique_ptr<meng::agent::Design>(new Parts(std::move(state)));
}

}  // namespace mstudio::part
