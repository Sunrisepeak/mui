// omui.theme.neutral — the neutral theme file, carried in the program.
export module omui.theme.neutral;

export import :neutral_theme;

import std;
import omui.theme;

export namespace omui::themes {

// Adds what neutral.theme.xdef.ts declares to the program's theme library, once
// (again: the same, a no-op). It extends the default pack's themes: added before it.
std::expected<void, theme::Diagnostics> add_neutral();

}  // namespace omui::themes
