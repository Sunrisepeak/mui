module mstudio.example.tables;

import std;
import openas;
import mcpplibs.os;
import meng.agent;
import meng.agent.control;
import mlibs.hash;
import mlibs.json;
import :catalog;

namespace mstudio::example {

namespace {

namespace agent = meng::agent;
namespace fs = mcpplibs::os::fs;
using agent::json_text;

// A table as its file has it: each line's bytes as they are, and its cells (RFC 4180: a cell in quotes holds commas,
// line breaks and doubled quotes).
struct Table {
    std::filesystem::path file;
    std::string name;
    struct Line {
        std::string text;  // with its line break
        std::vector<std::string> cells;
    };
    std::vector<Line> lines;  // the first names the columns
    std::string end = "\n";   // its line breaks

    [[nodiscard]] std::size_t rows() const noexcept { return lines.empty() ? 0 : lines.size() - 1; }
    [[nodiscard]] const std::vector<std::string>& columns() const { return lines.front().cells; }
    [[nodiscard]] const std::string& cell(std::size_t row, std::size_t column) const {
        static const std::string empty;
        const auto& cells = lines[row + 1].cells;
        return column < cells.size() ? cells[column] : empty;
    }
    // What a row is addressed by: its first cell, where that is a word no row before it has; else its place.
    [[nodiscard]] std::string key(std::size_t row) const {
        const std::string& first = cell(row, 0);
        const bool word = !first.empty() && std::ranges::all_of(first, [](char letter) { return std::isalnum(static_cast<unsigned char>(letter)) || letter == '-' || letter == '_' || letter == '.'; });
        const bool taken = std::ranges::any_of(std::views::iota(std::size_t{0}, row), [&](std::size_t before) { return cell(before, 0) == first; });
        return word && !taken ? first : std::format("row-{}", row + 1);
    }
};

std::string written(const std::string& cell) {
    if (cell.find_first_of(",\"\r\n") == std::string::npos) return cell;
    std::string out = "\"";
    for (const char letter : cell) out += letter == '"' ? std::string("\"\"") : std::string(1, letter);
    return out + "\"";
}
std::string line_of(const std::vector<std::string>& cells, std::string_view end) {
    std::string out;
    for (std::size_t index = 0; index < cells.size(); ++index) out += std::format("{}{}", index ? "," : "", written(cells[index]));
    return out + std::string(end);
}

std::expected<Table, std::string> read_table(const std::filesystem::path& file) {
    auto text = fs::read(file);
    if (!text) return std::unexpected(std::format("{}: {}", fs::utf8(file.filename()), text.error().message()));
    Table out{.file = file, .name = fs::utf8(file.stem()), .lines = {}};
    std::string line, cell;
    std::vector<std::string> cells;
    bool quoted = false;
    const auto finish = [&] {
        cells.push_back(std::exchange(cell, {}));
        out.lines.push_back({std::exchange(line, {}), std::exchange(cells, {})});
    };
    const std::string_view all = *text;
    for (std::size_t at = 0; at < all.size(); ++at) {
        const char letter = all[at];
        line += letter;
        if (quoted) {
            if (letter != '"') cell += letter;
            else if (at + 1 < all.size() && all[at + 1] == '"') cell += '"', line += all[++at];
            else quoted = false;
        } else if (letter == '"') quoted = true;
        else if (letter == ',') cells.push_back(std::exchange(cell, {}));
        else if (letter == '\n') {
            if (cell.ends_with('\r')) cell.pop_back(), out.end = "\r\n";
            finish();
        } else cell += letter;
    }
    if (!line.empty()) finish();
    std::erase_if(out.lines, [](const Table::Line& one) { return one.cells.size() == 1 && one.cells.front().empty(); });
    if (out.lines.empty()) return std::unexpected(std::format("{} is empty: its first line names its columns", fs::utf8(file.filename())));
    return out;
}
std::expected<void, std::string> write_table(const Table& table) {
    std::string text;
    for (std::size_t index = 0; index < table.lines.size(); ++index) {
        text += table.lines[index].text;
        if (index + 1 < table.lines.size() && !text.ends_with('\n')) text += table.end;  // a last line without a break, no longer last
    }
    if (auto done = fs::write_atomic(table.file, text); !done) return std::unexpected(std::format("{}: {}", fs::utf8(table.file.filename()), done.error().message()));
    return {};
}

std::vector<std::filesystem::path> files_of(const std::filesystem::path& directory) {
    std::vector<std::filesystem::path> out;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(directory, error))
        if (entry.is_regular_file(error) && entry.path().extension() == ".csv") out.push_back(entry.path());
    std::ranges::sort(out);
    return out;
}

// A row by its address: its table, read, and its place.
struct Row {
    Table table;
    std::size_t at = 0;
};
std::expected<Row, std::string> row_of(const std::filesystem::path& directory, std::string_view address) {
    const auto slash = address.find('/');
    const std::string name(address.substr(0, slash)), key(slash == std::string_view::npos ? std::string_view() : address.substr(slash + 1));
    for (const auto& file : files_of(directory)) {
        if (fs::utf8(file.stem()) != name) continue;
        auto table = read_table(file);
        if (!table) return std::unexpected(table.error());
        for (std::size_t row = 0; row < table->rows(); ++row)
            if (table->key(row) == key) return Row{std::move(*table), row};
        return std::unexpected(std::format("`{}` has no row `{}`", name, key));
    }
    return std::unexpected(std::format("no table `{}` is here", name));
}

bool number(const std::string& text) {
    double value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return !text.empty() && error == std::errc{} && end == text.data() + text.size() && std::isfinite(value) && text != "-0";
}
// What a column holds: numbers or truths where every cell that is not empty is one; else text.
agent::ValueType type_of(const Table& table, std::size_t column) {
    bool numbers = true, truths = true, any = false;
    for (std::size_t row = 0; row < table.rows(); ++row) {
        const std::string& cell = table.cell(row, column);
        if (cell.empty()) continue;
        any = true;
        numbers = numbers && number(cell);
        truths = truths && (cell == "true" || cell == "false");
    }
    return !any ? agent::ValueType::text : numbers ? agent::ValueType::number : truths ? agent::ValueType::boolean : agent::ValueType::text;
}
std::string value_of(const std::string& cell, agent::ValueType type) {
    if (type != agent::ValueType::text) return cell.empty() ? "null" : cell;
    return json_text(cell);
}
std::string cell_of(const mlibs::json::Node& value) { return value.is_string() ? *value.text() : value.is_null() || !value ? std::string() : value.dump(); }

}  // namespace

