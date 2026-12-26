// meng-system cutover (design 2026-12-17 §7, SP9): the train as train.xdef.json holds it — each repository at the commit
// of its branch, lowest first, and the commit of mui it was exported from — read back as it was written.
import std;
import mcpplibs.mtest;
import meng.system.cutover;

using namespace mcpplibs::mtest;
namespace cutover = meng::system::cutover;

static UTest cases{"system.cutover", [] {
    "a round of some repositories takes every one above the lowest it names"_test = [] {
        const std::vector<std::string> order{"mlibs", "mpal", "mrender", "omui", "mstudio"};
        expect(cutover::left_above(order, std::vector<std::string>{"mlibs", "omui"}) == std::vector<std::string>{"mpal", "mrender", "mstudio"})
            << "omui's lower repositories would keep the older mlibs";
        expect(cutover::left_above(order, std::vector<std::string>{"omui", "mstudio"}).empty()) << "closed upward";
        expect(cutover::left_above(order, std::vector<std::string>{"mstudio"}).empty() && cutover::left_above(order, {}).empty());
    };

    "a repository outside the organisation is acted on with its account's credentials (EG5); one inside, the environment's"_test = [] {
        const auto outside = cutover::acting("Sunrisepeak", "gho_token");
        expect(outside.git == std::vector<std::string>{"-c", "credential.helper=", "-c", "credential.helper=!gh auth git-credential"}) << "git asks gh, as that login";
        expect(outside.variables.size() == 1u && outside.variables[0].first == "GH_TOKEN" && outside.variables[0].second == "gho_token");
        const auto inside = cutover::acting("", "");
        expect(inside.git.empty() && inside.variables.empty()) << "nothing set: GH_TOKEN or the default login acts";
    };

    "the train written and read back: its repositories in order, each at its commit"_test = [] {
        const cutover::Train train{.cars = {{.name = "mlibs", .address = "https://github.com/meng-engine/mlibs", .commit = "a1", .from = "f0"},
                                            {.name = "mpal", .address = "https://github.com/meng-engine/mpal", .commit = "b2", .from = "f0"}}};
        const std::string text = cutover::written(train);
        expect(text.contains("\"$format\": \"mui.train@1\"") && text.ends_with("\n"));
        const auto root = std::filesystem::temp_directory_path() / std::format("mui-cutover-{}", std::random_device{}());
        std::filesystem::create_directories(root);
        std::ofstream(root / cutover::train_file, std::ios::binary) << text;
        const auto read = cutover::read(root);
        expect(fatal(read.has_value())) << (read ? "" : read.error());
        expect(read->cars.size() == 2u && read->cars[0].name == "mlibs" && read->cars[1].commit == "b2" && read->cars[1].branch == "design");
        std::error_code error;
        std::filesystem::remove_all(root, error);
        expect(cutover::read(root).has_value() && cutover::read(root)->cars.empty()) << "no train yet: nothing exported";
    };
}};
