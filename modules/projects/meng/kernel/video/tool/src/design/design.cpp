// meng.video.tool.design — see design.cppm.
module meng.video.tool.design;

import std;
import openas;
import meng.audio;
import meng.audio.design;
import mlibs.hash;
import mlibs.image;
import mlibs.json;
import mlibs.signal;

namespace meng::video::tool::design {

namespace {

namespace agent = meng::agent;
namespace code = meng::agent::documents::code;
namespace vid = meng::video;
using Export = mlibs::ts::Export;
using Node = mlibs::json::Node;

// A film's lists and its music: the node's segment in an address, where it is in the film's value, its kind, and its
// items' kind ("": one node, no list). One table, read both ways. The cues last: what an editor adds most.
struct List {
    std::string_view segment, pointer, kind, item;
};
constexpr std::array<List, 5> lists{{{"music", "/audio/music", "music", ""},
                                     {"cut", "/from/cut", "cut", "shot"},
                                     {"laid", "/audio/laid", "pieces", "piece"},
                                     {"effects", "/audio/effects", "effects", "effect"},
                                     {"cues", "/audio/cues", "cues", "cue"}}};

// A node: its film, the pointer of its value and its kind ("film": the export itself).
struct At {
    const Export* one = nullptr;
    std::string pointer, kind;
    std::shared_ptr<const mlibs::json::Document> data;
    [[nodiscard]] Node value() const { return data->root().at(pointer); }
};

std::expected<std::shared_ptr<const mlibs::json::Document>, std::string> read(const Export& one) {
    if (!one.problem.empty()) return std::unexpected(std::format("{}: {}", one.address, one.problem));
    auto document = mlibs::json::Document::parse(one.data.json, one.address);
    if (!document) return std::unexpected(document.error().text());
    return std::make_shared<const mlibs::json::Document>(std::move(*document));
}

const Export* first_film(const code::Project::Now& in) {
    const auto found = std::ranges::find(in.contents.exports, std::string_view("video"), [](const Export& one) { return std::string_view(one.data.kind); });
    return found == in.contents.exports.end() ? nullptr : &*found;
}

std::expected<At, std::string> at_of(code::Project& project, std::string_view address) {
    const code::Project::Now* in = project.now();
    if (!in) return std::unexpected(std::string("this directory is no project with content made in code"));
    const Export* best = nullptr;
    for (const auto& one : in->contents.exports)
        if (one.data.kind == "video" && (address == one.address || (address.starts_with(one.address) && address.size() > one.address.size() && address[one.address.size()] == '/')))
            if (!best || one.address.size() > best->address.size()) best = &one;
    const auto missing = [&] { return std::unexpected(std::format("no node `{}` here (ask `tree`)", address)); };
    if (!best) return missing();
    auto data = read(*best);
    if (!data) return std::unexpected(data.error());
    At found{.one = best, .pointer = {}, .kind = "film", .data = *data};
    if (address.size() == best->address.size()) return found;
    const std::string_view rest = address.substr(best->address.size() + 1);
    const std::size_t slash = rest.find('/');
    const auto list = std::ranges::find(lists, rest.substr(0, slash), &List::segment);
    const bool item = slash != std::string_view::npos;
    if (list == lists.end() || (item && list->item.empty())) return missing();
    found.pointer = std::string(list->pointer);
    found.kind = std::string(item ? list->item : list->kind);
    if (item) found.pointer += "/" + std::string(rest.substr(slash + 1));
    if (const Node value = found.value(); !value || (item || list->item.empty() ? !value.is_object() : !value.is_array())) return missing();
    return found;
}

std::string address_of(const Export& one, std::string_view segment, std::size_t index) { return std::format("{}/{}/{}", one.address, segment, index); }

// The film a node is in (of films one inside another, the nearest); none named, the first. Its value is not read.
std::expected<const Export*, std::string> film_of(const code::Project::Now& in, std::string_view of) {
    if (of.empty()) {
        if (const Export* first = first_film(in)) return first;
        return std::unexpected(std::string("this project has no film"));
    }
    const Export* best = nullptr;
    for (const Export& one : in.contents.exports)
        if (one.data.kind == "video" && of.starts_with(one.address) && (of.size() == one.address.size() || of[one.address.size()] == '/'))
            if (!best || one.address.size() > best->address.size()) best = &one;
    if (!best) return std::unexpected(std::format("no node `{}` here (ask `tree`)", of));
    return best;
}

// The node and property a pointer of a film's value is.
agent::Design::Place node_at(const Export& one, std::string_view pointer) {
    for (const List& list : lists) {
        if (!pointer.starts_with(list.pointer) || (pointer.size() > list.pointer.size() && pointer[list.pointer.size()] != '/')) continue;
        std::string_view rest = pointer.size() > list.pointer.size() ? pointer.substr(list.pointer.size() + 1) : std::string_view();
        std::string address = std::format("{}/{}", one.address, list.segment);
        if (!list.item.empty() && !rest.empty()) {
            const std::size_t slash = rest.find('/');
            address += "/" + std::string(rest.substr(0, slash));
            rest = slash == std::string_view::npos ? std::string_view() : rest.substr(slash + 1);
        }
        return {.address = std::move(address), .property = std::string(rest.substr(0, rest.find('/'))), .reach = {}};
    }
    return {.address = one.address, .property = pointer.empty() ? std::string() : std::string(pointer.substr(1)), .reach = {}};
}

std::optional<std::string> refused(const Export& one) {
    const auto film = vid::read_description(one.data.snapshot(), one.address);
    if (!film) return film.error().front().text();
    return std::nullopt;
}

// What a film's held content at `pointer` is, by its export's address ("": not held).
std::string held_at(const Export& one, std::string_view pointer) {
    const auto found = std::ranges::find(one.held, pointer, &mlibs::ts::Held::pointer);
    return found == one.held.end() ? std::string() : found->address;
}

double frames_a_second(const vid::Description& film) { return static_cast<double>(film.fps.num) / static_cast<double>(film.fps.den); }

// A shot's name: what it shows of the project's, by its export's name; else the file or content it says.
std::string shot_name(const Export& film, std::size_t index, const Node& shot) {
    const std::string pointer = std::format("/from/cut/{}/", index);
    for (const mlibs::ts::Held& held : film.held)
        if (held.pointer.starts_with(pointer)) return meng::agent::documents::called(held.address);
    for (const auto& [name, member] : shot.members())
        if (member.is_string()) return std::string(*member.text());
    return "shot";
}

// The address of the project's animation a shot of a film plays (`at`: where the film writes it): empty, it plays none.
std::string played(const code::Project::Now& in, const Export& film, std::string_view at) {
    for (const mlibs::ts::Held& held : film.held) {
        if (!held.pointer.starts_with(at)) continue;
        const auto one = std::ranges::find(in.contents.exports, held.address, &Export::address);
        if (one != in.contents.exports.end() && one->data.kind == "animation") return held.address;
    }
    return {};
}

// The film's frame at a moment of it.
std::int64_t frame_at(const vid::Description& film, double time) {
    return std::clamp<std::int64_t>(static_cast<std::int64_t>(std::floor(time * frames_a_second(film) + 1e-6)), 0, std::max<std::int64_t>(0, film.frames - 1));
}

// The shots seen at a frame of a film.
std::vector<Moment::Shot> shots_of(const code::Project::Now& in, const Export& film, const vid::Description& d, std::int64_t frame) {
    std::vector<Moment::Shot> out;
    const double fps = frames_a_second(d);
    if (d.from == vid::FramesFrom::cut) {
        for (const vid::SeenShot& one : vid::shots_at(d, frame)) {
            const vid::Shot& shot = d.cut[one.shot];
            out.push_back({.address = shot.with.empty() ? played(in, film, std::format("/from/cut/{}/", one.shot)) : std::string(), .time = static_cast<double>(one.frame) / fps, .share = one.share});
        }
    } else if (d.from == vid::FramesFrom::source) {
        out.push_back({.address = d.with.empty() ? played(in, film, "/from/") : std::string(), .time = static_cast<double>(frame) / fps});
    }
    return out;
}

// The film's picture made of its shots as who holds them draws them: none, one of them is not borrowed.
std::optional<std::expected<agent::Picture, std::string>> of_shots(const Borrowed& borrowed, std::span<const Moment::Shot> shots, const vid::Description& d, const agent::PreviewAsk& asked) {
    if (!borrowed || shots.empty() || std::ranges::any_of(shots, [](const Moment::Shot& one) { return one.address.empty(); })) return std::nullopt;
    const auto width = static_cast<std::uint32_t>(d.width), height = static_cast<std::uint32_t>(d.height);
    const auto view = [](const agent::Picture& picture) {
        return mlibs::image::View{reinterpret_cast<const std::uint8_t*>(picture.bytes.data()), static_cast<std::int32_t>(picture.width), static_cast<std::int32_t>(picture.height),
                                  static_cast<std::int32_t>(picture.width) * 4, mlibs::image::Alpha::premultiplied};
    };
    std::optional<agent::Picture> out;
    for (const Moment::Shot& shot : shots) {
        auto drawn = borrowed(shot.address, shot.time, width, height, asked);
        if (!drawn) return std::nullopt;
        if (!*drawn) return std::unexpected(drawn->error());
        if (!out) {
            out = std::move(**drawn);
            continue;
        }
        vid::dissolved(view(*out), view(**drawn), shot.share, std::span(reinterpret_cast<std::uint8_t*>(out->bytes.data()), out->bytes.size()));
        out->sharp = out->sharp || (*drawn)->sharp;
    }
    return std::move(*out);
}

std::string set_request(std::string_view node, std::string_view property) {
    return std::format(R"({{"op":"film.set","node":{},"property":{},"value":{{"$value":{{}}}}}})", agent::json_text(node), agent::json_text(property));
}

// The names of a film's bank, its sounds' lengths.
std::map<std::string, double> bank_of(const vid::Description& film) {
    std::map<std::string, double> out;
    if (!vid::is_content(film.sounds)) return out;
    if (const auto bank = meng::audio::read_sounds(vid::content_snapshot("sound", film.sounds), "sounds"))
        for (const auto& one : *bank) out.emplace(one.name, one.length());
    return out;
}

// A shot's length and size as its source says them, remembered for content (the same content, the same answer): a
// film's description is read at every change, and only a shot that changed is opened again.
void remember_extents(tool::Sources& sources) {
    for (auto& [kind, source] : sources.kinds) {
        if (!source.extent) continue;
        source.extent = [asked = source.extent, known = std::make_shared<std::map<std::uint64_t, tool::Source::Extent>>()](
                            const vid::Description& shot, const std::filesystem::path& base) -> std::expected<tool::Source::Extent, tool::Source::Refused> {
            if (!vid::is_content(shot.source)) return asked(shot, base);  // a file may change under its name
            mlibs::hash::Fnv1a hash;
            hash.str(shot.source).str(shot.with);
            if (const auto found = known->find(hash.value()); found != known->end()) return found->second;
            auto extent = asked(shot, base);
            if (extent) known->emplace(hash.value(), *extent);
            return extent;
        };
    }
}

}  // namespace

void reads(code::Project& project) {
    if (project.reader("video")) return;
    project.reads({.kind = "video", .subject = "film", .node = node_at, .refused = refused});
}

// The preview's frames, kept while the film is the same.
struct Films::Held {
    Borrowed borrowed;
    tool::Sources sources;  // `Sources` alone is the base class here; a moment at a time, none reads ahead
    std::string opened;  // what `frames` were opened for
    std::unique_ptr<vid::FrameSource> frames;

