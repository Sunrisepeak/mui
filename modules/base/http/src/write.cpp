// Messages written, and the small helpers a server needs: a query's value, a path decoded, a
// status's reason, a file's media type.
module mlibs.http;

import std;

namespace mlibs::http {

std::string query_value(std::string_view query, std::string_view key) {
    for (std::size_t at = 0; at < query.size();) {
        const std::size_t end = std::min(query.find('&', at), query.size());
        const std::string_view pair = query.substr(at, end - at);
        if (pair.starts_with(key) && pair.size() > key.size() && pair[key.size()] == '=')
            return std::string(pair.substr(key.size() + 1));
        at = end + 1;
    }
    return {};
}

std::string decoded(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    const auto digit = [](char letter) -> int {
        if (letter >= '0' && letter <= '9')
            return letter - '0';
        if (letter >= 'a' && letter <= 'f')
            return letter - 'a' + 10;
        if (letter >= 'A' && letter <= 'F')
            return letter - 'A' + 10;
        return -1;
    };
    for (std::size_t at = 0; at < text.size(); ++at) {
        if (text[at] == '%' && at + 2 < text.size() && digit(text[at + 1]) >= 0 &&
            digit(text[at + 2]) >= 0) {
            out += static_cast<char>(digit(text[at + 1]) * 16 + digit(text[at + 2]));
            at += 2;
        } else {
            out += text[at];
        }
    }
    return out;
}

std::string_view reason(int status) {
    switch (status) {
        case 101:
            return "Switching Protocols";
        case 200:
            return "OK";
        case 204:
            return "No Content";
        case 400:
            return "Bad Request";
        case 401:
            return "Unauthorized";
        case 403:
            return "Forbidden";
        case 404:
            return "Not Found";
        case 405:
            return "Method Not Allowed";
        case 413:
            return "Content Too Large";
        case 500:
            return "Internal Server Error";
        case 504:
            return "Gateway Timeout";
        default:
            return "Error";
    }
}

std::string response(int status, std::string_view body, const Options& options) {
    std::string out = std::format("HTTP/1.1 {} {}\r\n", status, reason(status));
    if (!options.type.empty())
        out += std::format("Content-Type: {}\r\n", options.type);
    out += std::format("Content-Length: {}\r\nConnection: {}\r\n", body.size(),
                       options.keep_alive ? "keep-alive" : "close");
    for (const auto& [name, value] : options.headers)
        out += std::format("{}: {}\r\n", name, value);
    out += "\r\n";
    out += body;
    return out;
}

std::string request(std::string_view method, std::string_view target, std::string_view host,
                    const Headers& headers, std::string_view body) {
    std::string out = std::format("{} {} HTTP/1.1\r\nHost: {}\r\n", method, target, host);
    for (const auto& [name, value] : headers)
        out += std::format("{}: {}\r\n", name, value);
    if (!body.empty())
        out += std::format("Content-Length: {}\r\n", body.size());
    out += "\r\n";
    out += body;
    return out;
}

std::string_view media_type(std::string_view extension) {
    constexpr std::array<std::pair<std::string_view, std::string_view>, 14> types{
        {{".html", "text/html; charset=utf-8"},
         {".js", "text/javascript"},
         {".mjs", "text/javascript"},
         {".wasm", "application/wasm"},
         {".json", "application/json"},
         {".css", "text/css"},
         {".md", "text/markdown"},
         {".svg", "image/svg+xml"},
         {".png", "image/png"},
         {".webp", "image/webp"},
         {".ttf", "font/ttf"},
         {".woff2", "font/woff2"},
         {".txt", "text/plain; charset=utf-8"},
         {".data", "application/octet-stream"}}};
    for (const auto& [known, type] : types)
        if (known == extension)
            return type;
    return "application/octet-stream";
}

}  // namespace mlibs::http
