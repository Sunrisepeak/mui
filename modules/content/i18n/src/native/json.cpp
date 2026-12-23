// Reading *.locale.xdef.json through mlibs.json — the one reader of JSON documents a program carries, so a program
// holds no second parser's tree for these: a malformed file is one diagnostic at its line and column; a pack's shape
// is checked whole, each problem at its place (mlibs.json.reader).
module mlibs.i18n.api;

import std;
import mlibs.json.reader;

namespace mlibs::i18n {

namespace {

using json = mlibs::json::Node;

// A pack's reading: the shared reader's checks (mlibs.json.reader) and the pack's own rules, every problem at once.
struct Reading : mlibs::json::Reader {
    using mlibs::json::Reader::Reader;

    // The text member `key` of `j`: the fallback when it is absent or wrong, said when there is none.
    std::string word(const json& j, std::string_view key, std::string_view fallback = {}) {
        const json v = j.is_object() ? j[key] : json{};
        if (!v) {
            if (fallback.empty()) say(j, std::format("it needs `{}`", key));
            return std::string(fallback);
        }
        return text(v, std::format("`{}`", key)).value_or(std::string(fallback));
    }

    template <std::size_t N>
    void words(const json& j, std::array<std::string, N>& out) {
        const auto items = list(j, "a list of names");
        if (!j.is_array()) return;
        if (items.size() != N) {
            say(j, std::format("this is {} names, not {}", N, items.size()));
            return;
        }
        for (std::size_t i = 0; i < N; ++i)
            if (auto name = text(items[i], "a name")) out[i] = std::move(*name);
    }

    template <std::size_t N>
    void widths(const json& j, std::array<std::array<std::string, N>, 3>& out) {
        members(j, "names by width (wide, abbreviated, narrow)");
        if (!j.is_object()) return;
        constexpr std::array<std::string_view, 3> names{"wide", "abbreviated", "narrow"};
        for (std::size_t w = 0; w < 3; ++w)
            if (const json width = j[names[w]]) words(width, out[w]);
            else say(j, std::format("it needs `{}`", names[w]));
    }

    std::vector<std::pair<Plural, std::string>> by_plural(const json& j) {
        std::vector<std::pair<Plural, std::string>> out;
        for (const auto& [category, v] : members(j, "forms by plural category")) {
            const auto p = parse_plural(category);
            if (!p) say(v, std::format("`{}` is not a plural category (zero one two few many other)", category));
            else if (auto form = text(v, "a plural form")) out.emplace_back(*p, std::move(*form));
        }
        return out;
    }

    PluralRules rules(const json& j) {
        auto r = PluralRules::parse(by_plural(j));
        if (!r) {
            say(j, r.error());
            return {};
        }
        return std::move(*r);
    }

    std::vector<NumberData::Compact> compact(const json& j) {
        std::vector<NumberData::Compact> out;
        for (const json& e : list(j, "compact forms")) {
            NumberData::Compact c;
            const auto magnitude = e.is_object() && e["magnitude"].is_integer() ? e["magnitude"].integer() : std::nullopt;
            if (!magnitude) {
                say(e, "a compact form needs an integer `magnitude`");
                continue;
            }
            c.magnitude = static_cast<int>(*magnitude);
            c.count = parse_plural(word(e, "count", "other")).value_or(Plural::other);
            c.pattern = word(e, "pattern");
            out.push_back(std::move(c));
        }
        return out;
    }

    // "HH:mm" at the member `key` of a day period's rule, as minutes after midnight.
    int minutes(const json& rule, std::string_view key) {
        const std::string hhmm = word(rule, key);
        int h = 0, m = 0;
        if (hhmm.size() != 5 || hhmm[2] != ':' || std::from_chars(hhmm.data(), hhmm.data() + 2, h).ec != std::errc{} ||
            std::from_chars(hhmm.data() + 3, hhmm.data() + 5, m).ec != std::errc{} || h > 24 || m > 59) {
            say(rule[key] ? rule[key] : rule, std::format("`{}` is not a time of day (HH:mm)", hhmm));
            return 0;
        }
        return h * 60 + m;
    }

