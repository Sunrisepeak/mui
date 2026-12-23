// The lab as a design (meng.agent.design@1): its sources read as a tree of materials, laws and channels, each
// node's properties typed by the definition's columns; its field as the picture; another state of its sources
// read as one.
module meng.matter.lab;

import std;
import openas;
import nlohmann.json;
import meng.agent;
import meng.matter.json;
import meng.cellular.matter.agent;
import :text;

namespace meng::matter::lab {

namespace {

using meng::agent::DesignNode;
using meng::agent::DesignProperty;
using meng::agent::ValueType;

const Json value_place = Json{{"$value", Json::object()}};

[[nodiscard]] std::string material_write(std::string_view name, Json properties) {
    return Json{{"op", "lab.material"}, {"name", name}, {"properties", std::move(properties)}}.dump();
}

// A law's member written: the law as it is, that member the value to fill (null takes it out).
[[nodiscard]] std::string law_write(const Json& law, std::string_view member) {
    Json rest = Json::object();
    for (auto item = law.begin(); item != law.end(); ++item)
        if (item.key() != "name") rest[item.key()] = item.value();
    rest[std::string(member)] = value_place;
    return Json{{"op", "lab.law"}, {"name", law.value("name", std::string())}, {"law", std::move(rest)}}.dump();
}

[[nodiscard]] ValueType law_member_type(std::string_view member) {
    if (member == "multiply" || member == "shift") return ValueType::integer;
    if (member == "recipe") return ValueType::boolean;
    if (member == "when" || member == "transfer" || member == "by" || member == "flag" || member == "become" || member == "event") return ValueType::text;
    return ValueType::json;
}

[[nodiscard]] std::string or_null(const Json& object, std::string_view member) {
    const auto found = object.is_object() ? object.find(std::string(member)) : object.end();
    return object.is_object() && found != object.end() ? found->dump() : std::string("null");
}

}  // namespace

// The structure and properties a set of sources has, read only: the lab's own, and a version's (`diff`).
class Lab::Sheet final : public meng::agent::Design {
public:
    [[nodiscard]] static std::expected<std::unique_ptr<Sheet>, std::string> of(const Texts& texts) {
        auto definition = read(definition_of(texts), "matter");
        if (!definition) return std::unexpected(problems_text(definition.error()));
        auto sheet = std::make_unique<Sheet>();
        sheet->definition_ = std::move(*definition);
        for (const auto& [path, text] : texts) {
            const std::string_view name = material_of(path);
            if (name.empty()) continue;
            Json row = parsed(text).value_or(Json::object());
            sheet->names_ += std::format("{}{}", sheet->names_.empty() ? "" : " ", name);
            sheet->materials_.emplace_back(std::string(name), row.is_object() ? std::move(row) : Json::object());
        }
        if (const auto laws = texts.find("laws.json"); laws != texts.end())
            if (auto read_laws = parsed(laws->second); read_laws && read_laws->is_array()) sheet->laws_ = std::move(*read_laws);
        return sheet;
    }

    [[nodiscard]] meng::agent::Facets facets() const noexcept override { return {.structure = true, .properties = true}; }

    [[nodiscard]] std::expected<std::vector<DesignNode>, std::string> children(std::string_view address) override {
        std::vector<DesignNode> out;
        if (address.empty()) {
            out.push_back({"materials", "group", "materials", materials_.size()});
            out.push_back({"laws", "group", "laws", laws_.size()});
            out.push_back({"channels", "group", "channels", definition_.channels.size()});
        } else if (address == "materials") {
            for (const auto& [name, row] : materials_) out.push_back({std::format("materials/{}", name), "material", name, 0});
        } else if (address == "laws") {
            for (const Json& law : laws_) {
                const std::string name = law.value("name", std::string());
                out.push_back({std::format("laws/{}", name), "law", name, 0});
            }
        } else if (address == "channels") {
            for (const ChannelSpec& channel : definition_.channels) out.push_back({std::format("channels/{}", channel.name), "channel", channel.name, 0});
        } else if (!material(address) && !law(address) && !channel(address)) {
            return std::unexpected(std::format("no node `{}`: materials/<name>, laws/<name>, channels/<name>, or one of those three", address));
        }
        return out;
    }