    // A film's description as it is drawn: each shot's length known.
    [[nodiscard]] std::expected<vid::Description, std::string> description(const code::Project& project, const Export& one) const {
        return film_description(one.data.snapshot(), one.address, project.directory(), sources);
    }
    // The same, as of what the project holds: what a picture of the film is made of is asked at every step of its moment.
    std::string described_of;
    vid::Description described;
    [[nodiscard]] std::expected<const vid::Description*, std::string> seen_of(const code::Project& project, const Export& one) {
        const std::string key = std::format("{} {}", one.address, project.revision());
        if (described_of != key) {
            auto made = description(project, one);
            if (!made) return std::unexpected(made.error());
            described = std::move(*made), described_of = key;
        }
        return &described;
    }
};

Films::Films(std::shared_ptr<code::Project> project, tool::Sources sources, bool keeps)
    : agent::Carded<agent::DesignSubject>({.name = "film",
                                           .interface_name = "meng.film@0.1",
                                           .capabilities = {.observation = true, .control = true, .time = true},
                                           .operations = catalog::catalog,
                                           .listing = catalog::listing,
                                           .guide = catalog::guide}),
      project_(std::move(project)), keeps_(keeps), held_(std::make_unique<Held>()) {
    held_->sources = std::move(sources);
    for (auto& [kind, source] : held_->sources.kinds) source.ahead = false;
    remember_extents(held_->sources);
    reads(*project_);
}
Films::~Films() = default;

void Films::borrows(Borrowed shots) { held_->borrowed = std::move(shots); }

std::expected<Moment, std::string> Films::seen(std::string_view of, double time) {
    const code::Project::Now* in = project_->now();
    if (!in) return std::unexpected(std::string("this directory is no project with content made in code"));
    const auto film = film_of(*in, of);
    if (!film) return std::unexpected(film.error());
    const auto held = held_->seen_of(*project_, **film);
    if (!held) return std::unexpected(held.error());
    const vid::Description& d = **held;
    return Moment{.shots = shots_of(*in, **film, d, frame_at(d, time)), .width = static_cast<std::uint32_t>(d.width), .height = static_cast<std::uint32_t>(d.height)};
}

std::optional<agent::Design::Place> Films::place_of(const agent::Request& request) const { return code::place_of(*project_, "film", request); }
std::optional<std::vector<Films::Reached>> Films::places_of(const agent::Request& request) { return code::places_of(*project_, "film", request); }

void Films::operate(std::string_view operation, const agent::Request& request, agent::Answer& answer) {
    if (operation == "film.listen") return listen(request, answer);
    code::edit(*project_, "film", "film", request, answer, [this](std::string_view node) -> std::expected<code::Written, std::string> {
        auto found = at_of(*project_, node);
        if (!found) return std::unexpected(found.error());
        return code::Written{found->one->address, found->pointer};
    });
}

void Films::listen(const agent::Request& request, agent::Answer& answer) {
    const auto next = std::format("[{}]", agent::way_out("the films here", R"({"op":"tree","subject":"film"})"));
    const auto refuse = [&](std::string_view code, const std::string& why) { answer.fail(code, why, openas::exit_code::failed, next); };
    const code::Project::Now* in = project_->now();
    if (!in) return refuse(openas::error_code::failed, "this directory is no project with content made in code");
    const Export* film = nullptr;
    if (const auto node = request["node"].text(); node && !node->empty()) {
        const auto found = at_of(*project_, *node);
        if (!found) return refuse(openas::error_code::not_found, found.error());
        if (found->kind != "film") return refuse(openas::error_code::invalid_argument, std::format("`{}` is no film: name a film, or none for the first", *node));
        film = found->one;
    } else if (!(film = first_film(*in))) {
        return refuse(openas::error_code::not_found, "this project has no film");
    }
    const auto description = held_->description(*project_, *film);
    if (!description) return refuse(openas::error_code::invalid_argument, description.error());
    const auto track = film_sound(*description, project_->directory(), held_->sources);
    if (!track) return refuse(openas::error_code::invalid_argument, track.error());
    if (track->empty()) return refuse(openas::error_code::invalid_argument, std::format("`{}` states no sound", film->address));
    const std::int32_t rate = description->rate;
    const std::size_t total = track->size() / 2;
    const double length = static_cast<double>(total) / rate;
    const double at = request["at"].number().value_or(0), seconds = request["seconds"].number().value_or(length - at);
    if (!(at >= 0 && at < length && seconds > 0 && at + seconds <= length + 1e-6))
        return refuse(openas::error_code::invalid_argument, std::format("`at` and `seconds` lie within the film's {:.3f} s", length));
    const auto frame_of = [&](double time) { return std::min(total, static_cast<std::size_t>(std::llround(time * rate))); };
    const std::size_t first = frame_of(at), last = frame_of(at + seconds);
    const std::span<const float> stretch = std::span(*track).subspan(first * 2, (last - first) * 2);

    // A second's level: the loudest of the momentary loudnesses (400 ms) that lie wholly in it. Measured over the whole
    // track, so that a stretch says of a moment what the whole says of it.
    const mlibs::signal::Envelope momentary = mlibs::signal::loudness({.samples = *track, .rate = rate, .channels = 2}, 0.4, 0.1);
    std::string levels;
    for (std::int32_t second = 0; second < static_cast<std::int32_t>(std::ceil(seconds - 1e-6)); ++second) {
        const double start = at + second, end = std::min(start + 1, at + seconds);
        double loudest = -std::numeric_limits<double>::infinity();
        for (auto window = static_cast<std::size_t>(std::llround(start * 10)); window < momentary.values.size() && static_cast<double>(window) / 10 + 0.4 <= end + 1e-6; ++window)
            loudest = std::max(loudest, static_cast<double>(momentary.values[window]));
        levels += std::format("{}{}", second ? "," : "", meng::audio::design::level_json(loudest));
    }
    std::string file;
    if (const auto out = request["out"].text()) {
        auto written = meng::audio::design::wav_below(project_->directory(), *out, stretch, rate);
        if (!written) return refuse(written.error().code, written.error().why);
        file = std::move(*written);
    }
    answer.data(std::format(R"({{"film":{},"at":{:.3f},{},"levels":[{}]{}}})", agent::json_text(film->address), at, meng::audio::design::measured(stretch, rate), levels, file));
    answer.result();
}

std::uint64_t Films::state_hash() const { return project_->state(); }
std::map<std::string, std::string> Films::texts() { return project_->modules(); }
std::expected<std::string, std::string> Films::apply(const std::map<std::string, std::string>& texts, Reason) { return code::apply_modules(*project_, texts); }
std::string Films::state() { return std::format("{:016x}", state_hash()); }

std::expected<std::vector<agent::DesignNode>, std::string> Films::children(std::string_view address) {
    std::vector<agent::DesignNode> out;
    const code::Project::Now* in = project_->now();
    if (!in) return std::unexpected(std::string("this directory is no project with content made in code"));
    // A film's own: its music and each of its lists that is there.
    const auto parts = [&](const At& film) {
        std::vector<agent::DesignNode> nodes;
        for (const List& list : lists) {
            const Node value = film.data->root().at(list.pointer);
            if (value && (list.item.empty() ? value.is_object() : value.is_array()))
                nodes.push_back({.address = std::format("{}/{}", film.one->address, list.segment), .kind = std::string(list.kind), .label = std::string(list.kind),
                                 .children = list.item.empty() ? 0 : value.size()});
        }
        return nodes;
    };
    // A list's items, each named by what it is, not by where it stands: a move keeps the name with it.
    const auto items = [&](const At& film) {
        std::vector<agent::DesignNode> nodes;
        const auto list = std::ranges::find(lists, film.kind, &List::kind);
        std::size_t index = 0;
        for (const Node& item : film.value().items()) {
            std::string label;
            if (list->item == "shot") {
                label = shot_name(*film.one, index, item);
            } else if (list->item == "cue") {
                label = item["sound"].text().value_or("");
            } else if (list->item == "piece") {
                const std::string file = item["file"].text().value_or("");
                label = file.starts_with("{") ? std::string("score") : file.substr(file.find_last_of('/') + 1);
            } else {
                label = item["kind"].text().value_or("");
            }
            if (label.empty()) label = std::string(list->item);
            nodes.push_back({.address = address_of(*film.one, list->segment, index++), .kind = std::string(list->item), .label = std::move(label), .children = 0});
        }
        return nodes;
    };
    if (address.empty()) {
        for (const auto& one : in->contents.exports) {
            if (one.data.kind != "video") continue;
            const auto film = at_of(*project_, one.address);
            out.push_back({.address = one.address, .kind = "film", .label = meng::agent::documents::called(one.address), .children = film ? parts(*film).size() : 0});
        }
        return out;
    }
    const auto found = at_of(*project_, address);
    if (!found) return std::unexpected(found.error());
    if (found->kind == "film") return parts(*found);
    if (const auto list = std::ranges::find(lists, found->kind, &List::kind); list != lists.end() && !list->item.empty()) return items(*found);
    return out;
}

std::vector<agent::NodeKind> Films::kinds() const {
    // A cue put in plays the first sound of the first film's bank.
    std::string sound = "click";
    if (const code::Project::Now* in = project_->now())
        if (const Export* film = first_film(*in))
            if (const auto description = vid::read_description(film->data.snapshot(), film->address))
                if (const auto bank = bank_of(*description); !bank.empty()) sound = bank.begin()->first;
    const auto item = [](std::string_view kind, std::string_view summary) {
        return agent::NodeKind{.kind = std::string(kind),
                               .summary = std::string(summary),
                               .insert = {},
                               .remove = R"({"op":"film.remove","node":{"$address":{}}})",
                               .move = R"({"op":"film.move","node":{"$address":{}},"index":{"$index":{}}})"};
    };
    return {{.kind = "cues",
             .summary = "a film's cues: the sounds of its bank at their moments",
             .insert = std::format(R"({{"op":"film.insert","node":{{"$parent":{{}}}},"index":{{"$index":{{}}}},"value":{{"sound":{},"at":0}}}})", agent::json_text(sound)),
             .remove = {},
             .move = {}},
            item("shot", "a shot of the cut: what it draws, from when, how long"),
            item("piece", "a piece laid under the film"),
            item("cue", "a sound of the bank at a moment")};
}

std::expected<std::vector<agent::DesignProperty>, std::string> Films::properties(std::string_view address) {
    std::vector<agent::DesignProperty> out;
    const code::Project::Now* in = project_->now();
    if (address.empty()) {
        if (in && !in->problem.empty())
            out.push_back({.name = "problem", .type = agent::ValueType::text, .value = agent::json_text(in->problem), .values = {}, .unit = {}, .minimum = {}, .maximum = {}, .write = {}, .computed = {}});
        return out;
    }
    const auto found = at_of(*project_, address);
    if (!found) return std::unexpected(found.error());
    in = project_->now();
    mlibs::xdef::Places places(in->made, in->contents, project_->unwritten());
    const Node value = found->value();
    const Export& film = *found->one;
    // A member as a property, written where the code writes it; absent ones that may be written, too.
    const auto add = [&](std::string_view name, agent::ValueType type, bool optional, std::string_view unit = {}, std::string values = {}) {
        std::string pointer = found->pointer + "/" + std::string(name);
        Node member = value;
        for (const auto part : std::views::split(name, '/')) member = member[std::string_view(part.begin(), part.end())];
        if (!member && !optional) return;
        agent::DesignProperty property{.name = std::string(name), .type = type, .value = member ? member.dump() : std::string("null"), .values = std::move(values),
                                       .unit = std::string(unit), .minimum = {}, .maximum = {}, .optional = optional, .write = {}, .computed = {}};
        if (const std::string held = held_at(film, found->pointer); !held.empty()) {
            // Another export's: its own to change.
        } else if (const auto computed = member ? places.computed(film.address, pointer) : std::nullopt) {
            property.computed = *computed;
        } else {
            property.write = set_request(address, name);
        }
        out.push_back(std::move(property));
    };
    const auto reference = [&](std::string_view name, const std::string& target) {
        if (!target.empty())
            out.push_back({.name = std::string(name), .type = agent::ValueType::reference, .value = agent::json_text(target), .values = {}, .unit = {}, .minimum = {}, .maximum = {}, .write = {}, .computed = {}});
    };
    using Type = agent::ValueType;
    if (found->kind == "film") {
        add("doc", Type::text, true);
        add("width", Type::integer, true, "px");
        add("height", Type::integer, true, "px");
        add("fps", value["fps"].is_string() ? Type::text : Type::number, true);
        add("seconds", Type::duration, true, "s");
        add("audio/rate", Type::integer, false, "Hz");
    } else if (found->kind == "shot") {
        for (const auto& [name, member] : value.members()) {
            if (name == "seconds" || name == "start" || name == "dissolve" || name == "with") continue;
            const std::string target = held_at(film, found->pointer + "/" + name);
            if (!target.empty()) reference(name, target);
            else add(name, Type::text, false);
        }
        add("seconds", Type::duration, true, "s");
        add("start", Type::duration, true, "s");
        add("dissolve", Type::duration, true, "s");
        add("with", Type::json, false);
    } else if (found->kind == "cue") {
        std::string names;
        if (const auto description = vid::read_description(film.data.snapshot(), film.address))
            for (const auto& [name, length] : bank_of(*description)) names += std::format("{}{}", names.empty() ? "" : " ", name);
        add("sound", names.empty() ? Type::text : Type::choice, false, {}, names);
        add("at", Type::duration, !value["frame"], "s");
        add("frame", Type::integer, false);
        add("gain", Type::number, true);
        add("pan", Type::number, true);
        add("pitch", Type::number, true);
    } else if (found->kind == "piece") {
        add("file", Type::text, false);
        for (const std::string_view name : {"at", "from", "to", "fade_in", "fade_out"}) add(name, Type::duration, true, "s");
        add("gain", Type::number, true);
    } else if (found->kind == "music") {
        reference("source", held_at(film, found->pointer));
        for (const auto& [name, member] : value.members())
            if (!member.is_object() && !member.is_array()) add(name, member.is_number() ? Type::number : member.is_string() ? Type::text : Type::json, false);
    } else if (value.is_object()) {
        for (const auto& [name, member] : value.members())
            if (!member.is_object() && !member.is_array()) add(name, member.is_number() ? Type::number : member.is_string() ? Type::text : member.is_boolean() ? Type::boolean : Type::json, false);
    }
    return out;
}

std::expected<agent::DesignTime, std::string> Films::time(std::string_view address) {
    const code::Project::Now* in = project_->now();
    if (!in) return std::unexpected(std::string("this directory is no project with content made in code"));
    agent::DesignTime out;
    const Export* film = nullptr;
    if (address.empty()) {
        film = first_film(*in);
        if (!film) return out;
    } else {
        const auto found = at_of(*project_, address);
        if (!found) return std::unexpected(found.error());
        film = found->one;
    }
    const auto description = held_->description(*project_, *film);
    if (!description) return std::unexpected(description.error());
    const vid::Description& d = *description;
    out.rate = frames_a_second(d);
    out.duration = static_cast<double>(d.frames) / out.rate;
    const std::string picture = film->address + "/cut";
    if (!d.cut.empty()) out.rows.push_back({.address = picture, .label = "picture", .kind = "picture"});
    const auto data = read(*film);
    double end = 0;
    for (std::size_t index = 0; index < d.cut.size(); ++index) {
        const vid::Shot& shot = d.cut[index];
        const double start = end - shot.dissolve;
        end = start + shot.seconds;
        const std::string node = address_of(*film, "cut", index);
        out.spans.push_back({.address = node, .label = data ? shot_name(*film, index, (*data)->root().at(std::format("/from/cut/{}", index))) : std::string("shot"), .start = start, .end = end,
                             .write = set_request(node, "seconds"), .row = picture});
    }
    for (std::size_t index = 0; index < d.laid.size(); ++index) {
        const vid::Laid& piece = d.laid[index];
        const std::string node = address_of(*film, "laid", index);
        out.rows.push_back({.address = node, .label = std::format("piece {}", index + 1), .kind = "sound"});
        const double stop = piece.to > 0 ? piece.at + piece.to - piece.from : out.duration;
        out.spans.push_back({.address = node, .label = std::format("piece {}", index + 1), .start = piece.at, .end = stop, .write = {}, .moves = set_request(node, "at"), .row = node});
    }
    if (!d.cues.empty()) {
        const std::string row = film->address + "/cues";
        out.rows.push_back({.address = row, .label = "cues", .kind = "cues"});
        const auto bank = bank_of(d);
        for (std::size_t index = 0; index < d.cues.size(); ++index) {
            const vid::SoundCue& cue = d.cues[index];
            const std::string node = address_of(*film, "cues", index);
            const double start = cue.frame >= 0 ? static_cast<double>(cue.frame) / out.rate : cue.at;
            const auto length = bank.find(cue.sound);
            out.spans.push_back({.address = node,
                                 .label = cue.sound,
                                 .start = start,
                                 .end = start + (length == bank.end() ? 0 : length->second),
                                 .write = {},
                                 .moves = cue.frame >= 0 ? std::string() : set_request(node, "at"),
                                 .row = row});
            out.markers.push_back({.name = cue.sound, .time = start, .address = node, .row = row});
        }
    }
    return out;
}

std::vector<std::string> Films::formats() const { return {std::string(agent::rgba8)}; }

std::expected<agent::Picture, std::string> Films::preview(const agent::PreviewAsk& ask) {
    const code::Project::Now* in = project_->now();
    if (!in) return std::unexpected(std::string("this directory is no project with content made in code"));
    const auto chosen = film_of(*in, ask.at);
    if (!chosen) return std::unexpected(chosen.error());
    const Export* const film = *chosen;
    const auto held = held_->seen_of(*project_, *film);
    if (!held) return std::unexpected(held.error());
    vid::Description d = **held;
    if (!(ask.scale > 0 && ask.scale <= 4)) return std::unexpected(std::string("`scale` is above 0 and at most 4"));
    d.width = std::max(2, static_cast<std::int32_t>(std::lround(d.width * ask.scale)));
    d.height = std::max(2, static_cast<std::int32_t>(std::lround(d.height * ask.scale)));
    const std::int64_t index = frame_at(d, ask.time);
    // The project's own shots are drawn by who holds them; anything else is the film's own to draw.
    if (auto picture = of_shots(held_->borrowed, shots_of(*in, *film, d, index), d, ask)) return std::move(*picture);
    // Opened anew whenever the project is evaluated again: a shot's code may change while the film's data does not.
    const std::string key = std::format("{} {} {}", film->address, ask.scale, project_->revision());
    if (!held_->frames || held_->opened != key) {
        held_->frames.reset();
        auto frames = film_frames(d, project_->directory(), held_->sources, "auto", index);
        if (!frames) return std::unexpected(frames.error());
        held_->frames = std::move(*frames);
        held_->opened = key;
    }
    const auto view = held_->frames->frame(index);
    if (!view) return std::unexpected(view.error());
    agent::Picture out{.format = std::string(agent::rgba8), .width = static_cast<std::uint32_t>(view->width), .height = static_cast<std::uint32_t>(view->height), .bytes = {}};
    out.bytes.resize(static_cast<std::size_t>(view->width) * static_cast<std::size_t>(view->height) * 4);
    for (std::int32_t row = 0; row < view->height; ++row)
        std::memcpy(out.bytes.data() + static_cast<std::size_t>(row) * view->width * 4, view->rgba + static_cast<std::size_t>(row) * view->stride, static_cast<std::size_t>(view->width) * 4);
    return out;
}

std::optional<agent::Design::Extent> Films::extent(std::string_view of) {
    const code::Project::Now* in = project_->now();
    const auto film = in ? film_of(*in, of) : std::expected<const Export*, std::string>(std::unexpect);
    const auto held = film ? held_->seen_of(*project_, **film) : std::expected<const vid::Description*, std::string>(std::unexpect);
    if (!held) return std::nullopt;
    return Extent{static_cast<double>((*held)->width), static_cast<double>((*held)->height)};
}

std::expected<std::vector<std::string>, std::string> Films::at(std::string_view of, double x, double y, double time) {
    const code::Project::Now* in = project_->now();
    if (!in) return std::unexpected(std::string("this directory is no project with content made in code"));
    const Export* film = nullptr;
    if (of.empty()) film = first_film(*in);
    else if (const auto found = at_of(*project_, of)) film = found->one;
    else return std::unexpected(found.error());
    std::vector<std::string> out;
    if (!film) return out;
    const auto description = held_->description(*project_, *film);
    if (!description) return std::unexpected(description.error());
    if (x < 0 || y < 0 || x >= description->width || y >= description->height) return out;
    double end = 0;
    for (std::size_t index = 0; index < description->cut.size(); ++index) {
        const double start = end - description->cut[index].dissolve;
        end = start + description->cut[index].seconds;
        if (time >= start && time < end) out.insert(out.begin(), address_of(*film, "cut", index));  // the later, on top
    }
    return out;
}

}  // namespace meng::video::tool::design