    void read(const json& j, LocaleData& d) {
        auto l = Locale::parse(word(j, "locale"));
        if (!l) say(j["locale"] ? j["locale"] : j, l.error());
        else d.locale = std::move(*l);
        d.cldr = word(j, "cldr", "?");
        if (const json p = j["plural"]) {
            if (const json cardinal = p["cardinal"]) d.cardinal = rules(cardinal);
            if (const json ordinal = p["ordinal"]) d.ordinal = rules(ordinal);
        }
        if (const json n = j["number"]) {
            NumberData& nd = d.number;
            if (const json s = n["symbols"]) {
                nd.decimal = word(s, "decimal", nd.decimal);
                nd.group = word(s, "group", nd.group);
                nd.minus = word(s, "minus", nd.minus);
                nd.plus = word(s, "plus", nd.plus);
                nd.percent = word(s, "percent", nd.percent);
                nd.exponential = word(s, "exponential", nd.exponential);
                nd.infinity = word(s, "infinity", nd.infinity);
                nd.nan = word(s, "nan", nd.nan);
            }
            nd.decimal_pattern = word(n, "decimal", nd.decimal_pattern);
            nd.percent_pattern = word(n, "percent", nd.percent_pattern);
            if (n["minimumGrouping"].is_integer()) nd.minimum_grouping = static_cast<int>(*n["minimumGrouping"].integer());
            if (const json c = n["compactShort"]) nd.compact_short = compact(c);
            if (const json c = n["compactLong"]) nd.compact_long = compact(c);
        }
        if (const json c = j["calendar"]) {
            CalendarData& cd = d.calendar;
            if (const json v = c["months"]) widths(v, cd.months);
            if (const json v = c["monthsStandalone"]) widths(v, cd.months_standalone);
            else cd.months_standalone = cd.months;
            if (const json v = c["days"]) widths(v, cd.days);
            if (const json v = c["daysStandalone"]) widths(v, cd.days_standalone);
            else cd.days_standalone = cd.days;
            if (const json v = c["daysShort"]) words(v, cd.days_short);
            else cd.days_short = cd.days[1];
            if (const json am = c["am"]) cd.am = {word(am, "wide"), word(am, "abbreviated"), word(am, "narrow")};
            if (const json pm = c["pm"]) cd.pm = {word(pm, "wide"), word(pm, "abbreviated"), word(pm, "narrow")};
            if (const json v = c["eras"]) words(v, cd.eras);
            constexpr std::array<std::string_view, 4> styles{"full", "long", "medium", "short"};
            for (auto [key, out] : {std::pair{"dateFormats", &cd.date_formats}, std::pair{"timeFormats", &cd.time_formats},
                                    std::pair{"dateTimeFormats", &cd.datetime_formats}}) {
                const json formats = c[key];
                if (!formats) {
                    say(c, std::format("it needs `{}`", key));
                    continue;
                }
                for (std::size_t i = 0; i < 4; ++i) (*out)[i] = word(formats, styles[i]);
            }
            if (const json skeletons = c["skeletons"]; skeletons.is_object())
                for (const auto& [k, v] : skeletons.members())
                    if (auto s = v.text()) cd.skeletons.emplace_back(k, std::move(*s));
            if (const json dp = c["dayPeriods"]) {
                if (const json rules = dp["rules"]; rules.is_array())
                    for (std::size_t i = 0; i < rules.size(); ++i) {
                        const json r = rules[i];
                        CalendarData::Period p;
                        p.name = word(r, "name");
                        if (r["at"]) {
                            p.at = true;
                            p.from = p.before = minutes(r, "at");
                        } else {
                            p.from = minutes(r, "from");
                            p.before = minutes(r, "before");
                        }
                        cd.period_rules.push_back(std::move(p));
                    }
                if (const json names = dp["names"]; names.is_object())
                    for (const auto& [k, v] : names.members())
                        if (auto s = v.text()) cd.period_names.emplace_back(k, std::move(*s));
            }
            cd.gmt_format = word(c, "gmtFormat", cd.gmt_format);
            cd.gmt_zero = word(c, "gmtZeroFormat", cd.gmt_zero);
            cd.hour_format = word(c, "hourFormat", cd.hour_format);
        }
        if (const json r = j["relative"]) {
            constexpr std::array<std::string_view, 8> units{"year", "quarter", "month", "week", "day", "hour", "minute", "second"};
            constexpr std::array<std::string_view, 3> names{"wide", "abbreviated", "narrow"};
            for (std::size_t u = 0; u < units.size(); ++u) {
                const json unit = r[units[u]];
                if (!unit) continue;
                for (std::size_t w = 0; w < 3; ++w) {
                    const json e = unit[names[w]];
                    if (!e) continue;
                    RelativeData::Unit& out = d.relative.units[u][w];
                    if (const json named = e["named"]; named.is_object())
                        for (const auto& [k, v] : named.members()) {
                            int offset = 0;
                            auto s = v.text();
                            if (std::from_chars(k.data(), k.data() + k.size(), offset).ec != std::errc{} || !s) say(v, std::format("`{}` is not an offset", k));
                            else out.named.emplace_back(offset, std::move(*s));
                        }
                    if (const json future = e["future"]) out.future = by_plural(future);
                    if (const json past = e["past"]) out.past = by_plural(past);
                }
            }
        }
        if (const json l = j["lists"]) {
            constexpr std::array<std::string_view, 3> types{"conjunction", "disjunction", "unit"};
            constexpr std::array<std::string_view, 3> names{"wide", "abbreviated", "narrow"};
            for (std::size_t t = 0; t < 3; ++t) {
                const json type = l[types[t]];
                if (!type) continue;
                for (std::size_t w = 0; w < 3; ++w) {
                    const json e = type[names[w]];
                    if (!e) continue;
                    ListData::Patterns& p = d.lists.types[t][w];
                    p.start = word(e, "start");
                    p.middle = word(e, "middle");
                    p.end = word(e, "end");
                    p.two = word(e, "two");
                }
            }
        }
    }
};

}  // namespace

std::expected<LocaleData, std::vector<mlibs::json::Problem>> read_locale_data(std::string_view text, std::string_view file) {
    auto document = mlibs::json::Document::parse(text, std::string(file));
    if (!document) return std::unexpected(std::vector<mlibs::json::Problem>{document.error()});
    Reading r(*document);
    const json j = document->root();
    if (!j.is_object() || j["format"].text() != "openmui.locale@0.1") {
        r.say(j["format"] ? j["format"] : j, "`format` is \"openmui.locale@0.1\"");
        return std::unexpected(std::move(r.problems));
    }
    LocaleData d;
    r.read(j, d);
    if (!r.problems.empty()) return std::unexpected(std::move(r.problems));
    return d;
}

std::expected<LikelySubtags, std::vector<mlibs::json::Problem>> read_likely_subtags(std::string_view text, std::string_view file) {
    auto document = mlibs::json::Document::parse(text, std::string(file));
    if (!document) return std::unexpected(std::vector<mlibs::json::Problem>{document.error()});
    mlibs::json::Reader r(*document);
    const json j = document->root();
    if (!j.is_object() || j["format"].text() != "openmui.likely@0.1" || !j["likely"].is_object()) {
        r.say(j, "a likely-subtags pack is {\"format\": \"openmui.likely@0.1\", \"likely\": {…}}");
        return std::unexpected(std::move(r.problems));
    }
    LikelySubtags out;
    for (const auto& [k, v] : j["likely"].members()) {
        const auto to = v.text();
        if (!to || !Locale::parse(k) || !Locale::parse(*to)) {
            r.say(v, std::format("`{}` is not a tag mapped to a tag", k));
            continue;
        }
        out.add(k, *to);
    }
    if (!r.problems.empty()) return std::unexpected(std::move(r.problems));
    return out;
}

}  // namespace mlibs::i18n