    [[nodiscard]] std::expected<std::vector<DesignProperty>, std::string> properties(std::string_view address) override {
        std::vector<DesignProperty> out;
        if (address == "materials" || address == "laws" || address == "channels") return out;
        if (const auto* found = material(address)) {
            const auto& [name, row] = *found;
            for (const Column& column : definition_.columns) {
                DesignProperty property{.name = column.name, .value = or_null(row, column.name), .optional = true,
                                        .write = material_write(name, Json{{column.name, value_place}})};
                switch (column.kind) {
                    case ColumnKind::number:
                        property.type = ValueType::number;
                        property.unit = column.unit;
                        property.minimum = column.least;
                        property.maximum = column.most;
                        break;
                    case ColumnKind::phase:
                        property.type = ValueType::choice;
                        property.values = "solid soft granular liquid gas";
                        break;
                    case ColumnKind::material:
                        property.type = ValueType::choice;  // another material, by its name
                        property.values = names_;
                        break;
                }
                out.push_back(std::move(property));
            }
            out.push_back({.name = "tags", .type = ValueType::list, .value = or_null(row, "tags"), .values = "text", .optional = true,
                           .write = material_write(name, Json{{"tags", value_place}})});
            // Its look, colour and grain: each written with the other as it is.
            const Json look = row.is_object() && row.contains("look") && row["look"].is_object() ? row["look"] : Json::object();
            const auto look_write = [&](std::string_view member) {
                Json written = look;
                written[std::string(member)] = value_place;
                return material_write(name, Json{{"look", std::move(written)}});
            };
            out.push_back({.name = "color", .type = ValueType::color, .value = or_null(look, "color"), .optional = true, .write = look_write("color")});
            out.push_back({.name = "grain", .type = ValueType::number, .value = or_null(look, "grain"), .minimum = 0.0, .optional = true, .write = look_write("grain")});
            return out;
        }
        if (const Json* found = law(address)) {
            if (!found->contains("when") && !found->contains("transfer"))
                out.push_back({.name = "when", .type = ValueType::text, .value = "null", .optional = true, .write = law_write(*found, "when")});
            for (auto member = found->begin(); member != found->end(); ++member) {
                if (member.key() == "name") continue;
                out.push_back({.name = member.key(), .type = law_member_type(member.key()), .value = member.value().dump(), .optional = true,
                               .write = law_write(*found, member.key())});
            }
            return out;
        }
        if (const ChannelSpec* found = channel(address)) {
            // The definition's own (a lab changes channels.json whole): read only.
            const auto text_or_null = [](const std::string& text) { return text.empty() ? std::string("null") : Json(text).dump(); };
            out.push_back({.name = "unit", .type = ValueType::text, .value = Json(found->unit).dump()});
            out.push_back({.name = "doc", .type = ValueType::text, .value = Json(found->doc).dump()});
            out.push_back({.name = "initial", .type = ValueType::number, .value = Json(found->initial).dump(), .unit = found->unit});
            out.push_back({.name = "fraction", .type = ValueType::integer, .value = std::to_string(found->fraction)});
            out.push_back({.name = "from", .type = ValueType::text, .value = text_or_null(found->from), .optional = true});
            out.push_back({.name = "resets", .type = ValueType::boolean, .value = found->resets ? "true" : "false"});
            out.push_back({.name = "rise", .type = ValueType::text, .value = text_or_null(found->rise), .optional = true});
            out.push_back({.name = "fall", .type = ValueType::text, .value = text_or_null(found->fall), .optional = true});
            return out;
        }
        return std::unexpected(std::format("no node `{}`: materials/<name>, laws/<name>, channels/<name>", address));
    }

private:
    [[nodiscard]] const std::pair<std::string, Json>* material(std::string_view address) const {
        if (!address.starts_with("materials/")) return nullptr;
        const auto found = std::ranges::find(materials_, address.substr(10), &std::pair<std::string, Json>::first);
        return found == materials_.end() ? nullptr : &*found;
    }
    [[nodiscard]] const Json* law(std::string_view address) const {
        if (!address.starts_with("laws/")) return nullptr;
        for (const Json& one : laws_)
            if (one.is_object() && one.value("name", std::string()) == address.substr(5)) return &one;
        return nullptr;
    }
    [[nodiscard]] const ChannelSpec* channel(std::string_view address) const {
        if (!address.starts_with("channels/")) return nullptr;
        const auto found = std::ranges::find(definition_.channels, address.substr(9), &ChannelSpec::name);
        return found == definition_.channels.end() ? nullptr : &*found;
    }

