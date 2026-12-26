// meng.agent:proxy (proxy.cppm): a subject reached through a session, its operations sent and its facets read back.
module meng.agent;

import std;
import openas;
import mlibs.base64;
import mlibs.json;
import meng.agent.control;

namespace meng::agent {

namespace {

using Node = mlibs::json::Node;

std::string text_of(const Node& node) { return node.text().value_or(""); }
// A request inside an answer (a property's `write`): as JSON, or none.
std::string request_of(const Node& node) { return node.is_object() ? node.dump() : std::string(); }
std::vector<std::string> texts_of(const Node& node) {
    std::vector<std::string> out;
    for (const auto& each : node.items()) out.push_back(text_of(each));
    return out;
}
// The same, one after another with a space between.
std::string words_of(const Node& node) {
    std::string out;
    for (const std::string& each : texts_of(node)) out += out.empty() ? each : " " + each;
    return out;
}
template <std::size_t N>
std::array<double, N> numbers_of(const Node& node, std::array<double, N> otherwise) {
    for (std::size_t index = 0; index < N; ++index) otherwise[index] = node[index].number().value_or(otherwise[index]);
    return otherwise;
}
std::string number_json(double value) { return std::isfinite(value) ? std::format("{}", value) : std::string("0"); }

}  // namespace

// Shared with the reply that fills it, which may outlive the proxy.
struct ProxySubject::Asked {
    std::string request;
    std::vector<mlibs::json::Document> records;
    std::optional<int> ended;  // its result's exit code
    [[nodiscard]] const mlibs::json::Document* of(std::string_view kind) const {
        const auto found = std::ranges::find_if(records, [&](const mlibs::json::Document& record) { return record.root()["kind"].text() == kind; });
        return found == records.end() ? nullptr : &*found;
    }
    // Its error in words (none: it was done, or has not ended).
    [[nodiscard]] std::optional<std::string> failure() const {
        if (const auto* error = of("error")) return text_of(error->root()["text"]);
        if (ended && *ended != openas::exit_code::done) return std::format("it ended with {}", *ended);
        return std::nullopt;
    }
};

struct ProxySubject::Owed {
    std::shared_ptr<Asked> asked;
    Answer answer;
    std::size_t given = 0;  // its records passed on
    openas::Effect effect = openas::Effect::read;
    bool took = false;  // what it changed is told
    std::string operation;
    std::chrono::steady_clock::time_point began = std::chrono::steady_clock::now();
    std::optional<std::size_t> said;  // its data record's number
};

ProxySubject::ProxySubject(Session& session, ProxyOptions options) : session_(session), options_(std::move(options)) {}
ProxySubject::~ProxySubject() { drop(std::format("`{}` is not held here any more", options_.name)); }

std::shared_ptr<ProxySubject::Asked> ProxySubject::send(std::string request) {
    auto asked = std::make_shared<Asked>();
    asked->request = std::move(request);
    session_.request(asked->request, [asked](std::string_view line) {
        if (asked->ended) return;
        auto record = mlibs::json::Document::parse(line, "record");
        if (!record || !record->root().is_object()) return;  // no record: what a program prints beside them
        if (record->root()["kind"].text() == "result") asked->ended = static_cast<int>(record->root()["exitCode"].integer().value_or(openas::exit_code::failed));
        asked->records.push_back(std::move(*record));
    });
    return asked;
}

bool ProxySubject::wait(const Asked& asked, std::chrono::milliseconds most) {
    const auto until = std::chrono::steady_clock::now() + most;
    while (!asked.ended) {
        session_.poll();
        if (asked.ended || std::chrono::steady_clock::now() >= until) break;
        std::this_thread::sleep_for(std::chrono::microseconds(50));
    }
    return asked.ended.has_value();
}

void ProxySubject::met(const Node& said) {
    here_ = true;
    const auto can = said["capabilities"];
    capabilities_ = {.observation = can["observation"].boolean().value_or(true), .budget = can["budget"].boolean().value_or(false), .control = can["control"].boolean().value_or(true),
                     .time = can["time"].boolean().value_or(false), .causes = can["causes"].boolean().value_or(false), .provenance = can["provenance"].boolean().value_or(false),
                     .preview = can["preview"].boolean().value_or(false), .history = can["history"].boolean().value_or(false)};
    // The facets that only read. Its sources are changed by its operations there, so they are not offered here; nor is
    // another state of them (`diff`), nor the reach of its writes.
    facets_ = {};
    designed_ = said["design"].is_object();
    const auto has = texts_of(said["design"]["facets"]);
    const auto facet = [&](std::string_view name) { return std::ranges::contains(has, name); };
    if (designed_)
        facets_ = {.operations = facet("operations"), .structure = facet("structure"), .properties = facet("properties"), .preview = facet("preview"), .time = facet("time"),
                   .space = facet("space"), .assets = facet("assets"), .world = facet("world")};
    const std::string hash = text_of(said["hash"]);
    std::uint64_t state = 0;
    std::from_chars(hash.data(), hash.data() + hash.size(), state, 16);
    if (state != state_) kept_.clear();
    state_ = state;
    looked_ = std::chrono::steady_clock::now();
}

std::expected<void, std::string> ProxySubject::meet(std::chrono::milliseconds wait_most) {
    const auto asked = send(R"({"op":"subjects"})");
    if (!wait(*asked, wait_most)) return std::unexpected(std::format("nothing answered `subjects` within {} ms", wait_most.count()));
    if (const auto failed = asked->failure()) return std::unexpected(std::format("`subjects` was refused: {}", *failed));
    const auto* data = asked->of("data");
    std::string others;
    if (data)
        for (const auto& each : data->root()["data"]["subjects"].items()) {
            if (each["name"].text() == options_.name) {
                met(each);
                return {};
            }
            others += std::format("{}`{}`", others.empty() ? "" : ", ", text_of(each["name"]));
        }
    return std::unexpected(std::format("no subject `{}` is there (there {}: {})", options_.name, others.contains(',') ? "are" : "is", others.empty() ? "none" : others));
}

void ProxySubject::operate(std::string_view operation, const Request& request, Answer& answer) {
    const auto entry = std::ranges::find(options_.operations, operation, [](const control::CatalogEntry& each) { return each.operation.name; });
    // As it came, less what this side's session read of it: who may, and what it is numbered here, are decided here.
    std::string line = std::format(R"({{"op":{})", json_text(operation));
    if (request.document)
        for (const auto& [name, value] : request.document->root().members())
            if (name != "op" && name != "re" && name != "approval" && name != "changes") line += std::format(",{}:{}", json_text(name), value.dump());
    const bool writes = entry == options_.operations.end() || entry->operation.effect != openas::Effect::read;
    auto asked = send(line + (writes ? R"(,"changes":true})" : "}"));
    owed_.push_back({.asked = asked, .answer = answer.later(), .given = 0, .effect = entry == options_.operations.end() ? openas::Effect::external : entry->operation.effect,
                     .operation = std::string(operation)});
    if (wait(*asked, options_.within)) deliver();
}

// What it changed and the request that takes it back, from where it says them — a kernel's session in the result, a
// program that knows no kernel in its data: this side's book of changes has them, once.
void ProxySubject::took(Owed& owed, const mlibs::json::Node& said) {
    if (owed.effect == openas::Effect::read || owed.took || !said.is_object()) return;
    const bool undo = said["undo"].is_object() || said["undo"].is_array();
    if (said["changed"].size() == 0 && !undo) return;
    owed.took = true;
    for (const auto& change : said["changed"].items())
        owed.answer.changed(text_of(change["at"]), text_of(change["property"]), change["kind"].text().value_or("set"), change["value"] ? change["value"].dump() : std::string());
    if (said["changed"].size() == 0) owed.answer.changed("", "", "set");
    if (undo) owed.answer.undo(said["undo"].dump());
}

// The records that came passed on, and the answers that ended ended.
void ProxySubject::deliver() {
    for (std::size_t index = 0; index < owed_.size();) {
        Owed& owed = owed_[index];
        for (; owed.given < owed.asked->records.size(); ++owed.given) {
            const auto record = owed.asked->records[owed.given].root();
            const std::string kind = text_of(record["kind"]);
            if (kind == "result") {
                // What changed is where a kernel's session says it, the result; a program that knows none says it in its data.
                if (record["changed"].size() == 0 && owed.said) took(owed, owed.asked->records[*owed.said].root()["data"]);
                took(owed, record);
                break;
            }
            if (kind == "data") {
                const auto data = record["data"];
                owed.said = owed.given;
                std::string text = data.dump();
                if (!options_.content.empty() && data.is_object() && !data[openas::content::key])
                    text = std::format("{{\"{}\":{}{}{}", openas::content::key, json_text(options_.content), data.size() ? "," : "", std::string_view(text).substr(1));
                owed.answer.data(text);
            } else if (kind == "notice") {
                owed.answer.notice(text_of(record["text"]));
            } else if (kind == "error") {
                owed.answer.error(text_of(record["code"]), text_of(record["text"]), record["next"].is_array() ? record["next"].dump() : std::string());
            }
        }
        if (!owed.asked->ended) {
            ++index;
            continue;
        }
        Owed ended = std::move(owed);
        owed_.erase(owed_.begin() + static_cast<std::ptrdiff_t>(index));
        // Its state is another: read with the answer where it comes at once, else at the next poll.
        if (ended.effect != openas::Effect::read) {
            kept_.clear();
            if (!meet(options_.within)) looked_ = {};
        }
        if (options_.answered)
            options_.answered(ended.operation, std::chrono::duration<double>(std::chrono::steady_clock::now() - ended.began).count(), ended.asked->failure().has_value());
        ended.answer.result(*ended.asked->ended);
    }
}

void ProxySubject::poll() {
    session_.poll();
    deliver();
    if (state_asked_ && state_asked_->ended) {
        if (const auto* data = state_asked_->of("data")) {
            here_ = false;
            for (const auto& each : data->root()["data"]["subjects"].items())
                if (each["name"].text() == options_.name) met(each);
        }
        state_asked_.reset();
    }
    if (!state_asked_ && std::chrono::steady_clock::now() - looked_ >= options_.every) {
        looked_ = std::chrono::steady_clock::now();
        state_asked_ = send(R"({"op":"subjects"})");
    }
}

void ProxySubject::drop(std::string_view why) {
    for (Owed& owed : std::exchange(owed_, {})) owed.answer.fail(openas::error_code::failed, why);
    state_asked_.reset();
}
void ProxySubject::forget() {
    kept_.clear();
    looked_ = {};
}

// ── its design ──────────────────────────────────────────────────────────────────────────────────────────────────────

std::expected<std::shared_ptr<const mlibs::json::Document>, std::string> ProxySubject::read(std::string request) {
    const auto now = std::chrono::steady_clock::now();
    // The same state, the same answer; a subject that gives no state is read again as often as its state would be.
    if (const auto found = kept_.find(request); found != kept_.end() && found->second.state == state_ && (state_ != 0 || now - found->second.when < options_.every)) return found->second.data;
    const auto asked = send(request);
    if (!wait(*asked, options_.reading)) return std::unexpected(std::format("it did not answer within {} ms", options_.reading.count()));
    if (const auto failed = asked->failure()) return std::unexpected(*failed);
    const auto* data = asked->of("data");
    if (!data) return std::unexpected(std::string("it answered no data"));
    auto held = mlibs::json::Document::parse(data->root()["data"].dump(), "data");
    if (!held) return std::unexpected(held.error().text());
    auto shared = std::make_shared<const mlibs::json::Document>(std::move(*held));
    kept_[std::move(request)] = {.state = state_, .when = now, .data = shared};
    return shared;
}

std::expected<std::vector<DesignNode>, std::string> ProxySubject::children(std::string_view address) {
    std::vector<DesignNode> out;
    for (std::int64_t cursor = 0;;) {
        auto page = read(std::format(R"({{"op":"tree","subject":{},"at":{},"limit":1000,"cursor":{}}})", json_text(options_.name), json_text(address), cursor));
        if (!page) return std::unexpected(page.error());
        const auto root = (*page)->root();
        for (const auto& node : root["nodes"].items())
            out.push_back({.address = text_of(node["address"]), .kind = text_of(node["kind"]), .label = text_of(node["label"]),
                           .children = static_cast<std::size_t>(std::max<std::int64_t>(0, node["children"].integer().value_or(0)))});
        const auto next = root["cursor"].integer();
        if (!next || *next <= cursor) return out;
        cursor = *next;
    }
}

std::vector<NodeKind> ProxySubject::kinds() const {
    std::vector<NodeKind> out;
    // (Reading asks the session: the kinds are the subject's, not this object's.)
    auto page = const_cast<ProxySubject*>(this)->read(std::format(R"({{"op":"tree","subject":{},"limit":1,"kinds":true}})", json_text(options_.name)));
    if (!page) return out;
    for (const auto& kind : (*page)->root()["kinds"].items())
        out.push_back({.kind = text_of(kind["kind"]), .summary = text_of(kind["summary"]), .insert = request_of(kind["insert"]), .remove = request_of(kind["remove"]),
                       .move = request_of(kind["move"]), .duplicate = request_of(kind["duplicate"])});
    return out;
}

std::expected<std::vector<DesignProperty>, std::string> ProxySubject::properties(std::string_view address) {
    auto page = read(std::format(R"({{"op":"props","subject":{},"at":{}}})", json_text(options_.name), json_text(address)));
    if (!page) return std::unexpected(page.error());
    std::vector<DesignProperty> out;
    for (const auto& property : (*page)->root()["properties"].items())
        out.push_back({.name = text_of(property["name"]),
                       .type = parse_value_type(text_of(property["type"])).value_or(ValueType::json),
                       .value = property["value"] ? property["value"].dump() : std::string("null"),
                       .values = words_of(property["values"]),
                       .unit = text_of(property["unit"]),
                       .minimum = property["minimum"].number(),
                       .maximum = property["maximum"].number(),
                       .animatable = property["animatable"].boolean().value_or(false),
                       .optional = property["optional"].boolean().value_or(false),
                       .write = request_of(property["write"]),
                       .computed = text_of(property["computed"]),
                       .fallback = property["fallback"] ? property["fallback"].dump() : std::string()});
    return out;
}

std::expected<DesignTime, std::string> ProxySubject::time(std::string_view at) {
    auto page = read(std::format(R"({{"op":"time","subject":{},"at":{},"limit":2000}})", json_text(options_.name), json_text(at)));
    if (!page) return std::unexpected(page.error());
    const auto root = (*page)->root();
    DesignTime out{.duration = root["ends"].boolean().value_or(true) ? root["duration"].number().value_or(0) : std::numeric_limits<double>::infinity(),
                   .rate = root["rate"].number().value_or(60), .markers = {}, .spans = {}};
    for (const auto& marker : root["markers"].items()) out.markers.push_back({.name = text_of(marker["name"]), .time = marker["time"].number().value_or(0), .address = text_of(marker["address"]), .row = text_of(marker["row"])});
    for (const auto& row : root["rows"].items()) out.rows.push_back({.address = text_of(row["address"]), .label = text_of(row["label"]), .kind = text_of(row["kind"])});
    for (const auto& span : root["spans"].items())
        out.spans.push_back({.address = text_of(span["address"]), .label = text_of(span["label"]), .start = span["start"].number().value_or(0), .end = span["end"].number().value_or(0),
                             .write = request_of(span["write"]), .starts = request_of(span["starts"]), .moves = request_of(span["moves"]), .row = text_of(span["row"]),
                             .stretches = request_of(span["stretches"]), .splits = request_of(span["splits"]), .removes = request_of(span["removes"]),
                             .closes = request_of(span["closes"])});
    return out;
}

std::expected<Picture, std::string> ProxySubject::preview(const PreviewAsk& ask) {
    std::string request = std::format(R"({{"op":"preview","subject":{},"time":{},"scale":{})", json_text(options_.name), number_json(ask.time), number_json(ask.scale));
    if (!ask.at.empty()) request += std::format(R"(,"at":{})", json_text(ask.at));
    if (!ask.asset.empty()) request += std::format(R"(,"asset":{})", json_text(ask.asset));
    if (!ask.format.empty()) request += std::format(R"(,"format":{})", json_text(ask.format));
    auto page = read(request + "}");
    if (!page) return std::unexpected(page.error());
    const auto root = (*page)->root();
    Picture out{.format = text_of(root["format"]), .width = static_cast<std::uint32_t>(root["width"].integer().value_or(0)), .height = static_cast<std::uint32_t>(root["height"].integer().value_or(0)),
                .bytes = text_of(root["bytes"]), .sharp = root["sharp"].boolean().value_or(false),
                .pending = root["pending"].boolean().value_or(false)};
    if (root["encoding"].text() == "base64") {
        const auto bytes = mlibs::base64::decode(out.bytes);
        if (!bytes) return std::unexpected(std::string("its picture's bytes are no base64"));
        out.bytes.assign(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    }
    return out;
}

std::expected<std::vector<std::string>, std::string> ProxySubject::at(std::string_view of, double x, double y, double time) {
    auto page = read(std::format(R"({{"op":"at","subject":{},"of":{},"x":{},"y":{},"time":{}}})", json_text(options_.name), json_text(of), number_json(x), number_json(y), number_json(time)));
    if (!page) return std::unexpected(page.error());
    const auto root = (*page)->root();
    std::vector<std::string> out;
    if (const auto address = root["address"].text()) out.push_back(*address);
    for (std::string& each : texts_of(root["bearing"])) out.push_back(std::move(each));
    return out;
}

std::expected<SourcePlace, std::string> ProxySubject::source_of(std::string_view address) {
    auto page = read(std::format(R"({{"op":"sources","subject":{},"at":{}}})", json_text(options_.name), json_text(address)));
    if (!page) return std::unexpected(page.error());
    const auto root = (*page)->root();
    return SourcePlace{.path = text_of(root["path"]), .line = static_cast<std::size_t>(root["line"].integer().value_or(0)),
                       .column = static_cast<std::size_t>(root["column"].integer().value_or(0))};
}

std::expected<std::vector<DesignBox>, std::string> ProxySubject::boxes(std::string_view of, double time) {
    auto page = read(std::format(R"({{"op":"space","subject":{},"of":{},"time":{}}})", json_text(options_.name), json_text(of), number_json(time)));
    if (!page) return std::unexpected(page.error());
    std::vector<DesignBox> out;
    for (const auto& box : (*page)->root()["boxes"].items()) {
        const auto place = numbers_of<4>(box["box"], {});
        out.push_back({.address = text_of(box["address"]), .label = text_of(box["label"]), .x = place[0], .y = place[1], .width = place[2], .height = place[3],
                       .moves = {text_of(box["moves"][0]), text_of(box["moves"][1])}, .sizes = {text_of(box["sizes"][0]), text_of(box["sizes"][1])}});
    }
    return out;
}

std::expected<std::vector<DesignPlacement>, std::string> ProxySubject::placements(std::string_view of, double time) {
    auto page = read(std::format(R"({{"op":"space","subject":{},"of":{},"time":{},"dimensions":3}})", json_text(options_.name), json_text(of), number_json(time)));
    if (!page) return std::unexpected(page.error());
    std::vector<DesignPlacement> out;
    for (const auto& placed : (*page)->root()["placements"].items())
        out.push_back({.address = text_of(placed["address"]), .label = text_of(placed["label"]), .shape = text_of(placed["shape"]), .position = numbers_of<3>(placed["position"], {0, 0, 0}),
                       .size = numbers_of<3>(placed["size"], {1, 1, 1}), .rotation = numbers_of<4>(placed["rotation"], {0, 0, 0, 1}),
                       .colour = placed["colour"].is_array() ? std::optional(numbers_of<3>(placed["colour"], {0, 0, 0})) : std::nullopt, .moves = text_of(placed["moves"]),
                       .turns = text_of(placed["turns"]), .sizes = text_of(placed["sizes"])});
    return out;
}

std::expected<DesignForm, std::string> ProxySubject::form(std::string_view at, double time) {
    auto page = read(std::format(R"({{"op":"form","subject":{},"at":{},"time":{}}})", json_text(options_.name), json_text(at), number_json(time)));
    if (!page) return std::unexpected(page.error());
    const auto bytes = mlibs::base64::decode(text_of((*page)->root()["bytes"]));
    if (!bytes) return std::unexpected(std::format("the form of `{}` came torn", at));
    return DesignForm{.format = text_of((*page)->root()["format"]), .bytes = std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size())};
}

std::expected<std::vector<DesignAsset>, std::string> ProxySubject::assets() {
    std::vector<DesignAsset> out;
    for (std::int64_t cursor = 0;;) {
        auto page = read(std::format(R"({{"op":"assets","subject":{},"limit":2000,"cursor":{}}})", json_text(options_.name), cursor));
        if (!page) return std::unexpected(page.error());
        const auto root = (*page)->root();
        for (const auto& asset : root["assets"].items())
            out.push_back({.id = text_of(asset["id"]), .kind = text_of(asset["kind"]), .label = text_of(asset["label"]), .hash = text_of(asset["hash"]), .origin = text_of(asset["origin"]),
                           .license = text_of(asset["license"]), .uses = texts_of(asset["uses"]), .used_by = texts_of(asset["used_by"])});
        const auto next = root["cursor"].integer();
        if (!next || *next <= cursor) return out;
        cursor = *next;
    }
}

int serve(Session& session, std::istream& in, std::ostream& out) {
    for (std::string line; std::getline(in, line);) {
        if (line.ends_with('\r')) line.pop_back();
        if (line.empty()) continue;
        bool ended = false;
        session.request(line, [&](std::string_view record) {
            out << record << '\n';
            if (const auto read = mlibs::json::Document::parse(record, "record"); read && read->root()["kind"].text() == "result") ended = true;
        });
        while (!ended) {
            session.poll();
            if (!ended) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        out.flush();
    }
    return 0;
}

}  // namespace meng::agent
