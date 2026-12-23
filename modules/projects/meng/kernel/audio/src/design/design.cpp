// meng.audio.design — see design.cppm.
module meng.audio.design;

import std;
import openas;
import meng.audio;
import mlibs.json;
import mlibs.math;
import mlibs.signal;
import mcpplibs.os;

namespace meng::audio::design {

namespace {

namespace agent = meng::agent;
namespace code = meng::agent::documents::code;
namespace fs = std::filesystem;
using Export = mlibs::ts::Export;
using Node = mlibs::json::Node;

constexpr std::int32_t rate = 48000;

bool of_sound(std::string_view kind) { return kind == "sound" || kind == "music"; }
std::string_view node_kind(std::string_view kind) { return kind == "sound" ? "bank" : "music"; }

// An export's name in the tree: its own, or its file's for a default one.
std::string label_of(const Export& one) {
    if (one.name != "default") return one.name;
    const std::size_t slash = one.address.find_last_of('/');
    return one.address.substr(slash == std::string::npos ? 0 : slash + 1);
}

std::string singular(std::string_view word) {
    for (const std::string_view end : {"ches", "shes", "sses", "xes", "uses"})
        if (word.ends_with(end)) return std::string(word.substr(0, word.size() - 2));
    if (word.ends_with("s") && word.size() > 1) return std::string(word.substr(0, word.size() - 1));
    return std::string(word);
}

bool objects(const Node& list) {
    if (!list.is_array() || list.size() == 0) return false;
    return std::ranges::all_of(list.items(), [](const Node& one) { return one.is_object(); });
}

bool map_of_objects(const Node& node) {
    if (!node.is_object() || node.size() == 0) return false;
    return std::ranges::all_of(node.members(), [](const auto& member) { return member.second.is_object(); });
}

// A node's place: its export, the pointer in its value, and the value read. `key`: its member's name ("" the export's).
struct At {
    const Export* one = nullptr;
    std::string pointer;
    std::shared_ptr<const mlibs::json::Document> data;
    std::string kind;
    [[nodiscard]] Node value() const { return data->root().at(pointer); }
    [[nodiscard]] std::string address() const { return one->address + pointer; }
};

// The nodes directly inside one, each with its kind.
struct Inside {
    std::string pointer, kind, label;
    Node value;
};
std::vector<Inside> inside(const At& at) {
    std::vector<Inside> out;
    const Node value = at.value();
    const bool bank = at.kind == "bank";
    const std::string key = at.pointer.substr(at.pointer.find_last_of('/') + 1);
    const bool map = !at.pointer.empty() && map_of_objects(value) && key.ends_with("s");
    for (const auto& [name, member] : value.members()) {
        const std::string pointer = at.pointer + "/" + name;
        if (member.is_object()) {
            out.push_back({.pointer = pointer, .kind = bank ? std::string("sound") : map ? singular(key) : name, .label = name, .value = member});
        } else if (objects(member)) {
            std::size_t index = 0;
            for (const Node& item : member.items()) {
                const std::string kind = singular(name);
                // Named by what it is where it has no name, so that a move keeps the label with the item.
                std::string label = item["name"].text().value_or("");
                if (label.empty() && item["wave"].text()) label = std::format("{} {}", *item["wave"].text(), item["length"].dump());
                if (label.empty()) label = std::format("{} {}", kind, index);
                out.push_back({.pointer = std::format("{}/{}", pointer, index), .kind = kind, .label = std::move(label), .value = item});
                ++index;
            }
        }
    }
    return out;
}

std::expected<std::shared_ptr<const mlibs::json::Document>, std::string> read(const Export& one) {
    if (!one.problem.empty()) return std::unexpected(std::format("{}: {}", one.address, one.problem));
    auto document = mlibs::json::Document::parse(one.data.json, one.address);
    if (!document) return std::unexpected(document.error().text());
    return std::make_shared<const mlibs::json::Document>(std::move(*document));
}

std::expected<At, std::string> at_of(code::Project& project, std::string_view address) {
    const code::Project::Now* in = project.now();
    if (!in) return std::unexpected(std::string("this directory is no project with content made in code"));
    const Export* best = nullptr;
    for (const auto& one : in->contents.exports)
        if (of_sound(one.data.kind) && (address == one.address || (address.starts_with(one.address) && address.size() > one.address.size() && address[one.address.size()] == '/')))
            if (!best || one.address.size() > best->address.size()) best = &one;
    const auto missing = [&] { return std::unexpected(std::format("no node `{}` here (ask `tree`)", address)); };
    if (!best) return missing();
    auto data = read(*best);
    if (!data) return std::unexpected(data.error());
    At found{.one = best, .pointer = {}, .data = *data, .kind = std::string(node_kind(best->data.kind))};
    std::string_view rest = address.substr(best->address.size());
    while (!rest.empty()) {
        bool stepped = false;
        for (const Inside& one : inside(found)) {
            const std::string_view tail = std::string_view(one.pointer).substr(found.pointer.size());
            if (rest.starts_with(tail) && (rest.size() == tail.size() || rest[tail.size()] == '/')) {
                found.pointer = one.pointer;
                found.kind = one.kind;
                rest.remove_prefix(tail.size());
                stepped = true;
                break;
            }
        }
        if (!stepped) return missing();
    }
    return found;
}

// The node and property a pointer of a bank's or a piece's value is: the deepest object on its way, then the property.
agent::Design::Place node_at(const Export& one, std::string_view pointer) {
    agent::Design::Place out{.address = one.address, .property = {}, .reach = {}};
    const auto data = read(one);
    if (!data) return out;
    std::size_t taken = 0;
    for (std::size_t from = 0; from < pointer.size();) {
        const std::size_t next = std::min(pointer.find('/', from + 1), pointer.size());
        const Node here = (*data)->root().at(pointer.substr(0, next));
        if (here && here.is_object()) out.address = one.address + std::string(pointer.substr(0, next)), taken = next;
        from = next;
    }
    if (taken < pointer.size()) {
        const std::string_view rest = pointer.substr(taken + 1);
        out.property = std::string(rest.substr(0, rest.find('/')));
    }
    return out;
}

std::string_view unit_of(std::string_view name) {
    for (const std::string_view one : {"at", "length", "attack", "hold", "decay", "release", "predelay", "seconds"})
        if (name == one) return "s";
    if (name == "pitch" || name == "cutoff") return "Hz";
    return {};
}

std::string snapshot(const Export& one) { return one.data.snapshot(); }

std::optional<std::string> refused(const Export& one) {
    if (one.data.kind == "sound") {
        const auto bank = read_sounds(snapshot(one), one.address);
        if (!bank) return bank.error().front().text();
    } else {
        const auto music = read_music(snapshot(one), one.address);
        if (!music) return music.error().front().text();
    }
    return std::nullopt;
}

}  // namespace

void reads(code::Project& project) {
    for (const std::string_view kind : {"sound", "music"}) {
        if (project.reader(kind)) continue;
        project.reads({.kind = std::string(kind), .subject = "sound", .node = node_at, .refused = refused});
    }
}

Sounds::Sounds(std::shared_ptr<code::Project> project, bool keeps)
    : agent::Carded<agent::DesignSubject>({.name = "sound",
                                           .interface_name = "meng.sound@0.1",
                                           .capabilities = {.observation = true, .control = true},
                                           .operations = catalog::catalog,
                                           .listing = catalog::listing,
                                           .guide = catalog::guide}),
      project_(std::move(project)), keeps_(keeps) {
    reads(*project_);
}

std::optional<agent::Design::Place> Sounds::place_of(const agent::Request& request) const {
    if (request.op == "sound.render") return std::nullopt;
    return code::place_of(*project_, "sound", request);
}

std::optional<std::vector<Sounds::Reached>> Sounds::places_of(const agent::Request& request) { return code::places_of(*project_, "sound", request); }

void Sounds::operate(std::string_view operation, const agent::Request& request, agent::Answer& answer) {
    if (operation == "sound.render") return render(request, answer);
    code::edit(*project_, "sound", "sound", request, answer, [this](std::string_view node) -> std::expected<code::Written, std::string> {
        auto found = at_of(*project_, node);
        if (!found) return std::unexpected(found.error());
        return code::Written{found->one->address, found->pointer};
    });
}

std::uint64_t Sounds::state_hash() const { return code::modules_hash(*project_); }
std::map<std::string, std::string> Sounds::texts() { return project_->modules(); }
std::expected<std::string, std::string> Sounds::apply(const std::map<std::string, std::string>& texts, Reason) { return code::apply_modules(*project_, texts); }
std::string Sounds::state() { return std::format("{:016x}", state_hash()); }

std::expected<std::vector<agent::DesignNode>, std::string> Sounds::children(std::string_view address) {
    std::vector<agent::DesignNode> out;
    if (address.empty()) {
        const code::Project::Now* in = project_->now();
        if (!in) return std::unexpected(std::string("this directory is no project with content made in code"));
        for (const auto& one : in->contents.exports) {
            if (!of_sound(one.data.kind)) continue;
            const auto found = at_of(*project_, one.address);
            out.push_back({.address = one.address, .kind = std::string(node_kind(one.data.kind)), .label = label_of(one), .children = found ? inside(*found).size() : 0});
        }
        return out;
    }
    const auto found = at_of(*project_, address);
    if (!found) return std::unexpected(found.error());
    for (const Inside& one : inside(*found)) {
        At child{.one = found->one, .pointer = one.pointer, .data = found->data, .kind = one.kind};
        out.push_back({.address = child.address(), .kind = one.kind, .label = one.label, .children = inside(child).size()});
    }
    return out;
}

std::vector<agent::NodeKind> Sounds::kinds() const {
    return {{.kind = "sound",
             .summary = "a sound of a bank: its layers",
             .insert = R"({"op":"sound.insert","node":{"$parent":{}},"list":"layers","index":{"$index":{}},"value":{"wave":"sine","length":0.2,"pitch":440}})",
             .remove = {},
             .move = {}},
            {.kind = "layer",
             .summary = "a layer of a sound: a wave or noise, its pitch, its envelope",
             .insert = {},
             .remove = R"({"op":"sound.remove","node":{"$address":{}}})",
             .move = R"({"op":"sound.move","node":{"$address":{}},"index":{"$index":{}}})"}};
}

std::expected<std::vector<agent::DesignProperty>, std::string> Sounds::properties(std::string_view address) {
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
    for (const auto& [name, member] : found->value().members()) {
        if (member.is_object() || objects(member)) continue;
        agent::ValueType type = agent::ValueType::json;
        if (member.is_number()) type = agent::ValueType::number;
        else if (member.is_string()) type = agent::ValueType::text;
        else if (member.is_boolean()) type = agent::ValueType::boolean;
        else if (member.is_array() && std::ranges::all_of(member.items(), [](const Node& one) { return one.is_number(); })) type = agent::ValueType::vector;
        agent::DesignProperty property{.name = name, .type = type, .value = member.dump(), .values = {}, .unit = std::string(unit_of(name)), .minimum = {}, .maximum = {}, .write = {}, .computed = {}};
        if (const auto computed = places.computed(found->one->address, found->pointer + "/" + name))
            property.computed = *computed;
        else
            property.write = std::format(R"({{"op":"sound.set","node":{},"property":{},"value":{{"$value":{{}}}}}})", agent::json_text(address), agent::json_text(name));
        out.push_back(std::move(property));
    }
    return out;
}

std::expected<agent::DesignTime, std::string> Sounds::time(std::string_view address) {
    agent::DesignTime out;
    if (address.empty()) return out;
    const auto found = at_of(*project_, address);
    if (!found) return std::unexpected(found.error());
    if (found->one->data.kind == "music") {
        const auto music = read_music(snapshot(*found->one), found->one->address);
        if (!music) return std::unexpected(music.error().front().text());
        out.duration = music->bar_seconds() * (music->bars(music->arrangement.intro) + music->bars(music->arrangement.loop));
        return out;
    }
    const auto bank = read_sounds(snapshot(*found->one), found->one->address);
    if (!bank) return std::unexpected(bank.error().front().text());
    // A bank's: each sound's length, a row of each; a sound's: its layers.
    std::string name;
    if (!found->pointer.empty()) name = found->pointer.substr(1, found->pointer.find('/', 1) - 1);
    const auto quoted = [](const std::string& node, std::string_view property) {
        return std::format(R"({{"op":"sound.set","node":{},"property":{},"value":{{"$value":{{}}}}}})", agent::json_text(node), agent::json_text(property));
    };
    for (const Sound& sound : *bank) {
        if (!name.empty() && sound.name != name) continue;
        const std::string node = found->one->address + "/" + sound.name;
        out.duration = std::max(out.duration, static_cast<double>(sound.length()));
        if (name.empty()) {
            out.rows.push_back({.address = node, .label = sound.name, .kind = "sound"});
            out.spans.push_back({.address = node, .label = sound.name, .start = 0, .end = sound.length(), .write = {}, .row = node});
            continue;
        }
        std::size_t index = 0;
        for (const Layer& layer : sound.layers) {
            const std::string own = std::format("{}/layers/{}", node, index++);
            out.rows.push_back({.address = own, .label = std::format("layer {}", index - 1), .kind = "layer"});
            out.spans.push_back({.address = own,
                                 .label = std::format("layer {}", index - 1),
                                 .start = layer.at,
                                 .end = layer.at + layer.length,
                                 .write = quoted(own, "length"),
                                 .moves = quoted(own, "at"),
                                 .row = own});
        }
    }
    return out;
}

void Sounds::render(const agent::Request& request, agent::Answer& answer) {
    const std::string node = request["node"].text().value_or("");
    const auto next = std::format("[{}]", agent::way_out("the banks and pieces here", R"({"op":"tree","subject":"sound","depth":2})"));
    const auto found = at_of(*project_, node);
    if (!found) return answer.fail(openas::error_code::not_found, found.error(), openas::exit_code::failed, next);
    std::vector<float> samples;
    if (found->one->data.kind == "music") {
        if (!found->pointer.empty())
            return answer.fail(openas::error_code::invalid_argument, std::format("a piece is rendered whole: `{}`", found->one->address), openas::exit_code::failed, next);
        const auto music = read_music(snapshot(*found->one), found->one->address);
        if (!music) return answer.fail(openas::error_code::invalid_argument, music.error().front().text(), openas::exit_code::failed, next);
        const double seconds = request["seconds"].number().value_or(music->bar_seconds() * (music->bars(music->arrangement.intro) + music->bars(music->arrangement.loop)));
        if (!(seconds > 0 && seconds <= 600)) return answer.fail(openas::error_code::invalid_argument, "`seconds` is above 0 and at most 600", openas::exit_code::failed, next);
        auto made = render_music(*music, seconds);
        if (!made) return answer.fail(openas::error_code::invalid_argument, made.error().front().text(), openas::exit_code::failed, next);
        samples = std::move(made->samples);
    } else {
        const std::string name = found->pointer.empty() ? std::string() : found->pointer.substr(1);
        const auto bank = read_sounds(snapshot(*found->one), found->one->address);
        if (!bank) return answer.fail(openas::error_code::invalid_argument, bank.error().front().text(), openas::exit_code::failed, next);
        const auto sound = std::ranges::find(*bank, name, &Sound::name);
        if (sound == bank->end()) return answer.fail(openas::error_code::invalid_argument, std::format("`{}` is no sound of a bank: name one (`<bank>/<name>`)", node), openas::exit_code::failed, next);
        Mixer mixer;
        const std::int32_t index = mixer.add(*sound);
        mixer.play(index, 0);
        samples = meng::audio::render(mixer, static_cast<std::int64_t>(std::ceil(sound->length() * rate)) + rate / 8);
    }
    std::string file;
    if (const auto out = request["out"].text()) {
        auto written = wav_below(project_->directory(), *out, samples, rate);
        if (!written) return answer.fail(written.error().code, written.error().why, openas::exit_code::failed, next);
        file = std::move(*written);
    }
    answer.data(std::format(R"({{{},"hash":"{:016x}"{}}})", measured(samples, rate), hash(samples), file));
    answer.result();
}

std::string level_json(double level) { return std::isfinite(level) ? std::format("{:.2f}", level) : std::string("null"); }

std::string measured(std::span<const float> samples, std::int32_t rate) {
    const mlibs::signal::Audio audio{.samples = samples, .rate = rate, .channels = 2};
    const float peak = mlibs::signal::true_peak(audio);
    return std::format(R"("seconds":{:.3f},"rate":{},"loudness_lufs":{},"true_peak_dbtp":{})", static_cast<double>(samples.size() / 2) / rate, rate,
                       level_json(mlibs::signal::integrated_loudness(audio)), level_json(peak > 0 ? 20 * mlibs::math::det::log(peak) / std::numbers::ln10 : -std::numeric_limits<double>::infinity()));
}

std::expected<std::string, Unwritten> wav_below(const std::filesystem::path& directory, std::string_view out, std::span<const float> samples, std::int32_t rate) {
    const fs::path relative = mcpplibs::os::fs::from_utf8(out);
    if (out.empty() || relative.is_absolute() || relative != relative.lexically_normal() || *relative.begin() == ".." || relative.extension() != ".wav")
        return std::unexpected(Unwritten{openas::error_code::invalid_argument, "`out` is a .wav below the project's directory"});
    const fs::path target = directory / relative;
    std::error_code error;
    fs::create_directories(target.parent_path(), error);
    const auto bytes = wav(samples, rate, false);
    if (auto written = mcpplibs::os::fs::write_atomic(target, std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size())); !written)
        return std::unexpected(Unwritten{openas::error_code::failed, std::format("{}: {}", out, written.error().message())});
    return std::format(R"(,"file":{})", agent::json_text(out));
}

}  // namespace meng::audio::design
