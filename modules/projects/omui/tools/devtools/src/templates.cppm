// omui.devtools.templates — the SDK's templates as `mcpp new --template` offers them (component-binding §10.1): where
// they are, the package that offers them and their names; a rendered template's manifest pointed at a checkout; what
// a strict TOML reader says of a manifest. `check templates` builds them; the system's release tries them as a new
// user meets them.
export module omui.devtools.templates;

import std;

export namespace omui::devtools::templates {

// Where the templates are, and the package `mcpp new --template` takes them from: their `{{self.name}}`.
inline constexpr std::string_view templates_directory = "modules/projects/omui/modules/sdk/templates";
inline constexpr std::string_view template_package = "omui.sdk";

// The templates `mcpp new --template` offers from the SDK (their directories under templates_directory).
inline constexpr std::array<std::string_view, 6> template_names{"app-cpp", "app-terminal", "app-ts", "component", "native", "theme"};

// Each member's package name and its path from the root.
[[nodiscard]] std::map<std::string, std::string> member_paths(const std::filesystem::path& root);

// A rendered template's manifest pointed at a checkout: each dependency on a member, written as the
// published version (`omui.theme = "0.1.0"`, `omui.build = { version = "0.1.0", host-module = true
// }`), becomes that member's path under `checkout`; everything else is kept. The template states
// what a user's project states; this is the one step that makes it build against this tree (`check
// templates`).
[[nodiscard]] std::string pointed_at(std::string_view manifest, const std::map<std::string, std::string>& members, std::string_view checkout);

// What a strict TOML reader says of a manifest (toml++, as a program reading its own mcpp.toml does): empty when it
// reads. mcpp's own parser takes more than TOML does (mcpp#964), so a manifest mcpp wrote is checked here too.
[[nodiscard]] std::string toml_problem(std::string_view manifest);

}  // namespace omui::devtools::templates
