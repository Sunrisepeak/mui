// mstudio:replay_design (replay_design.cppm): a replay@1 file as the subject `replay`.
module mstudio;

import std;
import openas;
import meng.agent;
import mlibs.hash;
import mlibs.json;
import mcpplibs.os;

namespace mstudio {

namespace {

namespace fs = std::filesystem;
namespace os = mcpplibs::os;
using meng::agent::json_text;
using meng::agent::ReplayStep;

constexpr double least_seconds = 0.1, most_seconds = 30;

std::string step_json(const ReplayStep& step) {
    std::string texts = "{";
    for (const auto& [path, text] : step.texts) texts += std::format("{}{}:{}", texts.size() > 1 ? "," : "", json_text(path), json_text(text));
    return std::format(R"({{"caption":{},"actor":{},"seconds":{},"node":{},"texts":{}}})", json_text(step.caption), json_text(step.actor), step.seconds,
                       json_text(step.node), texts + "}");
}

std::expected<ReplayStep, std::string> step_of(mlibs::json::Node node) {
    if (!node.is_object()) return std::unexpected("a step is an object: {caption, actor, seconds, node, texts: {path: text}}");
    ReplayStep step{.caption = node["caption"].text().value_or(""), .actor = node["actor"].text().value_or(""),
                    .seconds = node["seconds"].number().value_or(1.5), .texts = {}, .node = node["node"].text().value_or("")};
    if (step.seconds < least_seconds || step.seconds > most_seconds) return std::unexpected(std::format("a step's `seconds` is {} … {}", least_seconds, most_seconds));
    if (!node["texts"].is_object() || node["texts"].size() == 0) return std::unexpected("a step's `texts` holds its sources' texts, path → text, one at least");
    for (const auto& [path, text] : node["texts"].members()) {
        const auto read = text.text();
        if (!read) return std::unexpected(std::format("`texts.{}` is a source's text, a string", path));
        step.texts.emplace(std::string(path), *read);
    }
    return step;
}

}  // namespace

struct ReplayDesign::Impl {
    fs::path file;
    meng::agent::Replay replay;
    std::string text;  // the file's text, as written last
    ReplayOwner owner;

