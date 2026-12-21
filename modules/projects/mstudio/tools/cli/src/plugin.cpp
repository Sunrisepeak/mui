// mstudio plugin new | check | dev (cli.cppm): a plugin's first files, the suite on it, and the plugin served while
// it is written — the design 2026-12-20 §16, the plan's P1.
module mstudio.cli;

import std;
import openas;
import mcpplibs.os;
import mlibs.json;
import mstudio.plugin.cts;  // and the core it re-exports: the template, the host, the workbench
import mstudio.editors;     // the components a view may name

namespace mstudio::cli {

namespace {

using meng::agent::json_text;

std::optional<Role> role_of(std::string_view text) {
    if (text == "view") return Role::view;
    if (text == "domain") return Role::domain;
    if (text == "service") return Role::service;
    return std::nullopt;
}
std::optional<Tier> tier_of(std::string_view text) {
    if (text == "script") return Tier::script;
    if (text == "builtin") return Tier::builtin;
    if (text == "service") return Tier::service;
    return std::nullopt;
}

bool has_manifest(const std::filesystem::path& directory) {
    std::error_code error;
    for (const auto& file : std::filesystem::directory_iterator(directory, error)) {
        const std::string name = mcpplibs::os::fs::utf8(file.path().filename());
        if (name.ends_with(".plugin.xdef.ts") || name.ends_with(".plugin.xdef.json")) return true;
    }
    return false;
}

// A session made again for each request over the subjects served now (a reload makes the plugin's subject anew),
// the conversation's books — facts, changes, its latest data — kept across them: an `undo` takes back what the
// request before it changed.
class Fresh final : public meng::agent::Session {
public:
    Fresh(std::function<std::vector<meng::agent::Subject*>()> subjects, openas::Actor actor) : subjects_(std::move(subjects)) {
        options_.actor = std::move(actor);
        options_.facts = std::make_shared<meng::agent::Facts>();
        options_.changes = std::make_shared<meng::agent::Changes>();
        options_.last = std::make_shared<std::string>();
    }
    // An agent names itself (`"actor":"agent:helper"`) and is that agent from then on: in a dev session every agent has
    // the control the project gives agents, and a name is who authors what it edits. A line never makes it a person.
    void request(std::string_view line, const meng::agent::Reply& reply) override {
        if (auto parsed = mlibs::json::Document::parse(line, "request"))
            if (const auto claimed = openas::parse(parsed->root()["actor"].text().value_or("")); claimed && claimed->kind == openas::Kind::agent)
                options_.actor = *claimed;
        meng::agent::SubjectSession(subjects_(), options_).request(line, reply);
    }

private:
    std::function<std::vector<meng::agent::Subject*>()> subjects_;
    meng::agent::SessionOptions options_;
};

}  // namespace

int plugin_new(const meng::agent::Arguments& arguments, const openas::Actor& actor, std::ostream& out, std::ostream& err) {
    const std::string name = arguments.value("name").value_or("");
    const auto role = role_of(arguments.value("role").value_or("view"));
    const auto tier = tier_of(arguments.value("tier").value_or("script"));
    if (name.empty() || !role || !tier) {
        err << "mstudio plugin new: NAME [--role view|domain|service] [--tier script] [--dir DIR] [--author agent:NAME]\n";
        return 2;
    }
    const std::filesystem::path directory = mcpplibs::os::fs::from_utf8(arguments.value("dir").value_or(name));
    // Who writes it: an agent that asks is its author (never another named for it); a person names one or none.
    // `--actor agent:NAME` on a command line: an agent typed it.
    const auto said = openas::parse(arguments.value("actor").value_or(""));
    const std::string author = actor.kind != openas::Kind::person         ? openas::short_form(actor)
                               : said && said->kind == openas::Kind::agent ? openas::short_form(*said)
                                                                            : arguments.value("author").value_or("");
    auto written = write_plugin(directory, {.name = name, .role = *role, .tier = *tier, .author = author});
    if (!written) {
        err << std::format("mstudio plugin new: {}\n", written.error());
        return 1;
    }
    for (const auto& file : *written) out << std::format(R"({{"wrote":{}}})", json_text(mcpplibs::os::fs::generic_utf8(file))) << '\n';
    const std::string where = mcpplibs::os::fs::generic_utf8(directory);
    out << std::format(R"({{"plugin":{},"role":{},"dir":{},"next":[{{"why":"the suite on it, as it is","command":{}}},{{"why":"served while you write it","command":{}}}]}})",
                       json_text(name), json_text(role_name(*role)), json_text(where), json_text(std::format("mstudio plugin check {}", where)),
                       json_text(std::format("mstudio plugin dev {}", where)))
        << '\n';
    return 0;
}

int plugin_check(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err) {
    const std::filesystem::path directory = mcpplibs::os::fs::from_utf8(arguments.value("dir").value_or("."));
    if (!std::filesystem::is_directory(directory) || !has_manifest(directory)) {
        err << std::format("mstudio plugin check: no plugin in `{}`: a plugin's directory holds its <name>.plugin.xdef.ts (`mstudio plugin new NAME` writes one)\n",
                           mcpplibs::os::fs::generic_utf8(directory));
        return 2;
    }
    mstudio::editors::register_components();
    const mlibs::cts::Tally tally = plugin::cts::check(directory, project_plugins());
    out << plugin::cts::report(tally, directory);
    return tally.ok() ? 0 : 1;
}

int plugin_dev(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err) {
    const std::filesystem::path directory = mcpplibs::os::fs::from_utf8(arguments.value("dir").value_or("."));
    double seconds = 0;
    if (const auto given = arguments.value("seconds"); given && (std::from_chars(given->data(), given->data() + given->size(), seconds).ec != std::errc{} || seconds <= 0)) {
        err << std::format("mstudio plugin dev: `--seconds {}` is a time in seconds, more than 0\n", *given);
        return 2;
    }
    // The plugin held as the workbench holds one: a host beside a workbench; what it asks answered as its author's.
    std::unique_ptr<Workbench> workbench;
    std::unique_ptr<PluginDesign> design;  // the plugin as a designed subject: its files its sources, with a history
    PluginHost* held = nullptr;
    const auto subjects = [&] {
        std::vector<meng::agent::Subject*> out_subjects{workbench.get()};
        if (design) out_subjects.push_back(design.get());
        std::ranges::copy(held->subjects(), std::back_inserter(out_subjects));
        return out_subjects;
    };
    PluginHost host({.workbench_major = workbench_major,
                     .request =
                         [&](const Manifest& plugin, std::string_view request) {
                             const auto author = plugin.author.empty() ? std::nullopt : openas::parse(plugin.author);
                             std::string data, code, text;
                             meng::agent::SubjectSession(subjects(), {.actor = author.value_or(openas::Actor{openas::Kind::program, plugin.name, {}})})
                                 .request(request, [&](std::string_view record) {
                                     auto parsed = mlibs::json::Document::parse(record, "record");
                                     if (!parsed) return;
                                     const auto root = parsed->root();
                                     if (root["kind"].text() == "data" && data.empty()) data = root["data"].dump();
                                     if (root["kind"].text() == "error") {
                                         code = root["code"].text().value_or("");
                                         text = root["text"].text().value_or("");
                                     }
                                 });
                             if (!code.empty()) return std::format(R"({{"error":{{"code":{},"text":{}}}}})", json_text(code), json_text(text));
                             return std::format(R"({{"data":{}}})", data.empty() ? std::string("null") : data);
                         },
                     .limits = {},
                     .told = {},
                     .author_cap = {}});
    held = &host;
    workbench = std::make_unique<Workbench>(Layout{}, host);
    auto found = host.discover_plugin(directory);
    if (!found) {
        err << std::format("mstudio plugin dev: {}\n", to_text(found.error()));
        return 2;
    }
    const std::string name = *found;
    if (auto enabled = host.enable(name); !enabled) {
        err << std::format("mstudio plugin dev: {}\n", enabled.error());
        return 1;
    }
    if (auto active = host.activate(name); !active) {
        err << std::format("mstudio plugin dev: {}\n", active.error());
        return 1;
    }
    design = std::make_unique<PluginDesign>(host, name);
    // Served to agents: a session a connection, made anew for each request over what is served now.
    meng::agent::EndpointOptions options{.name = arguments.value("agent_name").value_or(std::format("mstudio.plugin.{}", name)),
                                         .directory = arguments.value("agent_dir") ? mcpplibs::os::fs::from_utf8(*arguments.value("agent_dir"))
                                                                                   : meng::agent::default_directory(),
                                         .app = std::format("mstudio.plugin.{}", name),
                                         .interface_name = std::string(workbench_interface),
                                         .spec = {},
                                         .session = [&] { return std::make_unique<Fresh>(subjects, openas::Actor{openas::Kind::agent, {}, {}}); },
                                         .wake = {},
                                         .loopback = std::nullopt,
                                         .per_connection = 0};
    meng::agent::Endpoint endpoint(std::move(options));
    if (auto started = endpoint.start(); !started) {
        err << std::format("mstudio plugin dev: its endpoint did not start: {}\n", started.error());
        return 1;
    }
    std::string served;
    for (meng::agent::Subject* subject : subjects()) served += std::format("{}{}", served.empty() ? "" : ",", json_text(subject->name()));
    out << std::format(R"({{"plugin":{},"dir":{},"endpoint":{},"subjects":[{}],"reloads":"on a change of its files, its state kept","design":"plugin.* edits its files, kept in a history"}})", json_text(name),
                       json_text(mcpplibs::os::fs::generic_utf8(directory)), json_text(endpoint.name()), served)
        << std::endl;
    // Its safe point: requests served, and its files looked at; a change reloads it, its state kept.
    const auto began = std::chrono::steady_clock::now();
    auto looked = began;
    int reloads = 0;
    while (seconds <= 0 || std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count() < seconds) {
        (void)endpoint.pump();
        if (std::chrono::steady_clock::now() - looked >= std::chrono::milliseconds(200)) {
            looked = std::chrono::steady_clock::now();
            if (host.changed(name)) {
                const auto reloaded = host.reload(name);
                ++reloads;
                if (reloaded) out << std::format(R"({{"reloaded":{},"state":"kept","reloads":{}}})", json_text(name), reloads) << std::endl;
                else out << std::format(R"({{"reloaded":{},"failed":{}}})", json_text(name), json_text(reloaded.error())) << std::endl;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    endpoint.stop();
    out << std::format(R"({{"plugin":{},"ended":true,"reloads":{}}})", json_text(name), reloads) << '\n';
    return 0;
}

}  // namespace mstudio::cli
