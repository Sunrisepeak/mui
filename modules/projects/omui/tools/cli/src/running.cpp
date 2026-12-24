// A running application's operations behind the tool kernel (RC3.9): `omui agent <op> <app> …` and `omui page <op> …`
// are the protocol's catalogs (omui.agent: ui.*, and the verbs generate.*, task.*; a tool above adds its own, D-294) through
// meng.agent's command line — each operation's parameters its catalog's, in its order, with no table of their own.
// A ui.* operation goes out as the protocol's request ({"op":"snapshot",…}); a verb as `invoke`. The application
// decides what it admits; its records come back as they are.
module omui.cli;

import std;
import mlibs.base64;
import mlibs.image;
import mcpplibs.os;
import omui.core;
import omui.agent;
import meng.agent;

namespace omui::cli {

namespace {

// Who a command line acts as when it says no one.
constexpr std::string_view default_actor = "agent:omui-cli";

class Running final : public meng::agent::Subject {
public:
    Running(std::string_view name, std::span<const meng::agent::control::CatalogEntry> operations, meng::agent::control::Guide guide, std::string_view listing,
            const Transport& send)
        : name_(name), operations_(operations), guide_(guide), listing_(listing), send_(send) {}
    [[nodiscard]] std::string_view name() const noexcept override { return name_; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "openmui.tree@0.1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return operations_; }
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override { return guide_; }
    [[nodiscard]] std::string_view listing() const noexcept override { return listing_; }
    void operate(std::string_view op, const meng::agent::Request& request, meng::agent::Answer& answer) override;

private:
    std::string_view                              name_;
    std::span<const meng::agent::control::CatalogEntry> operations_;
    meng::agent::control::Guide                         guide_;
    std::string_view                              listing_;
    const Transport&                              send_;
};

void Running::operate(std::string_view op, const meng::agent::Request& request, meng::agent::Answer& answer) {
    auto asked = parse_json(request.document->root().dump());
    if (!asked || !asked->map()) return answer.fail("invalid-argument", "a request is a JSON object");
    std::erase_if(*asked->map(), [](const auto& member) { return member.first == "op" || member.first == "re"; });
    const auto entry = std::ranges::find(operations_, op, [](const auto& e) { return e.operation.name; });
    if (!asked->get("actor") && entry != operations_.end() && entry->operation.effect != openas::Effect::read) asked->set("actor", std::string(default_actor));
    Value wire;
    if (op.starts_with("ui.")) {
        wire.set("op", std::string(op.substr(3)));
        for (auto& [key, value] : *asked->map()) wire.set(key, std::move(value));
    } else {  // a verb: what the request itself carries stays beside it, the rest are its arguments
        wire.set("op", "invoke").set("verb", std::string(op));
        Value args(Value::Map{});
        for (auto& [key, value] : *asked->map()) {
            if (key == "actor" || key == "answer" || key == "dry_run") wire.set(key, std::move(value));
            else args.set(key, std::move(value));
        }
        wire.set("args", std::move(args));
    }
    // Waiting is the application's (ui.wait's timeout); the answer may take that long, and a little more.
    std::chrono::milliseconds limit = std::chrono::seconds(30);
    if (const Value* timeout = wire.get("timeout")) limit = std::chrono::milliseconds(static_cast<std::int64_t>(timeout->as_double() * 1000) + 5000);
    bool ended = false;
    for (const Value& record : send_(wire, limit)) {
        const std::string_view kind = record.get("kind") ? record.get("kind")->as_string() : std::string_view{};
        if (kind == "data") answer.data(record.get("data") ? record.get("data")->json() : std::string("null"));
        else if (kind == "notice") answer.notice(record.get("text") ? record.get("text")->as_string() : std::string_view{});
        else if (kind == "error")
            answer.error(record.get("code") ? record.get("code")->as_string() : "failed", record.get("text") ? record.get("text")->as_string() : std::string_view{},
                         record.get("next") ? record.get("next")->json() : std::string());
        else if (kind == "result") {
            answer.result(static_cast<int>(record.get("exitCode") ? record.get("exitCode")->as_int(1) : 1));
            ended = true;
        }
    }
    if (!ended) answer.fail("unavailable", "the application gave no answer");
}

// Whether the application answered that no subject of its has the operation `name`: a `not-found` that quotes it. The
// refusal's code and the name are what is read, not its sentence, which is the kernel's to word.
bool unknown_operation(const std::vector<Value>& records, std::string_view name) {
    return std::ranges::any_of(records, [&](const Value& record) {
        return record.get("kind") && record.get("kind")->as_string() == "error" && record.get("code") && record.get("code")->as_string() == "not-found" &&
               record.get("text") && record.get("text")->as_string().contains(std::format("operation `{}`", name));
    });
}

// Whether the application has a verb of that name, as it says (`describe`'s verbs).
bool offers_verb(const Transport& send, std::string_view name) {
    for (const Value& record : send(Value{}.set("op", "describe"), std::chrono::seconds(10)))
        if (const Value* data = record.get("data"); data && data->get("verbs") && data->get("verbs")->list())
            for (const Value& verb : *data->get("verbs")->list())
                if (verb.get("name") && verb.get("name")->as_string() == name) return true;
    return false;
}

// A request made by the words (`{"op": name, …}`) as the invoke of the verb of that name: what the request itself
// carries beside it (who acts, an answer, a dry run), the rest its arguments; who acts said where it was not.
Value as_invoke(const Value& request) {
    Value wire = Value{}.set("op", "invoke").set("verb", request.get("op") ? std::string(request.get("op")->as_string()) : std::string());
    Value args(Value::Map{});
    for (const auto& [key, value] : *request.map()) {
        if (key == "op" || key == "re") continue;
        if (key == "actor" || key == "answer" || key == "dry_run") wire.set(key, value);
        else args.set(key, value);
    }
    if (!wire.get("actor")) wire.set("actor", std::string(default_actor));
    return wire.set("args", std::move(args));
}

// `--out FILE`: what an answer carries to keep — a picture (base64), its vectors (svg), a trace (chrome) — written
// there, the record saying where; the command line's own, as a person keeps a file.
std::string kept(std::string_view line, const std::string& file, std::ostream& err, bool& failed) {
    auto record = parse_json(line);
    if (!record || !record->get("kind") || record->get("kind")->as_string() != "data" || !record->get("data") || !record->get("data")->map()) return std::string(line);
    Value data = *record->get("data");
    // A moment's raw pixels (`preview`) are kept as a picture a program opens.
    if (const Value* format = data.get("format"); format && format->as_string() == meng::agent::rgba8 && data.get("bytes") && data.get("width") && data.get("height"))
        if (const auto pixels = mlibs::base64::decode(data.get("bytes")->as_string())) {
            const mlibs::image::Image picture{.width = static_cast<int>(data.get("width")->as_int()), .height = static_cast<int>(data.get("height")->as_int()), .rgba = {pixels->begin(), pixels->end()}};
            if (picture.rgba.size() == static_cast<std::size_t>(picture.width) * static_cast<std::size_t>(picture.height) * 4)
                if (const auto png = mlibs::image::encode_png(mlibs::image::view(picture))) {
                    std::erase_if(*data.map(), [](const auto& member) { return member.first == "bytes" || member.first == "encoding"; });
                    data.set("format", "image/png").set("base64", mlibs::base64::encode(*png));
                }
        }
    for (const std::string_view key : {"base64", "svg", "chrome"}) {
        const Value* held = data.get(key);
        if (!held) continue;
        std::string bytes(held->as_string());
        if (key == "base64") {
            auto decoded = mlibs::base64::decode(bytes);
            if (!decoded) {
                err << decoded.error() << '\n';
                failed = true;
                return std::string(line);
            }
            bytes.assign(reinterpret_cast<const char*>(decoded->data()), decoded->size());
        }
        if (auto written = mcpplibs::os::fs::write_atomic(file, bytes); !written) {
            err << written.error().message() << '\n';
            failed = true;
            return std::string(line);
        }
        std::erase_if(*data.map(), [&](const auto& member) { return member.first == key; });
        data.set("file", file);
        std::erase_if(*record->map(), [](const auto& member) { return member.first == "data"; });
        return record->set("data", std::move(data)).json();
    }
    return std::string(line);
}

}  // namespace

int print_records(std::vector<Value> records, std::ostream& out) {
    int code = 1;
    for (Value& record : records) {
        if (record.map()) std::erase_if(*record.map(), [](const auto& member) { return member.first == "re"; });
        if (record.get("kind") && record.get("kind")->as_string() == "result") code = static_cast<int>(record.get("exitCode") ? record.get("exitCode")->as_int(1) : 1);
        out << record.json() << '\n';
    }
    return code;
}

int call(std::vector<std::string> words, std::string_view self, const Transport& send, std::ostream& out, std::ostream& err) {
    const std::optional<std::string> actor = take_option(words, "--actor"), file = take_option(words, "--out");
    const auto refused = [&](std::string_view why) {
        err << self << " call: " << why << '\n';
        return 2;
    };
    if (words.empty()) return refused(R"(needs a request: '{"op":"snapshot","depth":1}')");
    // (a word left over is an option misspelt or a second request: said, for what is dropped in silence is believed done)
    if (words.size() > 1) return refused(std::format("`{}` is not read: one request, then --actor A and --out FILE; its parameters stand inside it", words[1]));
    auto request = parse_json(words.front());
    if (!request) return refused(std::format("the request: {}", request.error().text()));
    if (!request->map()) return refused("a request is a JSON object");
    if (actor && !request->get("actor")) request->set("actor", *actor);
    std::vector<Value> records = send(*request, std::chrono::seconds(30));
    bool failed = false;
    if (file)
        for (Value& record : records)
            if (auto written = parse_json(kept(record.json(), *file, err, failed))) record = std::move(*written);
    const int code = print_records(std::move(records), out);
    return failed && code == 0 ? 1 : code;
}

int operate_running(std::vector<std::string> words, const Transport& send, std::ostream& out, std::ostream& err, std::span<const Verbs> more) {
    std::optional<std::string> out_file;
    if (const auto at = std::ranges::find(words, std::string("--out")); at != words.end() && at + 1 != words.end()) {
        out_file = *(at + 1);
        words.erase(at, at + 2);
    }
    Running ui("ui", agent::catalog, agent::guide, agent::listing, send);
    Running generate("generate", agent::generate::catalog, agent::generate::guide, agent::generate::listing, send);
    Running job("job", agent::jobs::catalog, agent::jobs::guide, agent::jobs::listing, send);
    // The catalogs a tool above carries (Meng Studio's design.*), each a subject beside the protocol's.
    std::vector<std::unique_ptr<Running>> carried_here;
    std::vector<meng::agent::Subject*> subjects{&ui, &generate, &job};
    for (const Verbs& verbs : more) subjects.push_back(carried_here.emplace_back(std::make_unique<Running>(verbs.name, verbs.operations, verbs.guide, verbs.listing, send)).get());
    meng::agent::SubjectSession session(subjects);
    // `describe` and `find` are the protocol's here (ui.describe, ui.find), as every name the ui catalog has.
    if (!words.empty() && std::ranges::any_of(agent::catalog, [&](const auto& e) { return e.operation.name == "ui." + words.front(); })) words.front() = "ui." + words.front();
    const std::vector<std::string_view> viewed(words.begin(), words.end());
    // An operation of a subject the application holds beside these (a site's pages, a game's world — the runtime's
    // other subjects), or who is there: no catalog of it is carried here, so the words make its request as any
    // command line's do (`site.search --query install`: {"op":"site.search","query":"install"}) and the
    // application's own session answers it — its refusal too, with the ways on.
    const auto carried = [&](std::string_view operation) {
        const auto has = [&](std::span<const meng::agent::control::CatalogEntry> catalog) { return std::ranges::any_of(catalog, [&](const auto& entry) { return entry.operation.name == operation; }); };
        return has(agent::catalog) || has(agent::generate::catalog) || has(agent::jobs::catalog) ||
               std::ranges::any_of(more, [&](const Verbs& verbs) { return has(verbs.operations); });
    };
    if (!words.empty() && (words.front() == "subjects" || (words.front().contains('.') && !carried(words.front())))) {
        const auto made = meng::agent::request_from(viewed);
        if (!made) {
            err << "omui: " << made.error() << '\n';
            return 2;
        }
        const auto request = parse_json(*made);
        if (!request || !request->map()) {
            err << "omui: the words make no request\n";
            return 2;
        }
        auto records = send(*request, std::chrono::seconds(30));
        // A verb of the application's own that no catalog here carries (a designer's design.*, linked from above,
        // D-294): no subject knows it as an operation, the application says it has it (`describe`), and it goes
        // again as an `invoke` — its arguments by name, what the request itself carries beside them.
        if (words.front() != "subjects" && unknown_operation(records, words.front()) && offers_verb(send, words.front()))
            records = send(as_invoke(*request), std::chrono::seconds(30));
        return print_records(std::move(records), out);
    }
    if (!out_file) return meng::agent::command_line(session, viewed, out, err, {.product = "ui"});
    std::ostringstream answered;
    const int code = meng::agent::command_line(session, viewed, answered, err, {.product = "ui"});
    bool failed = false;
    for (const auto line : std::views::split(answered.str(), '\n'))
        if (!line.empty()) out << kept(std::string_view(line.begin(), line.end()), *out_file, err, failed) << '\n';
    return failed ? 1 : code;
}

}  // namespace omui::cli
