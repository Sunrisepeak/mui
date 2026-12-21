// meng.agent:annotations (annotations.cppm): the book of annotations.
module meng.agent;

import std;
import openas;
import mlibs.json;

namespace meng::agent {

namespace {

// Whether `address` is `node` or inside it ("sky/sun" is inside "sky").
bool at_or_inside(std::string_view address, std::string_view node) {
    return address == node || (address.size() > node.size() && address.starts_with(node) && address[node.size()] == '/');
}

}  // namespace

std::string json_of(const Annotation& annotation) {
    std::string thread;
    for (const Remark& remark : annotation.thread)
        thread += std::format(R"({}{{"by":{},"text":{},"at":{},"{}":"{}"}})", thread.empty() ? "" : ",", json_text(remark.by), json_text(remark.text), remark.at,
                              openas::content::key, openas::content::remark);
    std::string out = std::format(R"({{"id":{},"subject":{},"address":{},"property":{},"resolved":{},"detached":{},"thread":[{}])", annotation.id,
                                  json_text(annotation.subject), json_text(annotation.address), json_text(annotation.property), annotation.resolved, annotation.detached, thread);
    if (annotation.resolved) out += std::format(R"(,"resolved_by":{},"resolved_at":{})", json_text(annotation.resolved_by), annotation.resolved_at);
    return out + "}";
}

std::uint64_t Annotations::add(std::string subject, std::string address, std::string property, Remark first) {
    held_.push_back({.id = ++last_, .subject = std::move(subject), .address = std::move(address), .property = std::move(property), .thread = {std::move(first)},
                     .resolved = false, .resolved_by = {}, .resolved_at = 0, .detached = false});
    ++revision_;
    return last_;
}

std::expected<void, std::string> Annotations::reply(std::uint64_t id, Remark remark) {
    const auto found = std::ranges::find(held_, id, &Annotation::id);
    if (found == held_.end()) return std::unexpected(std::format("no annotation {} here", id));
    found->thread.push_back(std::move(remark));
    ++revision_;
    return {};
}

std::expected<void, std::string> Annotations::resolve(std::uint64_t id, std::string by, double at, bool open) {
    const auto found = std::ranges::find(held_, id, &Annotation::id);
    if (found == held_.end()) return std::unexpected(std::format("no annotation {} here", id));
    found->resolved = !open;
    found->resolved_by = open ? std::string() : std::move(by);
    found->resolved_at = open ? 0 : at;
    ++revision_;
    return {};
}

std::vector<Annotation> Annotations::read(const Asked& asked) const {
    std::vector<Annotation> out;
    for (const Annotation& one : held_)
        if ((asked.subject.empty() || one.subject == asked.subject) && (asked.at.empty() || at_or_inside(one.address, asked.at)) && (!asked.open || !one.resolved))
            out.push_back(one);
    return out;
}

std::optional<Annotation> Annotations::find(std::uint64_t id) const {
    const auto found = std::ranges::find(held_, id, &Annotation::id);
    if (found == held_.end()) return std::nullopt;
    return *found;
}

void Annotations::follow(std::span<const Delta> batch) {
    // Every change of the batch read against the addresses before it: a node moved carries what is at or inside it to
    // its new place; one removed detaches what is there; a detached one stays where it was (not carried by the node
    // that comes to its old place) until a node is put back there.
    for (Annotation& one : held_) {
        const std::string before = one.address;
        const bool was_detached = one.detached;
        std::optional<std::string> to;
        bool removed = false, inserted = false;
        for (const Delta& delta : batch) {
            if (delta.subject != one.subject) continue;
            if (delta.kind == "move" && !one.detached && !delta.value.empty() && at_or_inside(before, delta.address)) {
                auto parsed = mlibs::json::Document::parse(delta.value, "move");
                if (const auto place = parsed ? parsed->root().text() : std::nullopt; place && *place != delta.address)
                    to = *place + before.substr(delta.address.size());
            }
            if (delta.kind == "remove" && at_or_inside(before, delta.address)) removed = true;
            if (delta.kind == "insert" && at_or_inside(before, delta.address)) inserted = true;
        }
        if (to) one.address = *to;
        else if (removed && !one.detached) one.detached = true;
        else if (inserted && one.detached) one.detached = false;
        if (one.address != before || one.detached != was_detached) ++revision_;
    }
}

}  // namespace meng::agent
