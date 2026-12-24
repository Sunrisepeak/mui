// The designer slot's suite on its stand-in, over a language whose script is a view document mounted through the C ABI
// (as a binding mounts what it builds): the suite's own run, with no script engine; omui.lang.js runs it on TypeScript.
import std;
import mcpplibs.mtest;
import omui.core;
import omui.view;
import omui.abi;
import omui.player;
import omui.player.cts;
import omui.ui.base;
import omui.host.headless;

using namespace mcpplibs::mtest;
using namespace omui;

namespace {

// A "script" is a view document, mounted at "main".
class Documents final : public player::Engine {
public:
    explicit Documents(abi::OmuiRuntime runtime) : runtime_(runtime) {}
    std::future<player::Status> run(std::string code, std::string) override { return mount(code); }
    std::future<player::Status> reload(std::string code, std::string) override { return mount(code); }
    player::Status reload_now(std::string code, std::string) override { return mount(code).get(); }
    [[nodiscard]] bool idle() const override { return true; }

private:
    std::future<player::Status> mount(const std::string& code) {
        std::promise<player::Status> done;
        if (abi::omuiMount(runtime_, {"main", 4}, {code.data(), code.size()}) != abi::OMUI_SUCCESS) done.set_value(std::unexpected(Failure("the document does not mount")));
        else done.set_value({});
        return done.get_future();
    }
    abi::OmuiRuntime runtime_;
};

player::Language documents() {
    return {"view", {".view"}, [](abi::OmuiRuntime runtime) -> std::unique_ptr<player::Engine> { return std::make_unique<Documents>(runtime); }, {}};
}

class DocumentApp final : public player::cts::Application {
public:
    explicit DocumentApp(const std::filesystem::path& dir)
        : host_(HeadlessOptions{.level = HeadlessLevel::pixels, .size = {200, 100}}), player_(host_.runtime(), manifest_of(dir), {documents()}, {.design = true}) {
        expect(player_.start().has_value());
    }
    Runtime& runtime() override { return host_.runtime(); }
    player::Player& player() override { return player_; }
    void settle() override { host_.settle(); }
    void frame() override { (void)host_.step(); }
    std::vector<std::uint8_t> picture() override {
        const auto bytes = host_.pixels().bytes();
        return {bytes.begin(), bytes.end()};
    }

private:
    static player::Manifest manifest_of(const std::filesystem::path& dir) {
        player::Manifest manifest;
        manifest.id = "org.openmui.designer-slot";
        manifest.base = dir;
        manifest.scripts = {{"view", "app.view"}};
        return manifest;
    }
    Headless       host_;
    player::Player player_;
};

std::string page(std::string_view words) {
    return std::format(R"j({{"omui": "0.1", "view": {{"root": {{"type": "text", "id": "title", "props": {{"text": "{}"}}}}}}}})j", words);
}

}  // namespace

static UTest cases{"omui.player.cts", [] {
    register_base_components();
    player::cts::provide_stand_in();
    player::cts::declare({.make = [](const std::filesystem::path& dir) -> std::unique_ptr<player::cts::Application> { return std::make_unique<DocumentApp>(dir); },
                          .script = "app.view",
                          .first = page("First"),
                          .second = page("Second, longer"),
                          .broken = R"j({"omui": "0.1", "view": {"root": {"type": "colum"}}})j"},
                         {.subject = "stand-in"});
}};
