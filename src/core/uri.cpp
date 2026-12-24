#include "w32b/uri.h"

#include <algorithm>
#include <cctype>

namespace w32b {

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

std::string to_lower_ascii(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

std::string trim_uri_input(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    if (end - start >= 2 && s[start] == '"' && s[end - 1] == '"') {
        ++start;
        --end;
    }
    return s.substr(start, end - start);
}

std::string percent_decode(const std::string& s, bool plus_as_space) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) {
            int hi = hex_val(s[i + 1]);
            int lo = hex_val(s[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
        } else if (plus_as_space && s[i] == '+') {
            out.push_back(' ');
            continue;
        }
        out.push_back(s[i]);
    }
    return out;
}

std::string ParsedUri::param(const std::string& key) const {
    const std::string lkey = to_lower_ascii(key);
    for (const auto& kv : params) {
        if (to_lower_ascii(kv.first) == lkey) {
            return kv.second;
        }
    }
    return {};
}

ParsedUri parse_uri(const std::string& raw_uri) {
    ParsedUri out;
    out.raw = trim_uri_input(raw_uri);
    if (out.raw.empty()) return out;

    const size_t colon = out.raw.find(':');
    if (colon == std::string::npos || colon == 0) return out;

    // Validate scheme chars per RFC 3986: ALPHA *( ALPHA / DIGIT / "+" / "-" / "." )
    if (!std::isalpha(static_cast<unsigned char>(out.raw[0]))) return out;
    for (size_t i = 1; i < colon; ++i) {
        unsigned char c = static_cast<unsigned char>(out.raw[i]);
        if (!std::isalnum(c) && c != '+' && c != '-' && c != '.') return out;
    }

    out.scheme = to_lower_ascii(out.raw.substr(0, colon));
    std::string rest = out.raw.substr(colon + 1);

    // Strip fragment '#'
    const size_t hash_pos = rest.find('#');
    if (hash_pos != std::string::npos) {
        rest.resize(hash_pos);
    }

    // Split query '?'
    const size_t q_pos = rest.find('?');
    std::string path_part;
    if (q_pos != std::string::npos) {
        path_part = rest.substr(0, q_pos);
        out.query = rest.substr(q_pos + 1);
    } else {
        path_part = rest;
    }

    // Strip leading slashes from target (e.g. ms-settings://network-wifi -> network-wifi)
    size_t lead = 0;
    while (lead < path_part.size() && path_part[lead] == '/') ++lead;
    path_part = path_part.substr(lead);

    // Strip trailing slashes
    while (!path_part.empty() && path_part.back() == '/') path_part.pop_back();

    out.raw_target = path_part;
    out.target = to_lower_ascii(path_part);

    // Windows search-ms: places key=value&key2=val2 directly after the colon without '?'
    if (out.scheme == "search-ms" && out.query.empty() && path_part.find('=') != std::string::npos) {
        out.query = path_part;
    }

    // Parse query parameters
    if (!out.query.empty()) {
        size_t pos = 0;
        while (pos <= out.query.size()) {
            size_t amp = out.query.find('&', pos);
            std::string pair = (amp == std::string::npos)
                                   ? out.query.substr(pos)
                                   : out.query.substr(pos, amp - pos);
            if (!pair.empty()) {
                size_t eq = pair.find('=');
                if (eq != std::string::npos) {
                    out.params.emplace_back(
                        percent_decode(pair.substr(0, eq), true),
                        percent_decode(pair.substr(eq + 1), true));
                } else {
                    out.params.emplace_back(percent_decode(pair, true), "");
                }
            }
            if (amp == std::string::npos) break;
            pos = amp + 1;
        }
    }

    out.valid = true;
    return out;
}

static bool is_safe_http_url(const std::string& url) {
    std::string low = to_lower_ascii(url);
    return low.rfind("https://", 0) == 0 || low.rfind("http://", 0) == 0;
}

std::string extract_edge_redirect_url(const ParsedUri& uri) {
    if (!uri.valid || uri.scheme != "microsoft-edge") return {};

    // Case 1: microsoft-edge:?url=https%3A%2F%2Fexample.com
    std::string url = uri.param("url");
    if (!url.empty()) {
        // Sometimes double-encoded by Windows Search/Widgets
        if (url.find("%3A") != std::string::npos || url.find("%3a") != std::string::npos) {
            std::string decoded = percent_decode(url, false);
            if (is_safe_http_url(decoded)) return decoded;
        }
        if (is_safe_http_url(url)) return url;
    }

    // Case 2: microsoft-edge:https://example.com or microsoft-edge://https://example.com
    if (is_safe_http_url(uri.raw_target)) {
        std::string full = uri.raw_target;
        if (!uri.query.empty()) {
            full += "?" + uri.query;
        }
        return full;
    }

    // Case 3: microsoft-edge:?upn=...&url=... or raw after colon
    const size_t colon = uri.raw.find(':');
    if (colon != std::string::npos) {
        std::string tail = uri.raw.substr(colon + 1);
        while (!tail.empty() && tail.front() == '/') tail.erase(tail.begin());
        if (is_safe_http_url(tail)) return tail;
    }

    return {};
}

SearchMsQuery extract_search_ms_query(const ParsedUri& uri) {
    SearchMsQuery res;
    if (!uri.valid || uri.scheme != "search-ms") return res;

    res.query = uri.param("query");
    if (res.query.empty()) {
        res.query = uri.param("subquery");
    }

    // Inspect crumb parameters for location:
    // CVE / phishing vector: search-ms:query=invoice&crumb=location:\\attacker.com\share
    for (const auto& kv : uri.params) {
        if (to_lower_ascii(kv.first) == "crumb") {
            std::string val = kv.second;
            std::string low = to_lower_ascii(val);
            const std::string loc_prefix = "location:";
            size_t loc_pos = low.find(loc_prefix);
            if (loc_pos != std::string::npos) {
                std::string path = val.substr(loc_pos + loc_prefix.size());
                // Reject UNC paths (\\host, //host), WebDAV (http:, https:), or relative traversal
                std::string low_path = to_lower_ascii(path);
                if (path.rfind("\\\\", 0) == 0 || path.rfind("//", 0) == 0 ||
                    low_path.rfind("http:", 0) == 0 || low_path.rfind("https:", 0) == 0 ||
                    low_path.rfind("dav", 0) == 0 || path.find("@") != std::string::npos) {
                    res.blocked_remote = true;
                    res.local_location.clear();
                } else if (path.size() >= 2 && std::isalpha(static_cast<unsigned char>(path[0])) && path[1] == ':') {
                    res.local_location = path;
                }
            }
        }
    }

    return res;
}

} // namespace w32b
