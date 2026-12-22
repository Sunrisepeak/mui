// The example service (tables): its tables read and edited as a design, a line's edit leaving the others' bytes; and the
// plugin it is, held to the workbench's suite in a process of its own — this program, run with `--serve`.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import meng.agent.cts;
import mlibs.cts;
import mstudio;
import mstudio.example.tables;
import mstudio.plugin.cts;
import mstudio.project;
import omui.host.headless;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace fs = mcpplibs::os::fs;

namespace {

std::filesystem::path itself;  // this program: the service too

constexpr std::string_view items = "id,name,price,sold\nsword,Iron sword,120,true\nbow,\"Bow, yew\",80,true\npotion,\"A \"\"small\"\" potion\",5,false\n";

struct Shop {
    std::filesystem::path directory = std::filesystem::path(temp_dir()) / "shop";
    Shop() {
        std::filesystem::create_directories(directory);
        expect(fatal(fs::write_atomic(directory / "items.csv", items).has_value()));
    }
    [[nodiscard]] std::string text() const { return std::string(fs::read(directory / "items.csv").value_or("")); }
};

// The plugin's directory as it is, its program this one.
std::filesystem::path plugin_at(const std::filesystem::path& plugin) {
    const std::filesystem::path here = std::filesystem::path(__FILE__).parent_path().parent_path();
    std::filesystem::create_directories(plugin);
    for (const char* name : {"tables.ops.xdef.ts", "tables.cases.xdef.ts"}) std::filesystem::copy(here / name, plugin / name);
    std::filesystem::copy(here / "fixtures", plugin / "fixtures", std::filesystem::copy_options::recursive);
    std::string manifest(fs::read(here / "tables.plugin.xdef.ts").value_or(""));
    const std::string named = "entry: \"bin/tables\"";
    expect(fatal(manifest.contains(named)));
    manifest.replace(manifest.find(named), named.size(), std::format("entry: {}, arguments: [\"--serve\"]", agent::json_text(fs::utf8(itself))));
    expect(fatal(fs::write_atomic(plugin / "tables.plugin.xdef.ts", manifest).has_value()));
    return plugin;
}

// The tables of a shop of its own, as the suites ask for a new subject each time.
std::unique_ptr<mstudio::example::Tables> new_shop() {
    static std::atomic<int> made{0};
    const std::filesystem::path directory = std::filesystem::path(temp_dir()) / std::format("shop-{}", made.fetch_add(1));
    std::filesystem::create_directories(directory);
    expect(fatal(fs::write_atomic(directory / "items.csv", items).has_value()));
    return std::make_unique<mstudio::example::Tables>(directory);
}

}  // namespace

