#pragma once

#include <string>
#include <utility>
#include <vector>

namespace w32b {

struct ParsedUri {
    std::string raw;
    std::string scheme;     // lowercase, without trailing ':' (e.g., "ms-settings")
    std::string target;     // lowercase path/target before '?' and '#' (e.g., "network-wifi")
    std::string raw_target; // case-preserved target before '?' and '#'
    std::string query;      // raw query after '?'
    std::vector<std::pair<std::string, std::string>> params; // decoded key/value query params
    bool valid = false;

    std::string param(const std::string& key) const;
};

// Lowercase ASCII helper
std::string to_lower_ascii(const std::string& s);

// Trim surrounding whitespace and optional surrounding quotes
std::string trim_uri_input(const std::string& s);

// Percent-decode a URI component (%XX -> byte; optional '+' -> space for query)
std::string percent_decode(const std::string& s, bool plus_as_space = false);

// Parse any Windows URI scheme (e.g., "ms-settings:network-wifi?foo=bar",
// "microsoft-edge:?url=https%3A%2F%2Fexample.com", "ms-photos://viewer?file=...")
ParsedUri parse_uri(const std::string& raw_uri);

// Extract safe http/https URL from a microsoft-edge: URI.
// Returns empty string if no valid http(s) URL is embedded.
std::string extract_edge_redirect_url(const ParsedUri& uri);

// Extract local search query string from search-ms: URI while rejecting
// remote UNC/SMB phishing crumbs (e.g. crumb=location:\\evil\share).
struct SearchMsQuery {
    std::string query;
    std::string local_location; // empty unless strictly a local drive path like C:\...
    bool blocked_remote = false;
};
SearchMsQuery extract_search_ms_query(const ParsedUri& uri);

} // namespace w32b
