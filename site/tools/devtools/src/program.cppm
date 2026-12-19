// site.devtools.program: the site's own commands — its page tools (site split, profile, drive) and its check as it
// ships (check site) — for site-devtools and for the programs that compose it (the system's tool).
export module site.devtools.program;

import std;
import mlibs.devtools.program;

export namespace site::devtools::program {

[[nodiscard]] std::vector<mlibs::devtools::program::Command> commands();

}  // namespace site::devtools::program