    std::expected<void, std::string> write() {
        std::string next = meng::agent::write_replay(replay);
        if (!os::fs::write_atomic(file, next)) return std::unexpected(std::format("{}: not written", os::fs::utf8(file)));
        text = std::move(next);
        return {};
    }
};

ReplayDesign::ReplayDesign(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
ReplayDesign::~ReplayDesign() = default;

std::expected<std::unique_ptr<ReplayDesign>, std::string> ReplayDesign::open(fs::path file, ReplayOwner owner) {
    const auto bytes = os::fs::read(file);
    if (!bytes) return std::unexpected(std::format("{}: no such file (design.history.export writes a replay)", os::fs::utf8(file)));
    auto read = meng::agent::read_replay(*bytes, os::fs::utf8(file.filename()));
    if (!read) return std::unexpected(read.error());
    if (read->steps.empty()) return std::unexpected(std::format("{}: a replay has one step at least", os::fs::utf8(file)));
    auto impl = std::make_unique<Impl>(Impl{.file = std::move(file), .replay = std::move(*read), .text = *bytes, .owner = std::move(owner)});
    return std::unique_ptr<ReplayDesign>(new ReplayDesign(std::move(impl)));
}

const meng::agent::Replay& ReplayDesign::replay() const noexcept { return impl_->replay; }
const fs::path& ReplayDesign::file() const noexcept { return impl_->file; }

std::vector<double> ReplayDesign::starts() const {
    std::vector<double> out{0};
    for (const ReplayStep& step : impl_->replay.steps) out.push_back(out.back() + step.seconds);
    return out;
}

meng::agent::Capabilities ReplayDesign::capabilities() const noexcept {
    return {.observation = true, .control = true, .time = true, .preview = static_cast<bool>(impl_->owner.picture)};
}
std::span<const meng::agent::control::CatalogEntry> ReplayDesign::operations() const noexcept { return replay_catalog::catalog; }
std::string_view ReplayDesign::listing() const noexcept { return replay_catalog::listing; }
meng::agent::control::Guide ReplayDesign::guide() const noexcept { return replay_catalog::guide; }
std::uint64_t ReplayDesign::state_hash() const { return mlibs::hash::fnv1a(impl_->text); }

meng::agent::Facets ReplayDesign::facets() const noexcept {
    return {.sources = true, .operations = true, .structure = true, .properties = true, .preview = static_cast<bool>(impl_->owner.picture), .time = true};
}

void ReplayDesign::operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) {
    auto& steps = impl_->replay.steps;
    const std::size_t count = steps.size();
    const auto wrong = [&](std::string_view text) {
        answer.fail(openas::error_code::invalid_argument, text, openas::exit_code::failed, std::format("[{}]", meng::agent::way_out("its steps, numbered", R"({"op":"replay.steps"})")));
    };
    // A step's number in 1 … `most`, or none (said).
    const auto number = [&](std::string_view key, std::size_t most) -> std::optional<std::size_t> {
        const auto given = request[key].number();
        if (!given || *given < 1 || *given > static_cast<double>(most) || *given != std::floor(*given)) {
            wrong(std::format("`{}` is a step, 1 … {}", key, most));
            return std::nullopt;
        }
        return static_cast<std::size_t>(*given);
    };
    const auto written = [&] {
        if (auto kept = impl_->write(); !kept) {
            answer.fail(openas::error_code::failed, kept.error());
            return false;
        }
        return true;
    };
    if (operation == "replay.steps") {
        const std::vector<double> at = starts();
        std::string rows;
        for (std::size_t index = 0; index < count; ++index) {
            const ReplayStep& step = steps[index];
            std::string sources;
            for (const auto& [path, text] : step.texts) sources += std::format("{}{}", sources.empty() ? "" : ",", json_text(path));
            rows += std::format(R"({}{{"step":{},"caption":{},"actor":{},"seconds":{},"start":{},"node":{},"sources":[{}]}})", rows.empty() ? "" : ",", index + 1,
                                json_text(step.caption), json_text(step.actor), step.seconds, at[index], json_text(step.node), sources);
        }
        answer.data(std::format(R"({{"subject":{},"branch":{},"length":{},"steps":[{}]}})", json_text(impl_->replay.subject), json_text(impl_->replay.branch), at.back(), rows));
        return answer.result();
    }
    if (operation == "replay.set") {
        const auto step = number("step", count);
        if (!step) return;
        ReplayStep& one = steps[*step - 1];
        const auto caption = request["caption"].text();
        const auto seconds = request["seconds"].number();
        if (!caption && !seconds) return wrong("give `caption`, `seconds` or both");
        if (seconds && (*seconds < least_seconds || *seconds > most_seconds)) return wrong(std::format("`seconds` is {} … {}", least_seconds, most_seconds));
        std::string undo = std::format(R"({{"op":"replay.set","step":{})", *step);
        if (caption) {
            undo += std::format(R"(,"caption":{})", json_text(one.caption));
            one.caption = *caption;
            answer.changed(std::to_string(*step), "caption", "set", json_text(one.caption));
        }
        if (seconds) {
            undo += std::format(R"(,"seconds":{})", one.seconds);
            one.seconds = *seconds;
            answer.changed(std::to_string(*step), "seconds", "set", std::format("{}", one.seconds));
        }
        if (!written()) return;
        answer.undo(undo + "}");
        answer.data(std::format(R"({{"step":{},"caption":{},"seconds":{}}})", *step, json_text(one.caption), one.seconds));
        return answer.result();
    }
    if (operation == "replay.move") {
        const auto step = number("step", count);
        if (!step) return;
        const auto to = number("to", count);
        if (!to) return;
        if (*step < *to) std::rotate(steps.begin() + static_cast<std::ptrdiff_t>(*step - 1), steps.begin() + static_cast<std::ptrdiff_t>(*step), steps.begin() + static_cast<std::ptrdiff_t>(*to));
        else if (*step > *to) std::rotate(steps.begin() + static_cast<std::ptrdiff_t>(*to - 1), steps.begin() + static_cast<std::ptrdiff_t>(*step - 1), steps.begin() + static_cast<std::ptrdiff_t>(*step));
        if (!written()) return;
        // Each step whose place changed, as a move to its new address (what follows a node there follows it).
        for (std::size_t index = std::min(*step, *to); index <= std::max(*step, *to); ++index) {
            const std::size_t after = index == *step ? *to : *step < *to ? index - 1 : index + 1;
            answer.changed(std::to_string(index), "", "move", json_text(std::to_string(after)));
        }
        answer.undo(std::format(R"({{"op":"replay.move","step":{},"to":{}}})", *to, *step));
        answer.data(std::format(R"({{"step":{},"to":{},"caption":{}}})", *step, *to, json_text(steps[*to - 1].caption)));
        return answer.result();
    }
    if (operation == "replay.cut") {
        const auto step = number("step", count);
        if (!step) return;
        std::size_t through = *step;
        if (request["through"]) {
            const auto last = number("through", count);
            if (!last) return;
            through = *last;
        }
        if (through < *step) return wrong("`through` is the last step cut, at or after `step`");
        if (through - *step + 1 == count) return wrong("a replay keeps one step at least: cut fewer");
        std::string cut;
        for (std::size_t index = *step; index <= through; ++index) cut += (cut.empty() ? "" : ",") + step_json(steps[index - 1]);
        steps.erase(steps.begin() + static_cast<std::ptrdiff_t>(*step - 1), steps.begin() + static_cast<std::ptrdiff_t>(through));
        if (!written()) return;
        for (std::size_t index = *step; index <= through; ++index) answer.changed(std::to_string(index), "", "remove");
        for (std::size_t index = through + 1; index <= count; ++index)
            answer.changed(std::to_string(index), "", "move", json_text(std::to_string(index - (through - *step + 1))));
        answer.undo(std::format(R"({{"op":"replay.put","at":{},"step":[{}]}})", *step, cut));
        answer.data(std::format(R"({{"cut":{},"steps":{}}})", through - *step + 1, steps.size()));
        return answer.result();
    }
    if (operation == "replay.put") {
        const auto at = number("at", count + 1);
        if (!at) return;
        std::vector<ReplayStep> put;
        const auto given = request["step"];
        if (given.is_array()) {
            for (const auto& one : given.items()) {
                auto read = step_of(one);
                if (!read) return wrong(read.error());
                put.push_back(std::move(*read));
            }
        } else {
            auto read = step_of(given);
            if (!read) return wrong(read.error());
            put.push_back(std::move(*read));
        }
        if (put.empty()) return wrong("`step` is a step or a list of them, one at least");
        const std::size_t added = put.size();
        steps.insert(steps.begin() + static_cast<std::ptrdiff_t>(*at - 1), std::make_move_iterator(put.begin()), std::make_move_iterator(put.end()));
        if (!written()) return;
        for (std::size_t index = *at; index <= count; ++index) answer.changed(std::to_string(index), "", "move", json_text(std::to_string(index + added)));
        for (std::size_t index = *at; index < *at + added; ++index) answer.changed(std::to_string(index), "", "insert");
        answer.undo(std::format(R"({{"op":"replay.cut","step":{},"through":{}}})", *at, *at + added - 1));
        answer.data(std::format(R"({{"put":{},"steps":{}}})", added, steps.size()));
        return answer.result();
    }
    if (operation == "replay.pace") {
        std::vector<double> next;
        const auto scale = request["scale"].number();
        const auto seconds = request["seconds"];
        if (scale) {
            if (*scale < 0.1 || *scale > 10) return wrong("`scale` is 0.1 … 10");
            for (const ReplayStep& step : steps) next.push_back(step.seconds * *scale);
        } else if (seconds.number()) {
            next.assign(count, *seconds.number());
        } else if (seconds.is_array()) {
            if (seconds.size() != count) return wrong(std::format("`seconds` as a list has one a step: {}", count));
            for (const auto& one : seconds.items()) next.push_back(one.number().value_or(-1));
        } else {
            return wrong("give `scale` (each time multiplied), or `seconds`: a number for every step, or a list of one a step");
        }
        for (const double one : next)
            if (one < least_seconds || one > most_seconds) return wrong(std::format("a step's time on screen is {} … {} s; this pace makes one {} s", least_seconds, most_seconds, one));
        std::string before;
        for (std::size_t index = 0; index < count; ++index) {
            before += std::format("{}{}", before.empty() ? "" : ",", steps[index].seconds);
            steps[index].seconds = next[index];
            answer.changed(std::to_string(index + 1), "seconds", "set", std::format("{}", next[index]));
        }
        if (!written()) return;
        answer.undo(std::format(R"({{"op":"replay.pace","seconds":[{}]}})", before));
        answer.data(std::format(R"({{"length":{}}})", starts().back()));
        return answer.result();
    }
    if (operation == "replay.film") {
        if (!impl_->owner.film)
            return answer.fail(openas::error_code::not_found,
                               "the owner of what this replay replays films it: open the replay where its application runs (Meng Studio's development player), which "
                               "films it as the page plays it");
        const auto fps_given = request["fps"].number().value_or(30);
        if (fps_given < 1 || fps_given > 60 || fps_given != std::floor(fps_given)) return wrong("`fps` is 1 … 60");
        fs::path out = os::fs::from_utf8(request["out"].text().value_or(""));
        if (out.empty()) {
            std::string stem = os::fs::utf8(impl_->file.filename());
            if (const auto dot = stem.find('.'); dot != std::string::npos) stem.resize(dot);
            out = impl_->file.parent_path() / std::format("{}.film", stem);
        }
        auto filmed = impl_->owner.film(impl_->replay, out, static_cast<int>(fps_given));
        if (!filmed) return answer.fail(openas::error_code::failed, filmed.error());
        answer.data(*filmed);
        return answer.result();
    }
    answer.fail(openas::error_code::not_found, std::format("`{}` is not one of the replay's operations", operation));
}

std::optional<meng::agent::Design::Place> ReplayDesign::place_of(const meng::agent::Request& request) const {
    const auto step = request[request.op == "replay.put" ? "at" : "step"].number();
    if (!step || request.op == "replay.steps" || request.op == "replay.film" || request.op == "replay.pace") return std::nullopt;
    const std::string property = request.op != "replay.set" ? std::string() : request["seconds"] && !request["caption"] ? std::string("seconds") : request["caption"] && !request["seconds"] ? std::string("caption") : std::string();
    return Place{.address = std::format("{}", static_cast<std::int64_t>(*step)), .property = property, .reach = {}};
}

std::expected<std::vector<meng::agent::DesignNode>, std::string> ReplayDesign::children(std::string_view address) {
    const auto& steps = impl_->replay.steps;
    if (!address.empty()) {
        std::size_t index = 0;
        if (std::from_chars(address.data(), address.data() + address.size(), index).ec == std::errc{} && index >= 1 && index <= steps.size())
            return std::vector<meng::agent::DesignNode>{};
        return std::unexpected(std::format("no step `{}`: the steps are 1 … {} (ask `tree`)", address, steps.size()));
    }
    std::vector<meng::agent::DesignNode> out;
    for (std::size_t index = 0; index < steps.size(); ++index)
        out.push_back({.address = std::to_string(index + 1), .kind = "step", .label = steps[index].caption.empty() ? std::format("step {}", index + 1) : steps[index].caption, .children = 0});
    return out;
}

std::expected<std::vector<meng::agent::DesignProperty>, std::string> ReplayDesign::properties(std::string_view address) {
    using meng::agent::ValueType;
    const meng::agent::Replay& replay = impl_->replay;
    if (address.empty())
        return std::vector<meng::agent::DesignProperty>{
            {.name = "doc", .type = ValueType::text, .value = json_text(replay.doc)},
            {.name = "subject", .type = ValueType::text, .value = json_text(replay.subject)},
            {.name = "branch", .type = ValueType::text, .value = json_text(replay.branch)},
            {.name = "length", .type = ValueType::number, .value = std::format("{}", starts().back()), .unit = "s"},
        };
    if (auto known = children(address); !known) return std::unexpected(known.error());
    std::size_t index = 0;
    (void)std::from_chars(address.data(), address.data() + address.size(), index);
    const ReplayStep& step = replay.steps[index - 1];
    std::string sources;
    for (const auto& [path, text] : step.texts) sources += std::format("{}{}", sources.empty() ? "" : ",", json_text(path));
    const auto set = [&](std::string_view property) { return std::format(R"({{"op":"replay.set","step":{},"{}":{{"$value":{{}}}}}})", index, property); };
    return std::vector<meng::agent::DesignProperty>{
        {.name = "caption", .type = ValueType::text, .value = json_text(step.caption), .write = set("caption")},
        {.name = "seconds", .type = ValueType::number, .value = std::format("{}", step.seconds), .unit = "s", .minimum = least_seconds, .maximum = most_seconds, .write = set("seconds")},
        {.name = "actor", .type = ValueType::text, .value = json_text(step.actor)},
        {.name = "node", .type = ValueType::text, .value = json_text(step.node)},
        {.name = "sources", .type = ValueType::json, .value = std::format("[{}]", sources)},
    };
}

std::expected<meng::agent::DesignTime, std::string> ReplayDesign::time(std::string_view at) {
    if (!at.empty()) return std::unexpected(std::format("a replay is timed whole: ask `time` with no `at` (`{}` is one of its steps)", at));
    const std::vector<double> start = starts();
    meng::agent::DesignTime out{.duration = start.back(), .rate = 30, .markers = {}, .spans = {}};
    const auto& steps = impl_->replay.steps;
    for (std::size_t index = 0; index < steps.size(); ++index) {
        out.markers.push_back({.name = std::format("step {}", index + 1), .time = start[index]});
        out.spans.push_back({.address = std::to_string(index + 1), .label = steps[index].caption, .start = start[index], .end = start[index + 1],
                             .write = std::format(R"({{"op":"replay.set","step":{},"seconds":{{"$value":{{}}}}}})", index + 1)});
    }
    return out;
}

std::vector<std::string> ReplayDesign::formats() const {
    if (!impl_->owner.picture) return {};
    return {std::string(meng::agent::rgba8)};
}

std::expected<meng::agent::Picture, std::string> ReplayDesign::preview(const meng::agent::PreviewAsk& ask) {
    if (!impl_->owner.picture) return std::unexpected("the owner of what this replay replays draws it: open the replay where its application runs");
    if (!ask.at.empty()) return std::unexpected("a replay is drawn whole: its moment is `time`");
    return impl_->owner.picture(impl_->replay, std::clamp(ask.time, 0.0, starts().back()), ask.scale);
}

std::map<std::string, std::string> ReplayDesign::texts() { return {{os::fs::utf8(impl_->file.filename()), impl_->text}}; }

std::expected<std::string, std::string> ReplayDesign::apply(const std::map<std::string, std::string>& texts, Reason reason) {
    (void)reason;
    const std::string name = os::fs::utf8(impl_->file.filename());
    const auto found = texts.find(name);
    if (found == texts.end()) return std::unexpected(std::format("a replay's one source is `{}`", name));
    if (found->second == impl_->text) return std::string("{\"changed\":[]}");
    auto read = meng::agent::read_replay(found->second, name);
    if (!read) return std::unexpected(read.error());
    if (!os::fs::write_atomic(impl_->file, found->second)) return std::unexpected(std::format("{}: not written", name));
    impl_->replay = std::move(*read);
    impl_->text = found->second;
    return std::format(R"({{"changed":[{}]}})", json_text(name));
}

std::string ReplayDesign::state() { return std::format("{:016x}", state_hash()); }

}  // namespace mstudio
