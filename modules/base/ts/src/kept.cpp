// mlibs.ts: what modules evaluated to, kept (kept.cppm).
module mlibs.ts;

import std;
import mcpplibs.os;
import mlibs.hash;

namespace mlibs::ts {
namespace kept {
namespace {

namespace fs = mcpplibs::os::fs;

struct Place {
    std::mutex mutex;
    std::filesystem::path directory;
    std::string made_by;
};
Place& place() {
    static Place one;
    return one;
}

// A kept result as bytes: numbers and texts one after another, each text after its length.
struct Writer {
    std::string bytes;
    void number(std::uint64_t value) { bytes.append(reinterpret_cast<const char*>(&value), sizeof(value)); }
    void text(std::string_view value) { number(value.size()), bytes.append(value); }
    template <class List, class Each>
    void list(const List& all, const Each& each) {
        number(all.size());
        for (const auto& one : all) each(one);
    }
};
struct Reader {
    std::string_view rest;
    bool good = true;
    std::uint64_t number() {
        std::uint64_t value = 0;
        if (rest.size() < sizeof(value)) return good = false, 0;
        std::memcpy(&value, rest.data(), sizeof(value));
        rest.remove_prefix(sizeof(value));
        return value;
    }
    std::string text() {
        const std::uint64_t size = number();
        if (size > rest.size()) return good = false, std::string();
        std::string out(rest.substr(0, size));
        rest.remove_prefix(size);
        return out;
    }
    // (No more of them than there are bytes left: a torn file asks for no room.)
    template <class List, class Each>
    void list(List& into, const Each& each) {
        const std::uint64_t count = number();
        if (count > rest.size()) good = false;
        for (std::uint64_t index = 0; good && index < count; ++index) into.push_back(each());
    }
};

constexpr std::string_view mark = "mlibs.ts kept 1";

// The file of what is asked, and what it has to have been made of besides files. None: nothing is kept here.
struct Entry {
    std::filesystem::path file;
    std::string made_of;
};
std::optional<Entry> entry_of(const Asked& asked) {
    if (!asked.options.texts.empty()) return std::nullopt;
    Place& held = place();
    const std::scoped_lock lock(held.mutex);
    if (held.directory.empty()) return std::nullopt;
    hash::Fnv1a from, where;
    from.str(held.made_by).str(asked.text);
    for (const NamedModule& one : asked.options.modules) from.str(one.name).str(one.source);
    where.str(asked.what).str(asked.options.exported).str(asked.options.calls ? "calls" : "").str(fs::generic_utf8(asked.options.root));
    return Entry{.file = held.directory / std::format("{:016x}", where.value()), .made_of = std::format("{:016x} {} {}", from.value(), asked.what, asked.options.exported)};
}
std::uint64_t text_of(const std::filesystem::path& file) {
    const auto text = fs::read(fs::extended(file));
    return text ? hash::fnv1a(*text) : 0;
}

// The kept result, opened past its head: every file it was made of is as it was.
std::optional<std::string> opened(const Entry& entry) {
    const auto all = fs::read(entry.file);
    if (!all) return std::nullopt;
    Reader in{.rest = std::string_view(*all)};
    if (in.text() != mark || in.text() != entry.made_of) return std::nullopt;
    const std::uint64_t whole = in.number();
    if (whole != hash::fnv1a(in.rest)) return std::nullopt;
    for (std::uint64_t left = in.number(); left > 0 && in.good; --left) {
        const std::string file = in.text();
        if (const std::uint64_t was = in.number(); !in.good || was == 0 || text_of(fs::from_utf8(file)) != was) return std::nullopt;
    }
    return in.good ? std::optional(std::string(in.rest)) : std::nullopt;
}
void write(const Entry& entry, std::span<const std::filesystem::path> files, std::string_view result) {
    // A file written a moment ago may have been written after it was read: what was made of it is kept the next time.
    for (const std::filesystem::path& file : files) {
        std::error_code error;
        const auto when = std::filesystem::last_write_time(fs::extended(file), error);
        if (error || std::filesystem::file_time_type::clock::now() - when < std::chrono::seconds(5)) return;
    }
    Writer body;
    body.list(files, [&](const std::filesystem::path& file) { body.text(fs::utf8(file)), body.number(text_of(file)); });
    body.bytes += result;
    Writer out;
    out.text(mark), out.text(entry.made_of), out.number(hash::fnv1a(body.bytes));
    out.bytes += body.bytes;
    std::error_code error;
    std::filesystem::create_directories(entry.file.parent_path(), error);
    static_cast<void>(fs::write_atomic(entry.file, out.bytes));  // (one not kept is evaluated, the next time)
}

void put(Writer& out, const Data& data) { out.text(data.kind), out.text(data.json), out.text(data.format); }
Data data_in(Reader& in) {
    Data out;
    out.kind = in.text(), out.json = in.text(), out.format = in.text();
    return out;
}

}  // namespace

std::optional<Data> data(const Asked& asked) {
    const auto entry = entry_of(asked);
    const auto held = entry ? opened(*entry) : std::nullopt;
    if (!held) return std::nullopt;
    Reader in{.rest = *held};
    Data out = data_in(in);
    return in.good && in.rest.empty() ? std::optional(std::move(out)) : std::nullopt;
}
void keep(const Asked& asked, const Data& made, std::span<const std::filesystem::path> files) {
    const auto entry = entry_of(asked);
    if (!entry) return;
    Writer out;
    put(out, made);
    write(*entry, files, out.bytes);
}

std::optional<Contents> contents(const Asked& asked) {
    const auto entry = entry_of(asked);
    const auto held = entry ? opened(*entry) : std::nullopt;
    if (!held) return std::nullopt;
    Reader in{.rest = *held};
    Contents out;
    const auto count = [&] { return static_cast<std::uint32_t>(in.number()); };
    const auto limit = [&] { return in.number() ? std::optional(std::bit_cast<double>(in.number())) : (static_cast<void>(in.number()), std::nullopt); };
    in.list(out.exports, [&] {
        Export one;
        one.address = in.text(), one.file = fs::from_utf8(in.text()), one.name = in.text(), one.data = data_in(in), one.problem = in.text();
        in.list(one.held, [&] {
            Held from;
            from.pointer = in.text(), from.address = in.text();
            return from;
        });
        in.list(one.made, count), in.list(one.called, count);
        return one;
    });
    in.list(out.files, [&] { return fs::from_utf8(in.text()); });
    in.list(out.knobs, [&] {
        Knob one;
        one.name = in.text(), one.value = std::bit_cast<double>(in.number());
        one.min = limit(), one.max = limit(), one.step = limit();
        one.file = in.text(), one.line = count(), one.column = count();
        return one;
    });
    in.list(out.literals, [&] {
        Literal one;
        one.file = in.text(), one.offset = in.number();
        return one;
    });
    in.list(out.calls, [&] {
        std::vector<CalledAt> way;
        in.list(way, [&] {
            CalledAt one;
            one.function = in.text(), one.at.file = in.text(), one.at.line = count(), one.at.column = count();
            return one;
        });
        return way;
    });
    return in.good && in.rest.empty() ? std::optional(std::move(out)) : std::nullopt;
}
void keep(const Asked& asked, const Contents& made) {
    const auto entry = entry_of(asked);
    if (!entry) return;
    Writer out;
    const auto count = [&](std::uint32_t value) { out.number(value); };
    const auto limit = [&](const std::optional<double>& value) { out.number(value ? 1 : 0), out.number(std::bit_cast<std::uint64_t>(value.value_or(0))); };
    out.list(made.exports, [&](const Export& one) {
        out.text(one.address), out.text(fs::utf8(one.file)), out.text(one.name), put(out, one.data), out.text(one.problem);
        out.list(one.held, [&](const Held& from) { out.text(from.pointer), out.text(from.address); });
        out.list(one.made, count), out.list(one.called, count);
    });
    out.list(made.files, [&](const std::filesystem::path& file) { out.text(fs::utf8(file)); });
    out.list(made.knobs, [&](const Knob& one) {
        out.text(one.name), out.number(std::bit_cast<std::uint64_t>(one.value));
        limit(one.min), limit(one.max), limit(one.step);
        out.text(one.file), count(one.line), count(one.column);
    });
    out.list(made.literals, [&](const Literal& one) { out.text(one.file), out.number(one.offset); });
    out.list(made.calls, [&](const std::vector<CalledAt>& way) {
        out.list(way, [&](const CalledAt& one) { out.text(one.function), out.text(one.at.file), count(one.at.line), count(one.at.column); });
    });
    write(*entry, made.files, out.bytes);
}

}  // namespace kept

void keep_evaluated(std::filesystem::path directory, std::string made_by) {
    kept::Place& held = kept::place();
    const std::scoped_lock lock(held.mutex);
    held.directory = std::move(directory), held.made_by = std::move(made_by);
}

}  // namespace mlibs::ts
