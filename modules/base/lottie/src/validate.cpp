// mlibs.lottie: a text held to the specification's JSON Schema, through mlibs.json's checker.
module mlibs.lottie;

import std;
import mlibs.json;

namespace mlibs::lottie {

std::vector<json::Problem> validate(std::string_view text, std::string file) {
    // The schema is read once; it is the program's own, so it reads.
    static const auto schema = json::Document::parse(lottie_schema, "lottie.schema.json");
    if (!schema)
        return {schema.error()};
    const auto document = json::Document::parse(text, std::move(file));
    if (!document)
        return {document.error()};
    auto problems = json::validate(*schema, *document);
    // `$version` is the specification's own annotation of its schema (its validator is told of it),
    // not a keyword a document is held to.
    std::erase_if(problems, [](const json::Problem& problem) {
        return problem.file == "lottie.schema.json" && problem.at == "/$version";
    });
    return problems;
}

}  // namespace mlibs::lottie
