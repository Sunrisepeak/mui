// The book of what participants did (meng.agent:acts).
module meng.agent;

import std;
import openas;
import mlibs.json;

namespace meng::agent {

namespace {

constexpr std::array<std::string_view, 14> kind_names{"look", "point", "select", "hold", "set", "type", "insert", "remove", "move", "run", "undo", "ask", "refuse", "say"};

}  // namespace

std::span<const std::string_view> act_kind_names() noexcept { return kind_names; }
std::string_view act_kind_name(ActKind kind) noexcept {
    const auto index = static_cast<std::size_t>(kind);
    return index < kind_names.size() ? kind_names[index] : kind_names.front();
}
std::optional<ActKind> parse_act_kind(std::string_view name) noexcept {
    const auto found = std::ranges::find(kind_names, name);
    return found == kind_names.end() ? std::nullopt : std::optional(static_cast<ActKind>(found - kind_names.begin()));
}

std::uint64_t Acts::begin(Act act) {
    act.number = ++last_;
    act.ended = -1;
    tell(act);
    return act.number;
}

void Acts::end(Act act) {
    if (act.ended < act.at) act.ended = act.at;
    // In the order of their numbers: one answered later comes among those that were answered before it.
    auto at = kept_.end();
    while (at != kept_.begin() && std::prev(at)->number > act.number) --at;
    if (capacity_ > 0) {
        if (kept_.size() >= capacity_) {
            if (at == kept_.begin()) return tell(act);  // older than all that are kept
            kept_.pop_front();
            at = kept_.end();
            while (at != kept_.begin() && std::prev(at)->number > act.number) --at;
        }
        kept_.insert(at, act);
    }
    tell(act);
}

void Acts::tell(const Act& act) {
    std::erase_if(told_, [](const auto& one) { return one.expired(); });
    // (A copy: one told may let go, or ask to be told.)
    for (const auto& one : std::vector(told_))
        if (const auto told = one.lock()) (*told)(act);
}

std::shared_ptr<void> Acts::on_act(Told told) {
    auto held = std::make_shared<Told>(std::move(told));
    told_.push_back(held);
    return held;
}

bool Acts::followed() const noexcept {
    return std::ranges::any_of(told_, [](const auto& one) { return !one.expired(); });
}

std::vector<Act> Acts::read(std::uint64_t since, std::string_view actor, std::size_t limit) const {
    std::vector<Act> out;
    for (const Act& act : kept_) {
        if (act.number <= since || (!actor.empty() && act.actor != actor)) continue;
        if (out.size() == limit) break;
        out.push_back(act);
    }
    return out;
}

const Act* Acts::of_batch(std::uint64_t batch) const noexcept {
    if (batch == 0) return nullptr;
    const auto found = std::ranges::find(kept_, batch, &Act::batch);
    return found == kept_.end() ? nullptr : &*found;
}

std::string json_of(const Act& act) {
    std::string out = std::format(R"({{"act":{},"by":{},"at":{:.3f},)", act.number, json_text(act.actor), act.at);
    if (act.ended >= 0) out += std::format("\"ended\":{:.3f},", act.ended);
    return out + what_of(act).substr(1);
}

std::string what_of(const Act& act) {
    std::string out = std::format(R"({{"kind":"{}","operation":{})", act_kind_name(act.kind), json_text(act.operation));
    if (!act.targets.empty()) {
        out += ",\"targets\":[";
        for (std::size_t index = 0; index < act.targets.size(); ++index)
            out += std::format(R"({}{{"subject":{},"at":{}}})", index ? "," : "", json_text(act.targets[index].subject), json_text(act.targets[index].at));
        out += "]";
    }
    if (act.place.count) {
        out += ",\"place\":[";
        for (std::size_t index = 0; index < act.place.count; ++index) out += std::format("{}{}", index ? "," : "", act.place.at[index]);
        out += "]";
    }
    if (act.time) out += std::format(",\"time\":{}", *act.time);
    if (!act.property.empty()) out += std::format(",\"property\":{}", json_text(act.property));
    if (!act.before.empty()) out += std::format(",\"before\":{}", act.before);
    if (!act.after.empty()) out += std::format(",\"after\":{}", act.after);
    if (!act.intent.empty()) out += std::format(",\"intent\":{}", json_text(act.intent));
    if (!act.code.empty()) out += std::format(",\"code\":{}", json_text(act.code));
    if (!act.text.empty()) out += std::format(",\"text\":{}", json_text(act.text));
    if (act.fact) out += std::format(",\"fact\":{}", act.fact);
    if (act.batch) out += std::format(",\"batch\":{}", act.batch);
    if (act.undoes) out += std::format(",\"undoes\":{}", act.undoes);
    return out + "}";
}

std::expected<Act, std::string> read_what(std::string_view json) {
    const auto parsed = mlibs::json::Document::parse(json, "act");
    const auto root = parsed ? parsed->root() : mlibs::json::Node{};
    const auto kind = parse_act_kind(root["kind"].text().value_or(""));
    if (!kind) {
        std::string kinds;
        for (const std::string_view name : kind_names) kinds += std::format("{}{}", kinds.empty() ? "" : ", ", name);
        return std::unexpected(std::format("`act` is what it was: its `kind` ({}), its `operation`, its `targets`", kinds));
    }
    const auto text = [](const mlibs::json::Node& node) { return std::string(node.text().value_or("")); };
    Act out;
    out.kind = *kind, out.operation = text(root["operation"]), out.property = text(root["property"]);
    for (const auto& target : root["targets"].items()) out.targets.push_back({text(target["subject"]), text(target["at"])});
    for (const auto& value : root["place"].items())
        if (const auto at = value.number(); at && out.place.count < out.place.at.size()) out.place.at[out.place.count++] = *at;
    if (const auto time = root["time"].number()) out.time = *time;
    if (const auto before = root["before"]) out.before = before.dump();
    if (const auto after = root["after"]) out.after = after.dump();
    out.intent = text(root["intent"]), out.code = text(root["code"]), out.text = text(root["text"]);
    return out;
}

}  // namespace meng::agent
