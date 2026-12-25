#pragma once

#include <string>
#include <vector>

namespace w32b {

enum class WifiSecurityType {
    Open,
    Wpa2Personal,
    Wpa3Personal
};

struct WifiProfileSpec {
    std::string ssid;
    std::string passphrase; // ignored when security == Open
    WifiSecurityType security = WifiSecurityType::Wpa2Personal;
    bool auto_connect = true;
    bool hidden_ssid = false;
};

struct NetshNetwork {
    std::string ssid;
    int signal_pct = 0;
    std::string auth;
    bool secured = false;
    bool wpa3 = false;
};

// Escape XML special characters (&, <, >, ", ')
std::string xml_escape(const std::string& s);

// Hex-encode raw bytes as uppercase ASCII hex (for WLANProfile <SSID><hex>)
std::string to_hex_upper(const std::string& bytes);

// Validate and generate a complete Windows WLANProfile v1 XML document
// suitable for WlanSetProfile() on Windows 8, 8.1, 10, and 11.
std::string generate_wlan_profile_xml(const WifiProfileSpec& spec, std::string* error_out = nullptr);

// Cross-platform parsers for `netsh wlan` fallback (used when Win11 24H2 Location
// permission blocks WlanGetAvailableNetworkList or when WLANAPI cache is empty)
std::vector<NetshNetwork> parse_netsh_wlan_networks(const std::string& output);
std::vector<std::string> parse_netsh_wlan_profiles(const std::string& output);
std::string parse_netsh_connected_ssid(const std::string& output);

} // namespace w32b