std::span<const agent::control::CatalogEntry> Tables::operations() const noexcept { return mstudio::example::catalog; }
agent::control::Guide Tables::guide() const noexcept { return mstudio::example::guide; }
std::string_view Tables::listing() const noexcept { return mstudio::example::listing; }

std::uint64_t Tables::state_hash() const {
    mlibs::hash::Fnv1a hash;
    for (const auto& file : files_of(directory_)) hash.str(fs::utf8(file.filename())).str(std::string(fs::read(file).value_or("")));
    return hash.value();
}

std::expected<std::vector<agent::DesignNode>, std::string> Tables::children(std::string_view address) {
    std::vector<agent::DesignNode> out;
    for (const auto& file : files_of(directory_)) {
        const auto table = read_table(file);
        if (address.empty()) {
            // One that does not read is listed all the same, without rows: a person sees it is there.
            out.push_back({.address = fs::utf8(file.stem()), .kind = "table", .label = table ? std::format("{} · {} rows", table->name, table->rows()) : table.error(), .children = table ? table->rows() : 0});
            continue;
        }
        if (address != fs::utf8(file.stem())) continue;
        if (!table) return std::unexpected(table.error());
        for (std::size_t row = 0; row < table->rows(); ++row)
            out.push_back({.address = std::format("{}/{}", table->name, table->key(row)), .kind = "row", .label = table->cell(row, 0).empty() ? table->key(row) : table->cell(row, 0), .children = 0});
        return out;
    }
    if (address.empty()) return out;
    if (row_of(directory_, address)) return out;  // a row has nothing inside it
    return std::unexpected(std::format("nothing is at `{}`", address));
}

