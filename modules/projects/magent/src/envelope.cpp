module meng.agent;

import std;
import openas;
import mlibs.json;
import mlibs.quote;

namespace meng::agent {

std::string json_text(std::string_view text) {
    return mlibs::quote::json(text);
}

std::expected<Request, std::string> parse_request(std::string_view line) {
    auto parsed = mlibs::json::Document::parse(line, "request");
    if (!parsed) return std::unexpected(std::format("a request is one JSON object a line: {}", parsed.error().text()));
    auto document = std::make_shared<const mlibs::json::Document>(std::move(*parsed));
    const auto root = document->root();
    if (!root.is_object()) return std::unexpected(std::string("a request is one JSON object a line"));
    Request request;
    request.op = root["op"].text().value_or("");
    if (request.op.empty()) return std::unexpected(std::string("a request names its operation: \"op\""));
    if (const auto re = root["re"]) request.re = re.dump();
    request.answer = root["answer"].text().value_or("");
    request.document = std::move(document);
    return request;
}

std::expected<std::optional<std::array<double, 3>>, std::string> triple_of(const mlibs::json::Node& node, std::string_view name) {
    if (!node) return std::nullopt;
    const auto parts = node.items();
    std::array<double, 3> values{};
    for (std::size_t index = 0; index < 3; ++index) {
        const auto value = parts.size() == 3 ? parts[index].number() : std::nullopt;
        if (!value || !std::isfinite(*value)) return std::unexpected(std::format("`{}` is [x, y, z], three numbers", name));
        values[index] = *value;
    }
    return values;
}

std::string listed_within(std::string head, std::size_t count, std::optional<std::int64_t> budget, const std::function<std::string(std::size_t)>& item) {
    std::size_t shown = 0;
    for (; shown < count; ++shown) {
        std::string next = item(shown);
        if (shown) next.insert(0, ",");
        // What closes the answer (`],"more":N}`) still has to fit.
        if (budget && head.size() + next.size() + 22 > static_cast<std::size_t>(std::max<std::int64_t>(0, *budget))) break;
        head += next;
    }
    return head + std::format("],\"more\":{}}}", count - shown);
}

void answer_within(Answer& answer, std::optional<std::int64_t> budget, std::string_view data, std::string_view left_out) {
    if (budget && data.size() > static_cast<std::size_t>(std::max<std::int64_t>(0, *budget)))
        return answer.fail(openas::error_code::invalid_argument, std::format("`budget` {}: the least this answers, with {} left out, is {} bytes", *budget, left_out, data.size()));
    answer.data(data);
}

Answer::Answer(Reply reply, std::string re) : reply_(std::move(reply)), re_(std::move(re)) {}

void Answer::changed(std::string_view address, std::string_view property, std::string_view kind, std::string_view value, std::string_view before) {
    noted_->changes.push_back({std::string(address), std::string(property), std::string(kind), std::string(value), {}, std::string(before)});
}

void Answer::changed_in(std::string_view subject, std::string_view address, std::string_view property, std::string_view kind, std::string_view value) {
    noted_->changes.push_back({std::string(address), std::string(property), std::string(kind), std::string(value), std::string(subject)});
}

void Answer::undo(std::string_view request) { noted_->undo = std::string(request); }

void Answer::record(std::string_view kind, std::string_view members) {
    if (finished_ || !reply_) return;
    std::string line = std::format("{{\"kind\":{}", json_text(kind));
    if (!re_.empty()) line += std::format(",\"re\":{}", re_);
    if (!members.empty()) {
        line += ',';
        line += members;
    }
    if (kind == "result" && fact_ != 0 && !members.contains("\"fact\":")) line += std::format(",\"fact\":{}", fact_);
    if (kind == "error") {
        // Kept for the record of what was asked: a subject that writes its own records is read here.
        if (auto parsed = mlibs::json::Document::parse(std::format("{{{}}}", members), "record")) {
            code_ = parsed->root()["code"].text().value_or("");
            text_ = parsed->root()["text"].text().value_or("");
        }
    }
    // A success says what to send next — whoever writes the result (a subject that speaks records writes its own).
    if (kind == "result" && !next_.empty() && (members.contains("\"exitCode\":0,") || members.ends_with("\"exitCode\":0")) && !members.contains("\"next\":"))
        line += std::format(",\"next\":{}", next_);
    if (kind == "result" && tells_ && code_.empty() && !noted_->changes.empty()) {
        line += ",\"changed\":[";
        for (std::size_t index = 0; index < noted_->changes.size(); ++index) {
            const Noted::Change& change = noted_->changes[index];
            line += std::format("{}{{\"at\":{},\"property\":{},\"kind\":{}{}{}}}", index ? "," : "", json_text(change.address), json_text(change.property), json_text(change.kind),
                                change.value.empty() ? std::string() : std::format(",\"value\":{}", change.value),
                                change.subject.empty() ? std::string() : std::format(",\"subject\":{}", json_text(change.subject)));
        }
        line += std::format("]{}", noted_->undo.empty() ? std::string() : std::format(",\"undo\":{}", noted_->undo));
    }
    if (kind == "result" && also_)
        if (const std::string more = also_(); !more.empty()) line += ',' + more;
    line += '}';
    reply_(line);
    if (kind == "result") {
        finished_ = true;
        if (ended_) ended_(code_, text_);
        if (closed_) closed_(code_, text_);
    }
}

void Answer::data(std::string_view json) { record("data", std::format("\"data\":{}", json)); }
void Answer::notice(std::string_view text) { record("notice", std::format("\"text\":{}", json_text(text))); }
void Answer::error(std::string_view code, std::string_view text, std::string_view next, std::string_view way) {
    if (next.empty()) next = otherwise_;
    std::string members = std::format("\"code\":{},\"text\":{}", json_text(code), json_text(text));
    if (!way.empty()) members += std::format(",\"hint\":{}", json_text(way));  // the way out in words: openas's `hint` (§6.1)
    if (!next.empty()) members += std::format(",\"next\":{}", next);
    record("error", members);
}
void Answer::result(int exit_code) {
    record("result", std::format("\"exitCode\":{}", exit_code));
    finished_ = true;
}
void Answer::fail(std::string_view code, std::string_view text, int exit_code, std::string_view next) {
    error(code, text, next);
    result(exit_code);
}

std::string vector_json(float x, float y, float z) { return std::format("[{},{},{}]", x, y, z); }

std::string way_out(std::string_view why, std::string_view request) {
    return std::format("{{\"why\":{},\"request\":{}}}", json_text(why), request);
}

}  // namespace meng::agent
