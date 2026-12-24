// No page (any target but the Web): nothing to listen to, nothing to show,
// no clipboard, no localStorage. The host's loop still runs, stepped by
// hand — what its tests drive.
module omui.host.web;

import std;
import omui.core;
import mrender.raster;
import :platform;

namespace omui::page {

bool exists() { return false; }
bool open(std::string_view, std::string_view) { return false; }
Canvas canvas(std::string_view) { return {}; }
void take(std::vector<InputEvent>&, std::vector<Request>&) {}
void text_input(std::optional<Rect>, std::string_view) {}
void mirror(std::string_view) {}
void agent_reply(std::string_view) {}
std::string link_start(std::string_view) { return {}; }
void link_stop() {}
std::string clipboard() { return {}; }
void set_clipboard(std::string_view) {}
bool open_url(std::string_view) { return false; }
bool play_recording(std::string_view, double, double) { return false; }
void frame_began() {}
bool offer_file(std::string_view, std::string_view, std::string_view) { return false; }
bool storage() { return false; }
std::optional<std::string> storage_get(std::string_view) { return std::nullopt; }
bool storage_set(std::string_view, std::string_view) { return false; }
bool storage_remove(std::string_view) { return false; }
std::vector<std::string> storage_keys(std::string_view) { return {}; }
void present(std::string_view, const mrender::raster::Surface&) {}
bool renew_canvas(std::string_view) { return false; }
void backing(std::string_view, int, int) {}
bool hidden() { return false; }
bool loop(void (*)(void*), void*) { return false; }
std::vector<std::string> locales() { return {}; }
std::string query(std::string_view) { return {}; }
std::string switches() { return {}; }
void owes(int) {}
bool matches(std::string_view) { return false; }
bool reload_with(std::string_view, std::string_view) { return false; }
std::string route() { return {}; }
int route_moves() { return 0; }
void set_route(std::string_view) {}
std::string agent_guide() { return {}; }
void first_frame() {}
void ready() {}
void reading() {}
std::string projection() { return {}; }
std::string projected(std::string_view) { return {}; }
std::optional<std::expected<Pixels, std::string>> picture(std::string_view) { return std::nullopt; }
std::string link(std::string_view) { return {}; }
void fetch(std::string_view, int) {}
void want_fonts(std::optional<char32_t>) {}
void want_face(std::string_view, char32_t) {}

}  // namespace omui::page