std::vector<agent::NodeKind> Tables::kinds() const {
    return {{.kind = "table", .summary = "A table: its rows, in order", .insert = R"({"op":"tables.insert","table":{"$parent":{}},"index":{"$index":{}}})", .remove = {}, .move = {}},
            {.kind = "row", .summary = "A row of a table", .insert = {}, .remove = R"({"op":"tables.remove","at":{"$address":{}}})", .move = {},
             .duplicate = R"({"op":"tables.insert","table":{"$parent":{}},"index":{"$index":{}},"from":{"$address":{}}})"}};
}

std::expected<std::vector<agent::DesignProperty>, std::string> Tables::properties(std::string_view address) {
    std::vector<agent::DesignProperty> out;
    if (!address.contains('/')) {
        const auto rows = children(address);
        if (!rows) return std::unexpected(rows.error());
        out.push_back({.name = "rows", .type = agent::ValueType::integer, .value = std::format("{}", rows->size())});
        return out;
    }
    const auto row = row_of(directory_, address);
    if (!row) return std::unexpected(row.error());
    for (std::size_t column = 0; column < row->table.columns().size(); ++column) {
        const agent::ValueType type = type_of(row->table, column);
        out.push_back({.name = row->table.columns()[column], .type = type, .value = value_of(row->table.cell(row->at, column), type), .optional = type != agent::ValueType::text,
                       .write = std::format(R"({{"op":"tables.set","at":{},"column":{},"value":{{"$value":{{}}}}}})", json_text(address), json_text(row->table.columns()[column]))});
    }
    return out;
}