UTest cases{"mstudio.example.tables", [] {
    meng::agent::cts::declare({.make = [] { return new_shop(); }, .read = R"({"op":"tables.read","table":"items"})",
                               .change = R"({"op":"tables.set","at":"items/sword","column":"price","value":150})", .undo = R"({"op":"undo"})"}, {.subject = "tables"});
    meng::agent::cts::declare_design({.make = [] { return new_shop(); }, .address = "items/sword", .property = "price", .value = "150"}, {.subject = "tables"});

    "a table is a node, its rows inside it, each cell a typed property and the request that writes it"_test = [] {
        Shop shop;
        mstudio::example::Tables tables(shop.directory);
        const auto top = tables.children("");
        expect(fatal(top.has_value() && top->size() == 1u));
        expect(top->front().address == "items" && top->front().children == 3u);
        const auto rows = tables.children("items");
        expect(fatal(rows.has_value() && rows->size() == 3u));
        expect((*rows)[0].address == "items/sword" && (*rows)[2].address == "items/potion");
        const auto cells = tables.properties("items/potion");
        expect(fatal(cells.has_value() && cells->size() == 4u));
        expect((*cells)[1].type == agent::ValueType::text && (*cells)[1].value == R"("A \"small\" potion")") << (*cells)[1].value;
        expect((*cells)[2].type == agent::ValueType::number && (*cells)[2].value == "5" && (*cells)[3].type == agent::ValueType::boolean && (*cells)[3].value == "false");
        expect(!tables.children("nothing").has_value() && !tables.properties("items/shield").has_value());
    };

    "an edit changes its line alone and is taken back to the byte: a cell, a row put in, a row taken out"_test = [] {
        Shop shop;
        mstudio::example::Tables tables(shop.directory);
        agent::SubjectSession session({&tables});
        std::string said;
        const auto ask = [&](std::string_view request) {
            said.clear();
            session.request(request, [&](std::string_view record) { said += std::string(record) + "\n"; });
            return said.contains("\"exitCode\":0");
        };
        expect(ask(R"({"op":"tables.set","at":"items/bow","column":"price","value":95})")) << said;
        expect(shop.text() == std::string(items).replace(items.find("80"), 2, "95")) << shop.text();
        expect(ask(R"({"op":"undo"})") && shop.text() == items) << said << shop.text();
        expect(ask(R"({"op":"tables.insert","table":"items","index":1,"values":{"id":"axe","name":"Axe, two-handed","price":200}})")) << said;
        expect(shop.text().contains("true\naxe,\"Axe, two-handed\",200,\nbow")) << shop.text();
        expect(ask(R"({"op":"undo"})") && shop.text() == items) << said << shop.text();
        expect(ask(R"({"op":"tables.remove","at":"items/potion"})") && !shop.text().contains("potion")) << said;
        expect(ask(R"({"op":"undo"})") && shop.text() == items) << said << shop.text();
        expect(!ask(R"({"op":"tables.set","at":"items/sword","column":"weight","value":1})") && said.contains("no column `weight`")) << said;
    };

    "the plugin passes the workbench's suite in a process of its own"_test = [] {
        const std::filesystem::path plugin = plugin_at(std::filesystem::path(temp_dir()) / "tables");
        const auto tally = mstudio::plugin::cts::check(plugin);
        const std::string report = mstudio::plugin::cts::report(tally, plugin);
        expect(tally.count(mlibs::cts::Status::failed) == 0u) << report;
        expect(tally.count(mlibs::cts::Status::passed) >= 16u) << report;
    };

    "the workbench's own editors edit another process's tables: the outline lists them, a cell is set from the properties and written there, and taken back"_test = [] {
        Shop shop;
        (void)plugin_at(std::filesystem::path(temp_dir()) / "plugins" / "tables");
        std::vector<std::string> told;
        auto opened = mstudio::Project::open({.directory = shop.directory, .domains = {}, .plugins = {std::filesystem::path(temp_dir()) / "plugins"}, .told = [&](std::string_view what) { told.emplace_back(what); }});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        mstudio::Project& project = **opened;
        omui::Headless headless{[] {
            omui::HeadlessOptions options;
            options.size = {900, 600};
            return options;
        }()};
        project.attach(headless.runtime());
        headless.mount("main", mstudio::editors::window(project.studio()));
        const auto until = [&](const std::function<bool()>& holds) {
            for (int frame = 0; frame < 1200 && !holds(); ++frame) {
                headless.advance(omui::seconds(1.0 / 120));
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            return holds();
        };
        // The node of an id, wherever it is in the window.
        const auto shown = [&](std::string_view id) {
            omui::Runtime& runtime = headless.runtime();
            std::vector<omui::NodeId> left{runtime.root()};
            while (!left.empty()) {
                const omui::NodeId at = left.back();
                left.pop_back();
                if (runtime.path(at).ends_with(std::format("/{}", id))) return true;
                std::ranges::copy(runtime.children(at), std::back_inserter(left));
            }
            return false;
        };
        mstudio::editors::Studio& studio = project.studio();
        expect(fatal(until([&] { return shown("outline.outline.items.bow"); }))) << (told.empty() ? "the outline lists no row" : told.front());
        expect(studio.ask(R"({"op":"workbench.area.open","editor":"properties","side":"right"})").done);
        expect(studio.ask(R"({"op":"workbench.selection.set","addresses":["items/bow"]})").done);
        expect(until([&] { return shown("properties.properties.price"); })) << "the row's cells as properties";
        const auto properties = studio.ask(R"({"op":"props","subject":"tables","at":"items/bow","names":["price"]})");
        expect(properties.data.contains(R"("write":{"op":"tables.set")")) << properties.data << properties.text;
        (void)studio.ask(R"({"op":"tables.set","at":"items/bow","column":"price","value":95})");
        expect(until([&] { return shop.text().contains("yew\",95"); })) << shop.text();
        (void)studio.ask(R"({"op":"undo"})");
        expect(until([&] { return shop.text() == items; })) << shop.text();
        project.detach(headless.runtime());
    };
}};

int main(int argc, char** argv) {
    if (argc > 1 && std::string_view(argv[1]) == "--serve") {
        mstudio::example::Tables tables(std::filesystem::current_path());
        agent::SubjectSession session({&tables});
        return agent::serve(session, std::cin, std::cout);
    }
    itself = std::filesystem::absolute(argv[0]);
    return mcpplibs::mtest::run(argc, argv);
}
