// mstudio:reading — what the readers of Meng Studio's snapshots share: a text left out or asked for, and a snapshot
// parsed with its head checked.
module mstudio:reading;

import std;
import mlibs.json.reader;
import mlibs.xdef;

namespace mstudio {

struct TextReader : mlibs::json::Reader {
    using mlibs::json::Reader::Reader;

    // A text a snapshot may leave out, and one it must say.
    std::string optional(const mlibs::json::Node& at, std::string_view what) { return text(at, what).value_or(""); }
    std::string required(const mlibs::json::Node& at, std::string_view what) {
        if (!at) say(at, std::format("{} is missing", what));
        return optional(at, what);
    }
};

// The snapshot of a `kind`'s first major version, parsed: the document, or what is wrong with it (`written`: how one
// is written, said where its `$format` is another's).
std::expected<mlibs::json::Document, std::vector<mlibs::json::Problem>> snapshot_of(std::string_view snapshot, std::string_view file, std::string_view kind, std::string_view written) {
    auto document = mlibs::json::Document::parse(snapshot, std::string(file));
    if (!document) return std::unexpected(std::vector<mlibs::json::Problem>{document.error()});
    const auto root = document->root();
    if (const auto wrong = mlibs::xdef::format_problem(root["$format"].text(), kind, 1)) {
        mlibs::json::Reader reader(*document);
        reader.say(root, *wrong, std::string(written));
        return std::unexpected(std::move(reader.problems));
    }
    return std::move(*document);
}

}  // namespace mstudio
