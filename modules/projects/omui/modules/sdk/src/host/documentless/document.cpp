// What a host that shows no document answers (the desktop, Android): a page's host has its own.
module omui;

import std;
import :shown;

namespace omui::hosting {

std::vector<std::string> host_switches() { return {}; }
std::string host_document() { return {}; }
std::string host_document(std::string_view) { return {}; }
std::string host_link(std::string_view) { return {}; }
void host_file(std::string_view, std::function<void(std::expected<std::string, std::string>)> done) {
    if (done) done(std::unexpected(std::string("this host showed no document: there is no site to fetch a file of")));
}

}  // namespace omui::hosting
