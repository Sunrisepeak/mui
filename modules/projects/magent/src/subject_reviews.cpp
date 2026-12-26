// meng.agent:subject — the session's requests about remarks and reviews: `annotate`, `annotations`, `resolve`, `reviews`,
// `review.*`, and the `mark` a write names (D-482..D-484). The book is meng.agent:annotations.
module meng.agent;

import std;
import openas;
import mlibs.json;
import meng.agent.control;

namespace meng::agent {

namespace {

constexpr std::string_view threads_here = R"({"op":"annotations"})";
constexpr std::string_view reviews_here = R"({"op":"reviews","open":true})";

// A request's numbers: all finite, or none.
std::optional<std::vector<double>> finite(const mlibs::json::Node& given) {
    if (!given.is_array()) return std::nullopt;
    std::vector<double> out;
    for (const auto& item : given.items()) {
        const auto value = item.number();
        if (!value || !std::isfinite(*value)) return std::nullopt;
        out.push_back(*value);
    }
    return out;
}

// A request's words: every item a text that says something.
std::optional<std::vector<std::string>> texts(const mlibs::json::Node& given) {
    if (!given.is_array()) return std::nullopt;
    std::vector<std::string> out;
    for (const auto& item : given.items()) {
        const auto value = item.text();
        if (!value || value->empty()) return std::nullopt;
        out.push_back(*value);
    }
    return out;
}

// A picture is a file's name among its review's: never a way out of that directory.
bool file_name(std::string_view name) {
    return !name.empty() && name != "." && name != ".." && name.find_first_of("/\\:") == std::string_view::npos;
}

constexpr std::array<std::string_view, 7> mark_members{"asks", "box", "ink", "pictures", "with", "puts", "seen"};

bool says_a_mark(const Request& request) {
    return std::ranges::any_of(mark_members, [&](std::string_view name) { return static_cast<bool>(request[name]); });
}

// What a request says of a mark, as a change to one: the members it has. Error: the first that does not read.
std::expected<std::function<void(Mark&)>, std::string> mark_said(const Request& request) {
    Mark said;
    const bool asks = static_cast<bool>(request["asks"]), box = static_cast<bool>(request["box"]), ink = static_cast<bool>(request["ink"]),
               pictures = static_cast<bool>(request["pictures"]), with = static_cast<bool>(request["with"]), puts = static_cast<bool>(request["puts"]), seen = static_cast<bool>(request["seen"]);
    if (asks) {
        const auto word = asks_named(request["asks"].text().value_or(""));
        if (!word) return std::unexpected(std::string("`asks` is change, question or keep"));
        said.asks = *word;
    }
    if (box) {
        const auto numbers = finite(request["box"]);
        if (!numbers || numbers->size() != 4 || (*numbers)[2] < 0 || (*numbers)[3] < 0)
            return std::unexpected(std::string("`box` is [x, y, width, height], fractions of the node's box"));
        said.box = std::array{(*numbers)[0], (*numbers)[1], (*numbers)[2], (*numbers)[3]};
    }
    if (ink) {
        const std::string wanted = "`ink` is lines, each [x, y, x, y, …] in fractions of the node's box, 4096 numbers in all at most";
        if (!request["ink"].is_array()) return std::unexpected(wanted);
        std::size_t all = 0;
        for (const auto& line : request["ink"].items()) {
            auto numbers = finite(line);
            if (!numbers || numbers->size() < 2 || numbers->size() % 2 != 0 || (all += numbers->size()) > 4096) return std::unexpected(wanted);
            said.ink.push_back(std::move(*numbers));
        }
    }
    if (pictures) {
        auto names = texts(request["pictures"]);
        if (!names || !std::ranges::all_of(*names, file_name)) return std::unexpected(std::string("`pictures` are files' names among the review's pictures"));
        said.pictures = std::move(*names);
    }
    if (with) {
        auto nodes = texts(request["with"]);
        if (!nodes) return std::unexpected(std::string("`with` names other nodes of the same subject"));
        said.with = std::move(*nodes);
    }
    if (puts) {
        const auto given = request["puts"];
        if (!given.is_object()) return std::unexpected(std::string("`puts` is {property: value}: what the node's properties should be"));
        for (const auto& [property, value] : given.members()) said.puts.emplace(property, value.dump());
        if (said.puts.size() > 16 || std::ranges::any_of(said.puts, [](const auto& one) { return one.first.empty() || one.second.size() > 4096; }))
            return std::unexpected(std::string("`puts` holds 16 properties at most, each value 4096 bytes of JSON at most"));
    }
    if (seen) {
        const auto given = request["seen"];
        if (!given.is_object()) return std::unexpected(std::string("`seen` is {size: [w, h], scale, time, source, values: {…}, picture}"));
        if (const auto size = finite(given["size"]); size && size->size() == 2) said.seen.size = std::array{(*size)[0], (*size)[1]};
        said.seen.scale = given["scale"].number().value_or(0);
        if (const auto time = given["time"].number()) said.seen.time = *time;
        said.seen.source = given["source"].text().value_or("");
        if (given["values"] && given["values"].is_object()) said.seen.values = given["values"].dump();
        said.seen.picture = given["picture"].text().value_or("");
        if (!said.seen.picture.empty() && !file_name(said.seen.picture)) return std::unexpected(std::string("`seen.picture` is a file's name among the review's pictures"));
    }
    return std::function<void(Mark&)>([=](Mark& mark) {
        if (asks) mark.asks = said.asks;
        if (box) mark.box = said.box;
        if (ink) mark.ink = said.ink;
        if (pictures) mark.pictures = said.pictures;
        if (with) mark.with = said.with;
        if (puts) mark.puts = said.puts;
        if (seen) {
            const std::string version = std::move(mark.seen.version);
            mark.seen = said.seen;
            mark.seen.version = version;
        }
    });
}

}  // namespace

// `annotate`, `annotations`, `resolve`: remarks on places, and their threads. Anyone here annotates and replies; a
// person's review resolves a thread (or opens it again). What a remark says comes back as data, with its author. An
// annotation made while its author makes a review is a mark of it, a draft that is its author's alone until handed over.
void SubjectSession::annotations_request(const Request& request, Answer& answer) {
    Annotations& book = *options_.annotations;
    const std::string by = openas::format(options_.actor);
    const std::string self = participant_of(by);
    const auto hidden = [&](const Annotation& one) {
        if (!one.mark || one.mark->state != MarkState::draft) return false;
        const Review* const of = book.review(one.mark->review);
        return !of || participant_of(of->by) != self;
    };
    const auto refused = [&](std::string_view code, std::string_view text, std::string_view why, std::string_view way) {
        answer.fail(code, text, openas::exit_code::failed, ways({way_out(why, way)}));
    };
    if (request.op == "annotations") {
        const std::string subject = request["subject"].text().value_or(""), at = request["at"].text().value_or("");
        std::string out;
        for (const Annotation& one : book.read({.subject = subject, .at = at, .open = request["open"].boolean().value_or(false)}))
            if (!hidden(one)) out += (out.empty() ? "" : ",") + json_of(one);
        answer.data(std::format(R"({{"annotations":[{}]}})", out));
        return answer.result();
    }
    const auto id = request["id"].integer();
    const auto found = id && *id > 0 ? book.find(static_cast<std::uint64_t>(*id)) : std::nullopt;
    if (request.op == "resolve") {
        if (options_.actor.kind != openas::Kind::person)
            return answer.fail(openas::error_code::refused, "a person's review resolves a thread; an agent replies to it (`annotate` with its `id`)", openas::exit_code::failed);
        if (!id) return answer.fail(openas::error_code::invalid_argument, "`resolve` names the thread: `id` (as `annotations` lists them)", openas::exit_code::failed);
        if (found && found->mark && found->mark->state == MarkState::draft)
            return refused(openas::error_code::refused, std::format("{} is a draft: `annotate` {{id, remove: true}} takes it out, `review.submit` hands it over", *id),
                           "the reviews here", reviews_here);
        const bool open = request["open"].boolean().value_or(false);
        if (auto done = book.resolve(static_cast<std::uint64_t>(*id), by, now(), open); !done)
            return refused(openas::error_code::not_found, done.error(), "the threads here", threads_here);
        hold_marks();
        answer.data(std::format(R"({{"id":{},"resolved":{}}})", *id, !open));
        return answer.result();
    }
    const std::string text = request["text"].text().value_or("");
    if (id) {
        if (!found || hidden(*found)) return refused(openas::error_code::not_found, std::format("no annotation {} here", *id), "the threads here", threads_here);
        if (found->mark && found->mark->state == MarkState::draft) {
            if (request["remove"].boolean().value_or(false)) {
                if (auto done = book.withdraw(found->id, by); !done) return refused(openas::error_code::refused, done.error(), "your review", reviews_here);
                answer.data(std::format(R"({{"id":{},"removed":true}})", *id));
                return answer.result();
            }
            const auto said = mark_said(request);
            if (!said) return refused(openas::error_code::invalid_argument, said.error(), "what a mark says", R"({"op":"describe","subject":"review"})");
            if (auto done = book.edit(found->id, by, text, now(), *said); !done)
                return refused(openas::error_code::refused, done.error(), "your review", reviews_here);
            answer.data(std::format(R"({{"id":{},"edited":true}})", *id));
            return answer.result();
        }
        if (says_a_mark(request) || request["remove"])
            return refused(openas::error_code::refused, std::format("{} is handed over or no mark: it takes a reply (`text`) alone", *id), "what is marked", reviews_here);
        if (text.empty()) return answer.fail(openas::error_code::invalid_argument, "an annotation says something: `text`", openas::exit_code::failed);
        if (request["ask"].boolean().value_or(false)) {
            if (auto done = book.ask(found->id, by, text, now()); !done)
                return refused(openas::error_code::refused, done.error(), "take the mark first", std::format(R"({{"op":"review.take","mark":{}}})", *id));
            hold_marks();
            answer.data(std::format(R"({{"id":{},"asked":true}})", *id));
            return answer.result();
        }
        if (auto done = book.reply(found->id, {.by = by, .text = text, .at = now()}); !done)
            return refused(openas::error_code::not_found, done.error(), "the threads here", threads_here);
        hold_marks();
        answer.data(std::format(R"({{"id":{},"replied":true}})", *id));
        return answer.result();
    }
    const Review* const own = book.making(by);
    if (!own && says_a_mark(request))
        return refused(openas::error_code::refused, "`asks`, `box`, `ink`, `pictures`, `with`, `puts` and `seen` are a review's mark's: begin one first", "begin a review",
                       R"({"op":"review.begin"})");
    const auto said = mark_said(request);
    if (!said) return refused(openas::error_code::invalid_argument, said.error(), "what a mark says", R"({"op":"describe","subject":"review"})");
    Mark mark;
    (*said)(mark);
    // A mark may show what it means: kept, drawn on or pictured.
    if (text.empty() && !(own && (mark.asks == Asks::keep || !mark.ink.empty() || !mark.pictures.empty() || !mark.puts.empty())))
        return answer.fail(openas::error_code::invalid_argument, "an annotation says something: `text`", openas::exit_code::failed);
    const std::string subject = request["subject"].text().value_or(""), at = request["at"].text().value_or("");
    const auto held = std::ranges::find(subjects_, subject, [](const Subject* each) { return each->name(); });
    if (held == subjects_.end())
        return refused(openas::error_code::not_found, std::format("no subject `{}` here: an annotation names a subject and an address in it (`at`)", subject), "who is here",
                       R"({"op":"subjects"})");
    // Its place: a node the subject's structure has, where it has one — or one the picture of a review had.
    if (Design* design = (*held)->design(); design && design->facets().structure && !at.empty())
        if (auto known = design->children(at); !known && !(own && !place_since(*options_.changes, own->cursor, subject, at).changes.empty()))
            return refused(openas::error_code::not_found, std::format("`{}` has no node `{}`: {}", subject, at, known.error()), "its nodes",
                           std::format(R"({{"op":"tree","subject":{}}})", json_text(subject)));
    const std::string property = request["property"].text().value_or("");
    const Remark first{.by = by, .text = text, .at = now()};
    if (!own) {
        answer.data(std::format(R"({{"id":{}}})", book.add(subject, at, property, first)));
        return answer.result();
    }
    mark.seen.version = own->version;
    if (!mark.seen.time) mark.seen.time = own->time;
    const std::uint64_t made = book.put(own->id, subject, at, property, first, std::move(mark), *options_.changes);
    answer.data(std::format(R"({{"id":{},"review":{},"number":{}}})", made, own->id, book.find(made)->mark->number));
    return answer.result();
}

// `reviews`, and `review.begin`, `.submit`, `.leave`, `.take`, `.done`. A review is its author's: a person's is begun
// and handed over over their own connection (no name makes a person, D-419).
void SubjectSession::review_request(const Request& request, Answer& answer) {
    Annotations& book = *options_.annotations;
    const std::string by = openas::format(options_.actor);
    const auto refused = [&](std::string_view code, std::string_view text, std::string_view why, std::string_view way) {
        answer.fail(code, text, openas::exit_code::failed, ways({way_out(why, way)}));
    };
    if (request.op == "reviews") {
        answer.data(std::format(R"({{"reviews":{}}})", book.list(by, request["open"].boolean().value_or(false), *options_.changes)));
        return answer.result();
    }
    if (request.op == "review.begin") {
        const auto version = request["version"];
        std::uint64_t cursor = options_.changes->last();
        if (version)
            if (const auto number = version.integer(); number && *number >= 0 && static_cast<std::uint64_t>(*number) <= cursor) cursor = static_cast<std::uint64_t>(*number);
        const std::uint64_t made = book.begin(by, cursor, version ? version.dump() : std::string(), request["time"].number(), now());
        answer.data(std::format(R"({{"review":{},"version":{}}})", made, book.review(made)->version));
        answer.next("[" + way_out("put a mark on a node", R"({"op":"annotate","subject":"<subject>","at":"<address>","text":"what to change","asks":"change"})") + "," +
                    way_out("hand the marks over", R"({"op":"review.submit"})") + "," + way_out("leave it, its drafts kept", R"({"op":"review.leave"})") + "]");
        return answer.result();
    }
    if (request.op == "review.submit" || request.op == "review.leave") {
        const Review* const own = book.making(by);
        if (!own) return refused(openas::error_code::not_found, "you are making no review", "begin one", R"({"op":"review.begin"})");
        const std::uint64_t id = own->id;
        if (request.op == "review.leave") {
            if (auto done = book.leave(by); !done) return refused(openas::error_code::not_found, done.error(), "the reviews here", reviews_here);
            answer.data(std::format(R"({{"review":{},"left":true}})", id));
            return answer.result();
        }
        const auto marks = book.submit(by, request["words"].text().value_or(""), now(), *options_.changes);
        if (!marks)
            return refused(openas::error_code::refused, marks.error(), "put a mark on a node",
                           R"({"op":"annotate","subject":"<subject>","at":"<address>","text":"what to change"})");
        hold_marks();
        answer.data(std::format(R"({{"review":{},"marks":{}}})", id, *marks));
        return answer.result();
    }
    if (request.op != "review.take" && request.op != "review.done")
        return refused(openas::error_code::not_found, std::format("there is no `{}`: review.begin, .submit, .leave, .take and .done", request.op), "how a review goes",
                       R"({"op":"describe","subject":"review"})");
    const auto id = request["mark"].integer();
    const auto one = id && *id > 0 ? book.find(static_cast<std::uint64_t>(*id)) : std::nullopt;
    if (!one || !one->mark || one->mark->state == MarkState::draft)
        return refused(openas::error_code::not_found, "`mark` names a review's mark handed over, by its id", "the marks here", reviews_here);
    if (request.op == "review.done") {
        if (auto done = book.done(one->id, by, request["text"].text().value_or(""), now()); !done)
            return refused(openas::error_code::refused, done.error(), "the marks here", reviews_here);
        hold_marks();
        const auto after = book.find(one->id);
        std::string batches;
        for (const std::uint64_t batch : after->mark->batches) batches += std::format("{}{}", batches.empty() ? "" : ",", batch);
        answer.data(std::format(R"({{"mark":{},"state":"done","batches":[{}]}})", *id, batches));
        return answer.result();
    }
    if (options_.actor.kind == openas::Kind::person)
        return refused(openas::error_code::refused, "an agent takes a mark; a person makes the change themselves and resolves it", "close the mark",
                       std::format(R"({{"op":"resolve","id":{}}})", *id));
    // Two takers at one place would each hold it against the other: the second waits.
    if (options_.claims && one->mark->state == MarkState::open) {
        std::vector<std::string> places{std::format("{}/{}", one->subject, one->address)};
        for (const std::string& other : one->mark->with) places.push_back(std::format("{}/{}", one->subject, other));
        for (const Claim& held : options_.claims->held(now())) {
            if (held.kind != ClaimKind::review || participant_of(held.actor) == participant_of(by)) continue;
            const auto other = book.find(held.mark);
            if (!other || !other->mark || other->mark->asks == Asks::keep) continue;
            for (const std::string& place : places)
                if (held.part == place || within(place, held.part) || within(held.part, place))
                    return refused(openas::error_code::refused,
                                   std::format("mark {} is at the same place, and {} has it: take this one when that is done", other->id, held.actor), "who has what",
                                   reviews_here);
        }
    }
    if (auto done = book.take(one->id, by); !done) return refused(openas::error_code::refused, done.error(), "the marks here", reviews_here);
    hold_marks();
    answer.data(std::format(R"({{"mark":{}}})", book.whole(one->id, *options_.changes)));
    answer.next("[" + way_out("say it is done", std::format(R"({{"op":"review.done","mark":{}}})", *id)) + "," +
                way_out("ask its reviewer back", std::format(R"({{"op":"annotate","id":{},"text":"…","ask":true}})", *id)) + "]");
    return answer.result();
}

std::expected<std::uint64_t, SubjectSession::Refused> SubjectSession::mark_of(const Request& request) const {
    const auto given = request["mark"];
    if (!given) return 0;
    const auto id = given.integer();
    const auto one = id && *id > 0 ? options_.annotations->find(static_cast<std::uint64_t>(*id)) : std::nullopt;
    if (!one || !one->mark || one->mark->state == MarkState::draft)
        return std::unexpected(Refused{openas::error_code::not_found, std::format("`mark` names a review's mark handed over, by its id: there is none {}", given.dump()),
                                       ways({way_out("the marks here", reviews_here)})});
    const Mark& mark = *one->mark;
    const bool takes = (mark.state == MarkState::taken || mark.state == MarkState::asked) &&
                       participant_of(mark.taker) == participant_of(openas::format(options_.actor));
    if (options_.actor.kind != openas::Kind::person && !takes)
        return std::unexpected(Refused{openas::error_code::refused,
                                       std::format("mark {} is {}: take it (`review.take`) before changing for it", *id,
                                                   mark.taker.empty() ? std::string(name(mark.state)) : std::format("{}'s", mark.taker)),
                                       ways({way_out("take the mark", std::format(R"({{"op":"review.take","mark":{}}})", *id)), way_out("who has what", reviews_here)})});
    return one->id;
}

}  // namespace meng::agent
