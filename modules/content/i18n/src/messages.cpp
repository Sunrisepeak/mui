// Reading a catalog: the JSON a `*.messages.xdef.ts` evaluates to (D-139),
// `{"messages": {…}}`. Every message is parsed, and each problem keeps its
// line and column.
module mlibs.i18n.api;

import std;
import mlibs.xdef;
import mlibs.json.reader;

namespace mlibs::i18n {

namespace {

void collect(mlibs::json::Reader& read, const mlibs::json::Node& t, const std::string& prefix, Catalog& out) {
    for (const auto& [k, node] : t.members()) {
        const std::string key = prefix.empty() ? k : std::format("{}.{}", prefix, k);
        if (node.is_object()) {
            collect(read, node, key, out);
        } else if (const auto text = node.text()) {
            if (auto r = out.add(key, *text); !r) read.say(node, r.error());
        } else {
            read.say(node, std::format("`{}` is not a message (a string) or an object of them", key));
        }
    }
}

}  // namespace

std::expected<Catalog, std::vector<mlibs::json::Problem>> read_messages(std::string_view text, std::string_view file) {
    auto doc = mlibs::json::Document::parse(text, std::string(file));
    if (!doc) return std::unexpected(std::vector<mlibs::json::Problem>{doc.error()});
    mlibs::json::Reader read(*doc);
    const auto root = doc->root();
    // A reader's first check (D-209): the snapshot names its format.
    if (const auto wrong = mlibs::xdef::format_problem(root["$format"].text(), "messages", 1)) {
        read.say(root["$format"] ? root["$format"] : root, *wrong);
        return std::unexpected(std::move(read.problems));
    }
    read.object(root, {"messages", "$format"}, "a catalog", "{\"messages\": {…}}, as defineMessages evaluates");
    Catalog out;
    if (!root["messages"].is_object()) read.say(root, "a catalog is {\"messages\": {…}}: keys whose values are messages, or objects of them");
    else collect(read, root["messages"], "", out);
    if (!read.problems.empty()) return std::unexpected(std::move(read.problems));
    return out;
}

}  // namespace mlibs::i18n