void Tables::operate(std::string_view operation, const agent::Request& request, agent::Answer& answer) {
    const auto missing = [&](const std::string& text) { answer.fail(openas::error_code::not_found, text, openas::exit_code::failed, std::format("[{}]", agent::way_out("the tables and their rows", R"({"op":"tree","subject":"tables","depth":2})"))); };
    // Done: written, what changed and the request that takes it back answered with it.
    const auto done = [&](const Table& table, const std::string& address, std::string_view property, std::string_view kind, const std::string& undo) {
        if (const auto kept = write_table(table); !kept) return answer.fail(openas::error_code::failed, kept.error());
        answer.changed(address, property, kind);
        answer.undo(undo);
        answer.data(std::format(R"({{"at":{},"undo":{}}})", json_text(address), undo));
        answer.result();
    };
    if (operation == "tables.read") {
        const std::string name = request["table"].text().value_or("");
        for (const auto& file : files_of(directory_)) {
            if (fs::utf8(file.stem()) != name) continue;
            const auto table = read_table(file);
            if (!table) return missing(table.error());
            const auto from = static_cast<std::size_t>(std::max<std::int64_t>(0, request["from"].integer().value_or(0)));
            const auto limit = static_cast<std::size_t>(std::clamp<std::int64_t>(request["limit"].integer().value_or(100), 1, 1000));
            std::vector<agent::ValueType> types;
            std::string columns, rows;
            for (std::size_t column = 0; column < table->columns().size(); ++column) {
                types.push_back(type_of(*table, column));
                columns += std::format("{}{}", column ? "," : "", json_text(table->columns()[column]));
            }
            for (std::size_t row = from; row < table->rows() && row - from < limit; ++row) {
                std::string cells;
                for (std::size_t column = 0; column < types.size(); ++column) cells += std::format("{}{}", column ? "," : "", value_of(table->cell(row, column), types[column]));
                rows += std::format(R"({}{{"at":{},"cells":[{}]}})", rows.empty() ? "" : ",", json_text(std::format("{}/{}", table->name, table->key(row))), cells);
            }
            answer.data(std::format(R"({{"columns":[{}],"rows":[{}],"count":{}}})", columns, rows, table->rows()));
            return answer.result();
        }
        return missing(std::format("no table `{}` is here", name));
    }
    if (operation == "tables.set" || operation == "tables.remove") {
        const std::string address = request["at"].text().value_or("");
        auto row = row_of(directory_, address);
        if (!row) return missing(row.error());
        Table& table = row->table;
        Table::Line& line = table.lines[row->at + 1];
        if (operation == "tables.remove") {
            std::string values;
            for (std::size_t column = 0; column < table.columns().size(); ++column) values += std::format("{}{}:{}", column ? "," : "", json_text(table.columns()[column]), json_text(table.cell(row->at, column)));
            const std::string undo = std::format(R"({{"op":"tables.insert","table":{},"index":{},"values":{{{}}}}})", json_text(table.name), row->at, values);
            table.lines.erase(table.lines.begin() + static_cast<std::ptrdiff_t>(row->at) + 1);
            return done(table, address, "", "remove", undo);
        }
        const std::string name = request["column"].text().value_or("");
        const auto found = std::ranges::find(table.columns(), name);
        if (found == table.columns().end()) return missing(std::format("`{}` has no column `{}`", table.name, name));
        const auto column = static_cast<std::size_t>(found - table.columns().begin());
        const std::string before = table.cell(row->at, column);
        line.cells.resize(std::max(line.cells.size(), column + 1));
        line.cells[column] = cell_of(request["value"]);
        line.text = line_of(line.cells, table.end);
        const std::string now = std::format("{}/{}", table.name, table.key(row->at));  // its first cell set: its address is another
        return done(table, now, name, "set", std::format(R"({{"op":"tables.set","at":{},"column":{},"value":{}}})", json_text(now), json_text(name), json_text(before)));
    }
    if (operation == "tables.insert") {
        const std::string name = request["table"].text().value_or("");
        for (const auto& file : files_of(directory_)) {
            if (fs::utf8(file.stem()) != name) continue;
            auto table = read_table(file);
            if (!table) return missing(table.error());
            const auto at = static_cast<std::size_t>(std::clamp<std::int64_t>(request["index"].integer().value_or(static_cast<std::int64_t>(table->rows())), 0, static_cast<std::int64_t>(table->rows())));
            std::vector<std::string> cells;
            if (const auto from = request["from"].text()) {
                // A copy of a row of this table: its cells, the first one (its name here) with a number.
                const auto source = row_of(directory_, *from);
                if (!source || source->table.name != table->name) return missing(std::format("no row `{}` is in `{}`", *from, table->name));
                for (std::size_t column = 0; column < table->columns().size(); ++column) cells.push_back(source->table.cell(source->at, column));
                const std::string wanted = cells.empty() ? std::string() : cells.front();
                for (int counter = 2; !cells.empty() && row_of(directory_, std::format("{}/{}", table->name, cells.front())); ++counter) cells.front() = std::format("{}-{}", wanted, counter);
            } else {
                for (const std::string& column : table->columns()) cells.push_back(cell_of(request["values"][column]));
            }
            std::string text = line_of(cells, table->end);
            table->lines.insert(table->lines.begin() + static_cast<std::ptrdiff_t>(at) + 1, {std::move(text), std::move(cells)});
            const std::string address = std::format("{}/{}", table->name, table->key(at));
            return done(*table, address, "", "insert", std::format(R"({{"op":"tables.remove","at":{}}})", json_text(address)));
        }
        return missing(std::format("no table `{}` is here", name));
    }
    answer.fail(openas::error_code::not_found, std::format("`{}` is not served here", operation));
}

}  // namespace mstudio::example
