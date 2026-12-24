module omui.theme.neutral;

import std;
import omui.theme;

namespace omui::themes {

std::expected<void, theme::Diagnostics> add_neutral() { return theme::library().add(neutral_theme, "neutral.theme.xdef.json"); }

}  // namespace omui::themes