    Definition                                definition_;
    std::vector<std::pair<std::string, Json>> materials_;  // by name, in the sources' order
    Json                                      laws_ = Json::array();
    std::string                               names_;      // every material's name, a space between
};

std::expected<std::shared_ptr<Lab::Sheet>, std::string> Lab::sheet() {
    if (!sheet_) {
        auto made = Sheet::of(texts_);
        if (!made) return std::unexpected(made.error());
        sheet_ = std::move(*made);
    }
    return sheet_;
}

meng::agent::Facets Lab::facets() const noexcept {
    return {.sources = true, .operations = true, .structure = true, .properties = true, .preview = true, .diff = true};
}

std::optional<meng::agent::Design::Place> Lab::place_of(const meng::agent::Request& request) const {
    const std::string name(request["name"].text().value_or(""));
    if (request.op == "lab.material" && is_name(name)) {
        std::string property;
        if (const auto properties = request["properties"]; properties.is_object() && properties.members().size() == 1) property = properties.members().front().first;
        return Place{std::format("materials/{}", name), property, {}};
    }
    if (request.op == "lab.law" && !name.empty()) return Place{std::format("laws/{}", name), {}, {}};
    if (request.op == "lab.edit") {
        const std::string_view path = request["path"].text().value_or("");
        if (const std::string_view material = material_of(path); !material.empty()) return Place{std::format("materials/{}", material), {}, {}};
        if (path == "laws.json") return Place{"laws", {}, {}};
        if (path == "channels.json") return Place{"channels", {}, {}};
    }
    return std::nullopt;
}

std::expected<std::vector<DesignNode>, std::string> Lab::children(std::string_view address) {
    auto read = sheet();
    if (!read) return std::unexpected(read.error());
    return (*read)->children(address);
}

std::expected<std::vector<DesignProperty>, std::string> Lab::properties(std::string_view address) {
    auto read = sheet();
    if (!read) return std::unexpected(read.error());
    return (*read)->properties(address);
}

std::expected<meng::agent::Picture, std::string> Lab::preview(const meng::agent::PreviewAsk& ask) {
    if (!ask.at.empty() || !ask.asset.empty()) return std::unexpected("a lab draws one picture, its field: ask with no `at`");
    if (!ask.format.empty() && ask.format != "image/png") return std::unexpected(std::format("`{}`: a lab draws image/png", ask.format));
    const int cell = std::clamp(static_cast<int>(std::lround(ask.scale * options_.scale)), 1, 16);
    auto bytes = png(cell);
    if (!bytes) return std::unexpected(bytes.error());
    return meng::agent::Picture{.format = "image/png", .width = shape_.width * static_cast<std::uint32_t>(cell), .height = shape_.height * static_cast<std::uint32_t>(cell),
                                .bytes = std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size())};
}

std::expected<std::vector<std::string>, std::string> Lab::at(std::string_view of, double x, double y, double time) {
    (void)time;
    if (!of.empty()) return std::unexpected("a lab draws one picture, its field: ask with no `of`");
    if (x < 0 || y < 0) return std::vector<std::string>{};
    const auto column = static_cast<std::uint64_t>(x / options_.scale), row = static_cast<std::uint64_t>(y / options_.scale);
    if (column >= shape_.width || row >= shape_.height) return std::vector<std::string>{};
    const std::uint32_t material = world_.field->state().cells[row * shape_.width + column];  // channel 0: what the cell is
    const auto materials = world_.matter->program().materials();
    if (material >= materials.size()) return std::vector<std::string>{};
    return std::vector<std::string>{std::format("materials/{}", materials[material].name)};
}

std::expected<std::unique_ptr<meng::agent::Design>, std::string> Lab::version(const Texts& given) {
    Texts merged = texts();
    for (const auto& [path, text] : given) {
        if (lab::source_of(path) == Source::none) return std::unexpected(std::format("`{}` is no source of a lab", path));
        if (text.empty()) merged.erase(path);
        else merged[path] = text;
    }
    auto made = Sheet::of(merged);
    if (!made) return std::unexpected(made.error());
    return std::unique_ptr<meng::agent::Design>(std::move(*made));
}

}  // namespace meng::matter::lab
