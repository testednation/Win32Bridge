#include "w32b/wifi_xml.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace w32b {

namespace {

std::string trim_ws(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string lower_copy(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

} // namespace

std::string xml_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (char c : s) {
        switch (c) {
            case '&':  out += "&amp;";  break;
            case '<':  out += "&lt;";   break;
            case '>':  out += "&gt;";   break;
            case '"':  out += "&quot;"; break;
            case '\'': out += "&apos;"; break;
            default:   out.push_back(c); break;
        }
    }
    return out;
}

std::string to_hex_upper(const std::string& bytes) {
    static const char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (unsigned char b : bytes) {
        out.push_back(kHex[(b >> 4) & 0x0F]);
        out.push_back(kHex[b & 0x0F]);
    }
    return out;
}

std::string generate_wlan_profile_xml(const WifiProfileSpec& spec, std::string* error_out) {
    if (spec.ssid.empty() || spec.ssid.size() > 32) {
        if (error_out) *error_out = "SSID must be between 1 and 32 bytes.";
        return {};
    }
    if (spec.security != WifiSecurityType::Open) {
        if (spec.passphrase.size() < 8 || spec.passphrase.size() > 63) {
            if (error_out) *error_out = "WPA2/WPA3 passphrase must be between 8 and 63 characters.";
            return {};
        }
    }

    const std::string esc_ssid = xml_escape(spec.ssid);
    const std::string hex_ssid = to_hex_upper(spec.ssid);
    const char* auth = "open";
    const char* enc = "none";
    bool use_pmf = false;

    switch (spec.security) {
        case WifiSecurityType::Open:
            auth = "open";
            enc = "none";
            break;
        case WifiSecurityType::Wpa2Personal:
            auth = "WPA2PSK";
            enc = "AES";
            break;
        case WifiSecurityType::Wpa3Personal:
            auth = "WPA3SAE";
            enc = "AES";
            use_pmf = true;
            break;
    }

    std::ostringstream xml;
    xml << "<?xml version=\"1.0\"?>\n"
        << "<WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\">\n"
        << "  <name>" << esc_ssid << "</name>\n"
        << "  <SSIDConfig>\n"
        << "    <SSID>\n"
        << "      <hex>" << hex_ssid << "</hex>\n"
        << "      <name>" << esc_ssid << "</name>\n"
        << "    </SSID>\n";
    if (spec.hidden_ssid) {
        xml << "    <nonBroadcast>true</nonBroadcast>\n";
    }
    xml << "  </SSIDConfig>\n"
        << "  <connectionType>ESS</connectionType>\n"
        << "  <connectionMode>" << (spec.auto_connect ? "auto" : "manual") << "</connectionMode>\n"
        << "  <MSM>\n"
        << "    <security>\n"
        << "      <authEncryption>\n"
        << "        <authentication>" << auth << "</authentication>\n"
        << "        <encryption>" << enc << "</encryption>\n"
        << "        <useOneX>false</useOneX>\n";
    if (use_pmf) {
        xml << "        <transitionMode xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v4\">true</transitionMode>\n";
    }
    xml << "      </authEncryption>\n";

    if (spec.security != WifiSecurityType::Open) {
        xml << "      <sharedKey>\n"
            << "        <keyType>passPhrase</keyType>\n"
            << "        <protected>false</protected>\n"
            << "        <keyMaterial>" << xml_escape(spec.passphrase) << "</keyMaterial>\n"
            << "      </sharedKey>\n";
    }

    xml << "    </security>\n"
        << "  </MSM>\n"
        << "</WLANProfile>\n";

    if (error_out) error_out->clear();
    return xml.str();
}

std::vector<NetshNetwork> parse_netsh_wlan_networks(const std::string& output) {
    std::vector<NetshNetwork> out;
    std::istringstream iss(output);
    std::string line;
    NetshNetwork cur;
    bool have_cur = false;

    auto commit = [&]() {
        if (!have_cur || cur.ssid.empty()) return;
        for (auto& existing : out) {
            if (existing.ssid == cur.ssid) {
                if (cur.signal_pct > existing.signal_pct) existing.signal_pct = cur.signal_pct;
                if (existing.auth.empty() && !cur.auth.empty()) {
                    existing.auth = cur.auth;
                    existing.secured = cur.secured;
                    existing.wpa3 = cur.wpa3;
                }
                return;
            }
        }
        out.push_back(cur);
    };

    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string key = trim_ws(line.substr(0, colon));
        std::string val = trim_ws(line.substr(colon + 1));
        std::string klow = lower_copy(key);

        if (klow.rfind("ssid ", 0) == 0 && klow.rfind("bssid", 0) != 0) {
            commit();
            cur = NetshNetwork{};
            cur.ssid = val;
            have_cur = !val.empty();
        } else if (have_cur && (klow == "authentication" || klow.find("auth") == 0)) {
            cur.auth = val;
            std::string vlow = lower_copy(val);
            cur.secured = (vlow.find("open") == std::string::npos);
            cur.wpa3 = (vlow.find("wpa3") != std::string::npos);
        } else if (have_cur && (klow == "signal" || klow.find("signal") != std::string::npos)) {
            int pct = static_cast<int>(std::strtol(val.c_str(), nullptr, 10));
            if (pct > cur.signal_pct) cur.signal_pct = std::max(0, std::min(100, pct));
        }
    }
    commit();
    return out;
}

std::vector<std::string> parse_netsh_wlan_profiles(const std::string& output) {
    std::vector<std::string> out;
    std::istringstream iss(output);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string klow = lower_copy(trim_ws(line.substr(0, colon)));
        std::string val = trim_ws(line.substr(colon + 1));
        if (!val.empty() && klow.find("profile") != std::string::npos) {
            if (std::find(out.begin(), out.end(), val) == out.end()) {
                out.push_back(val);
            }
        }
    }
    return out;
}

std::string parse_netsh_connected_ssid(const std::string& output) {
    std::istringstream iss(output);
    std::string line;
    bool is_connected = false;
    std::string ssid;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string klow = lower_copy(trim_ws(line.substr(0, colon)));
        std::string val = trim_ws(line.substr(colon + 1));
        if (klow == "state") {
            is_connected = (lower_copy(val).find("connected") != std::string::npos &&
                            lower_copy(val).find("disconnected") == std::string::npos);
        } else if (klow == "ssid") {
            ssid = val;
        }
    }
    return is_connected ? ssid : std::string{};
}

} // namespace w32b
